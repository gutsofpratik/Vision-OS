// Harness: TagScan core — real files, real xattrs. Covers nested
// discovery, hidden items, tagged folders, symlink refusal, Trash
// and caller exclusions, nested/missing roots, both caps, cancel,
// unreadable folders, and blank/duplicate stored values.
#include "tagscan.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <sys/xattr.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
static void touch(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write("x");
    f.close();
}
static void tagRaw(const QString& path, const QByteArray& value) {
    const QByteArray p = QFile::encodeName(path);
    ::setxattr(p.constData(), TagScan::kTagXattr, value.constData(),
               size_t(value.size()), 0);
}

int main() {
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("no temp dir\n"); return 1; }
    const QDir root(tmp.path());
    root.mkpath("docs/deep");
    root.mkpath(".hidden-dir");
    root.mkpath(".Trash-1000/files");
    root.mkpath("cache");
    root.mkpath("locked");
    touch(root.filePath("docs/report.txt"));
    touch(root.filePath("docs/deep/nested.txt"));
    touch(root.filePath("docs/plain.txt"));
    touch(root.filePath(".hidden.txt"));
    touch(root.filePath(".hidden-dir/secret.txt"));
    touch(root.filePath(".Trash-1000/files/trashed.txt"));
    touch(root.filePath("cache/cached.txt"));
    touch(root.filePath("locked/inside.txt"));
    touch(root.filePath("blank.txt"));
    QFile::link(root.filePath("docs/report.txt"),
                root.filePath("alias.txt"));
    QFile::link(root.filePath("docs"), root.filePath("docs-alias"));

    tagRaw(root.filePath("docs/report.txt"), "Work, Urgent");
    tagRaw(root.filePath("docs/deep/nested.txt"), "Work");
    tagRaw(root.filePath("docs"), "FolderTag");
    tagRaw(root.filePath(".hidden.txt"), "Hidden");
    tagRaw(root.filePath(".hidden-dir/secret.txt"), "Hidden");
    tagRaw(root.filePath(".Trash-1000/files/trashed.txt"), "Work");
    tagRaw(root.filePath("cache/cached.txt"), "Work");
    tagRaw(root.filePath("locked/inside.txt"), "Work");
    tagRaw(root.filePath("blank.txt"), " , ,");
    ::chmod(QFile::encodeName(root.filePath("locked")).constData(), 0000);

    // parseTags: trimming, empties, duplicates.
    check(TagScan::parseTags(" Work,,Urgent, Work ,")
              == QStringList{"Work", "Urgent"},
          "parseTags cleans stored value");
    check(TagScan::parseTags("").isEmpty(), "parseTags empty");
    check(TagScan::readTags(root.filePath("docs/report.txt"))
              == QStringList{"Work", "Urgent"},
          "readTags round-trips");
    check(TagScan::readTags(root.filePath("docs/plain.txt")).isEmpty(),
          "readTags untagged is empty");
    check(TagScan::readTags(root.filePath("blank.txt")).isEmpty(),
          "readTags blank value is empty");

    TagScan::Options options;
    options.excludeDirs = {root.filePath("cache")};
    const TagScan::Result r =
        TagScan::scan({root.path()}, options);
    const QStringList expected = {
        root.filePath(".hidden-dir/secret.txt"),
        root.filePath(".hidden.txt"),
        root.filePath("docs"),
        root.filePath("docs/deep/nested.txt"),
        root.filePath("docs/report.txt"),
    };
    check(r.taggedPaths == expected,
          "scan finds tagged files/folders incl. hidden, sorted");
    check(!r.taggedPaths.contains(root.filePath("alias.txt")),
          "symlink to tagged file not reported");
    check(!r.taggedPaths.contains(
              root.filePath(".Trash-1000/files/trashed.txt")),
          "Trash contents never resurrected");
    check(!r.taggedPaths.contains(root.filePath("cache/cached.txt")),
          "caller exclusion honoured");
    check(!r.taggedPaths.contains(root.filePath("blank.txt")),
          "blank tag value not reported");
    check(!r.truncated && !r.cancelled, "full scan not truncated");
    check(r.unreadableDirs == 1, "unreadable folder counted");
    check(r.missingRoots.isEmpty(), "no missing roots");
    check(r.scanned > 10, "scanned counts entries");

    // Nested + duplicate + missing roots collapse/report honestly.
    const TagScan::Result nested = TagScan::scan(
        {root.path(), root.filePath("docs"), root.path(),
         root.filePath("no-such-place")},
        options);
    check(nested.taggedPaths == expected,
          "nested/duplicate roots do not double-report");
    check(nested.scanned == r.scanned,
          "nested roots are not walked twice");
    check(nested.missingRoots
              == QStringList{root.filePath("no-such-place")},
          "missing root named");

    // A symlink root resolves to its target folder.
    const TagScan::Result viaLink =
        TagScan::scan({root.filePath("docs-alias")}, {});
    check(viaLink.taggedPaths.contains(
              root.filePath("docs/report.txt")),
          "symlink root resolves");

    // Caps: scanned cap and found cap both flag truncation and
    // never claim more than the cap allows.
    TagScan::Options capped;
    capped.maxScanned = 3;
    const TagScan::Result byScan = TagScan::scan({root.path()}, capped);
    check(byScan.truncated && byScan.scanned == 3,
          "scanned cap truncates at the cap");
    TagScan::Options cappedFound;
    cappedFound.maxFound = 2;
    const TagScan::Result byFound =
        TagScan::scan({root.path()}, cappedFound);
    check(byFound.truncated && byFound.taggedPaths.size() == 2,
          "found cap truncates at the cap");

    // Cancel: stops promptly, says so, keeps what it had.
    int polls = 0;
    const TagScan::Result cancelled = TagScan::scan(
        {root.path()}, options,
        [&polls]() { return ++polls > 4; });
    check(cancelled.cancelled && !cancelled.truncated,
          "cancel stops and is not truncation");
    check(cancelled.scanned <= 4, "cancel stops promptly");

    ::chmod(QFile::encodeName(root.filePath("locked")).constData(), 0755);
    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
