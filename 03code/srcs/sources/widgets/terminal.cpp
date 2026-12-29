#include "common/i18n.h"
#include "terminal.h"
#include "common/dialog.h"
#include <QtWidgets>
#include <algorithm>

namespace
{
QString glyph(const VTermScreenCell &c)
{
    if (c.chars[0] == 0xffffffff)
    {
        return {};
    }
    if (!c.chars[0])
    {
        return " ";
    }
    int n = 0;
    while (n < VTERM_MAX_CHARS_PER_CELL && c.chars[n])
    {
        ++n;
    }
    return QString::fromUcs4(c.chars, n);
}
} // namespace
Terminal::Terminal(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setAttribute(Qt::WA_InputMethodEnabled);
    viewport()->setCursor(Qt::IBeamCursor);
    callbacks.sb_pushline = [](int count, const VTermScreenCell *line, void *data)
    {
        auto self = static_cast<Terminal *>(data);
        self->history.emplace_back(count);
        std::copy_n(line, count, self->history.back().data());
        if (self->history.size() > 3000)
        {
            self->history.pop_front();
        }
        return 1;
    };
    callbacks.sb_popline = [](int count, VTermScreenCell *line, void *data)
    {
        auto self = static_cast<Terminal *>(data);
        if (self->history.empty())
        {
            return 0;
        }
        auto &last = self->history.back();
        VTermScreenCell blank = {};
        blank.width = 1;
        std::fill_n(line, count, blank);
        std::copy_n(last.constData(), qMin(count, last.size()), line);
        self->history.pop_back();
        return 1;
    };
    callbacks.sb_clear = [](void *data)
    {
        static_cast<Terminal *>(data)->history.clear();
        return 1;
    };
    callbacks.settermprop = [](VTermProp prop, VTermValue *value, void *data)
    {
        if (prop == VTERM_PROP_CURSORVISIBLE)
        {
            static_cast<Terminal *>(data)->cursorVisible = value->boolean != 0;
        }
        return 1;
    };
    // libvterm can split a single OSC over any number of SSH reads.
    fallback.osc = [](int command, VTermStringFragment part, void *data)
    {
        if (command != 7 && command != 777)
        {
            return 0;
        }
        auto self = static_cast<Terminal *>(data);
        if (part.initial)
        {
            self->osc.clear();
            self->ignoreOsc = false;
        }
        if (self->osc.size() + part.len > 16384)
        {
            self->ignoreOsc = true;
        }
        if (self->ignoreOsc)
        {
            return 1;
        }
        self->osc.append(part.str, int(part.len));
        if (!part.final)
        {
            return 1;
        }
        auto payload = self->osc;
        self->osc.clear();
        if (command == 777 && payload.startsWith("zeroXterm:"))
        {
            bool ok = false;
            int pid = payload.mid(10).toInt(&ok);
            if (ok && pid > 0)
            {
                emit self->shellStarted(pid);
            }
        }
        if (command == 7 && payload.startsWith("file://"))
        {
            const auto url = QUrl::fromEncoded(payload);
            const auto path = url.path(QUrl::FullyDecoded);
            if (url.isValid() && path.startsWith('/') && !path.contains(QChar::Null))
            {
                emit self->directoryReported(path);
            }
        }
        return 1;
    };
    reset();
    setPixelSize(16);
}
Terminal::~Terminal()
{
    vterm_free(vt);
}
void Terminal::reset()
{
    if (vt)
    {
        vterm_free(vt);
    }
    history.clear();
    cursorVisible = true;
    anchor = selection = found = -1;
    vt = vterm_new(rows, cols);
    vterm_set_utf8(vt, 1);
    vterm_output_set_callback(
        vt,
        [](const char *bytes, size_t count, void *data)
        {
            emit static_cast<Terminal *>(data)->transmit(QByteArray(bytes, int(count)));
        },
        this);
    screen = vterm_obtain_screen(vt);
    vterm_screen_enable_altscreen(screen, 1);
    vterm_screen_set_callbacks(screen, &callbacks, this);
    vterm_screen_set_unrecognised_fallbacks(screen, &fallback, this);
    osc.clear();
    ignoreOsc = false;
    vterm_screen_reset(screen, 1);
    bottom();
}
void Terminal::bottom()
{
    verticalScrollBar()->setRange(0, int(history.size()));
    verticalScrollBar()->setValue(int(history.size()));
    viewport()->update();
}
void Terminal::feed(const QByteArray &bytes)
{
    bool atEnd = verticalScrollBar()->value() == verticalScrollBar()->maximum();
    vterm_input_write(vt, bytes.constData(), bytes.size());
    vterm_screen_flush_damage(screen);
    verticalScrollBar()->setRange(0, int(history.size()));
    if (atEnd)
    {
        bottom();
    }
    viewport()->update();
}
QSize Terminal::grid() const
{
    return {cols, rows};
}
void Terminal::setPixelSize(int size)
{
    fixed = QFont("Cascadia Mono");
    fixed.setStyleHint(QFont::Monospace);
    fixed.setPixelSize(size);
    QFontMetrics fm(fixed);
    cw = fm.horizontalAdvance('M');
    ch = fm.height() + 4;
    updateGrid();
}
void Terminal::updateGrid()
{
    cols = qMax(8, (viewport()->width() - 36) / cw);
    rows = qMax(2, (viewport()->height() - 24) / ch);
    anchor = selection = found = -1;
    vterm_set_size(vt, rows, cols);
    verticalScrollBar()->setPageStep(rows);
    bottom();
    emit resized(grid());
}
void Terminal::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    if (vt)
    {
        updateGrid();
    }
}
VTermScreenCell Terminal::cell(int row, int col) const
{
    VTermScreenCell c = {};
    if (row < int(history.size()))
    {
        return history.at(row).value(col);
    }
    vterm_screen_get_cell(screen, {row - int(history.size()), col}, &c);
    return c;
}
void Terminal::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    const QColor bg("#0d121a");
    painter.fillRect(viewport()->rect(), bg);
    VTermPos cursor;
    vterm_state_get_cursorpos(vterm_obtain_state(vt), &cursor);
    int top = verticalScrollBar()->value();
    auto color = [&](VTermColor col)
    {
        if (VTERM_COLOR_IS_DEFAULT_FG(&col))
        {
            return QColor("#d1dae7");
        }
        if (VTERM_COLOR_IS_DEFAULT_BG(&col))
        {
            return bg;
        }
        vterm_screen_convert_color_to_rgb(screen, &col);
        return QColor(col.rgb.red, col.rgb.green, col.rgb.blue);
    };
    for (int y = 0; y < rows; ++y)
    {
        for (int x = 0; x < cols; ++x)
        {
            auto c = cell(top + y, x);
            if (c.chars[0] == 0xffffffff)
            {
                continue;
            }
            QColor fg = color(c.fg), back = color(c.bg);
            if (c.attrs.reverse)
            {
                qSwap(fg, back);
            }
            int idx = (top + y) * cols + x;
            if (idx >= qMin(anchor, selection) && idx <= qMax(anchor, selection))
            {
                back = QColor("#30566d");
            }
            if (cursorVisible && x == cursor.col && y + top == cursor.row + int(history.size()) && hasFocus())
            {
                fg = bg;
                back = QColor("#52dfbf");
            }
            QRect box(18 + x * cw, 12 + y * ch, cw * qMax(1, int(c.width)), ch);
            if (back != bg)
            {
                painter.fillRect(box, back);
            }
            if (c.chars[0])
            {
                QFont f = fixed;
                f.setBold(c.attrs.bold);
                f.setItalic(c.attrs.italic);
                f.setUnderline(c.attrs.underline);
                f.setStrikeOut(c.attrs.strike);
                painter.setFont(f);
                painter.setPen(fg);
                painter.drawText(box, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip,
                                 glyph(c));
            }
        }
    }
}
int Terminal::indexAt(QPoint p) const
{
    return (verticalScrollBar()->value() + qBound(0, (p.y() - 12) / ch, rows - 1)) * cols +
           qBound(0, (p.x() - 18) / cw, cols - 1);
}
void Terminal::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
    {
        anchor = indexAt(e->pos());
        selection = anchor;
        viewport()->update();
    }
}
void Terminal::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton)
    {
        if (e->pos().y() < 0 || e->pos().y() > viewport()->height())
        {
            verticalScrollBar()->setValue(verticalScrollBar()->value() + (e->pos().y() < 0 ? -1 : 1));
        }
        selection = indexAt(e->pos());
        viewport()->update();
    }
}
QString Terminal::lineText(int row, int left, int right) const
{
    QString text;
    for (int x = left; x <= qMin(cols - 1, right); ++x)
    {
        text += glyph(cell(row, x));
    }
    while (text.endsWith(' '))
    {
        text.chop(1);
    }
    return text;
}
void Terminal::copy()
{
    int a = qMin(anchor, selection), b = qMax(anchor, selection);
    if (a < 0)
    {
        return;
    }
    QStringList lines;
    for (int y = a / cols; y <= b / cols && y < rows + int(history.size()); ++y)
    {
        lines << lineText(y, qMax(0, a - y * cols), b - y * cols);
    }
    QApplication::clipboard()->setText(lines.join('\n'));
}
bool Terminal::find(const QString &text)
{
    if (text.isEmpty())
    {
        return false;
    }
    int count = rows + int(history.size());
    for (int i = 1; i <= count; ++i)
    {
        int y = (found + i) % count;
        auto line = lineText(y);
        int pos = line.indexOf(text, 0, Qt::CaseInsensitive);
        if (pos >= 0)
        {
            found = y;
            int n = 0;
            for (int x = 0; x < cols; ++x)
            {
                int len = glyph(cell(y, x)).length();
                if (n <= pos && n + len > pos)
                {
                    anchor = y * cols + x;
                }
                n += len;
                if (n >= pos + text.size())
                {
                    selection = y * cols + x;
                    break;
                }
            }
            verticalScrollBar()->setValue(y - rows / 2);
            viewport()->update();
            return true;
        }
    }
    return false;
}
void Terminal::paste()
{
    QString text = QApplication::clipboard()->text();
    if (text.contains('\n') || text.contains('\r'))
    {
        UiKit::Dialog box(this, "dialog-paste", I18n::tr("确认粘贴多行命令"));
        box.setSizeGripEnabled(true);
        auto layout = box.body();
        layout->addWidget(new QLabel(I18n::tr("换行可能立即执行命令。请核对以下内容后再粘贴。")));
        auto preview = new QPlainTextEdit(text, &box);
        preview->setReadOnly(true);
        layout->addWidget(preview);
        box.addActions(I18n::tr("粘贴"), QDialog::Rejected);
        if (box.exec() != QDialog::Accepted)
        {
            return;
        }
    }
    text.replace("\r\n", "\n").replace('\n', '\r');
    vterm_keyboard_start_paste(vt);
    emit transmit(text.toUtf8());
    vterm_keyboard_end_paste(vt);
}
void Terminal::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    menu.addAction(I18n::tr("复制选区"), this, &Terminal::copy);
    menu.addAction(I18n::tr("粘贴"), this, &Terminal::paste);
    menu.exec(event->globalPos());
}
bool Terminal::event(QEvent *ev)
{
    if (ev->type() == QEvent::KeyPress && isEnabled())
    {
        keyPressEvent(static_cast<QKeyEvent *>(ev));
        return true;
    }
    return QAbstractScrollArea::event(ev);
}
void Terminal::keyPressEvent(QKeyEvent *e)
{
    auto mods = e->modifiers();
    int key = e->key();
    bool ctrl = mods & Qt::ControlModifier, shift = mods & Qt::ShiftModifier;
    if (ctrl && shift && key == Qt::Key_C)
    {
        copy();
        return;
    }
    if (ctrl && shift && key == Qt::Key_V)
    {
        paste();
        return;
    }
    if (ctrl && shift && key == Qt::Key_F)
    {
        emit menuSearch();
        return;
    }
    if (key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt)
    {
        return;
    }
    anchor = selection = -1;
    bottom();
    auto mod = VTermModifier((ctrl ? 4 : 0) | (shift ? 1 : 0) | ((mods & Qt::AltModifier) ? 2 : 0));
    static const QMap<int, VTermKey> keys = {
        {Qt::Key_Return, VTERM_KEY_ENTER},  {Qt::Key_Enter, VTERM_KEY_ENTER},
        {Qt::Key_Up, VTERM_KEY_UP},         {Qt::Key_Down, VTERM_KEY_DOWN},
        {Qt::Key_Left, VTERM_KEY_LEFT},     {Qt::Key_Right, VTERM_KEY_RIGHT},
        {Qt::Key_Tab, VTERM_KEY_TAB},       {Qt::Key_Backtab, VTERM_KEY_TAB},
        {Qt::Key_Home, VTERM_KEY_HOME},     {Qt::Key_End, VTERM_KEY_END},
        {Qt::Key_PageUp, VTERM_KEY_PAGEUP}, {Qt::Key_PageDown, VTERM_KEY_PAGEDOWN},
        {Qt::Key_Escape, VTERM_KEY_ESCAPE}, {Qt::Key_Delete, VTERM_KEY_DEL},
        {Qt::Key_Insert, VTERM_KEY_INS},    {Qt::Key_Backspace, VTERM_KEY_BACKSPACE}};
    if (keys.contains(key))
    {
        vterm_keyboard_key(vt, keys.value(key), mod);
    }
    else if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
    {
        vterm_keyboard_key(vt, VTermKey(VTERM_KEY_FUNCTION_0 + 1 + key - Qt::Key_F1), mod);
    }
    else if (ctrl && key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        emit transmit(QByteArray(1, char(1 + key - Qt::Key_A)));
    }
    else if (!e->text().isEmpty())
    {
        emit transmit(((mods & Qt::AltModifier) ? QByteArray("\x1b") : QByteArray()) + e->text().toUtf8());
    }
}
void Terminal::inputMethodEvent(QInputMethodEvent *e)
{
    if (!e->commitString().isEmpty())
    {
        emit transmit(e->commitString().toUtf8());
    }
    e->accept();
}
QVariant Terminal::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImCursorRectangle)
    {
        VTermPos pos;
        vterm_state_get_cursorpos(vterm_obtain_state(vt), &pos);
        return QRect(18 + pos.col * cw, 12 + pos.row * ch, cw, ch);
    }
    return QAbstractScrollArea::inputMethodQuery(query);
}
