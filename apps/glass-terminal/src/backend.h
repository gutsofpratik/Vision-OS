#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QSocketNotifier>
#include <QTimer>
#include <QVariantList>
#include "vtgrid.h"
// Real PTY sessions (posix_openpt + setsid + TIOCSCTTY), one interactive
// shell per tab. Output feeds a basic VT grid (vtgrid.h: SGR, cursor,
// erase/insert/delete, scroll region, alternate screen), so curses
// apps redraw in place instead of scrolling as a transcript.
class TerminalBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Term)
    QML_SINGLETON
    Q_PROPERTY(QString shell READ shell CONSTANT)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    Q_PROPERTY(QString hostName READ hostName CONSTANT)
    Q_PROPERTY(QString initialCwd READ initialCwd CONSTANT)
public:
    explicit TerminalBackend(QObject* parent = nullptr);
    ~TerminalBackend() override;
    QString shell() const { return m_shell; }
    QString userName() const;
    QString hostName() const;
    QString initialCwd() const; // GLASS_TERMINAL_CWD (Files handoff) or home
    // Returns session id > 0, or -1 and emits error(-1, reason).
    Q_INVOKABLE int createSession(int cols, int rows);
    Q_INVOKABLE int createSessionIn(int cols, int rows, const QString& cwd);
    // Save a transcript under ~/Documents (unique name); returns path or "".
    Q_INVOKABLE QString saveTranscript(const QString& text, const QString& label);
    Q_INVOKABLE bool write(int id, const QString& text);
    // Mouse reporting: encodes via the grid's DECSET modes and
    // writes raw bytes (X10 coordinates are not valid UTF-8).
    // False when the app has not asked for this event class.
    Q_INVOKABLE bool sendMouse(int id, int button, bool pressed,
                               bool motion, int col, int row,
                               int modifiers);
    // Paste: bracketed when the app enabled 2004, plain otherwise.
    Q_INVOKABLE bool pasteText(int id, const QString& text);
    Q_INVOKABLE bool bracketedPaste(int id) const;
    // Focus reporting (1004): ESC[I / ESC[O, only when enabled.
    Q_INVOKABLE void sendFocus(int id, bool focused);
    Q_INVOKABLE QString clipboardText() const;
    Q_INVOKABLE bool copyText(const QString& text);
    Q_INVOKABLE void resize(int id, int cols, int rows);
    // Real cell size in pixels (font metrics from QML), so the
    // grid sizes sixel/kitty placeholders and window reports.
    Q_INVOKABLE void setCellPixelSize(int id, int w, int h);
    Q_INVOKABLE void closeSession(int id);
    Q_INVOKABLE void clearSession(int id); // grid + scrollback
    // Profile colours resolve default/reverse cells in rich text.
    Q_INVOKABLE void setProfileColors(const QString& fg, const QString& bg);
    // Profile/theme persistence (QSettings; profile definitions live in QML).
    Q_INVOKABLE QString setting(const QString& key, const QString& fallback) const;
    Q_INVOKABLE void setSetting(const QString& key, const QString& value);
signals:
    void output(int id, const QString& text);
    // Full grid render after each drain: rich (SGR spans), plain
    // (find/export), and the cursor cell for the inline input.
    void screenChanged(int id, const QString& rich, const QString& plain,
                       int cursorLine, int cursorCol, bool alternate,
                       int scrollbackLines);
    void titleChanged(int id, const QString& title); // OSC 0/2 from the shell
    void cwdChanged(int id, const QString& cwd);     // OSC 7 file:// report
    void finished(int id, int code); // code -1 when killed by a signal/unknown
    void error(int id, const QString& message);
    void bell(int id); // BEL from the shell (visual bell in QML)
    // OSC 133 prompt marks, oldest first; each a map with line /
    // commandLine (plainText line indices), exitCode (-1 unknown)
    // and finished. Emitted only when the marks actually change.
    void promptMarksChanged(int id, const QVariantList& marks);
    // DECSET input modes changed (mouse tracking level,
    // bracketed paste, focus reporting) so QML can route pointer
    // events to the app instead of text selection.
    void modesChanged(int id, int mouseMode, bool bracketedPaste,
                      bool focusReporting);
private:
    struct Session { int master = -1; qint64 pid = -1; QSocketNotifier* notifier = nullptr; VtGrid grid; };
    void drain(int id);
    bool writeBytes(int id, const QByteArray& bytes);
    void emitScreen(int id);
    void reap();
    QString m_shell;
    QString m_fg = QStringLiteral("#e8edff");
    QString m_bg = QStringLiteral("#0a1128");
    QHash<int, Session> m_sessions;
    int m_nextId = 1;
    QTimer m_reapTimer;
};
