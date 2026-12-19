// Integration harness: ACL editing end to end — real
// system.posix_acl_access setxattr through FilesModel, verified
// by reading the xattr back and parsing it, plus the structured
// infoMap rows Get Info renders and the refusal cases (owner /
// owning group as named principal, unknown name, symlink).
// Folder default ACLs stay read-only rows. Throwaway HOME/XDG
// via the run script.
#include "filesmodel.h"
#include "permissions.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <cstdio>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
static FilePermissions::Acl readAcl(const QString& path,
                                    bool& present) {
    const QByteArray raw = QFile::encodeName(path);
    const ssize_t size = ::getxattr(
        raw.constData(), "system.posix_acl_access", nullptr, 0);
    present = size >= 0;
    if (!present) return FilePermissions::Acl();
    QByteArray buf(int(size), Qt::Uninitialized);
    const ssize_t got = ::getxattr(
        raw.constData(), "system.posix_acl_access", buf.data(),
        size_t(buf.size()));
    buf.resize(int(got));
    return FilePermissions::parsePosixAcl(buf);
}
static FilePermissions::Acl readDefaultAcl(const QString& path,
                                           bool& present) {
    const QByteArray raw = QFile::encodeName(path);
    const ssize_t size = ::getxattr(
        raw.constData(), "system.posix_acl_default", nullptr, 0);
    present = size >= 0;
    if (!present) return FilePermissions::Acl();
    QByteArray buf(int(size), Qt::Uninitialized);
    const ssize_t got = ::getxattr(
        raw.constData(), "system.posix_acl_default", buf.data(),
        size_t(buf.size()));
    buf.resize(int(got));
    return FilePermissions::parsePosixAcl(buf);
}
static QVariantMap aclEntry(const QVariantMap& info,
                            const QString& tag, int id) {
    for (const QVariant& v
             : info.value(QStringLiteral("aclEntries")).toList()) {
        const QVariantMap row = v.toMap();
        if (row.value(QStringLiteral("tag")).toString() == tag
                && row.value(QStringLiteral("id")).toInt() == id)
            return row;
    }
    return QVariantMap();
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }
    const QDir root(tmp.path());
    root.mkpath(QStringLiteral("scope/folder"));
    const QString doc = root.filePath(QStringLiteral("scope/doc.txt"));
    {
        QFile f(doc);
        f.open(QIODevice::WriteOnly);
        f.write("doc\n");
        f.close();
    }
    ::chmod(QFile::encodeName(doc).constData(), 0644);
    QFile::link(doc, root.filePath(QStringLiteral("scope/alias.txt")));

    FilesModel model;
    QStringList errors;
    QObject::connect(&model, &FilesModel::error,
                     [&](const QString& m) { errors << m; });
    model.navigate(root.filePath(QStringLiteral("scope")));
    const int row = model.rowForPath(doc);
    check(row >= 0, "doc listed");
    QVariantMap info = model.infoMap(row);
    check(info.value(QStringLiteral("hasAcl")).toBool() == false
              && info.value(QStringLiteral("aclEntries"))
                     .toList().isEmpty(),
          "no ACL initially");

    // Add a named user by numeric id: xattr appears, mask is
    // the union, infoMap carries editable structured rows.
    check(model.addAclEntryForRow(row, QStringLiteral("user"),
                                  QStringLiteral("1001"), 6),
          "add named user 1001 rw-");
    bool present = false;
    FilePermissions::Acl acl = readAcl(doc, present);
    check(present && acl.valid && acl.extended
              && FilePermissions::aclEntryPerms(
                     acl, QStringLiteral("named-user"), 1001) == 6
              && FilePermissions::aclEntryPerms(
                     acl, QStringLiteral("mask"), 0) == 6,
          "xattr holds named user + union mask");
    info = model.infoMap(model.rowForPath(doc));
    const QVariantMap named = aclEntry(
        info, QStringLiteral("named-user"), 1001);
    check(info.value(QStringLiteral("hasAcl")).toBool()
              && named.value(QStringLiteral("perms")).toInt() == 6
              && named.value(QStringLiteral("read")).toBool()
              && named.value(QStringLiteral("write")).toBool()
              && !named.value(QStringLiteral("execute")).toBool()
              && named.value(QStringLiteral("removable")).toBool()
              && !aclEntry(info, QStringLiteral("mask"), 0)
                      .isEmpty()
              && !aclEntry(info, QStringLiteral("group"), 0)
                      .isEmpty(),
          "infoMap structured rows (named, owning group, mask)");

    // Narrow the grant: mask recalculates down with it.
    check(model.setAclEntryForRow(model.rowForPath(doc),
                                  QStringLiteral("named-user"),
                                  1001, 4),
          "named user rw- -> r--");
    acl = readAcl(doc, present);
    check(FilePermissions::aclEntryPerms(
              acl, QStringLiteral("mask"), 0) == 4,
          "mask narrowed to union(group r--, named r--)");

    // Cap with the mask, then grant past it: the grant
    // recalculates the mask instead of staying capped.
    check(model.setAclEntryForRow(model.rowForPath(doc),
                                  QStringLiteral("mask"), 0, 0),
          "mask set to --- (intentional cap)");
    info = model.infoMap(model.rowForPath(doc));
    check(aclEntry(info, QStringLiteral("named-user"), 1001)
                  .value(QStringLiteral("effective"))
                  .toString()
              == QStringLiteral("effective ---"),
          "capped effective perms shown");
    check(model.setAclEntryForRow(model.rowForPath(doc),
                                  QStringLiteral("named-user"),
                                  1001, 7),
          "named user granted rwx");
    acl = readAcl(doc, present);
    check(FilePermissions::aclEntryPerms(
              acl, QStringLiteral("mask"), 0) == 7,
          "grant recalculated the mask to rwx");

    // Add + remove a named group; removing the last named
    // entry drops the mask and the xattr, mode back to base.
    check(model.addAclEntryForRow(model.rowForPath(doc),
                                  QStringLiteral("group"),
                                  QStringLiteral("2002"), 5),
          "add named group 2002 r-x");
    check(model.removeAclEntryForRow(model.rowForPath(doc),
                                     QStringLiteral("named-group"),
                                     2002),
          "remove named group");
    check(model.removeAclEntryForRow(model.rowForPath(doc),
                                     QStringLiteral("named-user"),
                                     1001),
          "remove last named user");
    acl = readAcl(doc, present);
    struct stat st {};
    ::lstat(QFile::encodeName(doc).constData(), &st);
    check(!present && (st.st_mode & 0777) == 0644,
          "base ACL: xattr dropped, mode 644 restored");
    info = model.infoMap(model.rowForPath(doc));
    check(!info.value(QStringLiteral("hasAcl")).toBool(),
          "infoMap back to no ACL");

    // Refusals write nothing and name the reason.
    errors.clear();
    check(!model.addAclEntryForRow(
              model.rowForPath(doc), QStringLiteral("user"),
              QString::number(::getuid()), 7),
          "owner as named user refused");
    check(!model.addAclEntryForRow(
              model.rowForPath(doc), QStringLiteral("group"),
              QString::number(st.st_gid), 7),
          "owning group as named group refused");
    check(!model.addAclEntryForRow(
              model.rowForPath(doc), QStringLiteral("user"),
              QStringLiteral("no-such-user-vision-os"), 4),
          "unknown user name refused");
    const int aliasRow = model.rowForPath(
        root.filePath(QStringLiteral("scope/alias.txt")));
    check(aliasRow >= 0
              && !model.addAclEntryForRow(
                     aliasRow, QStringLiteral("user"),
                     QStringLiteral("1001"), 4),
          "symlink ACL edit refused");
    acl = readAcl(doc, present);
    check(!present && errors.size() == 4,
          "refusals wrote nothing, four exact errors");

    // Folder default ACL: structured editable entries.
    const QString folder = root.filePath(
        QStringLiteral("scope/folder"));
    const FilePermissions::Acl def =
        FilePermissions::withAddedAclEntry(
            FilePermissions::aclFromMode(0755),
            QStringLiteral("named-user"), 1001, 5);
    const QByteArray defBytes =
        FilePermissions::serializePosixAcl(def);
    check(::setxattr(QFile::encodeName(folder).constData(),
                     "system.posix_acl_default",
                     defBytes.constData(),
                     size_t(defBytes.size()), 0) == 0,
          "default ACL fixture set");
    info = model.infoMap(model.rowForPath(folder));
    check(info.value(QStringLiteral("hasDefaultAcl")).toBool()
              && info.value(QStringLiteral("aclDefaultEntries"))
                     .toList().size() == 5
              && info.value(QStringLiteral("aclEntries"))
                     .toList().isEmpty(),
          "default ACL is structured entries incl. base");
    check(model.setDefaultAclEntryForRow(
              model.rowForPath(folder),
              QStringLiteral("owner"), 0, 5),
          "default owner entry edited");
    check(model.addDefaultAclEntryForRow(
              model.rowForPath(folder),
              QStringLiteral("group"),
              QStringLiteral("2002"), 4),
          "default named group added");
    {
        ssize_t sz = ::getxattr(
            QFile::encodeName(folder).constData(),
            "system.posix_acl_default", nullptr, 0);
        QByteArray buf(int(qMax<ssize_t>(sz, 0)),
                       Qt::Uninitialized);
        if (sz > 0)
            sz = ::getxattr(QFile::encodeName(folder).constData(),
                            "system.posix_acl_default",
                            buf.data(), size_t(buf.size()));
        buf.resize(int(qMax<ssize_t>(sz, 0)));
        const FilePermissions::Acl after =
            FilePermissions::parsePosixAcl(buf);
        check(sz > 0 && after.valid
                  && FilePermissions::aclEntryPerms(
                         after, QStringLiteral("owner"), 0) == 5
                  && FilePermissions::aclEntryPerms(
                         after, QStringLiteral("named-group"),
                         2002) == 4,
              "default ACL edits landed in the xattr");
    }
    check(model.removeDefaultAclEntryForRow(
              model.rowForPath(folder),
              QStringLiteral("named-user"), 1001)
              && model.removeDefaultAclEntryForRow(
                     model.rowForPath(folder),
                     QStringLiteral("named-group"), 2002),
          "default named entries removed");
    check(::getxattr(QFile::encodeName(folder).constData(),
                     "system.posix_acl_default", nullptr, 0) < 0
              && errno == ENODATA,
          "base default ACL removes the xattr");
    info = model.infoMap(model.rowForPath(folder));
    check(!info.value(QStringLiteral("hasDefaultAcl")).toBool(),
          "infoMap back to no default ACL");
    check(!model.addDefaultAclEntryForRow(
              model.rowForPath(doc), QStringLiteral("user"),
              QStringLiteral("1001"), 4),
          "default ACL on a file refused");

    // Apply to enclosed items over a real tree: access ACL
    // to everything inside, default ACL to subfolders,
    // capital-X for plain files, alias never followed.
    {
        root.mkpath(QStringLiteral("scope/tree/sub"));
        auto write = [&](const QString& rel, int mode) {
            const QString path = root.filePath(rel);
            QFile f(path);
            f.open(QIODevice::WriteOnly);
            f.write("x\n");
            f.close();
            ::chmod(QFile::encodeName(path).constData(),
                    mode_t(mode));
            return path;
        };
        const QString tree = root.filePath(
            QStringLiteral("scope/tree"));
        const QString sub = root.filePath(
            QStringLiteral("scope/tree/sub"));
        const QString tdoc = write(
            QStringLiteral("scope/tree/doc.txt"), 0600);
        const QString trun = write(
            QStringLiteral("scope/tree/run.sh"), 0700);
        const QString nested = write(
            QStringLiteral("scope/tree/sub/nested.txt"), 0600);
        write(QStringLiteral("scope/tree/.hidden"), 0600);
        const QString outside = write(
            QStringLiteral("scope/outside.txt"), 0600);
        QFile::link(outside, root.filePath(
                                 QStringLiteral("scope/tree/alias")));
        ::chmod(QFile::encodeName(tree).constData(), 0755);
        ::chmod(QFile::encodeName(sub).constData(), 0700);
        // A stale default ACL on the subfolder: applying
        // must replace it with the tree's, not merge.
        const QByteArray stale = FilePermissions::
            serializePosixAcl(FilePermissions::withAddedAclEntry(
                FilePermissions::aclFromMode(0700),
                QStringLiteral("named-group"), 2002, 7));
        ::setxattr(QFile::encodeName(sub).constData(),
                   "system.posix_acl_default", stale.constData(),
                   size_t(stale.size()), 0);

        model.navigate(root.filePath(QStringLiteral("scope")));
        check(model.addAclEntryForRow(model.rowForPath(tree),
                                      QStringLiteral("user"),
                                      QStringLiteral("1001"), 7),
              "enclosed: tree access ACL fixture");
        check(model.addDefaultAclEntryForRow(
                  model.rowForPath(tree), QStringLiteral("user"),
                  QStringLiteral("1001"), 5),
              "enclosed: tree default ACL fixture");
        QStringList progress;
        QObject::connect(
            &model, &FilesModel::applyEnclosedProgress,
            [&](int, int, const QString& text) {
                progress << text;
            });
        const QVariantMap result =
            model.applyPermissionsToEnclosedForRow(
                model.rowForPath(tree));
        check(result.value(QStringLiteral("applied")).toInt() == 5
                  && result.value(QStringLiteral("folders"))
                             .toInt() == 1
                  && result.value(QStringLiteral("files"))
                             .toInt() == 4
                  && result.value(
                             QStringLiteral("skippedSymlinks"))
                             .toInt() == 1
                  && result.value(QStringLiteral("failed"))
                             .toInt() == 0
                  && result.value(QStringLiteral("total"))
                             .toInt() == 6
                  && result.value(QStringLiteral("summary"))
                         .toString()
                         .contains(QStringLiteral("5 enclosed")),
              "enclosed: counts (5 applied, alias skipped)");
        check(!progress.isEmpty()
                  && progress.last().contains(
                         QStringLiteral("of 6")),
              "enclosed: progress text reported");
        bool present2 = false;
        FilePermissions::Acl itemAcl = readAcl(tdoc, present2);
        check(present2
                  && FilePermissions::aclEntryPerms(
                         itemAcl, QStringLiteral("named-user"),
                         1001) == 6
                  && FilePermissions::aclEntryPerms(
                         itemAcl, QStringLiteral("owner"), 0) == 6,
              "enclosed: plain file took ACL without Execute");
        itemAcl = readAcl(trun, present2);
        check(FilePermissions::aclEntryPerms(
                  itemAcl, QStringLiteral("named-user"), 1001) == 7
                  && FilePermissions::aclEntryPerms(
                         itemAcl, QStringLiteral("owner"), 0) == 7,
              "enclosed: program kept Execute");
        itemAcl = readAcl(nested, present2);
        check(FilePermissions::aclEntryPerms(
                  itemAcl, QStringLiteral("named-user"), 1001) == 6,
              "enclosed: nested file reached");
        itemAcl = readAcl(sub, present2);
        check(FilePermissions::aclEntryPerms(
                  itemAcl, QStringLiteral("named-user"), 1001) == 7,
              "enclosed: subfolder took access ACL exactly");
        itemAcl = readDefaultAcl(sub, present2);
        check(present2
                  && FilePermissions::aclEntryPerms(
                         itemAcl, QStringLiteral("named-user"),
                         1001) == 5
                  && FilePermissions::aclEntryPerms(
                         itemAcl, QStringLiteral("named-group"),
                         2002) == -1,
              "enclosed: subfolder default ACL replaced");
        itemAcl = readAcl(outside, present2);
        struct stat ost {};
        ::lstat(QFile::encodeName(outside).constData(), &ost);
        check(!present2 && (ost.st_mode & 0777) == 0600,
              "enclosed: alias target untouched");
        // Removing the tree's default ACL and re-applying
        // clears the subfolder's default to match.
        check(model.removeDefaultAclEntryForRow(
                  model.rowForPath(tree),
                  QStringLiteral("named-user"), 1001),
              "enclosed: tree default ACL removed");
        const QVariantMap again =
            model.applyPermissionsToEnclosedForRow(
                model.rowForPath(tree));
        itemAcl = readDefaultAcl(sub, present2);
        check(again.value(QStringLiteral("applied")).toInt() == 5
                  && !present2,
              "enclosed: no folder default clears subfolder's");
        // Refusals: a file and an alias have no enclosed tree.
        errors.clear();
        check(model.applyPermissionsToEnclosedForRow(
                     model.rowForPath(doc))
                      .isEmpty()
                  && model.applyPermissionsToEnclosedForRow(
                             model.rowForPath(root.filePath(
                                 QStringLiteral(
                                     "scope/alias.txt"))))
                         .isEmpty()
                  && errors.size() == 2,
              "enclosed: file and alias refused exactly");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
