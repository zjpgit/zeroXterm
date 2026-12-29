#include "common/i18n.h"
#include "login.h"
#include "common/ui.h"
using namespace UiKit;
Login::Login(Endpoint e, QWidget *parent) : Dialog(parent, "dialog-connect", I18n::tr("新建连接"), "SSH")
{
    setWindowTitle(I18n::tr("新建 SSH 连接"));
    setMinimumWidth(435);
    auto layout = body();
    layout->addWidget(new QLabel(I18n::tr("连接名称（可选）")));
    connectionName = new QLineEdit(e.name);
    connectionName->setObjectName("connectionName");
    connectionName->setMaxLength(80);
    connectionName->setPlaceholderText(I18n::tr("留空时在首页显示服务器 IP"));
    layout->addWidget(connectionName);
    auto fields = new QGridLayout;
    fields->addWidget(new QLabel(I18n::tr("主机地址")), 0, 0);
    fields->addWidget(new QLabel(I18n::tr("端口")), 0, 1);
    address = new QLineEdit(e.host);
    address->setPlaceholderText(I18n::tr("IP 地址或主机名"));
    fields->addWidget(address, 1, 0);
    port = new QLineEdit(QString::number(e.port));
    port->setFixedWidth(84);
    port->setValidator(new QIntValidator(1, 65535, port));
    fields->addWidget(port, 1, 1);
    layout->addLayout(fields);
    layout->addWidget(new QLabel(I18n::tr("用户名")));
    user = new QLineEdit(e.user);
    user->setPlaceholderText(I18n::tr("例如 dev"));
    layout->addWidget(user);
    layout->addWidget(new QLabel(I18n::tr("密码")));
    password = new QLineEdit;
    password->setEchoMode(QLineEdit::Password);
    password->setPlaceholderText(I18n::tr("仅用于本次 SSH 认证"));
    layout->addWidget(password);
    error = new QLabel;
    error->setObjectName("error");
    error->hide();
    layout->addWidget(error);
    layout->addSpacing(7);
    auto buttons = new QHBoxLayout;
    buttons->addStretch();
    auto cancel = button({}, QT_TRANSLATE_NOOP("I18n", "取消"), {}, "outline");
    auto submitButton = button({}, QT_TRANSLATE_NOOP("I18n", "连接"), {}, "primary");
    submitButton->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(submitButton);
    layout->addLayout(buttons);
    connect(submitButton, &QPushButton::clicked, this, &Login::submit);
    connect(cancel, &QPushButton::clicked, this, &Login::reject);
    if (!e.host.isEmpty() && !e.user.isEmpty())
    {
        password->setFocus();
    }
    else
    {
        address->setFocus();
    }
}
Endpoint Login::endpoint() const
{
    return {address->text().trimmed(), port->text().toInt(), user->text().trimmed(),
            connectionName->text().trimmed()};
}
QByteArray Login::takePassword()
{
    auto data = password->text().toUtf8();
    password->clear();
    return data;
}
void Login::submit()
{
    const auto e = endpoint();
    if (e.host.isEmpty() || e.host.contains(QRegularExpression("[\\s/@]")))
    {
        error->setText(I18n::tr("请填写有效的主机名或 IP 地址"));
        address->setFocus();
    }
    else if (e.port < 1 || e.port > 65535)
    {
        error->setText(I18n::tr("端口范围为 1 至 65535"));
        port->setFocus();
    }
    else if (e.user.isEmpty())
    {
        error->setText(I18n::tr("请填写用户名"));
        user->setFocus();
    }
    else if (password->text().isEmpty())
    {
        error->setText(I18n::tr("请填写密码"));
        password->setFocus();
    }
    else
    {
        accept();
        return;
    }
    error->show();
}
