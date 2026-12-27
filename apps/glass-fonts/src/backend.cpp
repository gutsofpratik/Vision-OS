#include "backend.h"
#include <algorithm>
#include <QCollator>
#include <QTimer>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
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

FontsBackend::FontsBackend(QObject* parent) : QObject(parent) {
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, [this] {
        // Hung fc-list is killed, never left running (batch54).
        m_timedOut = true;
        if (m_proc) m_proc->kill();
    });
    refresh();
}
FontsBackend::~FontsBackend() {
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
        m_proc->waitForFinished(3000);
    }
}
// Backend batch688 (testing569 F13; frontend572 left this to
// the backend lane): refresh() used to waitForFinished() in
// 50 ms slices on the GUI thread for the whole fc-list run --
// up to 10 s with the window unable to repaint, search, or
// close cleanly, starting in the constructor on open. Now the
// run is a member QProcess drained by readyRead signals with
// a QTimer deadline; every batch54/416 honesty rule is kept:
// could-not-start is not a timeout, hung/oversize runs are
// killed, nonzero/crashed/oversize never presents a partial
// list, stdout/stderr caps and name sanitising unchanged.
// A refresh asked for mid-run coalesces into one rerun after
// the current run finishes, so the list always ends current.
void FontsBackend::refresh() {
    if (m_busy) { m_pending = true; return; }
    startRefresh();
}
void FontsBackend::startRefresh() {
    const QString fc = trustedFontsTool(QStringLiteral("fc-list"));
    if (fc.isEmpty()) {
        m_families.clear();
        m_error = QStringLiteral("fontconfig's fc-list is not installed, so installed "
                                 "fonts cannot be listed.");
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
    m_out.clear(); m_err.clear();
    m_overStdout = false; m_timedOut = false;
    m_busy = true;
    m_error.clear();
    emit changed();
    m_proc = new QProcess(this);
    m_proc->setProcessEnvironment(scrubbedEnvironment());
    connect(m_proc, &QProcess::readyReadStandardOutput,
            this, &FontsBackend::drain);
    connect(m_proc, &QProcess::readyReadStandardError,
            this, &FontsBackend::drain);
    connect(m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            failRun(QStringLiteral("fc-list could not start: %1")
                        .arg(m_proc ? m_proc->errorString()
                                    : QString()));
    });
    connect(m_proc,
            qOverload<int, QProcess::ExitStatus>(
                &QProcess::finished),
            this, [this](int code, QProcess::ExitStatus st) {
        finishRun(code, int(st));
    });
    m_timer->start(timeoutMs);
    m_proc->start(fc, {QStringLiteral("--format=%{family[0]}\n")});
}
void FontsBackend::drain() {
    if (!m_proc) return;
    // Security batch416 caps, unchanged: stdout over 4 MiB is
    // refused honestly (never a partial list as complete),
    // stderr kept only to 64 KiB and drained/discarded past
    // that so the child never blocks on a full pipe.
    constexpr qsizetype kMaxStdout = 4 * 1024 * 1024;
    constexpr qsizetype kMaxStderr = 64 * 1024;
    m_out += m_proc->readAllStandardOutput();
    if (m_out.size() > kMaxStdout && !m_overStdout) {
        m_overStdout = true;
        // Refuse now: pipeline children of a hostile fc-list
        // Consumer contract (batch766): family names and
        // m_error (fc-list stderr) may still contain markup
        // characters (<, >, quotes) -- QML sinks showing them
        // (Font Book selected/preview, EmptyState, SidebarItem
        // label/badge) must stay textFormat: Text.PlainText,
        // never AutoText, or a hostile font fetches <img> URLs.
        // could hold the pipe long after the shell is killed.
        QProcess* proc = m_proc;
        failRun(QStringLiteral(
            "fc-list returned too much data, so "
            "installed fonts cannot be listed."));
        proc->kill();
        return;
    }
    const QByteArray err = m_proc->readAllStandardError();
    if (m_err.size() < kMaxStderr)
        m_err += err.left(kMaxStderr - m_err.size());
}
void FontsBackend::failRun(const QString& message) {
    m_timer->stop();
    if (m_proc) {
        QProcess* proc = m_proc;
        m_proc = nullptr;
        proc->disconnect(this);
        if (proc->state() == QProcess::NotRunning)
            proc->deleteLater();
        else
            connect(proc, &QProcess::finished, proc,
                    &QObject::deleteLater);
    }
    m_busy = false;
    m_families.clear();
    m_error = message;
    emit changed();
    if (m_pending) { m_pending = false; startRefresh(); }
}
void FontsBackend::finishRun(int exitCode, int exitStatus) {
    drain();
    m_timer->stop();
    if (m_proc) { m_proc->deleteLater(); m_proc = nullptr; }
    m_busy = false;
    if (m_overStdout) {
        m_families.clear();
        m_error = QStringLiteral("fc-list returned too much data, so "
                                 "installed fonts cannot be listed.");
        emit changed();
    } else if (m_timedOut) {
        m_families.clear();
        m_error = QStringLiteral("fc-list did not finish in time.");
        emit changed();
    } else if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const QString err =
            QString::fromUtf8(m_err).trimmed().left(512);
        m_families.clear();
        m_error = QStringLiteral("fc-list failed%1")
                      .arg(err.isEmpty() ? QString()
                                         : QStringLiteral(": ") + err);
        emit changed();
    } else {
        QHash<QString, int> counts;
        const QString out = QString::fromUtf8(m_out);
        for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            // Batch416: skip absurd lines, strip control/bidi/
            // zero-width characters a hostile font could use to
            // spoof another family's name in the list.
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
        // Backend batch988 (fontSort988): reading order, not
        // codepoint order. QStringList::sort(CaseInsensitive) put
        // every accented family (Álvarez, Émile, Åsa, Øyvind)
        // after Zebra and numbered families read 10 before 2.
        // Collate in the user's locale with numeric runs by
        // value; a C/POSIX locale has no collation rules at all
        // (Qt falls back to codepoints, numeric mode included),
        // so fall back to en_US there rather than silently
        // keeping codepoint order. Exact collation ties break
        // by codepoint so the list is deterministic.
        QLocale locale = QLocale::system();
        if (locale.language() == QLocale::C)
            locale = QLocale(QStringLiteral("en_US"));
        QCollator collator(locale);
        collator.setNumericMode(true);
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::stable_sort(names.begin(), names.end(),
            [&collator](const QString& a, const QString& b) {
                const int byName = collator.compare(a, b);
                if (byName != 0) return byName < 0;
                return a < b;
            });
        m_families.clear();
        for (const QString& n : names)
            m_families << QVariantMap{{QStringLiteral("family"), n},
                                      {QStringLiteral("styles"), counts.value(n)}};
        m_error = m_families.isEmpty()
            ? QStringLiteral("fc-list returned no fonts on this device.")
            : QString();
        emit changed();
    }
    if (m_pending) { m_pending = false; startRefresh(); }
}
// Backend batch1183 (fontfold1183): batch919 made search
// token-wise but each token still compared raw
// CaseInsensitive, so an unaccented query never found an
// accented family ("sohne" missed S\u00f6hne, "lodz" missed
// \u0141\u00f3d\u017a Sans, "aether" missed \u00c6ther, a decomposed
// query missed a composed family) and punctuation spelling
// missed too ("dejavu-sans"/"sans-dejavu"/"noto_sans"/
// "m+plus" found nothing). Fold both sides the way
// Books/Contacts search does: case-fold, decompose (NFD),
// drop combining marks after Latin letters only (a Hindi
// mark is part of the word, never stripped), expand Latin
// letters/ligatures with no decomposition, and treat
// punctuation as a word separator. Token semantics and the
// searched field (family) are unchanged.
static QString fontSearchKey(const QString& in) {
    const QString decomposed =
        in.trimmed().toCaseFolded().normalized(
            QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (!latinBase) out += c;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break; // æ
        case 0x0153: out += QStringLiteral("oe"); break; // œ
        case 0x00df: out += QStringLiteral("ss"); break; // ß
        case 0x00f8: out += QLatin1Char('o'); break;     // ø
        case 0x0111: out += QLatin1Char('d'); break;     // đ
        case 0x0142: out += QLatin1Char('l'); break;     // ł
        case 0x00fe: out += QStringLiteral("th"); break; // þ
        case 0x00f0: out += QLatin1Char('d'); break;     // ð
        case 0x0131: out += QLatin1Char('i'); break;     // ı
        case 0xfb00: out += QStringLiteral("ff"); break; // ﬀ
        case 0xfb01: out += QStringLiteral("fi"); break; // ﬁ
        case 0xfb02: out += QStringLiteral("fl"); break; // ﬂ
        case 0xfb03: out += QStringLiteral("ffi"); break; // ﬃ
        case 0xfb04: out += QStringLiteral("ffl"); break; // ﬄ
        case 0xfb05: case 0xfb06:
            out += QStringLiteral("st"); break;          // ﬅ/ﬆ
        default:
            // Letters/numbers stay; punctuation, symbols and
            // spaces are all one word separator, so hyphen,
            // underscore and plus spellings tokenise alike.
            out += (c.isLetterOrNumber() ? c
                                         : QLatin1Char(' '));
            break;
        }
    }
    return out;
}
QVariantList FontsBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_families;
    const QStringList tokens = fontSearchKey(query).split(
        QLatin1Char(' '), Qt::SkipEmptyParts);
    // A query of only combining marks/punctuation folds to no
    // tokens: no hits, never everything.
    if (tokens.isEmpty()) return {};
    QVariantList out;
    for (const QVariant& v : m_families) {
        const QString family = fontSearchKey(
            v.toMap().value(QStringLiteral("family")).toString());
        bool all = true;
        for (const QString& token : tokens)
            if (!family.contains(token)) {
                all = false;
                break;
            }
        if (all) out << v;
    }
    return out;
}
