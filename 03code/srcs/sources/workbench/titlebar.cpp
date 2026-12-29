#include "common/i18n.h"
#include "window.h"
#include "common/ui.h"
#include "common/Logger.h"
#include <qt_windows.h>
#include <windowsx.h>

void Window::addWindowControls(QHBoxLayout *top)
{
    titleBar = top->parentWidget();
    auto separator = new QFrame;
    separator->setObjectName("windowSeparator");
    separator->setFixedSize(1, 22);
    top->addWidget(separator, 0, Qt::AlignVCenter);

    auto controls = new QHBoxLayout;
    controls->setSpacing(2);
    top->addLayout(controls);
    auto minimize = UiKit::button("window-minimize", {}, QT_TRANSLATE_NOOP("I18n", "最小化"), "windowMinimize");
    windowSizeButton = UiKit::button("window-maximize", {}, QT_TRANSLATE_NOOP("I18n", "最大化"), "windowMaximize");
    auto closeButton = UiKit::button("window-close", {}, QT_TRANSLATE_NOOP("I18n", "关闭"), "windowClose");
    for (auto control : {minimize, windowSizeButton, closeButton})
    {
        control->setProperty("windowControl", true);
        control->setFixedSize(38, 34);
        control->setIconSize(QSize(16, 16));
        control->setCursor(control == closeButton ? Qt::PointingHandCursor : Qt::ArrowCursor);
        controls->addWidget(control);
    }
    connect(minimize, &QPushButton::clicked, this, &QWidget::showMinimized);
    connect(windowSizeButton, &QPushButton::clicked, this, &Window::toggleWindowSize);
    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);
}

void Window::toggleWindowSize()
{
    if (isMaximized())
    {
        showNormal();
    }
    else
    {
        showMaximized();
    }
}

void Window::updateWindowButton()
{
    const bool restore = isMaximized();
    const QString label = restore ? I18n::tr("还原") : I18n::tr("最大化");
    windowSizeButton->setIcon(UiKit::icon(restore ? "window-restore" : "window-maximize"));
    windowSizeButton->setToolTip(label);
    windowSizeButton->setAccessibleName(label);
}

void Window::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && windowSizeButton)
    {
        updateWindowButton();
    }
}

bool Window::nativeEvent(const QByteArray &eventType, void *message, long *result)
{
    auto msg = static_cast<MSG *>(message);
    if (msg->message == WM_GETMINMAXINFO)
    {
        // A frameless window otherwise covers the taskbar on some secondary monitors.
        MONITORINFO info = {};
        info.cbSize = sizeof(info);
        auto monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
        if (GetMonitorInfoW(monitor, &info))
        {
            auto limits = reinterpret_cast<MINMAXINFO *>(msg->lParam);
            limits->ptMaxPosition = {info.rcWork.left - info.rcMonitor.left, info.rcWork.top - info.rcMonitor.top};
            limits->ptMaxSize = {info.rcWork.right - info.rcWork.left, info.rcWork.bottom - info.rcWork.top};
        }
        else
        {
            Logger::error("获取最大化区域", QString("读取显示器工作区失败，错误码 %1").arg(GetLastError()));
        }
        return QMainWindow::nativeEvent(eventType, message, result);
    }
    if (msg->message == WM_NCLBUTTONDBLCLK && msg->wParam == HTCAPTION)
    {
        toggleWindowSize();
        *result = 0;
        return true;
    }
    if (msg->message != WM_NCHITTEST || !titleBar)
    {
        return QMainWindow::nativeEvent(eventType, message, result);
    }

    // Win32 uses signed screen pixels. Qt widget geometry uses local logical pixels.
    POINT point = {GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
    if (!ScreenToClient(msg->hwnd, &point))
    {
        Logger::error("标题栏坐标转换", QString("ScreenToClient 失败，错误码 %1").arg(GetLastError()));
        return QMainWindow::nativeEvent(eventType, message, result);
    }
    const auto scale = devicePixelRatioF();
    const QPoint pos(qFloor(point.x / scale), qFloor(point.y / scale));
    if (!isMaximized() && !isFullScreen())
    {
        constexpr int edge = 5;
        const bool left = pos.x() < edge;
        const bool right = pos.x() >= width() - edge;
        const bool top = pos.y() < edge;
        const bool bottom = pos.y() >= height() - edge;
        if (top || bottom)
        {
            *result = top ? (left    ? HTTOPLEFT
                             : right ? HTTOPRIGHT
                                     : HTTOP)
                          : (left    ? HTBOTTOMLEFT
                             : right ? HTBOTTOMRIGHT
                                     : HTBOTTOM);
            return true;
        }
        if (left || right)
        {
            *result = left ? HTLEFT : HTRIGHT;
            return true;
        }
    }
    // Let Windows handle the drag loop, leaving all toolbar buttons as Qt controls.
    const QPoint local = titleBar->mapFrom(this, pos);
    if (titleBar->rect().contains(local) && !qobject_cast<QAbstractButton *>(titleBar->childAt(local)))
    {
        *result = HTCAPTION;
        return true;
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}
