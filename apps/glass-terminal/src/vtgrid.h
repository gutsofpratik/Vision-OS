#pragma once
#include <QByteArray>
#include <QString>
#include <QStringDecoder>
#include <QVector>
// Basic VT100/xterm screen grid: the transcript model the Terminal
// lacked. Cells carry SGR attributes; CSI cursor/erase/insert/
// delete/scroll-region, alternate screen (1049/47), save/restore
// cursor, wrap-pending and OSC title/cwd/bell events are handled.
// Deliberately basic: no wide-char width table (CJK/emoji occupy
// one cell), no mouse reporting, no sixel/kitty graphics, charset
// switches are consumed and ignored. Scrollback (main screen only)
// is capped; the alternate screen never enters it.
class VtGrid {
public:
    struct Cell {
        QString ch = QStringLiteral(" ");
        int fg = -1, bg = -1; // -1 default, else 0xRRGGBB
        bool bold = false, italic = false, underline = false;
        bool reverse = false, dim = false, strike = false;
    };
    struct Events { // drained by the backend after each feed()
        QStringList titles, cwds;
        int bells = 0;
    };
    VtGrid(int cols = 80, int rows = 24);
    // Copyable for QHash storage; the UTF-8 decoder state is not
    // carried (copies happen before feeding, at session insert).
    VtGrid(const VtGrid& o);
    VtGrid& operator=(const VtGrid& o);
    void resize(int cols, int rows);
    void feed(const QByteArray& bytes);
    void clear(); // screen + scrollback, cursor home
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    int cursorRow() const { return m_cy; }
    int cursorCol() const { return m_cx; }
    bool cursorVisible() const { return m_cursorVisible; }
    bool alternate() const { return m_alt; }
    int scrollbackLines() const { return int(m_scrollback.size()); }
    Events takeEvents();
    // Scrollback + screen as plain text (find/export/transcript).
    QString plainText() const;
    // Same, as Qt rich text with SGR spans. defaultFg/Bg are CSS
    // colours used to resolve reverse video against the profile.
    QString richText(const QString& defaultFg,
                     const QString& defaultBg) const;
private:
    using Line = QVector<Cell>;
    Line blankLine() const;
    void putChar(const QString& ch);
    void lineFeed();
    void scrollUp(int n, int top, int bottom);
    void scrollDown(int n, int top, int bottom);
    void eraseInLine(int mode);
    void eraseInDisplay(int mode);
    void applySgr(const QVector<int>& params);
    void csiDispatch(const QByteArray& params, char finalByte);
    void oscDispatch(const QByteArray& body);
    void setAlternate(bool on);
    int m_cols, m_rows;
    QVector<Line> m_screen, m_savedScreen, m_scrollback;
    int m_cx = 0, m_cy = 0, m_savedCx = 0, m_savedCy = 0;
    int m_scrollTop = 0, m_scrollBottom = 0;
    bool m_alt = false, m_wrapPending = false, m_wrapMode = true;
    bool m_cursorVisible = true;
    Cell m_pen;
    Cell m_savedPen;
    QStringDecoder m_decoder{QStringDecoder::Utf8};
    enum class State { Ground, Esc, Csi, Osc, OscEsc, Charset } m_state =
        State::Ground;
    QByteArray m_csi, m_osc;
    Events m_events;
};
