#include "Logger.h"
#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QDir>
#include <QStandardPaths>
#include <QDebug>
void Logger::error(const QString &where, const QString &reason)
{
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    QString entry = QDateTime::currentDateTime().toString(Qt::ISODate) + " " + where + " - " + reason;
    entry.replace('\r', ' ').replace('\n', ' ');
    qWarning().noquote() << entry;
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QFile log(dir + "/errors.log");
    if (!QDir().mkpath(dir) || !log.open(QIODevice::WriteOnly | QIODevice::Append) ||
        log.write(entry.toUtf8() + "\n") < 0)
    {
        qWarning() << "无法写入日志" << log.fileName() << log.errorString();
    }
}
