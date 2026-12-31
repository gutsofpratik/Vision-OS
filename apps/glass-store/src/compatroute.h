#pragma once
// Unified compatibility routing: ONE verdict model for every foreign
// installer the Store (and scripts/compat-check.sh, which mirrors this
// table) is asked about — exe/msi, apk, dmg/pkg/.app, flatpak,
// AppImage, deb/rpm, Arch .pkg.tar.*, native ELF, bare Mach-O.
//
// Why a pure header: the score used to be an opaque number picked in
// analyseFile() with a single blockers string, so the UI could not say
// WHY a file scored 35, which findings were hard blockers vs warnings,
// or which of several gates (missing file / low score / verdict-only
// policy / missing lane tool) disabled the Install button. Here every
// verdict carries:
//   score + band, scoreFactors (base + signed adjustments that sum to
//   the score, so the number is auditable, never invented per-file),
//   blockers[] with severity (blocker|warning|info) and a stable code,
//   alternative (the honest next-best lane, when one exists),
//   gateReasons[] (every reason routing is refused, in check order).
//
// Darling verdict (docs/COMPATIBILITY.md, COMPAT_PACKAGING.md §3):
// Darling is AUR-only, NOT in the ISO, and mainly runs CLI tools.
// Modern GUI/Metal apps, Xcode GUI, Final Cut and Logic do not run.
// So the macOS gate is CLI-ONLY and structural, not score-based:
//   .app bundle            -> GUI by definition: never routed.
//   .dmg / mac .pkg        -> container whose payload (GUI vs CLI)
//                             cannot be known without mounting /
//                             expanding it: verdict only, never routed.
//   bare Mach-O binary     -> the one experimental CLI route, and
//                             only when `darling` is actually present.
// Nothing here ever promises a GUI mac app will open.
#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace CompatRoute {

struct Blocker {
    QString severity; // blocker | warning | info
    QString code;     // stable machine code, e.g. kernel-anticheat
    QString text;     // user-facing explanation
};
struct Factor {
    QString label;
    int delta = 0; // base factor carries the starting score
};
struct Input {
    QString fileName;      // basename only
    bool exists = false;
    bool isDir = false;    // .app bundles are directories
    bool appBundleValid = false; // dir has Contents/Info.plist
    QByteArray head;       // first >=1024 bytes (PE header lives there)
    QByteArray trailer;    // last 512 bytes (DMG koly block), may be empty
    QString hostArch;      // x86_64 | aarch64 | ...
    bool androidInitialized = false;
    bool toolPresent = false; // lane tool found by caller (per format)
};
struct Verdict {
    QString lane;    // Linux | Windows | Android | macOS | Unknown
    QString format;  // exe, apk, dmg, appimage, ...
    QString band;    // Excellent | Good | Fair | Poor | Blocked
    int score = 0;
    QString verdict;
    QString route;   // human route, "—" when none
    QString tool;    // lane executable name, "" when built in / none
    bool routable = false; // policy: may Store route it at all?
    QList<Blocker> blockers;
    QList<Factor> factors;
    QString alternative;
    QString darlingClass; // gui | container | cli | "" (not macOS)
    QStringList gateReasons; // filled by applyGates()
    bool canRoute = false;
};

inline QString bandFor(int score) {
    if (score >= 85) return QStringLiteral("Excellent");
    if (score >= 65) return QStringLiteral("Good");
    if (score >= 40) return QStringLiteral("Fair");
    if (score >= 20) return QStringLiteral("Poor");
    return QStringLiteral("Blocked");
}

// Whole-token name match: "payload.apk" must not trip the banking
// heuristic via "pay", and "setup" inside another word is not an
// installer hint. Tokens split on non-alphanumerics.
inline QStringList nameTokens(const QString& lowerName) {
    QStringList out;
    QString cur;
    for (const QChar c : lowerName) {
        if (c.isLetterOrNumber()) cur += c;
        else if (!cur.isEmpty()) { out << cur; cur.clear(); }
    }
    if (!cur.isEmpty()) out << cur;
    return out;
}
inline bool hasToken(const QStringList& toks, const char* w) {
    return toks.contains(QLatin1String(w));
}
inline bool startsWith(const QByteArray& b, const char* magic, int n) {
    return b.size() >= n && b.left(n) == QByteArray(magic, n);
}
inline quint16 le16(const QByteArray& b, int off) {
    if (b.size() < off + 2) return 0;
    return quint16(quint8(b[off])) | quint16(quint8(b[off + 1])) << 8;
}
inline quint32 le32(const QByteArray& b, int off) {
    if (b.size() < off + 4) return 0;
    return quint32(quint8(b[off])) | quint32(quint8(b[off + 1])) << 8
        | quint32(quint8(b[off + 2])) << 16 | quint32(quint8(b[off + 3])) << 24;
}
inline quint32 be32(const QByteArray& b, int off) {
    if (b.size() < off + 4) return 0;
    return quint32(quint8(b[off])) << 24 | quint32(quint8(b[off + 1])) << 16
        | quint32(quint8(b[off + 2])) << 8 | quint32(quint8(b[off + 3]));
}

// ELF identity vs host (batch803). The old check knew only the
// x86_64/aarch64 pair, so a RISC-V, LoongArch, PPC64, s390, MIPS
// or 32-bit ARM binary scored as a native program on x86_64 and
// routed to direct launch, where exec can only fail -- and so did
// an ET_REL object file or ET_CORE dump of the right machine, and
// a bare 4-byte ELF magic with no header behind it. Judge the
// whole identity the header carries: class, data encoding (the
// e_type/e_machine fields are in that encoding, so a big-endian
// header must not be read little-endian), executable type, and
// machine against the host's runnable set (32-bit x86 on x86_64
// and 32-bit ARM on aarch64 included). Returns {text, code} for a
// refusal, {"", ""} only for an executable this host can exec.
inline QPair<QString, QString> elfArchBlocker(const QByteArray& head,
                                              const QString& host) {
    auto refuse = [](const char* c, const QString& text) {
        return qMakePair(text, QLatin1String(c));
    };
    if (head.size() < 20)
        return refuse("signature-mismatch",
                      QStringLiteral("The ELF header is truncated, so "
                                     "there is no program here to run."));
    const quint8 elfClass = quint8(head[4]); // 1=32-bit, 2=64-bit
    const quint8 encoding = quint8(head[5]); // 1=LE, 2=BE
    if ((elfClass != 1 && elfClass != 2)
            || (encoding != 1 && encoding != 2))
        return refuse("signature-mismatch",
                      QStringLiteral("The ELF header's class/encoding "
                                     "bytes are not valid, so this is "
                                     "not a runnable program."));
    auto u16 = [&head, encoding](int off) {
        const quint16 lo = quint8(head[off]);
        const quint16 hi = quint8(head[off + 1]);
        return encoding == 1 ? quint16(lo | hi << 8)
                             : quint16(hi | lo << 8);
    };
    const quint16 type = u16(16);    // e_type
    const quint16 machine = u16(18); // e_machine
    if (type != 2 && type != 3) // ET_EXEC / ET_DYN (PIE) only
        return refuse("not-executable",
                      QStringLiteral("This ELF is %1, not an executable "
                                     "program — there is nothing to launch.")
                          .arg(type == 1 ? QStringLiteral("a relocatable object file")
                               : type == 4 ? QStringLiteral("a core dump")
                                           : QStringLiteral("not an executable type")));
    struct Machine { quint16 id; const char* name; };
    static const Machine kMachines[] = {
        {3, "32-bit x86"}, {62, "x86_64"}, {40, "32-bit ARM"},
        {183, "ARM64 (aarch64)"}, {243, "RISC-V"}, {258, "LoongArch"},
        {20, "PowerPC"}, {21, "PowerPC64"}, {22, "s390"},
        {8, "MIPS"}, {94, "Xtensa"}, {195, "ARCv2"}, {252, "C-SKY"},
    };
    const char* machineName = nullptr;
    for (const Machine& m : kMachines)
        if (m.id == machine) machineName = m.name;
    // Machines each host can exec natively (little-endian hosts:
    // a big-endian encoding of one of these is a different,
    // non-runnable variant, never a spelling of the same binary).
    const bool runnable =
        (host == QLatin1String("x86_64") && (machine == 62 || machine == 3))
        || (host == QLatin1String("aarch64") && (machine == 183 || machine == 40))
        || (host == QLatin1String("riscv64") && machine == 243)
        || (host == QLatin1String("loongarch64") && machine == 258)
        || (host == QLatin1String("i386") && machine == 3)
        || (host == QLatin1String("i686") && machine == 3);
    if (runnable && encoding == 1) return {};
    if (runnable)
        return refuse("wrong-arch",
                      QStringLiteral("Built for big-endian %1; this machine "
                                     "is %2 — it cannot run here.")
                          .arg(QLatin1String(machineName), host));
    if (machineName)
        return refuse("wrong-arch",
                      QStringLiteral("Built for %1; this machine is %2 — "
                                     "it cannot run here.")
                          .arg(QLatin1String(machineName), host));
    return refuse("wrong-arch",
                  QStringLiteral("Built for an unsupported CPU "
                                 "(e_machine=%1); this machine is %2 — "
                                 "it cannot run here.")
                      .arg(machine).arg(host));
}
// PE machine type via e_lfanew. 0x8664=x64, 0x14c=x86, 0xaa64=ARM64.
inline quint16 peMachine(const QByteArray& head) {
    const quint32 off = le32(head, 0x3c);
    if (off == 0 || off > 4096 || head.size() < int(off) + 6) return 0;
    if (!startsWith(head.mid(int(off), 4), "PE\0\0", 4)) return 0;
    return le16(head, int(off) + 4);
}
inline bool isMachO(const QByteArray& head) {
    // 64/32-bit Mach-O, both byte orders.
    if (startsWith(head, "\xcf\xfa\xed\xfe", 4) || startsWith(head, "\xfe\xed\xfa\xcf", 4)
        || startsWith(head, "\xce\xfa\xed\xfe", 4) || startsWith(head, "\xfe\xed\xfa\xce", 4))
        return true;
    // Fat/universal: CAFEBABE + small nfat_arch. A Java .class shares
    // the magic but its version fields make nfat_arch enormous.
    if (startsWith(head, "\xca\xfe\xba\xbe", 4)) {
        const quint32 n = be32(head, 4);
        return n >= 1 && n <= 20;
    }
    return false;
}

// Security batch816: a .flatpakref is untrusted input that
// names BOTH the app and the remote it installs from.
// `flatpak install --noninteractive <ref>` adds that remote
// (future updates come from it) and never shows the app's
// sandbox permissions, so the verdict must parse Name/Url
// out of the file itself: a ref with no usable Name/Url, a
// path-like Name, embedded credentials, or a plain-http
// remote (localhost excepted, same rule as addRemote) is
// refused, and a valid ref's verdict names the real app +
// remote instead of rating the file name 95/Excellent.
inline QString flatpakRefValue(const QByteArray& head, const char* key) {
    const QString text = QString::fromUtf8(head);
    const QString prefix = QLatin1String(key) + QLatin1Char('=');
    for (const QString& raw : text.split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(prefix))
            return line.mid(prefix.size()).trimmed();
    }
    return QString();
}
inline bool validFlatpakRefName(const QString& name) {
    if (name.size() < 3 || name.size() > 255
        || !name.contains(QLatin1Char('.'))
        || name.startsWith(QLatin1Char('.'))
        || name.endsWith(QLatin1Char('.')))
        return false;
    for (const QChar c : name)
        if (!c.isLetterOrNumber() && c != QLatin1Char('.')
            && c != QLatin1Char('_') && c != QLatin1Char('-'))
            return false;
    return true;
}
inline bool validFlatpakRefUrl(const QString& url) {
    const bool https = url.startsWith(QStringLiteral("https://"));
    const bool localHttp = url.startsWith(QStringLiteral("http://localhost"))
        && (url.size() == 16 || url.at(16) == QLatin1Char('/')
            || url.at(16) == QLatin1Char(':'));
    if (!https && !localHttp) return false;
    const QString authority = url.mid(url.indexOf(QStringLiteral("://")) + 3)
                                  .split(QLatin1Char('/')).first();
    if (authority.isEmpty() || authority.contains(QLatin1Char('@')))
        return false;
    for (const QChar c : url)
        if (c.isSpace() || c.category() == QChar::Other_Control
            || c == QLatin1Char('"') || c == QLatin1Char('<')
            || c == QLatin1Char('>'))
            return false;
    return true;
}

inline Verdict analyse(const Input& in) {
    Verdict v;
    const QString name = in.fileName.toLower();
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    const QString ext = dot > 0 ? name.mid(dot + 1) : QString();
    const QStringList toks = nameTokens(name);
    auto base = [&](const QString& lane, const QString& format, int score,
                    const QString& why) {
        v.lane = lane; v.format = format; v.score = score;
        v.factors.append({why, score});
    };
    auto adjust = [&](int delta, const QString& why) {
        v.score += delta; v.factors.append({why, delta});
    };
    auto block = [&](const QString& sev, const QString& code, const QString& text) {
        v.blockers.append({sev, code, text});
    };
    auto misnamed = [&](const QString& lane, const QString& format,
                        const QString& what) {
        base(lane, format, 5, QStringLiteral("Extension only — contents unverified"));
        v.routable = false; v.route = QStringLiteral("—");
        v.verdict = QStringLiteral("Blocked: not %1 (signature mismatch)").arg(what);
        block(QStringLiteral("blocker"), QStringLiteral("signature-mismatch"),
              QStringLiteral("The name says .%1 but the contents are not %2. "
                             "Renaming a file does not convert it; get the real %2 from its publisher.")
                  .arg(ext, what));
        v.alternative = QStringLiteral("Re-download the genuine file, or find the app in Discover (Arch/Flatpak).");
    };

    if (!in.exists) {
        base(QStringLiteral("Unknown"), ext, 0, QStringLiteral("File not found"));
        v.verdict = QStringLiteral("File not found — nothing to check");
        v.route = QStringLiteral("—");
        block(QStringLiteral("blocker"), QStringLiteral("not-found"),
              QStringLiteral("No file at that path, so no lane was chosen and no score was earned."));
        v.band = bandFor(v.score);
        return v;
    }

    if (name.contains(QStringLiteral(".pkg.tar.")) || name.endsWith(QStringLiteral(".pkg.tar"))) {
        base(QStringLiteral("Linux"), QStringLiteral("pkg.tar"), 90,
             QStringLiteral("Native Arch package format"));
        v.tool = QStringLiteral("pacman"); v.routable = true;
        v.verdict = QStringLiteral("Arch package — install with pacman -U (admin authorisation)");
        v.route = QStringLiteral("pkexec pacman -U <file>");
        block(QStringLiteral("warning"), QStringLiteral("trust-source"),
              QStringLiteral("Only install packages you built or trust; pacman does not verify a local file's origin, and dependencies must resolve from your repos."));
        v.alternative = QStringLiteral("Prefer the same app from the Arch repos or Flatpak when it exists there.");
    } else if (ext == QLatin1String("flatpakref") || ext == QLatin1String("flatpak")) {
        const bool isRef = ext == QLatin1String("flatpakref");
        const QString refName = isRef
            ? flatpakRefValue(in.head, "Name") : QString();
        const QString refUrl = isRef
            ? flatpakRefValue(in.head, "Url") : QString();
        if (isRef && !in.head.contains("[Flatpak Ref]")) {
            misnamed(QStringLiteral("Linux"), ext, QStringLiteral("a Flatpak reference"));
        } else if (isRef && (!validFlatpakRefName(refName)
                             || !validFlatpakRefUrl(refUrl))) {
            // batch816: header alone proves nothing -- without a
            // plain app id and an https remote there is nothing
            // verifiable to install, whatever the file is named.
            base(QStringLiteral("Linux"), ext, 5,
                 QStringLiteral("Extension only — contents unverified"));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Blocked: not a usable Flatpak reference");
            block(QStringLiteral("blocker"), QStringLiteral("flatpakref-invalid"),
                  QStringLiteral("A .flatpakref must name a plain app id (Name=) and an https remote (Url=, http only for localhost) with no embedded credentials. This file does not, so nothing is installed from it."));
            v.alternative = QStringLiteral("Get the reference from the app's publisher, or add a source you trust and install from Discover.");
        } else if (isRef) {
            base(QStringLiteral("Linux"), ext, 70,
                 QStringLiteral("Flatpak reference (app + remote named in the file)"));
            v.tool = QStringLiteral("flatpak"); v.routable = true;
            v.verdict = QStringLiteral("Install %1 from %2 via Flatpak")
                            .arg(refName, refUrl);
            v.route = QStringLiteral("flatpak install --user <file>");
            block(QStringLiteral("warning"), QStringLiteral("flatpakref-remote"),
                  QStringLiteral("This reference file names app %1 and remote %2. Installing adds that remote, so future updates for this app come from it, and the app's sandbox permissions are whatever that remote's build declares — they are not shown here. Only install if you trust that remote, not just the file name.")
                      .arg(refName, refUrl));
        } else {
            base(QStringLiteral("Linux"), ext, 90,
                 QStringLiteral("Flatpak bundle (offline install)"));
            v.tool = QStringLiteral("flatpak"); v.routable = true;
            v.verdict = QStringLiteral("Install via Flatpak");
            v.route = QStringLiteral("flatpak install --user <file>");
            block(QStringLiteral("warning"), QStringLiteral("sandbox-permissions"),
                  QStringLiteral("The app's sandbox permissions are declared inside the bundle and are not shown here; only install bundles from a publisher you trust."));
        }
    } else if (ext == QLatin1String("appimage")) {
        if (!startsWith(in.head, "\x7f" "ELF", 4)) {
            misnamed(QStringLiteral("Linux"), ext, QStringLiteral("an AppImage"));
        } else if (const auto [arch, elfCode] = elfArchBlocker(in.head, in.hostArch); !arch.isEmpty()) {
            base(QStringLiteral("Linux"), ext, 85, QStringLiteral("AppImage (single-file Linux app)"));
            adjust(-80, QStringLiteral("Not runnable on this machine"));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Blocked: AppImage cannot run on this machine");
            block(QStringLiteral("blocker"), elfCode, arch);
            v.alternative = QStringLiteral("Download the %1 build, or the Flatpak/Arch version.").arg(in.hostArch);
        } else {
            base(QStringLiteral("Linux"), ext, 85, QStringLiteral("AppImage (single-file Linux app)"));
            v.tool = QStringLiteral("fusermount3"); v.routable = true;
            // Type-2 AppImages carry AI\x02 at offset 8; a plain ELF
            // renamed .AppImage may still run but is not verified.
            if (!(in.head.size() >= 11 && in.head.mid(8, 2) == QByteArray("AI", 2))) {
                adjust(-20, QStringLiteral("No AppImage type marker — may be a renamed ELF"));
                block(QStringLiteral("warning"), QStringLiteral("no-appimage-marker"),
                      QStringLiteral("No AppImage marker in the header; this may be a plain ELF binary with an .AppImage name."));
            }
            v.verdict = QStringLiteral("Run as AppImage (FUSE; permissions are whatever the app asks for)");
            v.route = QStringLiteral("AppImage launcher (FUSE)");
            block(QStringLiteral("warning"), QStringLiteral("fuse-and-updates"),
                  QStringLiteral("Needs FUSE to mount; no sandbox and no auto-update unless the app ships its own."));
            v.alternative = QStringLiteral("A Flatpak of the same app adds sandboxing and updates.");
        }
    } else if (ext == QLatin1String("deb") || ext == QLatin1String("rpm")) {
        const bool magicOk = ext == QLatin1String("deb")
            ? startsWith(in.head, "!<arch>\n", 8)
            : startsWith(in.head, "\xed\xab\xee\xdb", 4);
        if (!magicOk) {
            misnamed(QStringLiteral("Linux"), ext,
                     ext == QLatin1String("deb") ? QStringLiteral("a Debian package")
                                                  : QStringLiteral("an RPM package"));
        } else {
            base(QStringLiteral("Linux"), ext, 35,
                 QStringLiteral("%1 package on an Arch base").arg(ext.toUpper()));
            v.routable = false; // verdict-only policy, never auto-converted
            v.verdict = QStringLiteral("Verdict only — not auto-installed on Arch");
            v.route = QStringLiteral("Dependency check before any install");
            block(QStringLiteral("blocker"), QStringLiteral("foreign-distro-package"),
                  QStringLiteral("Vision is Arch-based: %1 dependencies, maintainer scripts and library versions target %2 and may not resolve here. Converting the archive does not convert its dependencies.")
                      .arg(ext, ext == QLatin1String("deb") ? QStringLiteral("Debian/Ubuntu")
                                                            : QStringLiteral("Fedora/RHEL")));
            v.alternative = QStringLiteral("Use the Arch repo, AUR (labelled unsupported) or Flatpak build of this app; if none exists, an AppImage is the portable fallback.");
        }
    } else if (ext == QLatin1String("exe") || ext == QLatin1String("msi")) {
        // A real .msi is an OLE compound file, NOT an MZ binary — the
        // old MZ-only check blocked every genuine .msi.
        const bool magicOk = ext == QLatin1String("msi")
            ? startsWith(in.head, "\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1", 8)
            : startsWith(in.head, "MZ", 2);
        if (!magicOk) {
            misnamed(QStringLiteral("Windows"), ext, QStringLiteral("a Windows installer"));
        } else if (hasToken(toks, "valorant") || hasToken(toks, "vanguard")
                   || hasToken(toks, "easyanticheat") || hasToken(toks, "battleye")
                   || hasToken(toks, "faceit")
                   || (hasToken(toks, "kernel") && hasToken(toks, "driver"))) {
            base(QStringLiteral("Windows"), ext, 70, QStringLiteral("Windows binary via Wine/Proton"));
            adjust(-65, QStringLiteral("Kernel-level anti-cheat/driver"));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Blocked: kernel-level anti-cheat");
            block(QStringLiteral("blocker"), QStringLiteral("kernel-anticheat"),
                  QStringLiteral("Kernel anti-cheat and kernel drivers cannot run under Wine/Proton — the game will refuse to start. No workaround is promised."));
            v.alternative = QStringLiteral("Play a native Linux/Proton-supported title, or dual-boot Windows for this game.");
        } else if (ext == QLatin1String("exe") && peMachine(in.head) == 0xaa64
                   && in.hostArch != QLatin1String("aarch64")) {
            base(QStringLiteral("Windows"), ext, 70, QStringLiteral("Windows binary via Wine/Proton"));
            adjust(-65, QStringLiteral("ARM64 Windows binary on %1").arg(in.hostArch));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Blocked: ARM64 Windows binary");
            block(QStringLiteral("blocker"), QStringLiteral("wrong-arch"),
                  QStringLiteral("This .exe is built for Windows on ARM64; Wine translates Windows APIs, not CPU instructions, so it cannot run on %1.").arg(in.hostArch));
            v.alternative = QStringLiteral("Download the x64 Windows build, or a native Linux version.");
        } else {
            const bool installer = ext == QLatin1String("msi") || hasToken(toks, "setup")
                || hasToken(toks, "installer") || hasToken(toks, "install");
            base(QStringLiteral("Windows"), ext, installer ? 65 : 70,
                 installer ? QStringLiteral("Windows installer via Wine prefix")
                           : QStringLiteral("Windows binary via Wine/Proton"));
            v.tool = QStringLiteral("wine"); v.routable = true;
            v.verdict = installer ? QStringLiteral("Installer via Wine prefix (test first)")
                                  : QStringLiteral("Run via Wine/Proton prefix");
            v.route = QStringLiteral("Wine/Proton per-app prefix + DXVK/VKD3D");
            block(QStringLiteral("warning"), QStringLiteral("wine-limits"),
                  QStringLiteral("Drivers, kernel services and some DRM will not work; some Adobe/Office features are incomplete. Each app gets its own prefix and GPU choice."));
            v.alternative = QStringLiteral("Check Discover first — a native Linux or Flatpak build avoids the Wine lane entirely.");
        }
    } else if (ext == QLatin1String("apk") || ext == QLatin1String("xapk")
               || ext == QLatin1String("apks") || ext == QLatin1String("apkm")) {
        if (ext != QLatin1String("apk")) {
            base(QStringLiteral("Android"), ext, 15, QStringLiteral("Split-APK bundle"));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Blocked: split-APK bundle, not a single .apk");
            block(QStringLiteral("blocker"), QStringLiteral("split-apk"),
                  QStringLiteral(".%1 bundles contain split APKs that Waydroid's single-file install cannot apply; installing only the base split usually crashes.").arg(ext));
            v.alternative = QStringLiteral("Get the single universal .apk from the publisher, or install from an app store inside Waydroid.");
        } else if (!startsWith(in.head, "PK\x03\x04", 4)
                   && !startsWith(in.head, "PK\x05\x06", 4)) {
            misnamed(QStringLiteral("Android"), ext, QStringLiteral("an Android package"));
        } else if (hasToken(toks, "bank") || hasToken(toks, "banking")
                   || hasToken(toks, "wallet") || hasToken(toks, "pay")
                   || hasToken(toks, "payment") || hasToken(toks, "payments")) {
            base(QStringLiteral("Android"), ext, 70, QStringLiteral("Android app via Waydroid"));
            adjust(-55, QStringLiteral("Likely Play Integrity / banking checks"));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Likely blocked: Play Integrity / banking checks");
            block(QStringLiteral("blocker"), QStringLiteral("play-integrity"),
                  QStringLiteral("Banking and payment apps usually refuse uncertified environments like Waydroid (Play Integrity), even when the install itself succeeds."));
            v.alternative = QStringLiteral("Use the bank's website, or keep this app on a certified Android phone.");
        } else {
            base(QStringLiteral("Android"), ext, 70, QStringLiteral("Android app via Waydroid"));
            v.tool = QStringLiteral("waydroid"); v.routable = true;
            v.verdict = QStringLiteral("Install in Waydroid");
            v.route = QStringLiteral("Waydroid container: waydroid app install <file>");
            block(QStringLiteral("warning"), QStringLiteral("waydroid-limits"),
                  QStringLiteral("ARM-native games may not run and NVIDIA GPU acceleration is not promised; the iGPU path is preferred. Waydroid must be initialised once (binder + system image)."));
        }
    } else if (ext == QLatin1String("app") || ext == QLatin1String("dmg")
               || ext == QLatin1String("pkg")) {
        // Darling CLI-only gate: see header comment. GUI and container
        // payloads are NEVER routed, whatever the score says.
        v.lane = QStringLiteral("macOS"); v.format = ext; v.tool = QStringLiteral("darling");
        v.routable = false; v.route = QStringLiteral("—");
        if (ext == QLatin1String("app")) {
            v.darlingClass = QStringLiteral("gui");
            base(QStringLiteral("macOS"), ext, 15, QStringLiteral("macOS GUI app bundle"));
            if (!in.isDir || !in.appBundleValid) {
                adjust(-10, QStringLiteral("Not a valid .app bundle (no Contents/Info.plist)"));
                block(QStringLiteral("blocker"), QStringLiteral("invalid-app-bundle"),
                      QStringLiteral("This is not a complete .app bundle (a bundle is a folder containing Contents/Info.plist), so there is nothing Darling could even attempt."));
            }
            v.verdict = QStringLiteral("Blocked: macOS GUI app — Darling is CLI-only here");
            block(QStringLiteral("blocker"), QStringLiteral("darling-gui"),
                  QStringLiteral("Darling mainly runs macOS command-line tools. Modern GUI apps (Cocoa/Metal, Xcode GUI, Final Cut, Logic) do not run, so Vision refuses instead of opening it broken. Darling is also not shipped in the ISO (AUR-only, experimental)."));
            v.alternative = QStringLiteral("Use the Linux/Flatpak/web version of this app; a bare Mach-O command-line tool is the only macOS payload this lane attempts.");
        } else if (ext == QLatin1String("dmg")) {
            v.darlingClass = QStringLiteral("container");
            base(QStringLiteral("macOS"), ext, 15, QStringLiteral("macOS disk image (payload unknown)"));
            if (!in.trailer.isEmpty() && !in.trailer.startsWith("koly")) {
                adjust(-10, QStringLiteral("No DMG koly trailer — may be misnamed"));
                block(QStringLiteral("warning"), QStringLiteral("signature-mismatch"),
                      QStringLiteral("No DMG trailer block found; this may not be a real disk image."));
            }
            v.verdict = QStringLiteral("Verdict only: .dmg payload is not inspected or routed");
            block(QStringLiteral("blocker"), QStringLiteral("darling-container"),
                  QStringLiteral("A .dmg is a container — usually holding a GUI .app, which Darling cannot run. Vision does not mount it or guess the payload, so nothing is routed from a .dmg."));
            v.alternative = QStringLiteral("If the image contains a command-line tool, extract that single Mach-O binary and check it here; GUI apps need a Linux/Flatpak/web version.");
        } else { // mac .pkg (Arch .pkg.tar.* handled above)
            v.darlingClass = QStringLiteral("container");
            const bool xar = startsWith(in.head, "xar!", 4);
            base(QStringLiteral("macOS"), ext, 15, QStringLiteral("macOS installer package (payload unknown)"));
            if (!xar) {
                adjust(-10, QStringLiteral("No xar signature — may be misnamed"));
                block(QStringLiteral("warning"), QStringLiteral("signature-mismatch"),
                      QStringLiteral("A macOS .pkg is a xar archive; this file has no xar signature and may be misnamed."));
            }
            v.verdict = QStringLiteral("Verdict only: macOS .pkg is not expanded or routed");
            block(QStringLiteral("blocker"), QStringLiteral("darling-container"),
                  QStringLiteral("A macOS .pkg installer typically installs a GUI app and runs installer scripts; Darling cannot run either reliably. Vision does not expand it or fake an install."));
            v.alternative = QStringLiteral("Use the Linux/Flatpak/web version; only a bare Mach-O command-line tool is attempted in the Darling lane.");
        }
    } else if (isMachO(in.head)) {
        // The one Darling route: a bare command-line Mach-O binary.
        v.darlingClass = QStringLiteral("cli");
        base(QStringLiteral("macOS"), QStringLiteral("macho"), 45,
             QStringLiteral("Bare Mach-O binary — Darling CLI lane (experimental)"));
        v.tool = QStringLiteral("darling"); v.routable = true;
        v.verdict = QStringLiteral("Experimental: try as a Darling command-line tool");
        v.route = QStringLiteral("darling shell <file> (experimental, CLI only)");
        block(QStringLiteral("warning"), QStringLiteral("darling-experimental"),
              QStringLiteral("Darling is experimental, AUR-only and not in the ISO. Simple CLI tools may run; anything needing Cocoa/Metal/GUI frameworks will not, and failure is reported, not hidden."));
        v.alternative = QStringLiteral("A native Linux build of the same tool will always beat this lane.");
    } else if (startsWith(in.head, "\x7f" "ELF", 4)) {
        if (const auto [arch, elfCode] = elfArchBlocker(in.head, in.hostArch); !arch.isEmpty()) {
            base(QStringLiteral("Linux"), QStringLiteral("elf"), 80,
                 QStringLiteral("Native Linux ELF binary"));
            adjust(-75, QStringLiteral("Not runnable on this machine"));
            v.routable = false; v.route = QStringLiteral("—");
            v.verdict = QStringLiteral("Blocked: ELF cannot run on this machine");
            block(QStringLiteral("blocker"), elfCode, arch);
            v.alternative = QStringLiteral("Download the %1 build, or the Flatpak/Arch version.").arg(in.hostArch);
        } else {
            base(QStringLiteral("Linux"), QStringLiteral("elf"), 80,
                 QStringLiteral("Native Linux ELF binary"));
            v.routable = true;
            v.verdict = QStringLiteral("Run as a native Linux program");
            v.route = QStringLiteral("Direct launch (no lane needed)");
            block(QStringLiteral("warning"), QStringLiteral("elf-deps"),
                  QStringLiteral("Library dependencies may still be missing; a packaged Arch/Flatpak version resolves them for you."));
        }
    } else {
        base(QStringLiteral("Unknown"), ext, 0, QStringLiteral("Unrecognised file type"));
        v.routable = false; v.route = QStringLiteral("—");
        v.verdict = QStringLiteral("No lane for this file type");
        block(QStringLiteral("blocker"), QStringLiteral("unknown-format"),
              QStringLiteral("Supported: Arch .pkg.tar.*, Flatpak, AppImage, .deb/.rpm (verdict only), .exe/.msi, .apk, macOS .app/.dmg/.pkg (Darling CLI-only verdict), bare Mach-O CLI tools, native ELF."));
        v.alternative = QStringLiteral("Search Discover for a Linux build of this app.");
    }

    v.score = qBound(0, v.score, 100);
    v.band = bandFor(v.score);
    return v;
}

// Every reason routing is refused, in the order a user should fix
// them. canRoute is true only when the list is empty. This is the
// single gate Store's button state and routeFile() both consult, so
// the UI can never enable a route the backend would refuse (or hide
// why it is disabled).
inline void applyGates(Verdict& v, const Input& in) {
    v.gateReasons.clear();
    if (!in.exists)
        v.gateReasons << QStringLiteral("File not found.");
    if (!v.routable)
        v.gateReasons << QStringLiteral("Verdict only — this format is never auto-routed (%1).").arg(v.verdict);
    if (v.score < 40)
        v.gateReasons << QStringLiteral("Compatibility score %1/100 is below the 40 routing floor.").arg(v.score);
    if (!v.tool.isEmpty() && !in.toolPresent)
        v.gateReasons << QStringLiteral("Lane tool '%1' is not installed in this build — verdict only, nothing faked.").arg(v.tool);
    if (v.lane == QLatin1String("Android") && v.routable
            && in.toolPresent && !in.androidInitialized)
        v.gateReasons << QStringLiteral("Waydroid setup requires Android system and vendor images. Run sudo waydroid init on a Binder-capable host, then waydroid session start.");
    v.canRoute = v.gateReasons.isEmpty();
}

inline QString blockersText(const Verdict& v) {
    QStringList parts;
    for (const Blocker& b : v.blockers) parts << b.text;
    return parts.join(QLatin1Char(' '));
}
inline QString factorsText(const Verdict& v) {
    QStringList parts;
    for (int i = 0; i < v.factors.size(); ++i) {
        const Factor& f = v.factors[i];
        parts << (i == 0 ? QStringLiteral("%1 (%2)").arg(f.label).arg(f.delta)
                         : QStringLiteral("%1 (%2%3)").arg(f.label)
                               .arg(f.delta >= 0 ? QStringLiteral("+") : QString())
                               .arg(f.delta));
    }
    return parts.join(QStringLiteral(" · "));
}

} // namespace CompatRoute
