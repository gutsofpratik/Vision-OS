#pragma once
// Fixture gate for Settings read-only test hooks
// (security batch526): GLASS_SETTINGS_UFW_DEFAULT,
// GLASS_SETTINGS_PACMAN_LOG and
// GLASS_SETTINGS_UPOWER_HISTORY_DIR used to be honoured
// unconditionally, so leaked/planted session env could spoof
// the firewall block-all state, the update history and the
// battery history, and a FIFO/device target hung the GUI on
// an unbounded read. Same rule as the proc-input gate
// (batch501): honoured ONLY under
// GLASS_SETTINGS_TEST_HARNESS=1 with a canonical temp path
// (/tmp, /var/tmp, /dev/shm; symlink escape refused) of the
// right kind (regular file / directory). Production always
// reads the real system path.
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <sys/stat.h>

namespace GlassSettingsFixture {

inline bool harnessOn() {
    return qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
        == QStringLiteral("1");
}

inline QString canonicalTemp(const QString& env) {
    if (env.isEmpty() || !env.startsWith(QLatin1Char('/')))
        return QString();
    const QString canon = QFileInfo(env).canonicalFilePath();
    if (canon.isEmpty()) return QString();
    for (const QString& base : {QStringLiteral("/tmp/"),
                                QStringLiteral("/var/tmp/"),
                                QStringLiteral("/dev/shm/")})
        if (canon.startsWith(base)) return canon;
    return QString();
}

inline QString fixtureFilePath(const char* envName,
                               const QString& real) {
    if (!harnessOn()) return real;
    const QString canon =
        canonicalTemp(qEnvironmentVariable(envName));
    if (canon.isEmpty()) return real;
    struct stat st;
    if (::stat(canon.toUtf8().constData(), &st) == 0
        && S_ISREG(st.st_mode))
        return canon;
    return real;
}

inline QString fixtureDirPath(const char* envName,
                              const QString& real) {
    if (!harnessOn()) return real;
    const QString canon =
        canonicalTemp(qEnvironmentVariable(envName));
    if (canon.isEmpty()) return real;
    struct stat st;
    if (::stat(canon.toUtf8().constData(), &st) == 0
        && S_ISDIR(st.st_mode))
        return canon;
    return real;
}

// Bounded read: no source (real or fixture) may stream
// unbounded into the GUI thread. tail=true keeps the last
// cap bytes (pacman log: recent history is what is shown).
inline QByteArray readBounded(const QString& path, qint64 cap,
                              bool tail = false) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    if (tail && f.size() > cap) f.seek(f.size() - cap);
    return f.read(cap);
}

} // namespace GlassSettingsFixture
