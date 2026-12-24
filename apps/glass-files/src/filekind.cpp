#include "filekind.h"
#include <QSet>

namespace FileKind {
namespace {
bool in(const QSet<QString>& set, const QString& e) {
    return set.contains(e);
}

// An unknown suffix is echoed into the Kind word ("XYZ File")
// only when it looks like an extension. The suffix is
// filename-controlled — spaces/newlines/bidi overrides in a
// name would otherwise reach the Kind column verbatim and
// could spoof a known kind ("a. pdf document"), and archive
// entry names are not bounded by the 255-byte on-disk limit,
// so the echoed word must stay bounded too. Anything else is
// the plain generic "File" (still generic for contentsniff).
constexpr int kMaxEchoedSuffix = 16;
bool isEchoableSuffix(const QString& e) {
    if (e.isEmpty() || e.size() > kMaxEchoedSuffix) return false;
    for (const QChar c : e) {
        if (!c.isLetterOrNumber() && c != QLatin1Char('+')
            && c != QLatin1Char('-') && c != QLatin1Char('_'))
            return false;
    }
    return true;
}
} // namespace

QString kindFor(const QString& name, const QString& suffix,
                bool isDir) {
    if (isDir) return QStringLiteral("Folder");
    // Well-known extensionless names (exact, case-sensitive as
    // the tools that read them are, plus the dotfile configs).
    static const QSet<QString> kCodeNames = {
        QStringLiteral("Makefile"), QStringLiteral("Dockerfile"),
        QStringLiteral("CMakeLists.txt"),
        QStringLiteral("meson.build"),
        QStringLiteral(".gitignore"),
        QStringLiteral(".dockerignore"),
        QStringLiteral(".editorconfig"),
        QStringLiteral(".gitattributes")};
    if (kCodeNames.contains(name)) return QStringLiteral("Code");
    static const QSet<QString> kTextNames = {
        QStringLiteral("LICENSE"), QStringLiteral("LICENCE"),
        QStringLiteral("COPYING"), QStringLiteral("README"),
        QStringLiteral("CHANGELOG"), QStringLiteral("AUTHORS"),
        QStringLiteral("NOTICE")};
    if (kTextNames.contains(name)) return QStringLiteral("Text");

    const QString e = suffix.toLower();
    static const QSet<QString> kImage = {
        "png", "jpg", "jpeg", "gif", "webp", "bmp", "svg",
        "avif", "heic", "heif", "tiff", "tif", "ico", "icns",
        "jxl", "qoi"};
    if (in(kImage, e)) return QStringLiteral("Image");
    if (e == QStringLiteral("pdf"))
        return QStringLiteral("PDF Document");
    static const QSet<QString> kDesign = {
        "psd", "ai", "sketch", "fig", "xcf", "indd", "xd",
        "blend", "kra"};
    if (in(kDesign, e)) return QStringLiteral("Design");
    static const QSet<QString> kFont = {
        "ttf", "otf", "woff", "woff2", "ttc", "dfont"};
    if (in(kFont, e)) return QStringLiteral("Font");
    static const QSet<QString> kBook = {
        "epub", "mobi", "azw", "azw3", "cbz", "cbr", "fb2"};
    if (in(kBook, e)) return QStringLiteral("Book");
    static const QSet<QString> kAudio = {
        "mp3", "wav", "flac", "ogg", "oga", "opus", "m4a",
        "m4b", "aac", "aif", "aiff", "mid", "midi", "wma",
        "ape", "alac"};
    if (in(kAudio, e)) return QStringLiteral("Audio");
    static const QSet<QString> kVideo = {
        "mp4", "m4v", "mkv", "mov", "webm", "avi", "wmv",
        "flv", "mpg", "mpeg", "3gp", "ts", "mts"};
    if (in(kVideo, e)) return QStringLiteral("Video");
    static const QSet<QString> kArchive = {
        "zip", "tar", "gz", "tgz", "xz", "txz", "7z", "rar",
        "bz2", "tbz2", "zst", "lz4", "jar", "war", "cab"};
    if (in(kArchive, e)) return QStringLiteral("Archive");
    static const QSet<QString> kDisk = {"iso", "img", "dmg",
                                        "vmdk", "vdi", "qcow2"};
    if (in(kDisk, e)) return QStringLiteral("Disk Image");
    static const QSet<QString> kText = {
        "txt", "md", "markdown", "rtf", "log", "tex", "org",
        "rst", "adoc"};
    if (in(kText, e)) return QStringLiteral("Text");
    static const QSet<QString> kCode = {
        "cpp", "cc", "cxx", "h", "hpp", "qml", "py", "js",
        "mjs", "cjs", "ts", "tsx", "jsx", "vue", "rs", "go",
        "java", "kt", "kts", "scala", "swift", "c", "sh",
        "bash", "zsh", "fish", "html", "css", "scss", "less",
        "json", "yaml", "yml", "toml", "ini", "conf", "sql",
        "rb", "php", "pl", "lua", "proto", "xml", "cmake",
        "gradle", "mk"};
    if (in(kCode, e)) return QStringLiteral("Code");
    static const QSet<QString> kDocument = {
        "doc", "docx", "odt", "pages", "wpd"};
    if (in(kDocument, e)) return QStringLiteral("Document");
    static const QSet<QString> kSheet = {
        "xls", "xlsx", "ods", "csv", "tsv", "numbers"};
    if (in(kSheet, e)) return QStringLiteral("Spreadsheet");
    static const QSet<QString> kSlides = {
        "ppt", "pptx", "odp", "key"};
    if (in(kSlides, e)) return QStringLiteral("Presentation");
    static const QSet<QString> kApp = {
        "apk", "exe", "msi", "appimage", "deb", "rpm",
        "flatpak", "snap", "desktop"};
    if (in(kApp, e)) return QStringLiteral("Application");
    return isEchoableSuffix(e)
        ? e.toUpper() + QStringLiteral(" File")
        : QStringLiteral("File");
}

} // namespace FileKind
