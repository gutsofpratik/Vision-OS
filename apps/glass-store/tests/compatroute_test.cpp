// Standalone harness for unified compat routing (src/compatroute.h):
// every format in the task matrix, score-factor accounting, gate
// reasons, and the Darling CLI-only gate (GUI/container never routed).
// Build: cmake -DGLASS_STORE_TESTS=ON .. && ctest -R compatroute
// or:    g++ -std=c++20 -Isrc tests/compatroute_test.cpp \
//          $(pkg-config --cflags --libs Qt6Core) -fPIC -o /tmp/cr_test
#include "compatroute.h"
#include "waydroidstate.h"
#include <QTemporaryDir>
#include <cstdio>

using namespace CompatRoute;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

static Input in(const QString& name, const QByteArray& head = {},
                bool toolPresent = true) {
    Input i;
    i.fileName = name; i.exists = true; i.head = head;
    i.hostArch = QStringLiteral("x86_64"); i.toolPresent = toolPresent;
    i.androidInitialized = true;
    return i;
}
static Verdict run(const Input& i) {
    Verdict v = analyse(i);
    applyGates(v, i);
    // Score accounting: factors must sum to the (clamped) score.
    int sum = 0;
    for (const Factor& f : v.factors) sum += f.delta;
    CHECK(sum == v.score);
    CHECK(v.canRoute == v.gateReasons.isEmpty());
    CHECK(!v.band.isEmpty() && !v.verdict.isEmpty());
    return v;
}
static QByteArray elf(quint16 machine, bool appImage = false,
                      quint16 type = 2, bool bigEndian = false) {
    QByteArray b(64, '\0');
    b[0] = '\x7f'; b[1] = 'E'; b[2] = 'L'; b[3] = 'F';
    b[4] = '\x02'; // ELFCLASS64
    b[5] = bigEndian ? '\x02' : '\x01'; // EI_DATA
    b[6] = '\x01'; // EI_VERSION
    if (bigEndian) {
        b[16] = char(type >> 8); b[17] = char(type & 0xff);
        b[18] = char(machine >> 8); b[19] = char(machine & 0xff);
    } else {
        b[16] = char(type & 0xff); b[17] = char(type >> 8);
        b[18] = char(machine & 0xff); b[19] = char(machine >> 8);
    }
    if (appImage) { b[8] = 'A'; b[9] = 'I'; b[10] = '\x02'; }
    return b;
}
static QByteArray pe(quint16 machine) {
    QByteArray b(512, '\0');
    b[0] = 'M'; b[1] = 'Z';
    b[0x3c] = char(0x80);
    b[0x80] = 'P'; b[0x81] = 'E';
    b[0x84] = char(machine & 0xff); b[0x85] = char(machine >> 8);
    return b;
}

int main() {
    // Linux native lanes.
    CHECK(run(in("foo-1.0-1-x86_64.pkg.tar.zst")).canRoute);
    // Security batch816: a ref must name a plain app id and an
    // https remote; the verdict names both, never 95/Excellent
    // on the file name alone.
    const Verdict ref = run(in("org.mozilla.firefox.flatpakref",
        "[Flatpak Ref]\nName=org.mozilla.firefox\nBranch=stable\n"
        "Url=https://dl.flathub.org/repo/\n"));
    CHECK(ref.score == 70 && ref.canRoute);
    CHECK(ref.verdict.contains("org.mozilla.firefox")
          && ref.verdict.contains("dl.flathub.org"));
    CHECK(!run(in("org.mozilla.firefox.flatpakref",
        "[Flatpak Ref]\nName=org.mozilla.firefox\n"
        "Url=http://127.0.0.1:8080/repo/\n")).canRoute); // http remote
    CHECK(!run(in("noname.flatpakref",
        "[Flatpak Ref]\nUrl=https://dl.flathub.org/repo/\n")).canRoute);
    CHECK(!run(in("nourl.flatpakref",
        "[Flatpak Ref]\nName=org.example.App\n")).canRoute);
    CHECK(!run(in("evil.flatpakref",
        "[Flatpak Ref]\nName=../org.evil.App\n"
        "Url=https://example.com/repo/\n")).canRoute);
    CHECK(!run(in("creds.flatpakref",
        "[Flatpak Ref]\nName=org.example.App\n"
        "Url=https://user:pass@example.com/repo/\n")).canRoute);
    CHECK(!run(in("fake.flatpakref", "hello")).canRoute); // misnamed
    CHECK(run(in("app.flatpak")).canRoute);
    CHECK(run(in("App-x86_64.AppImage", elf(62, true))).score == 85);
    CHECK(run(in("App.AppImage", elf(62))).score == 65); // no AI marker
    CHECK(!run(in("App-arm64.AppImage", elf(183, true))).canRoute); // arch
    CHECK(!run(in("notes.AppImage", "plain text")).canRoute);
    CHECK(run(in("tool", elf(62))).canRoute);            // native ELF
    CHECK(!run(in("tool", elf(183))).canRoute);          // ELF wrong arch
    // Batch803: every other CPU is wrong-arch too, not just the
    // x86_64/aarch64 pair -- a RISC-V/LoongArch/PPC64/s390/MIPS/
    // ARM binary cannot exec on x86_64 however native its ELF is.
    CHECK(!run(in("tool", elf(243))).canRoute);          // RISC-V
    CHECK(!run(in("tool", elf(258))).canRoute);          // LoongArch
    CHECK(!run(in("tool", elf(21))).canRoute);           // PPC64
    CHECK(!run(in("tool", elf(22, false, 2, true))).canRoute); // s390x BE
    CHECK(!run(in("tool", elf(8))).canRoute);            // MIPS
    CHECK(!run(in("tool", elf(40))).canRoute);           // 32-bit ARM
    CHECK(!run(in("tool", elf(0))).canRoute);            // EM_NONE
    CHECK(!run(in("App-riscv.AppImage", elf(243, true))).canRoute);
    // 32-bit x86 still runs on x86_64; PIE (ET_DYN) is executable.
    CHECK(run(in("tool32", elf(3))).canRoute);
    CHECK(run(in("tool-pie", elf(62, false, 3))).canRoute);
    // An object file / core dump is not a program, same machine
    // or not: ET_REL and ET_CORE must never route to direct launch.
    CHECK(!run(in("main.o", elf(62, false, 1))).canRoute);
    CHECK(!run(in("core", elf(62, false, 4))).canRoute);
    CHECK(!run(in("lib.o", elf(62, true, 1))).canRoute);
    // Truncated / nonsense headers earn no native verdict.
    CHECK(!run(in("tool", QByteArray("\x7f" "ELF", 4))).canRoute);
    CHECK(!run(in("tool", elf(62, false, 2, true))).canRoute); // BE x86_64
    // On an aarch64 host the compat set flips (ARM32 included).
    {
        Input arm = in("tool", elf(183));
        arm.hostArch = QStringLiteral("aarch64");
        CHECK(run(arm).canRoute);
        Input arm32 = in("tool", elf(40));
        arm32.hostArch = QStringLiteral("aarch64");
        CHECK(run(arm32).canRoute);
        Input x64 = in("tool", elf(62));
        x64.hostArch = QStringLiteral("aarch64");
        CHECK(!run(x64).canRoute);
        Input riscv = in("tool", elf(243));
        riscv.hostArch = QStringLiteral("aarch64");
        CHECK(!run(riscv).canRoute);
    }

    // deb/rpm: verdict-only with alternative, magic enforced.
    const Verdict deb = run(in("app.deb", "!<arch>\n"));
    CHECK(deb.score == 35 && !deb.canRoute && !deb.alternative.isEmpty());
    CHECK(run(in("app.rpm", QByteArray("\xed\xab\xee\xdb", 4))).score == 35);
    CHECK(run(in("app.deb", "MZ....")).score == 5);      // misnamed deb

    // Windows: exe, genuine OLE msi (regression: MZ check blocked it),
    // anti-cheat, ARM64 PE, misnamed.
    CHECK(run(in("game.exe", pe(0x8664))).canRoute);
    CHECK(run(in("setup.exe", pe(0x8664))).score == 65);
    const Verdict msi = run(in("app.msi",
        QByteArray("\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1", 8)));
    CHECK(msi.canRoute && msi.score == 65);
    CHECK(!run(in("app.msi", pe(0x8664))).canRoute);     // MZ-named msi
    CHECK(run(in("valorant-setup.exe", pe(0x8664))).score == 5);
    CHECK(!run(in("app-arm64.exe", pe(0xaa64))).canRoute);
    CHECK(!run(in("app.exe", "text")).canRoute);

    QTemporaryDir setup;
    CHECK(setup.isValid());
    if (!setup.isValid()) return 1;
    const QDir work(setup.path());
    CHECK(work.mkdir("custom images"));
    const auto custom = work.filePath("custom images");
    QFile system(custom + "/system.img"), vendor(custom + "/vendor.img");
    CHECK(system.open(QIODevice::WriteOnly) && system.write("fixture") == 7);
    system.close();
    CHECK(!WaydroidState::initialized(work.path()));
    QFile config(work.filePath("waydroid.cfg"));
    CHECK(config.open(QIODevice::WriteOnly));
    CHECK(config.write("[waydroid]\nimages_path = " + custom.toUtf8() + "\n") > 0);
    config.close();
    CHECK(work.mkdir("rootfs"));
    CHECK(!WaydroidState::initialized(work.path()));
    CHECK(vendor.open(QIODevice::WriteOnly));
    CHECK(!WaydroidState::initialized(work.path()));
    CHECK(vendor.write("fixture") == 7);
    vendor.close();
    CHECK(WaydroidState::initialized(work.path()));
    CHECK(work.rmdir("rootfs"));
    CHECK(!WaydroidState::initialized(work.path()));

    Input uninitialized = in("app.apk", QByteArray("PK\x03\x04", 4));
    uninitialized.androidInitialized = false;
    CHECK(!run(uninitialized).canRoute);
    // Android: apk, banking token (not substring), split bundle.
    CHECK(run(in("app.apk", QByteArray("PK\x03\x04", 4))).canRoute);
    CHECK(run(in("payload.apk", QByteArray("PK\x03\x04", 4))).canRoute);
    CHECK(run(in("my-bank.apk", QByteArray("PK\x03\x04", 4))).score == 15);
    CHECK(!run(in("app.xapk", QByteArray("PK\x03\x04", 4))).canRoute);
    CHECK(!run(in("app.apk", "text")).canRoute);

    // Darling CLI-only gate: GUI + containers NEVER route, even with
    // darling present; bare Mach-O CLI is the only experimental route.
    Input app = in("FinalCut.app", {}, true);
    app.isDir = true; app.appBundleValid = true;
    const Verdict gui = run(app);
    CHECK(!gui.canRoute && gui.darlingClass == "gui" && gui.score == 15);
    Input badApp = in("Broken.app", {}, true);
    CHECK(run(badApp).score == 5);
    Input dmg = in("App.dmg", {}, true);
    dmg.trailer = QByteArray("koly", 4) + QByteArray(508, '\0');
    const Verdict dmgV = run(dmg);
    CHECK(!dmgV.canRoute && dmgV.darlingClass == "container");
    CHECK(!run(in("App.pkg", "xar!", true)).canRoute);
    const Verdict cli = run(in("ffmpeg-macos",
        QByteArray("\xcf\xfa\xed\xfe", 4), true));
    CHECK(cli.canRoute && cli.darlingClass == "cli" && cli.score == 45);
    // ...but with darling absent the gate names the missing tool.
    const Verdict cliNoTool = run(in("ffmpeg-macos",
        QByteArray("\xcf\xfa\xed\xfe", 4), false));
    CHECK(!cliNoTool.canRoute);
    CHECK(cliNoTool.gateReasons.join(' ').contains("darling"));
    // Java class shares CAFEBABE — must not become a Darling CLI tool.
    QByteArray java(16, '\0');
    java[0] = '\xca'; java[1] = '\xfe'; java[2] = '\xba'; java[3] = '\xbe';
    java[7] = 61; // major version 61
    CHECK(run(in("Main.class", java)).lane == "Unknown");

    // Missing file earns no score; unknown type names supported set.
    Input missing = in("setup.exe", pe(0x8664));
    missing.exists = false;
    const Verdict miss = run(missing);
    CHECK(miss.score == 0 && !miss.canRoute);
    CHECK(run(in("archive.zip", QByteArray("PK\x03\x04", 4))).score == 0);

    // Gate reasons stack: verdict-only + low score both explained.
    CHECK(deb.gateReasons.size() >= 2);

    if (failures == 0) std::printf("compatroute: all checks passed\n");
    return failures ? 1 : 0;
}
