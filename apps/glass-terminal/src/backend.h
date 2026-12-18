#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QSocketNotifier>
#include <QTimer>
// Real PTY sessions (posix_openpt + setsid + TIOCSCTTY), one interactive
// shell per tab. Output is ANSI-stripped plain text appended to a log:
// there is NO VT screen grid, so full-screen/curses apps run but render
// as a scrolling transcript, not a redrawn screen. The UI says so.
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
    Q_INVOKABLE void resize(int id, int cols, int rows);
    Q_INVOKABLE void closeSession(int id);
    // Profile/theme persistence (QSettings; profile definitions live in QML).
    Q_INVOKABLE QString setting(const QString& key, const QString& fallback) const;
    Q_INVOKABLE void setSetting(const QString& key, const QString& value);
signals:
    void output(int id, const QString& text);
    void titleChanged(int id, const QString& title); // OSC 0/2 from the shell
    void cwdChanged(int id, const QString& cwd);     // OSC 7 file:// report
    void finished(int id, int code); // code -1 when killed by a signal/unknown
    void error(int id, const QString& message);
    void bell(int id); // BEL from the shell (visual bell in QML)
private:
    struct Session { int master = -1; qint64 pid = -1; QSocketNotifier* notifier = nullptr; QByteArray pending; };
    void drain(int id);
    void reap();
    QString m_shell;
    QHash<int, Session> m_sessions;
    int m_nextId = 1;
    QTimer m_reapTimer;
};
