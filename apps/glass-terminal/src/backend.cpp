#include "backend.h"
#include <QDir>
#include <QSettings>
#include <QUrl>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QRegularExpression>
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
    const QString u = qEnvironmentVariable("USER");
    return u.isEmpty() ? QStringLiteral("user") : u;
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
    QString path = QDir(dir).filePath(stem + QStringLiteral(".log"));
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = QDir(dir).filePath(QStringLiteral("%1-%2.log").arg(stem).arg(i));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        emit error(-1, QStringLiteral("could not save transcript to %1").arg(path));
        return QString();
    }
    f.write(text.toUtf8());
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
    sess.notifier = new QSocketNotifier(master, QSocketNotifier::Read, this);
    m_sessions.insert(id, sess);
    connect(sess.notifier, &QSocketNotifier::activated, this, [this, id] { drain(id); });
    return id;
}
bool TerminalBackend::write(int id, const QString& text) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end() || it->master < 0) { emit error(id, QStringLiteral("session is not running")); return false; }
    QByteArray bytes = text.toUtf8();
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
void TerminalBackend::resize(int id, int cols, int rows) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end() || it->master < 0) return;
    winsize ws{}; ws.ws_col = ushort(qBound(20, cols, 500)); ws.ws_row = ushort(qBound(5, rows, 200));
    ::ioctl(it->master, TIOCSWINSZ, &ws); // kernel sends SIGWINCH to fg group
}
void TerminalBackend::closeSession(int id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    if (it->pid > 1) ::kill(pid_t(it->pid), SIGHUP);
    if (it->master >= 0) ::close(it->master);
    delete it->notifier;
    m_sessions.erase(it); // reap() collects the zombie by pid sweep below
}
void TerminalBackend::drain(int id) {
    auto it = m_sessions.find(id);
    if (it == m_sessions.end()) return;
    char buf[8192];
    while (true) {
        ssize_t n = ::read(it->master, buf, sizeof(buf));
        if (n > 0) { it->pending.append(buf, int(n)); if (n < ssize_t(sizeof(buf))) break; continue; }
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
        break; // EOF/EIO: shell exited; reap() emits finished
    }
    if (it->pending.isEmpty()) return;
    // Strip escape sequences; keep an incomplete trailing sequence buffered.
    QByteArray in = it->pending; it->pending.clear();
    QString out; int i = 0;
    while (i < in.size()) {
        unsigned char c = uchar(in[i]);
        if (c == 0x1b) {
            if (i + 1 >= in.size()) { it->pending = in.mid(i); break; }
            char kind = in[i + 1];
            if (kind == '[') { // CSI ... final byte 0x40-0x7e
                int j = i + 2; while (j < in.size() && !(uchar(in[j]) >= 0x40 && uchar(in[j]) <= 0x7e)) j++;
                if (j >= in.size()) { it->pending = in.mid(i); break; }
                i = j + 1; continue;
            }
            if (kind == ']') { // OSC ... BEL or ST; harvest title (0/2) + cwd (7)
                int j = i + 2; bool done = false;
                while (j < in.size()) { if (in[j] == '\a') { done = true; break; }
                    if (in[j] == 0x1b && j + 1 < in.size() && in[j + 1] == '\\') { j++; done = true; break; } j++; }
                if (!done) { it->pending = in.mid(i); break; }
                int end = (in[j] == '\a') ? j : j - 1;
                QString osc = QString::fromUtf8(in.mid(i + 2, end - (i + 2)));
                int semi = osc.indexOf(QLatin1Char(';'));
                if (semi > 0) {
                    QString code = osc.left(semi), payload = osc.mid(semi + 1);
                    if ((code == QStringLiteral("0") || code == QStringLiteral("2"))
                        && !payload.trimmed().isEmpty())
                        emit titleChanged(id, payload.trimmed());
                    else if (code == QStringLiteral("7"))
                        emit cwdChanged(id, QUrl(payload).toLocalFile());
                }
                i = j + 1; continue;
            }
            i += 2; continue; // two-byte escape
        }
        if (c == '\r') { if (i + 1 < in.size() && in[i + 1] == '\n') i++; out += QLatin1Char('\n'); i++; continue; }
        if (c == '\b') { if (!out.isEmpty() && !out.endsWith(QLatin1Char('\n'))) out.chop(1); i++; continue; }
        if (c == '\a') { emit bell(id); i++; continue; }
        // Copy one UTF-8 sequence (or single byte) verbatim.
        int len = (c >= 0xf0) ? 4 : (c >= 0xe0) ? 3 : (c >= 0xc0) ? 2 : 1;
        if (i + len > in.size()) { it->pending = in.mid(i); break; }
        out += QString::fromUtf8(in.mid(i, len)); i += len;
    }
    if (!out.isEmpty()) emit output(id, out);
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
