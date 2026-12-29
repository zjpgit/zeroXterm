#include "common/i18n.h"
#include "connection.h"
#include "common/Logger.h"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QSet>

namespace
{
QString child(const QString &base, const QString &name)
{
    return base.endsWith('/') ? base + name : base + "/" + name;
}
bool exists(const QString &path)
{
    QFileInfo info(path);
    return info.exists() || info.isSymLink();
}
QString kindOf(const LIBSSH2_SFTP_ATTRIBUTES &a)
{
    if (a.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS)
    {
        if (LIBSSH2_SFTP_S_ISDIR(a.permissions))
        {
            return QT_TRANSLATE_NOOP("I18n", "目录");
        }
        if (LIBSSH2_SFTP_S_ISREG(a.permissions))
        {
            return QT_TRANSLATE_NOOP("I18n", "文件");
        }
        if (LIBSSH2_SFTP_S_ISLNK(a.permissions))
        {
            return QT_TRANSLATE_NOOP("I18n", "链接");
        }
    }
    return QT_TRANSLATE_NOOP("I18n", "特殊");
}
} // namespace
bool Paths::safeName(const QString &name)
{
    static const QRegularExpression invalid(
        R"rx([\\/:*?"<>|\x00-\x1f]|[. ]$|^(CON|PRN|AUX|NUL|COM[0-9¹²³]|LPT[0-9¹²³]|CONIN\$|CONOUT\$)(?: *\.|$))rx",
        QRegularExpression::CaseInsensitiveOption);
    return !name.isEmpty() && !invalid.match(name).hasMatch();
}
QString Paths::uniqueName(const QString &path, bool directory, const QSet<QString> &reserved)
{
    QFileInfo f(path);
    QString suffix = directory ? QString() : f.suffix();
    if (path.endsWith(".tar.gz", Qt::CaseInsensitive) && !directory)
    {
        suffix = path.right(6);
    }
    QString base = path;
    if (!suffix.isEmpty() && suffix.size() + 1 < f.fileName().size())
    {
        base.chop(suffix.size() + 1);
    }
    QString result = path;
    for (int i = 1; exists(result) || reserved.contains(result.toCaseFolded()); ++i)
    {
        result = base + QString(" (%1)").arg(i) + path.mid(base.size());
    }
    return result;
}
QString Connection::fileError() const
{
    const auto code = libssh2_sftp_last_error(sftp);
    if (code == LIBSSH2_FX_PERMISSION_DENIED)
    {
        return I18n::tr("无权访问");
    }
    if (code == LIBSSH2_FX_NO_SUCH_FILE || code == LIBSSH2_FX_NO_SUCH_PATH)
    {
        return I18n::tr("路径不存在");
    }
    return I18n::tr("SFTP 错误 %1，SSH %2").arg(code).arg(libssh2_session_last_errno(ssh));
}
QString Connection::realPath(const QString &path)
{
    QByteArray bytes = path.toUtf8();
    char buffer[8192];
    int n = call(
        [&]()
        {
            return libssh2_sftp_realpath(sftp, bytes.constData(), buffer, sizeof(buffer));
        });
    if (n <= 0 || buffer[0] != '/')
    {
        throw TransferError{fileError()};
    }
    return QString::fromUtf8(buffer, n);
}
Entries Connection::list(const QString &path)
{
    Entries result;
    QByteArray bytes = path.toUtf8();
    LIBSSH2_SFTP_HANDLE *dir = nullptr;
    if (call(
            [&]()
            {
                dir = libssh2_sftp_opendir(sftp, bytes.constData());
                return status(dir);
            }) < 0)
    {
        throw TransferError{fileError(), false, true};
    }
    QString problem;
    for (;;)
    {
        char buffer[8192];
        LIBSSH2_SFTP_ATTRIBUTES a = {};
        int n = call(
            [&]()
            {
                return libssh2_sftp_readdir(dir, buffer, sizeof(buffer), &a);
            });
        if (n <= 0)
        {
            if (n < 0)
            {
                problem = fileError();
            }
            break;
        }
        QByteArray raw(buffer, n);
        if (raw == "." || raw == "..")
        {
            continue;
        }
        QString name = QString::fromUtf8(raw);
        QString kind = kindOf(a);
        if (raw.contains('\0') || raw.contains('/') || name.toUtf8() != raw)
        {
            kind = "特殊";
        }
        result.push_back({name, kind, a.filesize, QDateTime::fromSecsSinceEpoch(a.mtime)});
    }
    if (call(
            [&]()
            {
                return libssh2_sftp_closedir(dir);
            }) < 0 &&
        problem.isEmpty())
    {
        problem = fileError();
    }
    if (!problem.isEmpty())
    {
        throw TransferError{problem};
    }
    return result;
}
void Connection::listPending()
{
    QString path;
    int pid = 0;
    {
        QMutexLocker lock(&s.mutex);
        path.swap(s.requested);
        pid = s.probePid;
        s.probePid = 0;
    }
    if (pid > 0 && sftp)
    {
        QByteArray link = "/proc/" + QByteArray::number(pid) + "/cwd";
        char buffer[8192];
        int n = call(
            [&]()
            {
                return libssh2_sftp_readlink(sftp, link.constData(), buffer, sizeof(buffer));
            });
        if (n > 0 && buffer[0] == '/' && !QByteArray(buffer, n).contains(char(0)))
        {
            emit s.workingDirectory(QString::fromUtf8(buffer, n));
        }
        else
        {
            Logger::error("读取远端 Shell 工作目录 " + QString::fromLatin1(link), fileError());
            emit s.workingDirectory({});
        }
    }
    if (path.isEmpty())
    {
        return;
    }
    try
    {
        if (!sftp && call(
                         [&]()
                         {
                             sftp = libssh2_sftp_init(ssh);
                             return status(sftp);
                         }) < 0)
        {
            throw TransferError{I18n::tr("SFTP 不可用，请检查服务器配置后刷新重试")};
        }
        path = realPath(path);
        auto entries = list(path);
        emit s.listing(path, entries, {});
    }
    catch (const TransferError &e)
    {
        Logger::error("读取远程目录 " + path, e.reason);
        emit s.listing(path, {}, e.reason);
    }
}
void Connection::serviceJob(const Job &job)
{
    do
    {
        shellIO();
        listPending();
        if (job->cancelled)
        {
            return;
        }
        if (job->paused)
        {
            idle(20);
        }
    } while (job->paused);
}
void Connection::inspect(const QString &source, bool directory, quint64 *size)
{
    QByteArray bytes = source.toUtf8();
    LIBSSH2_SFTP_ATTRIBUTES a = {};
    if (call(
            [&]()
            {
                return libssh2_sftp_lstat(sftp, bytes.constData(), &a);
            }) < 0)
    {
        throw TransferError{fileError(), false, true};
    }
    if (kindOf(a) != (directory ? "目录" : "文件") || (!directory && !(a.flags & LIBSSH2_SFTP_ATTR_SIZE)))
    {
        throw TransferError{I18n::tr("文件类型变化、符号链接或未知大小"), false, true};
    }
    *size = a.filesize;
}
void Connection::copyFile(const Job &job, const QString &source, const QString &target, quint64 size)
{
    QTemporaryFile temp(QFileInfo(target).absolutePath() + "/.zeroXterm-XXXXXX");
    if (!temp.open())
    {
        throw TransferError{temp.errorString(), true};
    }
    auto remote = source.toUtf8();
    LIBSSH2_SFTP_HANDLE *file = nullptr;
    if (call(
            [&]()
            {
                file = libssh2_sftp_open(sftp, remote.constData(), LIBSSH2_FXF_READ, 0);
                return status(file);
            }) < 0)
    {
        throw TransferError{fileError(), false, true};
    }
    quint64 received = 0;
    QString issue;
    bool diskError = false;
    if (!job->directory)
    {
        emit s.progress(job, 0, size, QT_TRANSLATE_NOOP("I18n", "下载中"));
    }
    while (!job->cancelled)
    {
        char data[65536];
        int n = call(
            [&]()
            {
                return int(libssh2_sftp_read(file, data, sizeof(data)));
            });
        if (n < 0)
        {
            issue = fileError();
            break;
        }
        if (!n)
        {
            break;
        }
        if (received + quint64(n) > size)
        {
            issue = I18n::tr("下载期间文件大小变化");
            break;
        }
        if (temp.write(data, n) != n)
        {
            diskError = true;
            issue = temp.errorString();
            break;
        }
        received += n;
        if (!job->directory && refresh.elapsed() >= 90)
        {
            emit s.progress(job, received, size, QT_TRANSLATE_NOOP("I18n", "下载中"));
            refresh.restart();
        }
        serviceJob(job);
    }
    if (call(
            [&]()
            {
                return libssh2_sftp_close(file);
            }) < 0 &&
        issue.isEmpty())
    {
        issue = fileError();
    }
    if (job->cancelled)
    {
        return;
    }
    if (!issue.isEmpty())
    {
        throw TransferError{issue, diskError};
    }
    if (received != size)
    {
        throw TransferError{I18n::tr("传输字节数与源文件大小不一致")};
    }
    if (!temp.flush())
    {
        throw TransferError{temp.errorString(), true};
    }
    temp.close();
    // Same-volume rename without replacement. Never fall back to copying a partial file.
    if (!temp.rename(target))
    {
        throw TransferError{temp.errorString(), true};
    }
    temp.setAutoRemove(false);
    if (!job->directory)
    {
        emit s.progress(job, size, size, QT_TRANSLATE_NOOP("I18n", "下载中"));
    }
}
void Connection::transfer(const Job &job)
{
    struct Item
    {
        QString source;
        QString target;
        bool directory;
    };
    QVector<Item> items{{job->source, job->target, job->directory}};
    int skipped = 0, failed = 0, success = 0;
    QStringList problems;
    auto record = [&](const QString &path, const TransferError &e)
    {
        if (e.skip)
        {
            ++skipped;
        }
        else
        {
            ++failed;
        }
        Logger::error("下载 " + path, e.reason);
        problems << path + " · " + e.reason;
    };
    if (job->directory)
    {
        emit s.progress(job, 0, 0, QT_TRANSLATE_NOOP("I18n", "正在统计"));
    }
    // Breadth-first traversal avoids following symlinks and unbounded recursive calls.
    for (int i = 0; i < items.size() && !job->cancelled; ++i)
    {
        Item item = items.at(i);
        if (!item.directory)
        {
            continue;
        }
        serviceJob(job);
        try
        {
            quint64 ignored = 0;
            inspect(item.source, true, &ignored);
            auto entries = list(item.source);
            for (const auto &entry : entries)
            {
                QString path = child(item.source, entry.name);
                if (!Paths::safeName(entry.name) || (entry.kind != "文件" && entry.kind != "目录"))
                {
                    record(path, {I18n::tr("符号链接、特殊类型或 Windows 不支持的名称"), false, true});
                    continue;
                }
                items.append(Item{path, child(item.target, entry.name), entry.kind == "目录"});
            }
        }
        catch (const TransferError &e)
        {
            record(item.source, e);
            items[i].target.clear();
        }
    }
    QSet<QString> created;
    int total = items.size() + skipped + failed;
    for (const auto &item : items)
    {
        if (item.target.isEmpty())
        {
            --total;
        }
    }
    for (const auto &item : items)
    {
        if (item.target.isEmpty())
        {
            continue;
        }
        serviceJob(job);
        if (job->cancelled)
        {
            break;
        }
        try
        {
            auto parent = QFileInfo(item.target).absolutePath();
            if (!Paths::safeName(QFileInfo(item.target).fileName()) || exists(item.target) ||
                (item.target != job->target && !created.contains(parent)) || QFileInfo(parent).isSymLink())
            {
                throw TransferError{I18n::tr("目标重名或路径不安全，未覆盖"), false, true};
            }
            quint64 size = 0;
            inspect(item.source, item.directory, &size);
            if (item.directory)
            {
                if (!QDir().mkdir(item.target))
                {
                    throw TransferError{I18n::tr("无法创建目录 ") + item.target, false, false};
                }
                created.insert(item.target);
            }
            else
            {
                copyFile(job, item.source, item.target, size);
            }
            if (!job->cancelled)
            {
                ++success;
            }
        }
        catch (const TransferError &e)
        {
            record(item.source, e);
            if (e.fatal)
            {
                break;
            }
        }
        if (job->directory && (refresh.elapsed() > 75 || success + skipped + failed == total))
        {
            refresh.restart();
            emit s.progress(job, success + skipped + failed, total, QT_TRANSLATE_NOOP("I18n", "下载中"));
        }
    }
    QString state = job->cancelled ? QT_TRANSLATE_NOOP("I18n", "已取消")
                                   : (failed || skipped ? (success ? QT_TRANSLATE_NOOP("I18n", "部分完成")
                                                                   : QT_TRANSLATE_NOOP("I18n", "未完成"))
                                                        : QT_TRANSLATE_NOOP("I18n", "已完成"));
    problems.prepend(I18n::tr("成功 %1 项，跳过 %2 项，失败 %3 项").arg(success).arg(skipped).arg(failed));
    emit s.completed(job, state, problems.join('\n'));
}
