#pragma once
#include <QThread>
#include <QMutex>
#include <QQueue>
#include <QSet>
#include <QSize>
#include <QDateTime>
#include <atomic>
#include <memory>
#include <functional>

struct Endpoint
{
    QString host;
    int port = 22;
    QString user;
    QString name;
};
struct RemoteEntry
{
    QString name;
    QString kind;
    quint64 size = 0;
    QDateTime modified;
};
using Entries = QVector<RemoteEntry>;
Q_DECLARE_METATYPE(Entries)
struct Download
{
    QString source;
    QString target;
    bool directory = false;
    std::atomic_bool cancelled{false};
    std::atomic_bool paused{false};
};
using Job = std::shared_ptr<Download>;
Q_DECLARE_METATYPE(Job)

class Connection;
class Session final : public QThread
{
    Q_OBJECT
public:
    Session(const Endpoint &server, QByteArray password, QSize grid, QObject *parent = nullptr);
    ~Session() override;
    void approve(bool trust);
    void send(const QByteArray &bytes);
    void resizeTerminal(QSize grid);
    void requestWorkingDirectory(int pid);
    void browse(const QString &directory);
    void enqueue(const Job &task);
    void cancel(const Job &task);
    void stop();
signals:
    void verifyHost(QString fingerprint);
    void ready(QString cipher, QString peerIp);
    void received(QByteArray bytes);
    void workingDirectory(QString folder);
    void listing(QString path, Entries entries, QString error);
    void progress(Job job, quint64 current, quint64 total, QString state);
    void completed(Job job, QString state, QString details);
    void failed(QString reason);

protected:
    void run() override;

private:
    friend class Connection;
    Endpoint server;
    QByteArray password;
    QMutex mutex;
    QByteArray outgoing;
    QSize grid;
    QString requested;
    int probePid = 0;
    QQueue<Job> queue;
    std::atomic_int trust{0};
    std::atomic_bool stopping{false};
};
namespace Paths
{
bool safeName(const QString &name);
QString uniqueName(const QString &path, bool directory, const QSet<QString> &reserved = {});
} // namespace Paths
