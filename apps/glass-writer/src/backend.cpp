#include "backend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUrl>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static QString recentPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recent.json");
}
namespace {
// One editor cap for both directions (batch783): readFile refuses
// files over this, so writeFile must refuse them too -- otherwise
// a >2 MiB paste saved "successfully" and the next Open failed
// with the editor-limit error, trapping the document outside the
// app that wrote it.
constexpr qint64 kMaxEditorBytes = 2 * 1024 * 1024;
// 12 remembered paths never need more than this (batch391).
constexpr qint64 kMaxRecentBytes = 64 * 1024;
// Bounded regular-file-only read of the recents store: a planted
// FIFO must not block the constructor's open, a symlink to
// /dev/zero must not stream forever, and a huge store must not
// be read whole into memory. O_NONBLOCK makes the FIFO open
// return so fstat can refuse it; the size cap is checked on the
// fd and again while reading (swap/growth-proof).
bool readBoundedRecent(const QString& path, QByteArray* out) {
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode)
              && st.st_size <= kMaxRecentBytes;
    QByteArray data;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxRecentBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (ok) *out = data;
    return ok;
}
} // namespace
WriterBackend::WriterBackend(QObject* parent) : QObject(parent) {
    QByteArray raw;
    // First run (missing), non-regular or oversize store: no
    // recents, and the app still opens (batch391).
    if (!readBoundedRecent(recentPath(), &raw)) return;
    QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject()) return;
    for (const QJsonValue& v :
         doc.object().value(QStringLiteral("recent")).toArray()) {
        // Drifted entries (non-string/blank) never become blank
        // Recent rows; duplicates and anything past the 12
        // remember() keeps are dropped on load too.
        if (!v.isString()) continue;
        const QString path = v.toString();
        if (path.trimmed().isEmpty() || m_recent.contains(path)) continue;
        m_recent << path;
        if (m_recent.size() >= 12) break;
    }
}
QString WriterBackend::home() const {
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
}
QString WriterBackend::expand(const QString& path) const {
    QString p = path.trimmed();
    if (p == QStringLiteral("~")) return home();
    if (p.startsWith(QStringLiteral("~/"))) p = home() + p.mid(1);
    return QDir::cleanPath(p);
}
void WriterBackend::remember(const QString& path) {
    m_recent.removeAll(path); m_recent.prepend(path);
    while (m_recent.size() > 12) m_recent.removeLast();
    persistRecent();
    emit changed();
}
void WriterBackend::persistRecent() const {
    QDir().mkpath(QFileInfo(recentPath()).absolutePath());
    QJsonArray arr; for (const QString& r : m_recent) arr << r;
    QSaveFile f(recentPath());
    if (f.open(QIODevice::WriteOnly)) {
        const QByteArray bytes =
            QJsonDocument(QJsonObject{{QStringLiteral("recent"), arr}})
                .toJson();
        // A short write (full disk) must not rename a truncated
        // recents file over the good one (backend114).
        if (f.write(bytes) == bytes.size()) f.commit();
        else f.cancelWriting();
    }
}
bool WriterBackend::exists(const QString& path) const {
    return QFileInfo(expand(path)).isFile();
}
void WriterBackend::removeRecent(const QString& path) {
    if (m_recent.removeAll(path) == 0) return;
    persistRecent();
    emit changed();
}
namespace {
// Preview-link open (testing574 F12), glass-text batch66 shape:
// trusted xdg-open only (never PATH-resolved, a ~/.local/bin
// shadow could run instead), scrubbed environment so the handler
// inherits no LD_PRELOAD/BASH_ENV/shadow PATH from Writer. A
// temp-dir fake is accepted ONLY under GLASS_WRITER_TEST_HARNESS=1.
QString trustedXdgTool(const QString& name) {
    if (qEnvironmentVariable("GLASS_WRITER_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (canon.startsWith(QStringLiteral("/tmp/"))
                || canon.startsWith(QStringLiteral("/var/tmp/"))
                || canon.startsWith(QStringLiteral("/dev/shm/")))
                return canon;
        }
    }
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"}) {
        const QString cand = QLatin1String(d)
            + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment scrubbedLinkEnv() {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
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
                            "SSH_ASKPASS", "QT_PLUGIN_PATH",
                            "QML_IMPORT_PATH", "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES", "OPENSSL_CONF",
                            "OPENSSL_MODULES", "OPENSSL_ENGINES",
                            "GIO_EXTRA_MODULES", "GTK_MODULES",
                            "GTK_PATH", "GST_PLUGIN_PATH",
                            "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"), QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin"));
    return env;
}
} // namespace
QVariant WriterBackend::openLink(const QString& link) {
    auto result = [](bool ok, const QString& error) {
        return QVariant(QVariantMap{
            {QStringLiteral("ok"), ok},
            {QStringLiteral("error"), error}});
    };
    const QString trimmed = link.trimmed();
    if (trimmed.startsWith(QLatin1Char('#')))
        return result(true, QString());
    const QUrl url(trimmed);
    // Schemeless/empty/dash links never reach xdg-open as argv.
    if (trimmed.isEmpty() || url.scheme().isEmpty() || !url.isValid())
        return result(false, QStringLiteral(
            "That link has no address to open."));
    const QString exe = trustedXdgTool(QStringLiteral("xdg-open"));
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(scrubbedLinkEnv());
    if (exe.isEmpty() || !proc.startDetached())
        return result(false, QStringLiteral(
            "No app answered for that link."));
    return result(true, QString());
}
QVariant WriterBackend::readFile(const QString& path) {
    QString p = expand(path);
    QFileInfo fi(p);
    if (!fi.isFile())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("No file at ") + p}};
    if (fi.size() > kMaxEditorBytes)
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("File is over the 2 MB editor limit.")}};
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not open ") + p}};
    // Backend batch823: this decoded every document as UTF-8, so
    // a BOM-marked UTF-16 document (Windows Notepad default)
    // opened as NUL-separated garble and a Latin-1 document with
    // U+FFFD replacements -- and Save then overwrote the original
    // with that garble. Sniff the BOM like Text/Books: UTF-16LE/BE
    // only with one (without it NUL bytes are binary), UTF-8 BOM
    // stripped. Undecodable/binary files are refused honestly,
    // left byte-exact and out of Recents, instead of being handed
    // back as replacement characters a Save would persist.
    // Bounded read: a file growing past the limit after the size
    // check must not be silently truncated either.
    constexpr qint64 kMaxDocBytes = 2 * 1024 * 1024;
    const QByteArray bytes = f.read(kMaxDocBytes + 1);
    auto refuse = [&p](const QString& error) {
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), p},
                {QStringLiteral("error"), error}};
    };
    if (bytes.size() > kMaxDocBytes)
        return refuse(QStringLiteral("File is over the 2 MB editor limit."));
    auto startsWith = [&bytes](std::initializer_list<unsigned char> bom) {
        if (bytes.size() < int(bom.size())) return false;
        int i = 0;
        for (unsigned char b : bom)
            if (uchar(bytes.at(i++)) != b) return false;
        return true;
    };
    if (startsWith({0xFF, 0xFE, 0x00, 0x00})
        || startsWith({0x00, 0x00, 0xFE, 0xFF}))
        return refuse(QStringLiteral(
            "UTF-32 text is not supported — refusing to open it so "
            "it cannot be damaged by saving."));
    QStringConverter::Encoding encoding = QStringConverter::Utf8;
    int bomBytes = 0;
    if (startsWith({0xFF, 0xFE})) {
        encoding = QStringConverter::Utf16LE; bomBytes = 2;
    } else if (startsWith({0xFE, 0xFF})) {
        encoding = QStringConverter::Utf16BE; bomBytes = 2;
    } else if (startsWith({0xEF, 0xBB, 0xBF})) {
        bomBytes = 3;
    }
    const QByteArray body = bytes.mid(bomBytes);
    if (encoding != QStringConverter::Utf8 && body.size() % 2 != 0)
        return refuse(QStringLiteral(
            "Truncated UTF-16 file (odd byte count) — refusing to "
            "open it so it cannot be damaged by saving."));
    QStringDecoder decoder(encoding);
    const QString text = decoder.decode(body);
    if (text.contains(QChar('\0')) || decoder.hasError())
        return refuse(QStringLiteral(
            "Not a UTF-8 or UTF-16 text file — refusing to open it "
            "so it cannot be damaged by saving."));
    remember(p);
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("text"), text}, {QStringLiteral("error"), QString()}};
}
QVariant WriterBackend::writeFile(const QString& path, const QString& text) {
    QString p = expand(path);
    if (p.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a file path first, e.g. ~/Documents/note.md")}};
    QFileInfo fi(p);
    if (!fi.absoluteDir().exists())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Folder does not exist: ")
                    + fi.absolutePath() + QStringLiteral(" — create it in Files first.")}};
    const QByteArray bytes = text.toUtf8();
    // Batch783: refuse before touching the file, so the original
    // stays byte-exact and the user can trim/copy instead of
    // saving a document Writer itself will not reopen.
    if (bytes.size() > kMaxEditorBytes)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), p},
                {QStringLiteral("error"),
                 QStringLiteral("That document is over the 2 MB editor "
                                "limit and was not saved — Writer could "
                                "not reopen it. Trim it or save a copy "
                                "elsewhere first.")}};
    QSaveFile f(p);
    if (!f.open(QIODevice::WriteOnly))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not write ") + p}};
    // A short write (full disk / size limit) must never rename
    // the truncated temp over the document and claim success:
    // the original stays byte-exact and the pane shows the
    // failure (backend114; same shape as Spreadsheet/Presentation).
    if (f.write(bytes) != bytes.size()) {
        QString osError = f.errorString();
        if (osError.isEmpty()
            || osError == QStringLiteral("Unknown error"))
            osError = QStringLiteral(
                "the write came up short — the disk may be full");
        f.cancelWriting();
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), p},
                {QStringLiteral("error"),
                 QStringLiteral("Could not save ") + p
                     + QStringLiteral(" (") + osError
                     + QStringLiteral(") — the original file was "
                                      "left unchanged.")}};
    }
    if (!f.commit())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not save ") + p}};
    remember(p);
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}
