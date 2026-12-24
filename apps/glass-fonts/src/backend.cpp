#include "backend.h"
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace {
// fc-list is never PATH-resolved (security batch47): a
// ~/.local/bin shadow first on PATH could run arbitrary code in
// the user session and fake the installed-font list. Trusted
// system dirs only, re-resolved at each refresh; a temp-dir fake
// is accepted ONLY under explicit GLASS_FONTS_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); a home shadow never is.
// Absent from trusted dirs = honest not-installed error, never
// an invented font list.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedFontsTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_FONTS_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d) + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedEnvironment() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
} // namespace

FontsBackend::FontsBackend(QObject* parent) : QObject(parent) { refresh(); }
void FontsBackend::refresh() {
    m_families.clear(); m_error.clear();
    const QString fc = trustedFontsTool(QStringLiteral("fc-list"));
    if (fc.isEmpty()) {
        m_error = QStringLiteral("fontconfig's fc-list is not installed, so installed "
                                 "fonts cannot be listed.");
        emit changed(); return;
    }
    QProcess p;
    p.setProcessEnvironment(scrubbedEnvironment());
    p.start(fc, {QStringLiteral("--format=%{family[0]}\n")});
    // Failure honesty (backend batch54, mirrors Text spell-check):
    // a tool that cannot start is not a timeout, a hung tool is
    // killed rather than left to the destructor, and a nonzero /
    // crashed run never presents its partial output as the
    // complete installed-font list.
    if (!p.waitForStarted(3000)) {
        m_error = QStringLiteral("fc-list could not start: %1")
                      .arg(p.errorString());
        emit changed(); return;
    }
    int timeoutMs = 10000;
    if (qEnvironmentVariable("GLASS_FONTS_TEST_HARNESS")
        == QStringLiteral("1")) {
        bool ok = false;
        const int cap = qEnvironmentVariableIntValue(
            "GLASS_FONTS_TEST_TIMEOUT_MS", &ok);
        if (ok && cap > 0) timeoutMs = cap;
    }
    // Security batch416: family names are font-file-controlled
    // text (a downloaded font in ~/.local/share/fonts names
    // itself), so fc-list output is untrusted input, not a
    // trusted system list. The old waitForFinished()+readAll()
    // let QProcess buffer it unbounded on the GUI thread -- a
    // crafted font set could print gigabytes inside the timeout
    // window and freeze/OOM Font Book on open, and a failing run
    // turned unbounded stderr into a megabyte error string.
    // Drain incrementally with hard caps: stdout over 4 MiB is
    // refused honestly (never a partial list as complete),
    // stderr is kept only to 64 KiB and drained/discarded past
    // that so the child never blocks on a full pipe.
    constexpr qsizetype kMaxStdout = 4 * 1024 * 1024;
    constexpr qsizetype kMaxStderr = 64 * 1024;
    QByteArray outBytes, errBytes;
    bool overStdout = false;
    auto drain = [&]() {
        outBytes += p.readAllStandardOutput();
        if (outBytes.size() > kMaxStdout) overStdout = true;
        const QByteArray err = p.readAllStandardError();
        if (errBytes.size() < kMaxStderr)
            errBytes += err.left(kMaxStderr - errBytes.size());
    };
    QElapsedTimer timer;
    timer.start();
    bool finished = false;
    while (!(finished = p.waitForFinished(50))) {
        drain();
        if (overStdout) break;
        if (timer.elapsed() >= timeoutMs) break;
    }
    if (!finished) {
        p.kill();
        p.waitForFinished(3000);
        m_error = overStdout
            ? QStringLiteral("fc-list returned too much data, so "
                             "installed fonts cannot be listed.")
            : QStringLiteral("fc-list did not finish in time.");
        emit changed(); return;
    }
    drain();
    if (overStdout) {
        m_error = QStringLiteral("fc-list returned too much data, so "
                                 "installed fonts cannot be listed.");
        emit changed(); return;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        const QString err =
            QString::fromUtf8(errBytes).trimmed().left(512);
        m_error = QStringLiteral("fc-list failed%1")
                      .arg(err.isEmpty() ? QString()
                                         : QStringLiteral(": ") + err);
        emit changed(); return;
    }
    QHash<QString, int> counts;
    const QString out = QString::fromUtf8(outBytes);
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // A real family name is short and printable: skip absurd
        // lines, and strip control/bidi/zero-width characters a
        // hostile font could use to spoof another family's name
        // in the list (batch416).
        if (line.size() > 512) continue;
        QString name;
        name.reserve(line.size());
        for (const QChar c : line) {
            const ushort u = c.unicode();
            if (u < 0x20 || (u >= 0x7f && u <= 0x9f)
                || (u >= 0x202a && u <= 0x202e)
                || (u >= 0x2066 && u <= 0x2069)
                || (u >= 0x200b && u <= 0x200f) || u == 0xfeff)
                continue;
            name += c;
        }
        name = name.trimmed();
        if (!name.isEmpty()) counts[name]++;
    }
    QStringList names = counts.keys();
    names.sort(Qt::CaseInsensitive);
    for (const QString& n : names)
        m_families << QVariantMap{{QStringLiteral("family"), n},
                                  {QStringLiteral("styles"), counts.value(n)}};
    if (m_families.isEmpty())
        m_error = QStringLiteral("fc-list returned no fonts on this device.");
    emit changed();
}
QVariantList FontsBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_families;
    QVariantList out;
    for (const QVariant& v : m_families)
        if (v.toMap().value(QStringLiteral("family")).toString()
                .contains(query.trimmed(), Qt::CaseInsensitive)) out << v;
    return out;
}
