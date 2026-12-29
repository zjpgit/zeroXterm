#include "ui.h"
#include "i18n.h"
namespace UiKit
{
QIcon icon(const QString &name)
{
    return QIcon(":/images/icons/" + name + ".svg");
}
QPushButton *button(QString name, QString text, QString tooltip, QString role)
{
    auto b = new QPushButton;
    if (!text.isEmpty())
    {
        I18n::bind(b, "text", text);
    }
    if (!name.isEmpty())
    {
        b->setIcon(icon(name));
    }
    b->setCursor(Qt::PointingHandCursor);
    if (!tooltip.isEmpty())
    {
        I18n::bind(b, "toolTip", tooltip);
    }
    b->setObjectName(role);
    b->setIconSize(QSize(17, 17));
    b->setFocusPolicy(Qt::NoFocus);
    if (text.isEmpty())
    {
        b->setFixedSize(31, 31);
    }
    return b;
}
QLabel *symbol(QString name, int size)
{
    auto l = new QLabel;
    l->setPixmap(icon(name).pixmap(size, size));
    return l;
}
QHBoxLayout *bar(QVBoxLayout *parent, int height)
{
    auto box = new QFrame;
    box->setObjectName("bar");
    box->setFixedHeight(height);
    auto layout = new QHBoxLayout(box);
    layout->setContentsMargins(16, 0, 14, 0);
    layout->setSpacing(7);
    parent->addWidget(box);
    return layout;
}
void title(QHBoxLayout *row, QString name, QString text, QString badge)
{
    row->addWidget(symbol(name, 19));
    auto label = new QLabel;
    I18n::bind(label, "text", text);
    label->setObjectName("heading");
    row->addWidget(label);
    if (!badge.isEmpty())
    {
        auto tag = new QLabel(badge);
        tag->setObjectName("badge");
        row->addWidget(tag, 0, Qt::AlignVCenter);
    }
    row->addStretch();
}
QString bytes(quint64 amount)
{
    return QLocale::c().formattedDataSize(qint64(amount), 1, QLocale::DataSizeTraditionalFormat);
}
QString entryIcon(QString name, QString kind)
{
    if (kind == "目录")
    {
        return "folder";
    }
    auto ext = QFileInfo(name).suffix().toLower();
    if (QStringList{"gz", "sh", "json", "log", "yml", "md"}.contains(ext))
    {
        return "file-" + ext;
    }
    return "file";
}
} // namespace UiKit
