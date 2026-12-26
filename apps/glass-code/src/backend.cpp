#include "backend.h"
#include "glasswallpaper.h"
#include <QElapsedTimer>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringDecoder>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace {
// One editor cap for both directions (batch793): readFile refuses
// files over this, so writeFile must refuse them too -- otherwise
// a >2 MiB paste saved "successfully", overwrote the previous
// good file, and the next Open failed with the editor-limit error.
constexpr qint64 kMaxEditorBytes = 2 * 1024 * 1024;
} // namespace
static QString recentPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/recent.json");
}
// Backend batch353: recent.json is user-editable/corruptible, so
// its load must keep only what remember() itself can write: at
// most kMaxStoredRecent distinct non-empty path strings. The old
// load appended QJsonValue::toString() for every entry, so a
// drifted 123/null/true/[]/{} invented a blank Recent row, exact
// and padded duplicates shadowed each other, and a 40-entry (or
// 40,000-entry) list ignored the 12 cap the QML Repeater then
// built rows for -- and the next open/save persisted the junk
// canonically. A planted FIFO/device at the store path also
// blocked/streamed the constructor's unbounded readAll().
constexpr int kMaxStoredRecent = 12;
constexpr qint64 kMaxStoredRecentBytes = 256 * 1024;
static QStringList normalizeStoredRecent(const QJsonValue& value) {
    QStringList out;
    if (!value.isArray()) return out;
    for (const QJsonValue& v : value.toArray()) {
        if (!v.isString()) continue;
        const QString path = v.toString().trimmed();
        if (path.isEmpty() || path.size() > 4096
                || out.contains(path))
            continue;
        out << path;
        if (out.size() >= kMaxStoredRecent) break;
    }
    return out;
}

// Security batch975: Settings Privacy > Developer Tools master
// switch. Developer Tools has no portal table in kPrivacyCaps,
// so Settings enforces OFF against nothing (saved choice only);
// native Code never read the switch, so Run still wrote the
// buffer to a temp file and executed it with python3/node while
// the user had developer tools off. Mirror Settings'
// privacyMasterOn() exactly: shared store first, legacy
// Settings-local copy second, default on. Editing/reading files
// stays allowed; only execution is gated.
static bool developerToolsMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral("customize/privacy-cap-allow-apps-to-request-app-developer-tools"),
        QVariant());
    if (v.isValid()) return v.toBool();
    QSettings legacy(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-settings"));
    return legacy.value(
        QStringLiteral("glass-settings-team1/privacy-cap-allow-apps-to-request-app-developer-tools"),
        true).toBool();
}
CodeBackend::CodeBackend(QObject* parent) : QObject(parent) {
    const QFileInfo fi(recentPath());
    if (!fi.isFile() || fi.size() > kMaxStoredRecentBytes) return;
    QFile f(recentPath());
    if (!f.open(QIODevice::ReadOnly)) return;
    QJsonParseError error;
    const QJsonDocument doc =
        QJsonDocument::fromJson(f.read(kMaxStoredRecentBytes + 1),
                                &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return;
    m_recent = normalizeStoredRecent(
        doc.object().value(QStringLiteral("recent")));
}
QString CodeBackend::expand(const QString& path) const {
    QString p = path.trimmed();
    QString home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
    if (p == QStringLiteral("~")) return home;
    if (p.startsWith(QStringLiteral("~/"))) p = home + p.mid(1);
    return QDir::cleanPath(p);
}
void CodeBackend::remember(const QString& path) {
    m_recent.removeAll(path); m_recent.prepend(path);
    while (m_recent.size() > kMaxStoredRecent) m_recent.removeLast();
    QDir().mkpath(QFileInfo(recentPath()).absolutePath());
    QJsonArray arr; for (const QString& r : m_recent) arr << r;
    QSaveFile f(recentPath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("recent"), arr}}).toJson());
        f.commit();
    }
    emit changed();
}
QVariant CodeBackend::readFile(const QString& path) {
    // Empty check BEFORE expand(): cleanPath("") is ".", which
    // used to swallow the friendly error (frontend602 F7).
    if (path.trimmed().isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a file path first, e.g. ~/code/main.py")}};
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
    // Backend batch1038: this decoded every file as UTF-8, so a
    // BOM-marked UTF-16 source file (Windows Notepad / PowerShell
    // default) opened as NUL-separated garble and a Latin-1 file
    // with U+FFFD replacements -- and Save then overwrote the
    // original with that garble. Sniff the BOM like Writer/Books:
    // UTF-16LE/BE only with one (without it NUL bytes are binary),
    // UTF-8 BOM stripped. Undecodable/binary files are refused
    // honestly, left byte-exact and out of Recents, instead of
    // being handed back as replacement characters a Save would
    // persist. Bounded read: a file growing past the limit after
    // the size check must not be silently truncated either.
    constexpr qint64 kMaxEditorBytes = 2 * 1024 * 1024;
    const QByteArray bytes = f.read(kMaxEditorBytes + 1);
    auto refuse = [&p](const QString& error) {
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), p},
                {QStringLiteral("error"), error}};
    };
    if (bytes.size() > kMaxEditorBytes)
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
QVariant CodeBackend::writeFile(const QString& path, const QString& text) {
    if (path.trimmed().isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("Type a file path first, e.g. ~/code/main.py")}};
    QString p = expand(path);
    QFileInfo fi(p);
    if (!fi.absoluteDir().exists())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Folder does not exist: ")
                    + fi.absolutePath() + QStringLiteral(" — create it in Files first.")}};
    const QByteArray bytes = text.toUtf8();
    // Batch793: refuse before touching the file, so the original
    // stays byte-exact and the user can trim/copy instead of
    // saving a file Code itself will not reopen.
    if (bytes.size() > kMaxEditorBytes)
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), p},
                {QStringLiteral("error"),
                 QStringLiteral("That file is over the 2 MB editor "
                                "limit and was not saved — Code could "
                                "not reopen it. Trim it or save a copy "
                                "elsewhere first.")}};
    QSaveFile f(p);
    if (!f.open(QIODevice::WriteOnly))
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not write ") + p}};
    f.write(bytes);
    if (!f.commit())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("path"), p},
                {QStringLiteral("error"), QStringLiteral("Could not save ") + p}};
    remember(p);
    return QVariantMap{{QStringLiteral("ok"), true}, {QStringLiteral("path"), p},
            {QStringLiteral("error"), QString()}};
}

QString CodeBackend::interpreterFor(const QString& language) const {
    if (language == QStringLiteral("python")) {
        QString p = QStandardPaths::findExecutable(QStringLiteral("python3"));
        return p.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("python")) : p;
    }
    if (language == QStringLiteral("javascript"))
        return QStandardPaths::findExecutable(QStringLiteral("node"));
    return QString();
}
QVariant CodeBackend::runBuffer(const QString& language, const QString& text) const {
    if (!developerToolsMasterOn())
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral(
                    "Developer Tools is off in Settings > Privacy. "
                    "Turn it on there to run code. Nothing was executed.")}};
    QString interp = interpreterFor(language);
    QString want = language == QStringLiteral("python")
        ? QStringLiteral("python3") : QStringLiteral("node");
    if (interp.isEmpty())
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral("No ") + want
                    + QStringLiteral(" interpreter found on PATH — install it to run ")
                    + language + QStringLiteral(" here. Nothing was executed.")}};
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    // Security batch356: never write the buffer to a fixed
    // run-buffer.py/.js path. QFile WriteOnly follows a planted
    // symlink there (overwriting/creating its target) and blocks
    // forever opening a FIFO, before the run timeout starts.
    // QTemporaryFile creates a fresh O_EXCL regular file with an
    // unpredictable name; it is removed on every exit below.
    QTemporaryFile f(dir + QStringLiteral("/run-buffer-XXXXXX.")
        + (language == QStringLiteral("python") ? QStringLiteral("py") : QStringLiteral("js")));
    f.setAutoRemove(false);
    const QByteArray bytes = text.toUtf8();
    if (!f.open() || f.write(bytes) != bytes.size() || !f.flush()) {
        const QString tmp = f.fileName();
        f.close();
        if (!tmp.isEmpty()) QFile::remove(tmp);
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral("Could not write temp file ") + tmp}};
    }
    const QString tmp = f.fileName();
    f.close();
    QProcess proc;
    proc.setProgram(interp);
    proc.setArguments({tmp});
    proc.setWorkingDirectory(QStandardPaths::writableLocation(QStandardPaths::HomeLocation));
    proc.start();
    if (!proc.waitForStarted(3000)) {
        QFile::remove(tmp);
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), QString()},
                {QStringLiteral("error"), QStringLiteral("Could not start ") + interp}};
    }
    // Backend batch668: the editor has no stdin to type into,
    // so close the child's write channel -- input() then sees
    // EOF at once instead of blocking for the whole timeout.
    proc.closeWriteChannel();
    // Drain stdout/stderr incrementally with a hard cap per
    // stream. waitForFinished()+readAll() buffered a printing
    // program's output without bound in QProcess, then again
    // as the QString handed to the QML output pane: an
    // accidental oversize/infinite print froze or OOMed Code
    // instead of being stopped. Over the cap the run is
    // killed and the truncation is named, never presented as
    // the program's complete output.
    constexpr qsizetype kMaxRunOutputBytes = 256 * 1024;
    QByteArray outBytes, errBytes;
    bool overOutput = false;
    auto drain = [&]() {
        const QByteArray chunkOut = proc.readAllStandardOutput();
        if (outBytes.size() + chunkOut.size() > kMaxRunOutputBytes)
            overOutput = true;
        outBytes += chunkOut.left(kMaxRunOutputBytes - outBytes.size());
        const QByteArray chunkErr = proc.readAllStandardError();
        if (errBytes.size() + chunkErr.size() > kMaxRunOutputBytes)
            overOutput = true;
        errBytes += chunkErr.left(kMaxRunOutputBytes - errBytes.size());
    };
    QElapsedTimer timer;
    timer.start();
    bool finished = false;
    while (!(finished = proc.waitForFinished(25))) {
        drain();
        if (overOutput) break;
        if (timer.elapsed() >= 5000) break;
    }
    const bool timedOut = !finished && !overOutput;
    if (!finished) { proc.kill(); proc.waitForFinished(1000); }
    drain();
    QString out = QString::fromUtf8(outBytes);
    QString errOut = QString::fromUtf8(errBytes);
    QString combined = out + (errOut.isEmpty() ? QString()
        : (out.isEmpty() ? errOut : QStringLiteral("\n[stderr]\n") + errOut));
    QFile::remove(tmp);
    if (overOutput) {
        combined += QStringLiteral(
            "\n[Output truncated — the program printed more "
            "than the 256 KB output limit and was stopped.]");
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), combined},
                {QStringLiteral("error"), QStringLiteral(
                    "Output limit exceeded: the program printed "
                    "more than 256 KB and was stopped.")}};
    }
    if (timedOut)
        return QVariantMap{{QStringLiteral("ok"), false}, {QStringLiteral("exitCode"), -1},
                {QStringLiteral("output"), combined},
                {QStringLiteral("error"), QStringLiteral("Timed out after 5 seconds and was stopped.")}};
    return QVariantMap{{QStringLiteral("ok"), proc.exitCode() == 0},
            {QStringLiteral("exitCode"), proc.exitCode()},
            {QStringLiteral("output"), combined},
            {QStringLiteral("error"), proc.exitCode() == 0 ? QString()
                : QStringLiteral("Exited with code ") + QString::number(proc.exitCode())}};
}
