#include "backend.h"
#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QSettings>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QRegularExpression>
#include <QTimer>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <pwd.h>

TerminalBackend::TerminalBackend(QObject* parent) : QObject(parent),
    m_shell(qEnvironmentVariable("SHELL", QStringLiteral("/bin/bash"))) {
    m_reapTimer.setInterval(500);
    connect(&m_reapTimer, &QTimer::timeout, this, &TerminalBackend::reap);
    m_reapTimer.start();
}
TerminalBackend::~TerminalBackend() {
    for (auto it = m_sessions.begin(); it != m_sessions.end(); ++it) {
        if (it->pid > 1) ::kill(pid_t(it->pid), SIGHUP);
        if (it->master >= 0) ::close(it->master);
        delete it->notifier;
    }
}
QString TerminalBackend::userName() const {
    // Real uid identity (title must match the shell prompt's user);
    // $USER is forgeable and disagreed with the prompt.
    if (const passwd* pw = getpwuid(getuid()))
        return QString::fromUtf8(pw->pw_name);
    return QString();
}
QString TerminalBackend::hostName() const { return QSysInfo::machineHostName(); }
QString TerminalBackend::initialCwd() const {
    const QString env = qEnvironmentVariable("GLASS_TERMINAL_CWD");
    return (!env.isEmpty() && QDir(env).exists()) ? env : QDir::homePath();
}
int TerminalBackend::createSession(int cols, int rows) {
    return createSessionIn(cols, rows, initialCwd());
}
QString TerminalBackend::saveTranscript(const QString& text, const QString& label) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty() || !QDir(dir).exists()) dir = QDir::homePath();
    QString stem = label.trimmed();
    stem.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]+")), QStringLiteral("-"));
    if (stem.isEmpty()) stem = QStringLiteral("terminal");
    // Claim the first free name atomically with NewOnly
    // (O_CREAT|O_EXCL, security batch316): an exists() probe
    // follows symlinks, so a planted dangling link at this
    // predictable <tab-title>.log name read as free and the
    // WriteOnly open wrote the transcript through it, creating
    // its target outside Documents. NewOnly refuses any
    // existing entry — file, dangling link, or one planted
    // after a probe — and the next suffix is tried instead.
    QString path;
    QFile f;
    for (int i = 1;; ++i) {
        path = QDir(dir).filePath(
            i == 1 ? stem + QStringLiteral(".log")
                   : QStringLiteral("%1-%2.log").arg(stem).arg(i));
        f.setFileName(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly
                   | QIODevice::Text))
            break;
        const QFileInfo taken(path);
        if (!taken.exists() && !taken.isSymbolicLink()) {
            emit error(-1, QStringLiteral("could not save transcript to %1").arg(path));
            return QString();
        }
    }
    const QByteArray bytes = text.toUtf8();
    if (f.write(bytes) != bytes.size() || !f.flush()) {
        emit error(-1, QStringLiteral("could not save transcript to %1").arg(path));
        f.close();
        QFile::remove(path); // never leave a truncated log claiming success
        return QString();
    }
    return path;
}
int TerminalBackend::createSessionIn(int cols, int rows, const QString& cwd) {
    int master = ::posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || ::grantpt(master) != 0 || ::unlockpt(master) != 0) {
        emit error(-1, QStringLiteral("could not allocate a PTY: ") + QString::fromLocal8Bit(std::strerror(errno)));
        if (master >= 0) ::close(master);
        return -1;
    }
    const char* slaveName = ::ptsname(master);
    if (!slaveName) { emit error(-1, QStringLiteral("ptsname failed")); ::close(master); return -1; }
    QByteArray slave(slaveName);
    winsize ws{}; ws.ws_col = ushort(qBound(20, cols, 500)); ws.ws_row = ushort(qBound(5, rows, 200));
    ::ioctl(master, TIOCSWINSZ, &ws);
    if (::access(m_shell.toLocal8Bit().constData(), X_OK) != 0) {
        emit error(-1, QStringLiteral("shell %1 is not executable: %2")
                           .arg(m_shell, QString::fromLocal8Bit(std::strerror(errno))));
        ::close(master);
        return -1;
    }
    QByteArray shell = m_shell.toLocal8Bit();
    QByteArray home = (!cwd.isEmpty() && QDir(cwd).exists() ? cwd : initialCwd()).toLocal8Bit();
    pid_t pid = ::fork();
    if (pid < 0) {
        emit error(-1, QStringLiteral("fork failed: ") + QString::fromLocal8Bit(std::strerror(errno)));
        ::close(master); return -1;
    }
    if (pid == 0) { // child: new session, slave becomes controlling tty
        ::setsid();
        int s = ::open(slave.constData(), O_RDWR);
        if (s < 0) _exit(127);
        ::ioctl(s, TIOCSCTTY, 0);
        ::dup2(s, STDIN_FILENO); ::dup2(s, STDOUT_FILENO); ::dup2(s, STDERR_FILENO);
        if (s > STDERR_FILENO) ::close(s);
        ::close(master);
        ::setenv("TERM", "xterm-256color", 1);
        // So shell-integration snippets (shell-integration/) and
        // prompts can tell they are running under Glass Terminal
        // and emit OSC 133 prompt marks / OSC 7 cwd reports.
        ::setenv("TERM_PROGRAM", "GlassTerminal", 1);
        ::setenv("GLASS_TERMINAL", "1", 1);
        if (::chdir(home.constData()) != 0) { /* shell still starts in inherited cwd */ }
        ::execl(shell.constData(), shell.constData(), "-i", nullptr);
        const char* msg = "Glass Terminal: could not start your shell.\r\n";
        (void)!::write(STDERR_FILENO, msg, std::strlen(msg));
        _exit(127);
    }
    int flags = ::fcntl(master, F_GETFL, 0);
    ::fcntl(master, F_SETFL, flags | O_NONBLOCK);
    int id = m_nextId++;
    Session sess; sess.master = master; sess.pid = pid;
    sess.grid.resize(cols, rows);
    sess.notifier = new QSocketNotifier(master, QSocketNotifier::Read, this);
    m_sessions.insert(id, sess);
    connect(sess.notifier, &QSocketNotifier::activated, this, [this, id] { drain(id); });
    return id;
}
bool TerminalBackend::write(int id, const QString& text) {
    return writeBytes(id, text.toUtf8());
}
bool TerminalBackend::writeBytes(int id, const QByteArray& bytes) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end() || it->master < 0) { emit error(id, QStringLiteral("session is not running")); return false; }
    qint64 off = 0;
    while (off < bytes.size()) {
        qint64 n = ::write(it->master, bytes.constData() + off, size_t(bytes.size() - off));
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                pollfd pfd{it->master, POLLOUT, 0};
                if (::poll(&pfd, 1, 2000) > 0) continue;
                emit error(id, QStringLiteral("write to PTY timed out (input buffer full)"));
                return false;
            }
            emit error(id, QStringLiteral("write to PTY failed: ") + QString::fromLocal8Bit(std::strerror(errno)));
            return false;
        }
        off += n;
    }
    return true;
}
bool TerminalBackend::sendMouse(int id, int button, bool pressed,
                                bool motion, int col, int row,
                                int modifiers) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return false;
    const QByteArray bytes = it->grid.encodeMouse(
        button, pressed, motion, col, row, modifiers);
    return !bytes.isEmpty() && writeBytes(id, bytes);
}
bool TerminalBackend::pasteText(int id, const QString& text) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end() || text.isEmpty()) return false;
    return writeBytes(id, it->grid.encodePaste(text));
}
bool TerminalBackend::bracketedPaste(int id) const {
    auto it = m_sessions.constFind(id);
    return it != m_sessions.constEnd() && it->grid.bracketedPaste();
}
void TerminalBackend::sendFocus(int id, bool focused) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end() || !it->grid.focusReporting()) return;
    writeBytes(id, focused ? QByteArray("\x1b[I")
                           : QByteArray("\x1b[O"));
}
QString TerminalBackend::clipboardText() const {
    QClipboard* clip = QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}
bool TerminalBackend::copyText(const QString& text) {
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip || text.isEmpty()) return false;
    clip->setText(text);
    return true;
}
void TerminalBackend::resize(int id, int cols, int rows) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end() || it->master < 0) return;
    winsize ws{}; ws.ws_col = ushort(qBound(20, cols, 500)); ws.ws_row = ushort(qBound(5, rows, 200));
    ::ioctl(it->master, TIOCSWINSZ, &ws); // kernel sends SIGWINCH to fg group
    it->grid.resize(cols, rows);
    emitScreen(id);
}
void TerminalBackend::setCellPixelSize(int id, int w, int h) {
    auto it = m_sessions.find(id);
    if (it != m_sessions.end()) it->grid.setCellPixelSize(w, h);
}
void TerminalBackend::closeSession(int id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    if (it->pid > 1) ::kill(pid_t(it->pid), SIGHUP);
    if (it->master >= 0) ::close(it->master);
    delete it->notifier;
    m_sessions.erase(it); // reap() collects the zombie by pid sweep below
}
void TerminalBackend::emitScreen(int id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    const VtGrid& g = it->grid;
    emit screenChanged(id, g.richText(m_fg, m_bg), g.plainText(),
                       g.scrollbackLines() + g.cursorRow(),
                       g.cursorCol(), g.alternate(),
                       g.scrollbackLines());
}
void TerminalBackend::setProfileColors(const QString& fg,
                                       const QString& bg) {
    m_fg = fg; m_bg = bg;
    for (auto it = m_sessions.begin(); it != m_sessions.end(); ++it)
        emitScreen(it.key());
}
void TerminalBackend::clearSession(int id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    it->grid.clear();
    it->grid.takeEvents(); // drop the marksChanged clear() raised
    emit promptMarksChanged(id, QVariantList());
    emitScreen(id);
}
static QVariantList marksVariant(const VtGrid& grid) {
    QVariantList out;
    for (const VtGrid::PromptMark& m : grid.promptMarks())
        out.append(QVariantMap{
            {QStringLiteral("line"), m.line},
            {QStringLiteral("commandLine"), m.commandLine},
            {QStringLiteral("exitCode"), m.exitCode},
            {QStringLiteral("finished"), m.finished}});
    return out;
}
void TerminalBackend::drain(int id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    QByteArray chunk;
    char buf[8192];
    // Bounded per event-loop turn: a flooding process (`yes`, a
    // build log) must not starve the UI or grow chunk without
    // limit. Leftover input re-arms via a zero timer; the socket
    // notifier alone would not refire for already-readable data
    // once we stop reading mid-stream on some platforms.
    constexpr int kDrainCap = 256 * 1024;
    bool more = false;
    while (chunk.size() < kDrainCap) {
        ssize_t n = ::read(it->master, buf, sizeof(buf));
        if (n > 0) { chunk.append(buf, int(n));
                     if (n < ssize_t(sizeof(buf))) break; continue; }
        break; // EAGAIN: drained. EOF/EIO: reap() emits finished.
    }
    if (chunk.size() >= kDrainCap) {
        pollfd pfd{it->master, POLLIN, 0};
        more = ::poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN);
    }
    if (chunk.isEmpty()) return;
    if (more)
        QTimer::singleShot(0, this, [this, id] { drain(id); });
    it->grid.feed(chunk);
    const VtGrid::Events ev = it->grid.takeEvents();
    // Grid replies (DA/DSR/window reports, kitty query answers)
    // go back to the application on the PTY.
    for (const QByteArray& reply : ev.responses)
        writeBytes(id, reply);
    for (const QString& title : ev.titles) emit titleChanged(id, title);
    for (const QString& cwd : ev.cwds) emit cwdChanged(id, cwd);
    for (int i = 0; i < ev.bells; ++i) emit bell(id);
    if (ev.marksChanged)
        emit promptMarksChanged(id, marksVariant(it->grid));
    if (ev.modesChanged)
        emit modesChanged(id, it->grid.mouseMode(),
                          it->grid.bracketedPaste(),
                          it->grid.focusReporting());
    emitScreen(id);
}
void TerminalBackend::reap() {
    int status = 0; pid_t pid;
    while ((pid = ::waitpid(-1, &status, WNOHANG)) > 0) {
        for (auto it = m_sessions.begin(); it != m_sessions.end(); ++it) {
            if (it->pid == pid) {
                int id = it.key();
                drain(id);
                if (it->master >= 0) ::close(it->master);
                delete it->notifier;
                m_sessions.erase(it);
                emit finished(id, WIFEXITED(status) ? WEXITSTATUS(status) : -1);
                break;
            }
        }
    }
}
QString TerminalBackend::setting(const QString& key, const QString& fallback) const {
    return QSettings().value(key, fallback).toString();
}
void TerminalBackend::setSetting(const QString& key, const QString& value) {
    QSettings s; s.setValue(key, value); s.sync();
}
