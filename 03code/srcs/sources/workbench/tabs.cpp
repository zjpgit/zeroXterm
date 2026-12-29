#include "common/i18n.h"
#include "window.h"
#include "common/dialog.h"
#include "common/ui.h"
using namespace UiKit;

namespace
{
class SessionTabs final : public QTabBar
{
public:
    void reveal(int index);

protected:
    QSize tabSizeHint(int index) const override;
    QSize minimumTabSizeHint(int index) const override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QToolButton *scrollButton(Qt::ArrowType direction) const;
    int wheelRemainder = 0;
};

QSize SessionTabs::tabSizeHint(int index) const
{
    const int textWidth = fontMetrics().horizontalAdvance(tabText(index));
    return QSize(qBound(174, textWidth + 74, 264), 36);
}

QSize SessionTabs::minimumTabSizeHint(int index) const
{
    return tabSizeHint(index);
}

QToolButton *SessionTabs::scrollButton(Qt::ArrowType direction) const
{
    for (auto arrow : findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly))
    {
        if (arrow->isVisible() && arrow->arrowType() == direction)
        {
            return arrow;
        }
    }
    return nullptr;
}

void SessionTabs::reveal(int index)
{
    // Qt only scrolls on a change of index. The active tab may have been scrolled out of view.
    auto left = scrollButton(Qt::LeftArrow);
    auto right = scrollButton(Qt::RightArrow);
    if (!left || !right)
    {
        return;
    }
    for (int step = 0; step < count(); ++step)
    {
        const auto rect = tabRect(index);
        if (rect.left() < 0 && left->isEnabled())
        {
            left->click();
        }
        else if (rect.left() > 0 && rect.right() >= left->x() && right->isEnabled())
        {
            right->click();
        }
        else
        {
            break;
        }
    }
}

void SessionTabs::wheelEvent(QWheelEvent *event)
{
    // Scroll the strip itself. QTabBar's default wheel handler switches the active shell.
    const bool pixels = !event->pixelDelta().isNull();
    const QPoint delta = pixels ? event->pixelDelta() : event->angleDelta();
    const int distance = qAbs(delta.x()) > qAbs(delta.y()) ? delta.x() : delta.y();
    if (distance == 0)
    {
        return;
    }
    event->accept();
    if ((distance > 0) != (wheelRemainder > 0))
    {
        wheelRemainder = 0;
    }
    wheelRemainder += distance;
    const int threshold = pixels ? 48 : 120;
    const int steps = qAbs(wheelRemainder) / threshold;
    wheelRemainder %= threshold;
    const auto direction = distance > 0 ? Qt::LeftArrow : Qt::RightArrow;
    if (auto arrow = scrollButton(direction))
    {
        for (int i = 0; i < steps && arrow->isEnabled(); ++i)
        {
            arrow->click();
        }
    }
}

class ConnectionPopup final : public QFrame
{
public:
    explicit ConnectionPopup(QWidget *parent);
    void openAt(QWidget *anchor, int currentRow);
    QListWidget *list;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void filterRows(const QString &query);
    QLineEdit *filter;
    QLabel *count, *empty;
};

ConnectionPopup::ConnectionPopup(QWidget *parent) : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName("connectionPopup");
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_NoMouseReplay);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);
    auto top = new QHBoxLayout;
    top->addWidget(new QLabel(I18n::tr("所有连接")));
    count = new QLabel;
    count->setObjectName("badge");
    top->addWidget(count);
    top->addStretch();
    auto shortcut = new QLabel("Ctrl+Shift+L");
    shortcut->setObjectName("pickerHint");
    top->addWidget(shortcut);
    layout->addLayout(top);
    filter = new QLineEdit;
    filter->setObjectName("connectionFilter");
    filter->setPlaceholderText(I18n::tr("搜索连接名、IP、主机、用户名或端口"));
    filter->addAction(icon("search"), QLineEdit::LeadingPosition);
    filter->setClearButtonEnabled(true);
    filter->installEventFilter(this);
    layout->addWidget(filter);
    list = new QListWidget;
    list->setObjectName("openSessions");
    list->setFrameShape(QFrame::NoFrame);
    list->setFocusPolicy(Qt::NoFocus);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setMouseTracking(true);
    list->viewport()->setCursor(Qt::PointingHandCursor);
    layout->addWidget(list, 1);
    empty = new QLabel(I18n::tr("没有匹配的连接"));
    empty->setObjectName("pickerHint");
    empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(empty, 1);
    connect(filter, &QLineEdit::textChanged, this, &ConnectionPopup::filterRows);
    connect(filter, &QLineEdit::returnPressed, this,
            [this]()
            {
                if (auto item = list->currentItem())
                {
                    emit list->itemActivated(item);
                }
            });
}

void ConnectionPopup::openAt(QWidget *anchor, int currentRow)
{
    const QPoint origin = anchor->mapToGlobal(QPoint(anchor->width(), anchor->height() + 6));
    auto screen = QGuiApplication::screenAt(origin);
    const auto area = (screen ? screen : QGuiApplication::primaryScreen())->availableGeometry();
    const int popupWidth = qMin(400, area.width());
    const int popupHeight = qMin(112 + 60 * qMin(7, list->count()), area.height());
    const int x = qBound(area.left(), origin.x() - popupWidth, area.right() - popupWidth + 1);
    const int y = qBound(area.top(), origin.y(), area.bottom() - popupHeight + 1);
    filterRows({});
    setGeometry(x, y, popupWidth, popupHeight);
    show();
    list->setCurrentRow(qMax(0, currentRow));
    list->scrollToItem(list->currentItem(), QAbstractItemView::PositionAtCenter);
    filter->setFocus();
}

void ConnectionPopup::filterRows(const QString &query)
{
    int first = -1;
    int matches = 0;
    const auto needle = query.trimmed();
    for (int i = 0; i < list->count(); ++i)
    {
        auto item = list->item(i);
        const bool match = item->data(Qt::UserRole).toString().contains(needle, Qt::CaseInsensitive);
        item->setHidden(!match);
        if (match)
        {
            ++matches;
            if (first < 0)
            {
                first = i;
            }
        }
    }
    count->setText(needle.isEmpty() ? QString::number(matches)
                                    : QString("%1 / %2").arg(matches).arg(list->count()));
    empty->setVisible(matches == 0);
    list->setVisible(matches != 0);
    list->setCurrentRow(first);
    list->scrollToTop();
}

bool ConnectionPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == filter && event->type() == QEvent::KeyPress)
    {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Escape)
        {
            close();
            return true;
        }
        if (key == Qt::Key_Up || key == Qt::Key_Down)
        {
            const int step = key == Qt::Key_Down ? 1 : -1;
            for (int i = list->currentRow() + step; i >= 0 && i < list->count(); i += step)
            {
                if (!list->isRowHidden(i))
                {
                    list->setCurrentRow(i);
                    list->scrollToItem(list->item(i));
                    break;
                }
            }
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}
} // namespace

void Window::showConnections()
{
    if (pages.isEmpty())
    {
        return;
    }
    auto popup = new ConnectionPopup(this);
    auto list = popup->list;
    for (auto page : pages)
    {
        const auto &e = page->server;
        const QString host = e.host.contains(':') ? "[" + e.host + "]" : e.host;
        const QString endpoint = e.user + "@" + host + ":" + QString::number(e.port);
        const QString name = QString::number(page->id) + "   " + (e.name.isEmpty() ? host : e.name);
        const QString state = page->online    ? I18n::tr("已连接")
                              : page->session ? I18n::tr("连接中")
                                              : I18n::tr("未连接");
        auto item = new QListWidgetItem(list);
        item->setSizeHint({0, 60});
        item->setData(Qt::UserRole, name + " " + endpoint + " " + page->peerIp);
        item->setData(Qt::UserRole + 1, page->id);
        item->setData(Qt::AccessibleTextRole, name + " " + endpoint + " " + state);
        item->setToolTip((name + "\n" + endpoint + " · " + state).toHtmlEscaped());
        auto row = new QWidget;
        row->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto line = new QHBoxLayout(row);
        line->setContentsMargins(12, 5, 12, 5);
        line->setSpacing(11);
        line->addWidget(symbol(page->online ? "status-online" : page->session ? "refresh" : "status-offline", 10));
        auto text = new QVBoxLayout;
        text->setSpacing(2);
        auto title = new QLabel;
        title->setTextFormat(Qt::PlainText);
        title->setObjectName("pickerTitle");
        title->setText(name);
        title->setMinimumWidth(1);
        text->addWidget(title);
        auto detail = new QLabel;
        detail->setTextFormat(Qt::PlainText);
        detail->setObjectName("pickerHint");
        detail->setText(endpoint);
        detail->setMinimumWidth(1);
        text->addWidget(detail);
        line->addLayout(text, 1);
        auto mark = new QLabel(page == selected ? I18n::tr("当前") : state);
        mark->setObjectName(page == selected ? "pickerCurrent" : "pickerHint");
        line->addWidget(mark);
        list->setItemWidget(item, row);
    }
    auto activate = [this, popup](QListWidgetItem *item)
    {
        const int id = item->data(Qt::UserRole + 1).toInt();
        popup->close();
        for (int i = 0; i < pages.size(); ++i)
        {
            if (pages[i]->id == id)
            {
                selectTab(i);
                static_cast<SessionTabs *>(tabs)->reveal(i);
                return;
            }
        }
    };
    connect(list, &QListWidget::itemClicked, popup, activate);
    connect(list, &QListWidget::itemActivated, popup, activate);
    popup->openAt(connectionList, pages.indexOf(selected));
}

void Window::buildTabStrip(QHBoxLayout *head)
{
    head->setContentsMargins(10, 0, 10, 0);
    head->setSpacing(4);
    homeTab = button("home", QT_TRANSLATE_NOOP("I18n", "首页"), QT_TRANSLATE_NOOP("I18n", "返回首页"), "homeTab");
    homeTab->setCheckable(true);
    homeTab->setFixedSize(96, 36);
    head->addWidget(homeTab);
    connect(homeTab, &QPushButton::clicked, this,
            [this]()
            {
                selectTab(-1);
            });
    tabs = new SessionTabs;
    tabs->setObjectName("sessions");
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    tabs->setUsesScrollButtons(true);
    tabs->setMovable(true);
    tabs->setTabsClosable(true);
    tabs->setElideMode(Qt::ElideMiddle);
    tabs->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    tabs->setIconSize({11, 11});
    tabs->setMinimumWidth(80);
    tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    for (auto arrow : tabs->findChildren<QToolButton *>(QString(), Qt::FindDirectChildrenOnly))
    {
        arrow->setCursor(Qt::PointingHandCursor);
    }
    head->addWidget(tabs, 1);
    connect(tabs, &QTabBar::tabMoved, this,
            [this](int from, int to)
            {
                pages.move(from, to);
            });
    connect(tabs, &QTabBar::currentChanged, this, &Window::selectTab);
    connect(tabs, &QTabBar::tabBarClicked, this,
            [this](int index)
            {
                if (!selected && index >= 0 && index == tabs->currentIndex() &&
                    !(QApplication::mouseButtons() & Qt::RightButton))
                {
                    selectTab(index);
                }
            });
    connect(tabs, &QTabBar::tabCloseRequested, this, &Window::closeTab);
    connect(tabs, &QTabBar::customContextMenuRequested, this, &Window::showTabMenu);
    connectionList = button("next", {}, QT_TRANSLATE_NOOP("I18n", "所有连接  Ctrl+Shift+L"), "connectionList");
    connectionList->setEnabled(false);
    head->addWidget(connectionList);
    connect(connectionList, &QPushButton::clicked, this, &Window::showConnections);
    connect(new QShortcut(QKeySequence("Ctrl+Shift+L"), this), &QShortcut::activated, connectionList,
            &QPushButton::click);
}

void Window::showTabMenu(const QPoint &pos)
{
    const int index = tabs->tabAt(pos);
    if (index < 0)
    {
        return;
    }
    QMenu menu(this);
    menu.setObjectName("sessionMenu");
    auto close = menu.addAction(I18n::tr("关闭此连接"));
    auto others = menu.addAction(I18n::tr("关闭其他连接"));
    auto right = menu.addAction(I18n::tr("关闭右侧连接"));
    menu.addSeparator();
    auto all = menu.addAction(I18n::tr("关闭全部连接"));
    others->setEnabled(pages.size() > 1);
    right->setEnabled(index + 1 < pages.size());
    auto action = menu.exec(tabs->mapToGlobal(pos));
    if (action == close)
    {
        closeTab(index);
    }
    else if (action == others)
    {
        auto targets = pages;
        targets.removeAt(index);
        closePages(targets, others->text());
    }
    else if (action == right)
    {
        closePages(pages.mid(index + 1), right->text());
    }
    else if (action == all)
    {
        const auto targets = pages;
        closePages(targets, all->text());
    }
}

void Window::closePages(const QVector<SessionPage *> &targets, const QString &action)
{
    if (targets.isEmpty())
    {
        return;
    }
    int jobs = 0;
    for (auto page : targets)
    {
        jobs += page->active.size();
    }
    const QString caption = action.isEmpty() ? I18n::tr("关闭连接标签") : action;
    QString text;
    if (targets.size() == 1)
    {
        const auto page = targets.first();
        const auto &e = page->server;
        const QString host = e.host.contains(':') ? "[" + e.host + "]" : e.host;
        const QString endpoint = e.user + "@" + host + ":" + QString::number(e.port);
        const QString name = e.name.isEmpty() ? endpoint : e.name;
        text = I18n::tr("确定关闭标签 %1「%2」吗？").arg(QString::number(page->id), name);
        if (!e.name.isEmpty())
        {
            text += "\n" + endpoint;
        }
        if (page->session)
        {
            text +=
                page->online ? I18n::tr("\n关闭后将断开 SSH 连接。") : I18n::tr("\n关闭后将取消正在建立的连接。");
        }
    }
    else
    {
        text = I18n::tr("即将关闭 %1 个连接标签。").arg(targets.size());
    }
    if (jobs)
    {
        text += I18n::tr("\n%1 个未完成的下载也将停止。").arg(jobs);
    }
    if (!Dialog::confirm(this, "dialog-disconnect", caption, text, I18n::tr("确认关闭")))
    {
        return;
    }
    const bool onHome = !selected;
    for (auto page : targets)
    {
        if (page->session)
        {
            page->session->stop();
        }
    }
    {
        // Keep the two panes on their current session until the entire group is removed.
        QSignalBlocker blocker(tabs);
        for (int i = pages.size() - 1; i >= 0; --i)
        {
            auto page = pages[i];
            if (!targets.contains(page))
            {
                continue;
            }
            if (selected == page)
            {
                selected = nullptr;
            }
            for (const auto &job : page->active)
            {
                reserved.remove(job->target.toCaseFolded());
            }
            pages.removeAt(i);
            tabs->removeTab(i);
            consoles->removeWidget(page);
            browsers->removeWidget(page->left);
            delete page;
        }
    }
    connectionList->setEnabled(!pages.isEmpty());
    selectTab(onHome ? -1 : tabs->currentIndex());
}
