#pragma once
#include "net/session.h"
#include "common/dialog.h"
class QLineEdit;
class QLabel;
class Login final : public UiKit::Dialog
{
public:
    Login(Endpoint endpoint, QWidget *parent);
    Endpoint endpoint() const;
    QByteArray takePassword();

private:
    void submit();
    QLineEdit *address;
    QLineEdit *port;
    QLineEdit *user;
    QLineEdit *connectionName;
    QLineEdit *password;
    QLabel *error;
};
