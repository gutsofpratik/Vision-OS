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
    }

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
