#include "common/i18n.h"
#include "dialog.h"
#include "ui.h"

namespace UiKit
{
namespace
{
class DialogHeader final : public QFrame
{
public:
    DialogHeader(QDialog &dialog, const QString &iconName, const QString &caption, const QString &badge);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    QPoint offset;
};

DialogHeader::DialogHeader(QDialog &dialog, const QString &iconName, const QString &caption, const QString &badge)
    : QFrame(&dialog)
{
    setObjectName("dialogHeader");
    setFixedHeight(54);
    auto row = new QHBoxLayout(this);
    row->setContentsMargins(21, 0, 12, 0);
    row->setSpacing(9);
    title(row, iconName, caption, badge);
    for (auto label : findChildren<QLabel *>())
    {
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    auto closeButton = button("window-close", {}, QT_TRANSLATE_NOOP("I18n", "关闭"), "dialogClose");
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setIconSize(QSize(16, 16));
    closeButton->setFixedSize(34, 32);
    closeButton->setAutoDefault(false);
    row->addWidget(closeButton);
    connect(closeButton, &QPushButton::clicked, &dialog, &QDialog::reject);
}

void DialogHeader::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        offset = event->globalPos() - window()->frameGeometry().topLeft();
        event->accept();
        return;
    }
    QFrame::mousePressEvent(event);
}

void DialogHeader::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton)
    {
        window()->move(event->globalPos() - offset);
        event->accept();
        return;
    }
    QFrame::mouseMoveEvent(event);
}

void installHeader(QDialog &dialog, const QString &iconName, const QString &caption, const QString &badge = {})
{
    dialog.setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    dialog.setWindowTitle(caption);
    dialog.setObjectName("appDialog");
    dialog.setContentsMargins(1, 1, 1, 1);
    auto header = new DialogHeader(dialog, iconName, caption, badge);
    dialog.layout()->setMenuBar(header);
}

QLabel *messageLabel(const QString &message)
{
    auto label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setText(message);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setMinimumHeight(44);
    return label;
}
} // namespace

Dialog::Dialog(QWidget *parent, const QString &iconName, const QString &caption, const QString &badge)
    : QDialog(parent ? parent->window() : nullptr)
{
    setMinimumWidth(412);
    content = new QVBoxLayout(this);
    content->setContentsMargins(22, 18, 22, 20);
    content->setSpacing(11);
    installHeader(*this, iconName, caption, badge);
}

QVBoxLayout *Dialog::body() const
{
    return content;
}

void Dialog::addActions(const QString &action, DialogCode defaultAction)
{
    auto row = new QHBoxLayout;
    row->addStretch();
    auto cancel = button({}, QT_TRANSLATE_NOOP("I18n", "取消"), {}, "outline");
    auto submit = button({}, action, {}, "primary");
    cancel->setAutoDefault(false);
    submit->setAutoDefault(false);
    cancel->setFocusPolicy(Qt::StrongFocus);
    submit->setFocusPolicy(Qt::StrongFocus);
    row->addWidget(cancel);
    row->addWidget(submit);
    content->addSpacing(6);
    content->addLayout(row);
    auto preferred = defaultAction == Accepted ? submit : cancel;
    preferred->setDefault(true);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(submit, &QPushButton::clicked, this, &QDialog::accept);
}

bool Dialog::confirm(QWidget *parent, const QString &iconName, const QString &caption, const QString &message,
                     const QString &action)
{
    Dialog dialog(parent, iconName, caption);
    dialog.setMinimumWidth(500);
    dialog.body()->addWidget(messageLabel(message));
    dialog.addActions(action, Rejected);
    return dialog.exec() == Accepted;
}

void Dialog::inform(QWidget *parent, const QString &caption, const QString &message)
{
    Dialog dialog(parent, "dialog-help", caption);
    dialog.body()->addWidget(messageLabel(message));
    auto ok = button({}, QT_TRANSLATE_NOOP("I18n", "确定"), {}, "primary");
    ok->setDefault(true);
    dialog.body()->addWidget(ok, 0, Qt::AlignRight);
    connect(ok, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
}

QString Dialog::selectDirectory(QWidget *parent, const QString &initial)
{
    QFileDialog picker(parent->window());
    picker.setOption(QFileDialog::DontUseNativeDialog);
    picker.setFileMode(QFileDialog::Directory);
    picker.setOption(QFileDialog::ShowDirsOnly);
    picker.setDirectory(initial);
    picker.setLabelText(QFileDialog::LookIn, I18n::tr("位置"));
    picker.setLabelText(QFileDialog::FileName, I18n::tr("目录"));
    picker.setLabelText(QFileDialog::FileType, I18n::tr("类型"));
    picker.setLabelText(QFileDialog::Accept, I18n::tr("选择目录"));
    picker.setLabelText(QFileDialog::Reject, I18n::tr("取消"));
    if (auto buttons = picker.findChild<QDialogButtonBox *>())
    {
        for (auto control : buttons->buttons())
        {
            control->setCursor(Qt::PointingHandCursor);
            control->setObjectName(buttons->buttonRole(control) == QDialogButtonBox::AcceptRole ? "primary"
                                                                                                : "outline");
        }
    }
    installHeader(picker, "dialog-folder", I18n::tr("选择保存目录"));
    picker.setSizeGripEnabled(true);
    if (picker.exec() != Accepted)
    {
        return {};
    }
    return picker.selectedFiles().value(0);
}
} // namespace UiKit
