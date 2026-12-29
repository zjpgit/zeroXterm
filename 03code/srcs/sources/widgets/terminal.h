#pragma once
#include <QAbstractScrollArea>
#pragma push_macro("small")
#undef small
#include <vterm.h>
#pragma pop_macro("small")
#include <deque>

class Terminal final : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit Terminal(QWidget *parent = nullptr);
    ~Terminal() override;
    void reset();
    void feed(const QByteArray &bytes);
    void setPixelSize(int size);
    QSize grid() const;
    bool find(const QString &text);
    QString lineText(int row, int left = 0, int right = 100000) const;
signals:
    void transmit(QByteArray bytes);
    void resized(QSize grid);
    void menuSearch();
    void directoryReported(QString directory);
    void shellStarted(int pid);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    bool event(QEvent *event) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void inputMethodEvent(QInputMethodEvent *) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void contextMenuEvent(QContextMenuEvent *) override;

private:
    void updateGrid();
    void copy();
    void paste();
    void bottom();
    int indexAt(QPoint p) const;
    VTermScreenCell cell(int row, int col) const;
    VTerm *vt = nullptr;
    VTermScreen *screen = nullptr;
    VTermScreenCallbacks callbacks = {};
    VTermStateFallbacks fallback = {};
    QByteArray osc;
    bool ignoreOsc = false;
    std::deque<QVector<VTermScreenCell>> history;
    int cols = 80, rows = 24, cw = 9, ch = 21;
    int anchor = -1, selection = -1, found = -1;
    bool cursorVisible = true;
    QFont fixed;
};
