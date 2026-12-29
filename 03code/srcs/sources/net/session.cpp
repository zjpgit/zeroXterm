#include "common/i18n.h"
#include "connection.h"
#include "common/Logger.h"
#include <QCryptographicHash>
#include <QSettings>
#include <QEventLoop>
#include <QTimer>
#include <QNetworkProxy>
#include <QHostAddress>

Session::Session(const Endpoint &target, QByteArray secret, QSize size, QObject *parent)
    : QThread(parent), server(target), password(std::move(secret)), grid(size)
{
    qRegisterMetaType<Entries>("Entries");
    qRegisterMetaType<Job>("Job");
}
Session::~Session()
{
    stop();
    wait();
}
void Session::stop()
{
    stopping = true;
}
void Session::approve(bool accepted)
{
    trust = accepted ? 1 : -1;
}
void Session::send(const QByteArray &bytes)
{
    QMutexLocker lock(&mutex);
    outgoing.append(bytes);
}
void Session::resizeTerminal(QSize size)
{
    QMutexLocker lock(&mutex);
    grid = size;
}
void Session::requestWorkingDirectory(int pid)
{
    QMutexLocker lock(&mutex);
    probePid = pid;
}
void Session::browse(const QString &directory)
{
    QMutexLocker lock(&mutex);
    requested = directory;
}
void Session::enqueue(const Job &task)
{
    QMutexLocker lock(&mutex);
    queue.enqueue(task);
}
void Session::cancel(const Job &task)
{
    QMutexLocker lock(&mutex);
    task->cancelled = true;
    if (queue.removeOne(task))
    {
        lock.unlock();
        emit completed(task, QT_TRANSLATE_NOOP("I18n", "已取消"), I18n::tr("任务尚未开始，未创建本地文件。"));
    }
}
void Session::run()
{
    try
    {
        Connection connection(*this);
        connection.serve();
    }
    catch (const SessionError &e)
    {
        if (!stopping && !e.reason.isEmpty())
        {
            Logger::error(server.host + ":" + QString::number(server.port), e.reason);
            emit failed(e.reason);
        }
    }
    password.fill(0);
    password.clear();
}
Connection::Connection(Session &owner) : s(owner)
{
    refresh.start();
}
Connection::~Connection()
{
    // Keep the descriptor owned until libssh2 is through with it.
    if (ssh)
    {
        shutdown(fd, SD_BOTH);
        libssh2_session_set_blocking(ssh, 0);
        if (sftp)
        {
            libssh2_sftp_shutdown(sftp);
        }
        libssh2_session_free(ssh);
    }
    socket.abort();
}
void Connection::checkStop() const
{
    if (s.stopping)
    {
        throw SessionError{};
    }
}
void Connection::idle(int milliseconds)
{
    fd_set readable, writable;
    FD_ZERO(&readable);
    FD_ZERO(&writable);
    FD_SET(fd, &readable);
    if (libssh2_session_block_directions(ssh) & LIBSSH2_SESSION_BLOCK_OUTBOUND)
    {
        FD_SET(fd, &writable);
    }
    timeval timeout = {0, milliseconds * 1000};
    if (select(0, &readable, &writable, nullptr, &timeout) == SOCKET_ERROR)
    {
        throw SessionError{I18n::tr("网络等待失败 (WSA %1)").arg(WSAGetLastError())};
    }
}
int Connection::status(void *ptr) const
{
    if (ptr)
    {
        return 0;
    }
    int error = libssh2_session_last_errno(ssh);
    return error ? error : -1;
}
// libssh2 keeps resumable operations on the session. Only this worker touches it.
int Connection::call(const std::function<int()> &operation, bool service)
{
    QElapsedTimer timer;
    timer.start();
    for (;;)
    {
        checkStop();
        int result = operation();
        if (result != LIBSSH2_ERROR_EAGAIN)
        {
            if (result == LIBSSH2_ERROR_SOCKET_DISCONNECT || result == LIBSSH2_ERROR_SOCKET_RECV ||
                result == LIBSSH2_ERROR_SOCKET_SEND)
            {
                throw SessionError{I18n::tr("服务器断开或网络中断")};
            }
            return result;
        }
        if (timer.elapsed() > 20000)
        {
            throw SessionError{I18n::tr("SSH 通信超时，请检查网络后重新连接")};
        }
        const bool sending = libssh2_session_block_directions(ssh) & LIBSSH2_SESSION_BLOCK_OUTBOUND;
        if (service && shell && !sending)
        {
            shellIO();
        }
        idle(12);
    }
}
void Connection::require(int result, const QString &stage)
{
    if (result < 0)
    {
        throw SessionError{stage + QString(" (SSH %1)").arg(result)};
    }
}
void Connection::verify()
{
    size_t length = 0;
    int type = 0;
    auto raw = libssh2_session_hostkey(ssh, &length, &type);
    if (!raw || !length)
    {
        throw SessionError{I18n::tr("服务器未提供主机密钥")};
    }
    const auto digest = QCryptographicHash::hash(QByteArray(raw, int(length)), QCryptographicHash::Sha256);
    const QString fingerprint = "SHA256:" + QString::fromLatin1(digest.toBase64(QByteArray::OmitTrailingEquals));
    QSettings settings;
    const QString id = s.server.host.toLower() + ":" + QString::number(s.server.port);
    const QString key = "knownHosts/" + QString::fromLatin1(id.toUtf8().toHex());
    if (settings.contains(key))
    {
        if (settings.value(key).toString() != fingerprint)
        {
            throw SessionError{I18n::tr("主机密钥已变化，已阻止登录。请联系管理员核实。\n当前指纹 ") +
                               fingerprint};
        }
        return;
    }
    emit s.verifyHost(fingerprint);
    while (s.trust == 0)
    {
        checkStop();
        QThread::msleep(20);
    }
    if (s.trust != 1)
    {
        throw SessionError{};
    }
    // Two tabs can confirm their first trust prompt for the same endpoint together.
    static QMutex knownHosts;
    QMutexLocker lock(&knownHosts);
    if (settings.contains(key) && settings.value(key).toString() != fingerprint)
    {
        throw SessionError{I18n::tr("主机密钥与其他标签刚确认的指纹不一致，已阻止登录。")};
    }
    settings.setValue(key, fingerprint);
    settings.sync();
    if (settings.status() != QSettings::NoError)
    {
        throw SessionError{I18n::tr("无法保存主机信任记录")};
    }
}
void Connection::serve()
{
    QEventLoop loop;
    QTimer poll;
    QElapsedTimer timeout;
    timeout.start();
    QObject::connect(&poll, &QTimer::timeout, &loop,
                     [&]()
                     {
                         if (s.stopping || socket.state() == QAbstractSocket::ConnectedState ||
                             socket.state() == QAbstractSocket::UnconnectedState || timeout.elapsed() > 10000)
                         {
                             loop.quit();
                         }
                     });
    poll.start(20);
    socket.setProxy(QNetworkProxy::NoProxy);
    QObject::connect(&socket, &QTcpSocket::connected, &loop, &QEventLoop::quit);
    socket.connectToHost(s.server.host, quint16(s.server.port));
    if (socket.state() != QAbstractSocket::ConnectedState)
    {
        loop.exec();
    }
    poll.stop();
    checkStop();
    if (socket.state() != QAbstractSocket::ConnectedState)
    {
        throw SessionError{timeout.elapsed() > 10000
                               ? I18n::tr("连接超时")
                               : I18n::tr("主机不可达或连接被拒绝 · ") + socket.errorString()};
    }
    socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    socket.setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    fd = libssh2_socket_t(socket.socketDescriptor());
    ssh = libssh2_session_init();
    if (!ssh)
    {
        throw SessionError{I18n::tr("SSH 会话初始化失败")};
    }
    libssh2_session_set_blocking(ssh, 0);
    require(call(
                [&]()
                {
                    return libssh2_session_handshake(ssh, fd);
                }),
            I18n::tr("SSH 握手失败，请检查端口和服务器算法"));
    verify();
    const QByteArray user = s.server.user.toUtf8();
    int rc = call(
        [&]()
        {
            return libssh2_userauth_password_ex(ssh, user.constData(), user.size(), s.password.constData(),
                                                s.password.size(), nullptr);
        });
    s.password.fill(0);
    s.password.clear();
    require(rc, I18n::tr("密码认证失败，请检查用户名、密码及服务器登录策略"));
    openPty();
    startShell();
    emit s.ready(QString::fromLatin1(libssh2_session_methods(ssh, LIBSSH2_METHOD_CRYPT_CS)),
                 socket.peerAddress().toString());
    s.browse(".");
    for (;;)
    {
        checkStop();
        shellIO();
        listPending();
        Job job;
        {
            QMutexLocker lock(&s.mutex);
            if (!s.queue.isEmpty())
            {
                job = s.queue.dequeue();
            }
        }
        if (job)
        {
            transfer(job);
        }
        else
        {
            idle(12);
        }
    }
}
void Connection::openPty()
{
    require(call(
                [&]()
                {
                    shell = libssh2_channel_open_session(ssh);
                    return status(shell);
                },
                false),
            I18n::tr("无法创建 Shell 通道"));
    {
        QMutexLocker lock(&s.mutex);
        lastGrid = s.grid;
    }
    require(call(
                [&]()
                {
                    return libssh2_channel_request_pty_ex(shell, "xterm-256color", 14, nullptr, 0,
                                                          lastGrid.width(), lastGrid.height(), 0, 0);
                },
                false),
            I18n::tr("服务器拒绝分配伪终端"));
}
void Connection::startShell()
{
    // exec preserves the PID of the interactive login shell. Never feed tracking commands
    // into the PTY, where a foreground application might consume them as user input.
    static const char launch[] =
        R"shell(exec /bin/sh -c 'printf "\033]777;zeroXterm:%s\007" "$$"; exec "${SHELL:-/bin/sh}" -il')shell";
    const QByteArray banner(libssh2_session_banner_get(ssh));
    if (!banner.contains("OpenSSH_for_Windows"))
    {
        int started = call(
            [&]()
            {
                return libssh2_channel_exec(shell, launch);
            },
            false);
        if (started != LIBSSH2_ERROR_CHANNEL_REQUEST_DENIED)
        {
            require(started, I18n::tr("启动远程登录 Shell 失败"));
            return;
        }
        Logger::error("启动交互终端", "服务器禁用 exec，回退到普通 Shell 和 OSC 7");
        require(call(
                    [&]()
                    {
                        return libssh2_channel_free(shell);
                    },
                    false),
                I18n::tr("释放被拒绝的终端通道失败"));
        shell = nullptr;
        openPty();
    }
    require(call(
                [&]()
                {
                    return libssh2_channel_shell(shell);
                },
                false),
            I18n::tr("启动远程 Shell 失败"));
}
void Connection::shellIO()
{
    checkStop();
    QSize grid;
    {
        QMutexLocker lock(&s.mutex);
        writing.swap(s.outgoing);
        grid = s.grid;
    }
    int pos = 0;
    while (pos < writing.size())
    {
        int count = call(
            [&]()
            {
                return int(
                    libssh2_channel_write(shell, writing.constData() + pos, qMin(16384, writing.size() - pos)));
            },
            false);
        require(count, I18n::tr("终端输入发送失败"));
        if (!count)
        {
            throw SessionError{I18n::tr("终端写入中断")};
        }
        pos += count;
    }
    writing.clear();
    if (grid != lastGrid)
    {
        int rc = call(
            [&]()
            {
                return libssh2_channel_request_pty_size(shell, grid.width(), grid.height());
            },
            false);
        if (rc < 0)
        {
            Logger::error("调整 PTY 大小", QString::number(rc));
        }
        lastGrid = grid;
    }
    char buf[16384];
    QByteArray data;
    for (int stream = 0; stream < 2; ++stream)
    {
        for (int n = 0; n < 8; ++n)
        {
            int len = int(libssh2_channel_read_ex(shell, stream, buf, sizeof(buf)));
            if (len == LIBSSH2_ERROR_EAGAIN || len == 0)
            {
                break;
            }
            require(len, I18n::tr("读取终端失败，连接已中断"));
            data.append(buf, len);
        }
    }
    if (!data.isEmpty())
    {
        emit s.received(data);
    }
    if (libssh2_channel_eof(shell))
    {
        throw SessionError{I18n::tr("远程 Shell 已退出")};
    }
}
