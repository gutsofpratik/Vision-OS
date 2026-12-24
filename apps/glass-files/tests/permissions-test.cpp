// Harness for Sharing & Permissions bit rules (src/permissions.*).
#include "permissions.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectStr(const QString& got, const QString& want,
                      const char* what) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace FilePermissions;

    expect(has(0644, "owner", "read") && has(0644, "owner", "write")
               && !has(0644, "owner", "execute"),
           "0644 owner rw-");
    expect(has(0644, "group", "read") && !has(0644, "group", "write"),
           "0644 group r--");
    expect(has(0755, "everyone", "execute")
               && !has(0755, "everyone", "write"),
           "0755 everyone r-x");
    expect(!has(0755, "nobody", "read") && !has(0755, "owner", "fly"),
           "unknown who/kind has nothing");

    expect(withBit(0644, "group", "write", true) == 0664,
           "group write on");
    expect(withBit(0664, "group", "write", false) == 0644,
           "group write off");
    expect(withBit(0600, "everyone", "read", true) == 0604,
           "everyone read on");
    expect(withBit(0644, "owner", "read", true) == 0644,
           "already-on is unchanged");
    // Special bits survive every toggle.
    expect(withBit(04755, "group", "write", true) == 04775,
           "setuid preserved");
    expect(withBit(02755, "owner", "execute", false) == 02655,
           "setgid preserved");
    expect(withBit(01777, "everyone", "write", false) == 01775,
           "sticky preserved");
    expect(withBit(0644, "bogus", "read", true) == 0644,
           "unknown who unchanged");
    expect(withBit(0644, "owner", "bogus", true) == 0644,
           "unknown kind unchanged");

    expectStr(accessLabel(0600, "owner"), "Read & Write", "owner label");
    expectStr(accessLabel(0644, "group"), "Read only", "group label");
    expectStr(accessLabel(0622, "everyone"), "Write only",
              "everyone write-only label");
    expectStr(accessLabel(0600, "everyone"), "No Access",
              "everyone no-access label");
    expectStr(accessLabel(0700, "owner"), "Read & Write",
              "execute does not change access words");

    expectStr(symbolic(0755), "rwxr-xr-x", "symbolic 755");
    expectStr(symbolic(0644), "rw-r--r--", "symbolic 644");
    expectStr(symbolic(0000), "---------", "symbolic 000");
    expectStr(symbolic(04755), "rwsr-xr-x", "symbolic setuid");
    expectStr(symbolic(04644), "rwSr--r--", "symbolic setuid no-exec");
    expectStr(symbolic(01777), "rwxrwxrwt", "symbolic sticky");
    expectStr(symbolic(01766), "rwxrw-rwT", "symbolic sticky no-exec");
    expectStr(symbolic(0100644), "rw-r--r--", "file-type bits masked");

    expectStr(octal(0755), "755", "octal 755");
    expectStr(octal(0644), "644", "octal 644");
    expectStr(octal(0007), "007", "octal pads");
    expectStr(octal(04755), "4755", "octal keeps special digit");
    expectStr(octal(0), "000", "octal zero");

    // POSIX ACL xattr parsing: header version + 8-byte entries.
    {
        auto entry = [](quint16 tag, quint16 perms, quint32 id) {
            QByteArray b;
            b.append(char(tag & 0xff)); b.append(char(tag >> 8));
            b.append(char(perms & 0xff)); b.append(char(perms >> 8));
            for (int i = 0; i < 4; ++i)
                b.append(char((id >> (8 * i)) & 0xff));
            return b;
        };
        QByteArray x("\x02\x00\x00\x00", 4); // version 2
        x += entry(0x01, 7, 0xffffffff);      // owner rwx
        x += entry(0x02, 7, 1001);            // named user rwx
        x += entry(0x04, 5, 0xffffffff);      // group r-x
        x += entry(0x08, 6, 2002);            // named group rw-
        x += entry(0x10, 5, 0xffffffff);      // mask r-x
        x += entry(0x20, 0, 0xffffffff);      // everyone ---
        const Acl acl = parsePosixAcl(x);
        expect(acl.valid && acl.extended
                   && acl.entries.size() == 6,
               "extended ACL parses");
        expect(acl.entries[1].tag == "named-user"
                   && acl.entries[1].hasId
                   && acl.entries[1].id == 1001
                   && acl.entries[1].perms == 7
                   && acl.entries[1].hasEffective
                   && acl.entries[1].effective == 5,
               "named user capped by mask (rwx -> r-x)");
        expect(acl.entries[3].effective == 4,
               "named group rw- masked to r--");
        expect(acl.entries[2].effective == 5
                   && !acl.entries[0].hasEffective
                   && !acl.entries[5].hasEffective,
               "group masked; owner/everyone not");
        expectStr(aclPerms(7), "rwx", "aclPerms rwx");
        expectStr(aclPerms(5), "r-x", "aclPerms r-x");
        expectStr(aclPerms(0), "---", "aclPerms ---");
        expectStr(aclEntryLabel(acl.entries[1], "alice"),
                  "Named user alice", "named user label");
        expectStr(aclEntryLabel(acl.entries[4], ""),
                  "Mask", "mask label");

        QByteArray base("\x02\x00\x00\x00", 4);
        base += entry(0x01, 6, 0xffffffff);
        base += entry(0x04, 4, 0xffffffff);
        base += entry(0x20, 4, 0xffffffff);
        const Acl b = parsePosixAcl(base);
        expect(b.valid && !b.extended && b.entries.size() == 3
                   && !b.entries[1].hasEffective,
               "base ACL is not extended, no mask");

        expect(!parsePosixAcl(QByteArray()).valid,
               "empty ACL invalid");
        expect(!parsePosixAcl(QByteArray("\x01\x00\x00\x00", 4)
                                  + entry(0x01, 7, 0)).valid,
               "version 1 ACL invalid");
        expect(!parsePosixAcl(x.left(x.size() - 3)).valid,
               "truncated ACL invalid");
        QByteArray badTag("\x02\x00\x00\x00", 4);
        badTag += entry(0x40, 7, 0);
        expect(!parsePosixAcl(badTag).valid,
               "unknown tag ACL invalid");
        QByteArray badPerms("\x02\x00\x00\x00", 4);
        badPerms += entry(0x01, 8, 0);
        expect(!parsePosixAcl(badPerms).valid,
               "perms outside 0-7 invalid");
        // Structurally broken xattrs are invalid too (the same
        // rules serialize/edit enforce), never shown as
        // editable rows whose every edit then fails.
        auto raw = [&](std::initializer_list<QByteArray> es) {
            QByteArray b("\x02\x00\x00\x00", 4);
            for (const QByteArray& e : es) b += e;
            return b;
        };
        const quint32 U = 0xffffffffu;
        expect(!parsePosixAcl(raw({})).valid,
               "header-only ACL invalid");
        expect(!parsePosixAcl(raw({entry(0x01, 7, U),
                                   entry(0x01, 7, U),
                                   entry(0x04, 5, U),
                                   entry(0x20, 0, U)})).valid,
               "duplicate owner ACL invalid");
        expect(!parsePosixAcl(raw({entry(0x01, 7, U),
                                   entry(0x04, 5, U)})).valid,
               "missing everyone ACL invalid");
        expect(!parsePosixAcl(raw({entry(0x01, 7, U),
                                   entry(0x04, 5, U),
                                   entry(0x10, 5, U),
                                   entry(0x20, 0, U)})).valid,
               "mask without named entry ACL invalid");
        expect(!parsePosixAcl(raw({entry(0x01, 7, U),
                                   entry(0x02, 7, 1001),
                                   entry(0x04, 5, U),
                                   entry(0x20, 0, U)})).valid,
               "named entry without mask ACL invalid");
        expect(!parsePosixAcl(raw({entry(0x01, 7, U),
                                   entry(0x02, 7, 1001),
                                   entry(0x02, 4, 1001),
                                   entry(0x04, 5, U),
                                   entry(0x10, 7, U),
                                   entry(0x20, 0, U)})).valid,
               "duplicate named-user id ACL invalid");
        expect(!parsePosixAcl(raw({entry(0x01, 7, U),
                                   entry(0x02, 7, 1001),
                                   entry(0x04, 5, U),
                                   entry(0x10, 5, U),
                                   entry(0x10, 7, U),
                                   entry(0x20, 0, U)})).valid,
               "two masks ACL invalid");
    }

    // ACL editing transforms + serialisation round-trip.
    {
        const Acl base = aclFromMode(0644);
        expect(base.valid && !base.extended
                   && aclEntryPerms(base, "owner", 0) == 6
                   && aclEntryPerms(base, "group", 0) == 4
                   && aclEntryPerms(base, "everyone", 0) == 4
                   && aclEntryPerms(base, "mask", 0) == -1,
               "aclFromMode 644 base entries");
        // Add a named user: mask appears as union(group, named).
        const Acl added = withAddedAclEntry(base, "named-user",
                                            1001, 6);
        expect(added.valid && added.extended
                   && aclEntryPerms(added, "named-user", 1001) == 6
                   && aclEntryPerms(added, "mask", 0) == 6,
               "add named user creates union mask");
        const Acl reparsed = parsePosixAcl(serializePosixAcl(added));
        expect(reparsed.valid && reparsed.extended
                   && reparsed.entries.size() == 5
                   && aclEntryPerms(reparsed, "named-user", 1001) == 6
                   && aclEntryPerms(reparsed, "mask", 0) == 6,
               "serialised ACL round-trips through the parser");
        // Canonical order even when entries were appended unsorted.
        const Acl two = withAddedAclEntry(
            withAddedAclEntry(added, "named-user", 999, 4),
            "named-group", 2002, 5);
        const Acl twoRt = parsePosixAcl(serializePosixAcl(two));
        expect(twoRt.entries.size() == 7
                   && twoRt.entries[1].id == 999
                   && twoRt.entries[2].id == 1001
                   && twoRt.entries[3].tag == "group"
                   && twoRt.entries[4].tag == "named-group"
                   && twoRt.entries[5].tag == "mask"
                   && aclEntryPerms(two, "mask", 0) == 7,
               "named entries serialise sorted, mask is the union");
        // Adding an existing principal updates, never duplicates.
        const Acl upd = withAddedAclEntry(two, "named-user",
                                          1001, 4);
        expect(upd.entries.size() == two.entries.size()
                   && aclEntryPerms(upd, "named-user", 1001) == 4,
               "re-adding a principal updates its perms");
        // Granting more recalculates a capping mask away...
        Acl capped = withAclEntryPerms(two, "mask", 0, 4);
        expect(capped.valid
                   && aclEntryPerms(capped, "mask", 0) == 4
                   && capped.entries[1].hasEffective
                   && capped.entries[1].effective == 4,
               "mask edit is an exact cap (effective shown)");
        const Acl granted = withAclEntryPerms(
            capped, "named-user", 1001, 7);
        expect(aclEntryPerms(granted, "mask", 0) == 7,
               "named grant recalculates the mask (not capped)");
        // Owning-group edit also recalculates; owner/everyone
        // are refused (the mode rows own them).
        expect(withAclEntryPerms(two, "group", 0, 7).valid,
               "owning group entry editable");
        expect(!withAclEntryPerms(two, "owner", 0, 7).valid
                   && !withAclEntryPerms(two, "everyone", 0, 7).valid
                   && !withAddedAclEntry(base, "owner", 0, 7).valid,
               "owner/everyone ACL edits refused");
        // Removing entries: mask narrows, last removal drops it.
        const Acl oneLeft = withoutAclEntry(
            withoutAclEntry(two, "named-user", 999),
            "named-group", 2002);
        expect(oneLeft.valid && oneLeft.extended
                   && aclEntryPerms(oneLeft, "mask", 0) == 6,
               "removals narrow the mask to the remaining union");
        const Acl noneLeft = withoutAclEntry(oneLeft,
                                             "named-user", 1001);
        expect(noneLeft.valid && !noneLeft.extended
                   && aclEntryPerms(noneLeft, "mask", 0) == -1
                   && aclEntryPerms(noneLeft, "group", 0) == 4,
               "last named removal drops the mask, base remains");
        // Default-ACL scope: owner/everyone entries editable
        // (no mode row owns them there), access scope unchanged.
        const Acl defOwner = withAclEntryPerms(
            two, "owner", 0, 5, true);
        const Acl defEvery = withAclEntryPerms(
            two, "everyone", 0, 0, true);
        expect(defOwner.valid
                   && aclEntryPerms(defOwner, "owner", 0) == 5
                   && defEvery.valid
                   && aclEntryPerms(defEvery, "everyone", 0) == 0
                   && aclEntryPerms(defOwner, "mask", 0) == 7,
               "default ACL owner/everyone editable, mask kept");
        expect(!withoutAclEntry(two, "named-user", 4242).valid
                   && !withoutAclEntry(two, "mask", 0).valid
                   && !withAddedAclEntry(base, "named-user",
                                         1001, 8).valid,
               "removing absent/mask and bad perms refused");
        // Structurally broken ACLs are never serialised/edited.
        Acl broken = added;
        broken.entries.append(broken.entries[1]); // duplicate id
        expect(serializePosixAcl(broken).isEmpty()
                   && !withAddedAclEntry(broken, "named-user",
                                         1002, 4).valid,
               "duplicate named id: no serialise, no edit");
        Acl maskOnly = base;
        AclEntry m; m.tag = "mask"; m.perms = 7;
        maskOnly.entries.append(m);
        expect(serializePosixAcl(maskOnly).isEmpty(),
               "mask without named entries does not serialise");
    }

    // Apply-to-enclosed rules: decisions, capital-X, words.
    {
        expect(enclosedDecision(true, 1000, 1000)
                   == EnclosedDecision::SkipSymlink
                   && enclosedDecision(false, 1001, 1000)
                          == EnclosedDecision::SkipNotOwned
                   && enclosedDecision(false, 1000, 1000)
                          == EnclosedDecision::Apply
                   && enclosedDecision(false, 1001, 0)
                          == EnclosedDecision::Apply,
               "enclosed: alias skipped, non-owner skipped, "
               "root applies");
        const Acl folder = withAddedAclEntry(
            aclFromMode(0755), "named-user", 1001, 7);
        const Acl plainFile = enclosedAccessAcl(folder, false,
                                                0644);
        expect(plainFile.valid && plainFile.extended
                   && aclEntryPerms(plainFile, "owner", 0) == 6
                   && aclEntryPerms(plainFile, "named-user",
                                    1001) == 6
                   && aclEntryPerms(plainFile, "mask", 0) == 6
                   && aclEntryPerms(plainFile, "group", 0) == 4
                   && aclEntryPerms(plainFile, "everyone", 0) == 4,
               "enclosed: plain file gains no Execute anywhere");
        const Acl program = enclosedAccessAcl(folder, false,
                                              0755);
        const Acl subfolder = enclosedAccessAcl(folder, true,
                                                0700);
        expect(aclEntryPerms(program, "owner", 0) == 7
                   && aclEntryPerms(program, "named-user",
                                    1001) == 7
                   && aclEntryPerms(subfolder, "owner", 0) == 7
                   && aclEntryPerms(subfolder, "mask", 0) == 7,
               "enclosed: program and subfolder take it exactly");
        const Acl base = enclosedAccessAcl(aclFromMode(0750),
                                           false, 0600);
        expect(base.valid && !base.extended
                   && aclEntryPerms(base, "owner", 0) == 6
                   && aclEntryPerms(base, "group", 0) == 4
                   && aclEntryPerms(base, "everyone", 0) == 0,
               "enclosed: base folder ACL applies as mode");
        expect(!enclosedAccessAcl(Acl(), true, 0755).valid,
               "enclosed: invalid source ACL refused");
        expectStr(enclosedProgressText(12, 40),
                  "Applying to enclosed items… 12 of 40",
                  "enclosed progress words");
        EnclosedCounts counts;
        counts.applied = 12; counts.folders = 3;
        counts.files = 9; counts.skippedSymlinks = 2;
        counts.skippedNotOwned = 1; counts.failed = 1;
        expectStr(enclosedSummaryText("Docs", counts),
                  "Applied “Docs” permissions to 12 enclosed "
                  "item(s) (3 folder(s), 9 file(s)); 2 alias(es) "
                  "skipped, 1 not owned by you, left alone, "
                  "1 failed.",
                  "enclosed summary states partial apply");
        expectStr(enclosedSummaryText("Empty",
                                      EnclosedCounts()),
                  "“Empty” has no enclosed items — nothing "
                  "to apply.",
                  "enclosed summary for an empty folder");
    }

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
