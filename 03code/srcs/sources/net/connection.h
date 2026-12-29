#pragma once
#include <libssh2.h>
#include <libssh2_sftp.h>
#include "session.h"
#include <QTcpSocket>
#include <QElapsedTimer>

class Connection
{
public:
    explicit Connection(Session &owner);
    ~Connection();
    void serve();

private:
    int call(const std::function<int()> &operation, bool service = true);
    int status(void *ptr) const;
    void require(int result, const QString &stage);
    void shellIO();
    void idle(int milliseconds);
    void verify();
    void openPty();
    void startShell();
    void checkStop() const;
    void listPending();
    QString realPath(const QString &path);
    Entries list(const QString &path);
    QString fileError() const;
    void transfer(const Job &job);
    void serviceJob(const Job &job);
    void copyFile(const Job &job, const QString &source, const QString &target, quint64 size);
    void inspect(const QString &source, bool directory, quint64 *size);
    Session &s;
    QTcpSocket socket;
    LIBSSH2_SESSION *ssh = nullptr;
    LIBSSH2_CHANNEL *shell = nullptr;
    LIBSSH2_SFTP *sftp = nullptr;
    libssh2_socket_t fd = LIBSSH2_INVALID_SOCKET;
    QByteArray writing;
    QSize lastGrid;
    QElapsedTimer refresh;
};
struct SessionError
{
    QString reason;
};
struct TransferError
{
    QString reason;
    bool fatal = false;
    bool skip = false;
};
