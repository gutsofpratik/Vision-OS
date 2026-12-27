#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QFileSystemWatcher>
#include <QObject>
#include <QProcess>
#include <QtQml/qqmlregistration.h>
#include <QSettings>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QVariant>
#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QImageReader>
#include <QUrl>
#include <QMap>
#include <cmath>
#ifdef __linux__
#include <pwd.h>
#include <unistd.h>
#endif
#include "glasswallpaper.h"
#include "trustedtool.h"
#include "compatguard.h"
// Tiny QSettings bridge for QML (widget layout etc.). Qt.labs.settings is
// not present in every Qt install we compile against, so persistence goes
// through C++ QSettings like the rest of the shell. Org/app names are set
// in main.cpp, so shell-local values land in
// ~/.config/GlassOS/glass-shell.conf.
//
// Personalisation (wallpaper, appearance, dock/menu/widgets choices)
// does NOT live there: it lives in the shared store
// ~/.config/GlassOS/glass-ui.conf (common/glasswallpaper.h) that
// Settings writes. sharedGet/sharedSet below are that store, and
// sharedPrefsChanged fires when another process (Settings) rewrites it,
// so the desktop/lock/dock/menu re-read live without a restart.
class ShellPrefs : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShellPrefs)
    QML_SINGLETON
public:
    explicit ShellPrefs(QObject* parent = nullptr) : QObject(parent) {
        // Rect/marker files are live-session state, not prefs:
        // a previous shell (crash, restart, resolution change)
        // leaves pill rects and identity markers behind, and the
        // effect would bend/mask the first frame of this session
        // with them until each surface first publishes. The
        // shell is their only writer, so clear them once per
        // process before any surface can publish.
        static bool staleCleared = false;
        if (!staleCleared) {
            staleCleared = true;
            QDir dir(QStandardPaths::writableLocation(
                         QStandardPaths::ConfigLocation)
                     + QStringLiteral("/GlassOS"));
            for (const QString& f : dir.entryList(
                     {QStringLiteral("glass-rects-*.json"),
                      QStringLiteral("glass-active-overlay.txt"),
                      QStringLiteral("glass-active-centre.txt")},
                     QDir::Files))
                QFile::remove(dir.filePath(f));
            m_markerKnown = true;       // cleared: known-empty
            m_centreMarkerKnown = true;
        }
        const QString& path = sharedPath();
        // Watch the directory too: QSettings may replace the file
        // (temp + rename), which drops a file-only watch, and the file
        // may not exist until Settings first writes it.
        m_watcher.addPath(QFileInfo(path).absolutePath());
        if (QFileInfo::exists(path)) m_watcher.addPath(path);
        m_sharedStamp = fileStamp(path);
        auto poke = [this, path]() {
            if (QFileInfo::exists(path)
                && !m_watcher.files().contains(path))
                m_watcher.addPath(path);
            // The directory watch fires for EVERY file in
            // ~/.config/GlassOS -- including our own
            // glass-rects-*.json / glass-active-overlay.txt writes
            // on every overlay open/close. Ungated, each of those
            // re-ran applyShared + nine surfaces' refreshPrefs
            // (dozens of fresh QSettings parses + a full wallpaper
            // decode). Only a real glass-ui.conf change is a
            // prefs change; duplicate watcher events for one write
            // collapse the same way.
            const FileStamp stamp = fileStamp(path);
            if (stamp == m_sharedStamp) return;
            m_sharedStamp = stamp;
            emit sharedPrefsChanged();
        };
        connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, poke);
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
                this, poke);
    }
    // size/mtime/metadata-change fingerprint as plain integers:
    // the QString form (three number conversions + concats) was
    // rebuilt on every sharedGet/getString -- dozens per
    // applyShared -- just to compare against the last one.
    struct FileStamp {
        qint64 size = -1, mtime = -1, ctime = -1;
        bool operator==(const FileStamp&) const = default;
    };
    static FileStamp fileStamp(const QString& path) {
        const QFileInfo fi(path);
        if (!fi.exists()) return {};
        return {fi.size(), fi.lastModified().toMSecsSinceEpoch(),
                fi.metadataChangeTime().toMSecsSinceEpoch()};
    }
    // Shared-store path is process-constant; resolving it
    // allocated on every sharedGet.
    static const QString& sharedPath() {
        static const QString path =
            GlassWallpaper::sharedConfigPath();
        return path;
    }
    // F9 (batch994): qa/* prefs act only with GLASS_QA=1 in
    // the shell environment; normal sessions ignore them.
    Q_INVOKABLE bool qaEnabled() const {
        return qgetenv("GLASS_QA") == "1";
    }
    Q_INVOKABLE QString getString(const QString& key, const QString& fallback) const {
        // One cached QSettings, re-synced only when the file stamp
        // moves: a fresh QSettings per call re-parses the whole
        // store, and refreshPrefs paths call this in bunches.
        if (!m_localSettings) {
            m_localSettings = new QSettings();
            m_localFile = m_localSettings->fileName();
        }
        const FileStamp stamp = fileStamp(m_localFile);
        if (!(stamp == m_localStamp)) {
            m_localSettings->sync();
            m_localStamp = stamp;
        }
        return m_localSettings->value(key, fallback).toString();
    }
    Q_INVOKABLE void setString(const QString& key, const QString& value) {
        if (!m_localSettings) {
            m_localSettings = new QSettings();
            m_localFile = m_localSettings->fileName();
        }
        m_localSettings->setValue(key, value);
        m_localSettings->sync();
        m_localStamp = fileStamp(m_localFile);
    }
    // KWin glass effect heartbeat: the effect refreshes
    // glass-effect-dock-active.txt (throttled) only while it
    // actually renders the Dock composite. Dock.qml stands
    // its in-scene Canvas backdrop down while this is fresh,
    // so blur/refraction render exactly once -- compositor
    // when it paints (app windows behind the Dock included),
    // in-scene wallpaper copy when it does not (software
    // backend / effect not landing, Dec 18 VM state).
    // Lane H Dec 22 (gen647 VM: panels never mapped, shell
    // RSS 142->584 MB, CPU 50-95%, Search black+restart):
    // the in-scene Canvas backdrop is the cost centre on
    // software/VM graphics. Every GlassBackdrop instance
    // loadImage()s the full wallpaper into 3 canvases +
    // a probe (CC ~15 instances, prewarmed hidden), then
    // paints 26 filtered drawImage taps in software on
    // open -- under TCG/vmwgfx/llvmpipe that starves the
    // GUI thread past the heartbeat watchdog, so the
    // panel surface never gets to map. On such drivers
    // the backdrop stands down entirely: panels map
    // instantly on the low-alpha Clear veil (transparency
    // already passes veil-only) and the KWin effect, when
    // it can paint, still adds real cross-window blur.
    // Real GPUs (i915/amdgpu/nouveau/nvidia) keep Canvas.
    // GLASS_CANVAS_BACKDROP=0/1 forces either way only
    // under the test harness (security batch581: leaked
    // session env must not lift the software-GL safety
    // floor and re-arm the Canvas paint storm).
    Q_INVOKABLE bool softwareGlass() const {
        static const bool v = [] {
            const QByteArray force =
                qgetenv("GLASS_SHELL_TEST_HARNESS") == "1"
                    ? qgetenv("GLASS_CANVAS_BACKDROP")
                    : QByteArray();
            if (force == "0") return true;
            if (force == "1") return false;
            if (qgetenv("QT_QUICK_BACKEND") == "software"
                    || qgetenv("LIBGL_ALWAYS_SOFTWARE") == "1")
                return true;
            static const QStringList vmDrivers{
                QStringLiteral("vmwgfx"),
                QStringLiteral("bochs-drm"),
                QStringLiteral("virtio-pci"),
                QStringLiteral("simpledrm"),
                QStringLiteral("vboxvideo"),
                QStringLiteral("qxl"),
                QStringLiteral("cirrus")};
            const QDir drm(QStringLiteral("/sys/class/drm"));
            for (const QString& card : drm.entryList(
                     {QStringLiteral("card[0-9]*")},
                     QDir::Dirs | QDir::NoDotAndDotDot)) {
                if (card.contains(QLatin1Char('-'))) continue;
                const QString drv = QFileInfo(
                    drm.filePath(card
                        + QStringLiteral("/device/driver")))
                    .symLinkTarget();
                if (vmDrivers.contains(
                        QFileInfo(drv).fileName()))
                    return true;
            }
            return false;
        }();
        return v;
    }
    Q_INVOKABLE bool glassEffectDockActive() const {
        return glassEffectActive(QStringLiteral("dock"));
    }
    // Per-surface heartbeat (batch4 Dec 20): every shell glass
    // surface now carries the in-scene GlassBackdrop blur+
    // refraction layer; the KWin effect refreshes
    // glass-effect-<stem>-active.txt only while it actually
    // composites that surface, and QML stands its Canvas
    // layer down while fresh -- one blur, never double, and
    // the compositor path (app windows behind included) wins
    // whenever it truly paints. Stem is sanitised like
    // publishGlassRects so a QML typo cannot path-traverse.
    Q_INVOKABLE bool glassEffectActive(const QString& surface) const {
        QString name;
        for (QChar c : surface)
            if (c.isLetterOrNumber() || c == QLatin1Char('-'))
                name += c;
        if (name.isEmpty()) return false;
        const QString dir = QStandardPaths::writableLocation(
            QStandardPaths::ConfigLocation)
            + QStringLiteral("/GlassOS");
        const QFileInfo info(dir + QStringLiteral("/glass-effect-")
                             + name + QStringLiteral("-active.txt"));
        // Lane A Dec 22: was 15000 -- effect bails (coverage/
        // rects/transform) after a success left Canvas stood
        // down up to 15 s painting NOTHING (veil-only slab,
        // "transparency not working" in VM). Effect now writes
        // heartbeat at 1 s cadence; 2.5 s freshness means a
        // bailing effect hands back to Canvas within ~2.5 s.
        return info.exists()
            && info.lastModified().msecsTo(
                   QDateTime::currentDateTime()) < 2500;
    }
    // Per-pill refraction rects for the KWin glass effect: CC/Search
    // publish their pill/card rects (window-local logical px
    // [x,y,w,h,radius]) so displacement bends at each pill edge,
    // not the whole overlay window. Atomic replace; effect caches
    // by mtime. Surface name is sanitised to a filename.
    // claimIdentity=false is the exit-animation publish: rects
    // keep tracking the fading surface, but a closing overlay
    // must not steal the identity marker back from the overlay
    // that just replaced it. Empty rects still release a marker
    // this surface owns, claim or not.
    Q_INVOKABLE void publishGlassRects(const QString& surface,
                                       const QVariantList& rects,
                                       bool claimIdentity = true) {
        // Desktop-freeze P0 (gen739): on VM/software GL the
        // KWin glass effect is disabled in the user kwinrc
        // before KWin starts (glass-session stand-down), so
        // nobody reads these rect/marker files -- yet every
        // panel/dock/menu entrance still ran the 33 ms
        // tracking timers into JSON builds + QSaveFile
        // writes on the shell GUI thread. Publish only
        // where the effect can paint.
        if (softwareGlass()) return;
        // Fast path: every real caller passes a clean literal;
        // only rebuild (allocating) when a character actually
        // needs stripping. Tracking publishes run every 33 ms.
        QString name = surface;
        for (QChar c : surface)
            if (!c.isLetterOrNumber() && c != QLatin1Char('-')) {
                name.clear();
                for (QChar d : surface)
                    if (d.isLetterOrNumber()
                        || d == QLatin1Char('-')) name += d;
                break;
            }
        if (name.isEmpty()) return;
        if (m_rectDir.isEmpty())
            m_rectDir = QStandardPaths::writableLocation(
                QStandardPaths::ConfigLocation)
                + QStringLiteral("/GlassOS");
        const QString& dir = m_rectDir;
        // Rect publishes happen on every overlay open/close/resize;
        // mkpath stats every path component each time. Ensure once.
        if (!m_rectDirReady) { QDir().mkpath(dir); m_rectDirReady = true; }
        QJsonArray arr;
        for (const QVariant& v : rects) {
            const QVariantList r = v.toList();
            if (r.size() != 5 || arr.size() >= 24) continue;
            const double x = r[0].toDouble(), y = r[1].toDouble();
            const double w = r[2].toDouble(), h = r[3].toDouble();
            double rad = r[4].toDouble();
            // A NaN/degenerate rect would poison the shader SDF for
            // the whole surface; drop it here, clamp the corner to
            // the pill it describes.
            if (!std::isfinite(x) || !std::isfinite(y)
                || !std::isfinite(w) || !std::isfinite(h)
                || !std::isfinite(rad) || w <= 4 || h <= 4
                || w > 10000 || h > 10000)
                continue;
            rad = qBound(0.0, rad, qMin(w, h) / 2.0);
            // Tracking publishes run every 33ms through the
            // entrance/exit springs; quantise to half px so
            // spring-epsilon jitter does not rewrite the file
            // (and churn the effect mtime cache) after settle.
            // Size rounds up: the mask must never shrink inside
            // the QML pill it describes.
            auto q05 = [](double v) { return std::round(v * 2.0) / 2.0; };
            auto ceil05 = [](double v) { return std::ceil(v * 2.0) / 2.0; };
            arr.append(QJsonArray{q05(x), q05(y), ceil05(w),
                                  ceil05(h), q05(rad)});
        }
        // Top-right overlays (CC/widgets/NC/accessibility/banners)
        // share geometry the effect cannot tell apart, and KWin does
        // not expose the layer-shell scope -- so the shell also
        // publishes WHICH overlay is open. Non-empty rects claim the
        // marker; empty rects (close) release it only if we own it,
        // so closing CC cannot erase a banner's identity. Runs even
        // when the rect JSON is unchanged (surface switch).
        static const QStringList overlays{
            QStringLiteral("controlcentre"), QStringLiteral("widgets"),
            QStringLiteral("notifications"),
            QStringLiteral("accessibility"),
            QStringLiteral("banners")};
        if (overlays.contains(name)) {
            if (m_overlayMarker.isEmpty())
                m_overlayMarker = dir
                    + QStringLiteral("/glass-active-overlay.txt");
            const QString& marker = m_overlayMarker;
            // The shell is the marker's only writer (the effect
            // only reads it), so cache the current value instead
            // of opening+reading the file on every publish. First
            // publish seeds from disk (a previous shell may have
            // left one behind).
            if (!m_markerKnown) {
                QFile mf(marker);
                if (mf.open(QIODevice::ReadOnly | QIODevice::Text))
                    m_markerCurrent =
                        QString::fromUtf8(mf.readAll()).trimmed();
                m_markerKnown = true;
            }
            const QString want = arr.isEmpty()
                ? (m_markerCurrent == name ? QString()
                                           : m_markerCurrent)
                : claimIdentity ? name : m_markerCurrent;
            if (want != m_markerCurrent) {
                QSaveFile out(marker);
                if (out.open(QIODevice::WriteOnly)) {
                    out.write(want.toUtf8());
                    if (out.commit()) m_markerCurrent = want;
                }
            }
        }
        // Centred overlays (search/launcher) share the large-centred
        // geometry the effect cannot tell apart -- the Launcher
        // classified as Search and loaded Search's rect file. Same
        // claim/release grammar, SEPARATE marker file: banners are
        // independent of the mutually-exclusive overlays and must
        // not steal centre identity while Search is open.
        static const QStringList centred{
            QStringLiteral("search"), QStringLiteral("launcher")};
        if (centred.contains(name)) {
            if (m_centreMarker.isEmpty())
                m_centreMarker = dir
                    + QStringLiteral("/glass-active-centre.txt");
            const QString& marker = m_centreMarker;
            // Same only-writer cache as the overlay marker: this
            // used to open+read the file on every publish while
            // the overlay path beside it was already cached.
            if (!m_centreMarkerKnown) {
                QFile mf(marker);
                if (mf.open(QIODevice::ReadOnly | QIODevice::Text))
                    m_centreMarkerCurrent =
                        QString::fromUtf8(mf.readAll()).trimmed();
                m_centreMarkerKnown = true;
            }
            const QString want = arr.isEmpty()
                ? (m_centreMarkerCurrent == name
                       ? QString() : m_centreMarkerCurrent)
                : claimIdentity ? name : m_centreMarkerCurrent;
            if (want != m_centreMarkerCurrent) {
                QSaveFile out(marker);
                if (out.open(QIODevice::WriteOnly)) {
                    out.write(want.toUtf8());
                    if (out.commit())
                        m_centreMarkerCurrent = want;
                }
            }
        }
        const QByteArray json =
            QJsonDocument(arr).toJson(QJsonDocument::Compact);
        // Write-on-change: timers re-publish identical rects, and
        // every rewrite churns the effect's mtime cache.
        if (m_lastRectJson.value(name) == json) return;
        QSaveFile f(dir + QStringLiteral("/glass-rects-") + name
                    + QStringLiteral(".json"));
        // Cache only after the commit lands: caching first meant
        // one failed write (full disk, transient IO) suppressed
        // every later identical publish and the surface never
        // got its rects until the layout changed.
        if (f.open(QIODevice::WriteOnly)
            && f.write(json) == json.size() && f.commit())
            m_lastRectJson.insert(name, json);
    }
    // Clear<->Tinted + a11y glass flags must reach the compositor
    // effect too, not just the QML veil: Settings writes the shared
    // store, shell mirrors it into kwinrc [Effect-glass] and asks
    // KWin to reconfigure. Writes only on change (applyShared runs
    // on every shared-store poke); DarkTint stays off (legacy,
    // ignored by the effect) -- veil colour follows appearance
    // via DarkAppearance (milky rule: white only light+Tinted).
    Q_INVOKABLE void syncGlassEffect(double glassAlpha,
                                     bool reduceTransparency,
                                     bool increaseContrast,
                                     bool darkAppearance) {
        // qBound passes NaN through, and a NaN alpha would
        // write TintScale=nan into kwinrc (the effect sanitises
        // on read, but the file stays poisoned and the want-map
        // churns). Fall back to the Clear preset.
        const double a = qBound(0.1,
            std::isfinite(glassAlpha) ? glassAlpha : 0.2, 0.95);
        // Clear preset (0.2) = scale 1.0 (shipped recipe); clearer
        // thins the veil, Tinted (0.78) firms it to the cap.
        const double scale = a <= 0.2 ? 0.6 + 2.0 * a
                                      : qMin(2.0, 1.0 + (a - 0.2) * 2.4);
        // Batch511: same harness+temp gate as a11yConfigRoot.
        const QString root = GlassTrusted::fixtureRoot(
            "GLASS_SHELL_CONFIG_ROOT",
            QStandardPaths::writableLocation(
                QStandardPaths::ConfigLocation));
        if (root != m_glassRoot || m_glassPath.isEmpty()) {
            m_glassRoot = root;
            m_glassPath = root + QStringLiteral("/kwinrc");
            m_lastGlassStamp = {};
            m_lastGlassAlpha = -1;
        }
        const QString& path = m_glassPath;
        // applyShared calls this on every prefs change, most of
        // which do not touch glass at all. Same inputs + kwinrc
        // untouched since we last verified it = nothing to
        // build, read, parse or write. (Compared as fields:
        // building the want-map + scale string just to compare
        // was the fixed cost of every prefs change.)
        if (a == m_lastGlassAlpha
            && reduceTransparency == m_lastGlassRt
            && increaseContrast == m_lastGlassIc
            && darkAppearance == m_lastGlassDark
            && fileStamp(path) == m_lastGlassStamp)
            return;
        const QMap<QString, QString> want{
            {QStringLiteral("TintScale"),
             QString::number(scale, 'f', 3)},
            {QStringLiteral("ReduceTransparency"),
             reduceTransparency ? QStringLiteral("true")
                                : QStringLiteral("false")},
            {QStringLiteral("IncreaseContrast"),
             increaseContrast ? QStringLiteral("true")
                              : QStringLiteral("false")},
            {QStringLiteral("DarkTint"), QStringLiteral("false")},
            // Appearance drives the effect's firmed/solid tint
            // colour (RT/IC): dark grey in dark mode, white in
            // light. Without it RT composited a solid WHITE panel
            // behind dark pills (DarkTint ships off for Clear).
            {QStringLiteral("DarkAppearance"),
             darkAppearance ? QStringLiteral("true")
                            : QStringLiteral("false")}};
        QStringList lines;
        QFile in(path);
        if (in.open(QIODevice::ReadOnly | QIODevice::Text))
            lines = QString::fromUtf8(in.readAll())
                        .split(QLatin1Char('\n'));
        QString section;
        QMap<QString, QString> have;
        for (const QString& raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('['))
                && line.endsWith(QLatin1Char(']'))) {
                section = line.mid(1, line.size() - 2);
                continue;
            }
            if (section != QLatin1String("Effect-glass")) continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq > 0)
                have[line.left(eq).trimmed()] =
                    line.mid(eq + 1).trimmed();
        }
        // Compat chrome migration (Dec 23 2026 photo): an
        // installed user's kwinrc may still name the Aurorae
        // VisionGlass theme (KWin's own migration writes it),
        // which would keep the square-corner separate strip
        // forever despite /etc/xdg moving to the native plugin.
        // Migrate only our own/absent decoration choices; a
        // user-chosen custom decoration is never stomped.
        QMap<QString, QString> haveDeco;
        section.clear();
        for (const QString& raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('['))
                && line.endsWith(QLatin1Char(']'))) {
                section = line.mid(1, line.size() - 2);
                continue;
            }
            if (section != QLatin1String("org.kde.kdecoration2"))
                continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq > 0)
                haveDeco[line.left(eq).trimmed()] =
                    line.mid(eq + 1).trimmed();
        }
        const QString decoLibrary = haveDeco.value(
            QStringLiteral("library"));
        const bool migrateDeco = decoLibrary.isEmpty()
            || decoLibrary == QLatin1String("org.glassos.visionglass")
            || (decoLibrary.startsWith(
                    QLatin1String("org.kde.kwin.aurorae"))
                && haveDeco.value(QStringLiteral("theme"))
                       .contains(QLatin1String("VisionGlass")));
        const QMap<QString, QString> wantDeco = migrateDeco
            ? QMap<QString, QString>{
                  {QStringLiteral("library"),
                   QStringLiteral("org.glassos.visionglass")},
                  {QStringLiteral("theme"),
                   QStringLiteral("VisionGlass")},
                  {QStringLiteral("ButtonsOnLeft"),
                   QStringLiteral("XIA")},
                  {QStringLiteral("ButtonsOnRight"), QString()}}
            : QMap<QString, QString>{};
        bool same = true;
        for (auto it = want.cbegin(); it != want.cend(); ++it)
            if (have.value(it.key()) != it.value()) same = false;
        for (auto it = wantDeco.cbegin(); it != wantDeco.cend(); ++it)
            if (haveDeco.value(it.key()) != it.value()) same = false;
        if (same) {
            m_lastGlassAlpha = a;
            m_lastGlassRt = reduceTransparency;
            m_lastGlassIc = increaseContrast;
            m_lastGlassDark = darkAppearance;
            m_lastGlassStamp = fileStamp(path);
            return;
        }
        section.clear();
        QMap<QString, bool> done;
        for (QString& raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('['))
                && line.endsWith(QLatin1Char(']'))) {
                const QMap<QString, QString>& endingWant =
                    section == QLatin1String("Effect-glass") ? want
                    : wantDeco;
                if (section == QLatin1String("Effect-glass")
                    || section
                           == QLatin1String("org.kde.kdecoration2")) {
                    // Accumulate: assigning raw per missing key
                    // kept only the LAST one, so a kwinrc whose
                    // [Effect-glass] lacked 2+ keys (followed by
                    // another section) silently lost the rest on
                    // every sync and never converged.
                    QString insert;
                    for (auto it = endingWant.cbegin();
                         it != endingWant.cend(); ++it)
                        if (!done.value(it.key())) {
                            insert += it.key() + QLatin1Char('=')
                                + it.value() + QLatin1Char('\n');
                            done[it.key()] = true;
                        }
                    if (!insert.isEmpty())
                        raw = insert + QLatin1Char('[')
                            + line.mid(1, line.size() - 2)
                            + QLatin1Char(']');
                }
                section = line.mid(1, line.size() - 2);
                continue;
            }
            const QMap<QString, QString>& sectionWant =
                section == QLatin1String("Effect-glass") ? want
                : wantDeco;
            if (section != QLatin1String("Effect-glass")
                && section
                       != QLatin1String("org.kde.kdecoration2"))
                continue;
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            const QString key = line.left(eq).trimmed();
            if (sectionWant.contains(key) && !done.value(key)) {
                raw = key + QLatin1Char('=')
                    + sectionWant.value(key);
                done[key] = true;
            }
        }
        bool sectionSeen = false;
        for (const QString& raw : lines)
            if (raw.trimmed() == QLatin1String("[Effect-glass]"))
                sectionSeen = true;
        bool decoSeen = false;
        for (const QString& raw : lines)
            if (raw.trimmed()
                == QLatin1String("[org.kde.kdecoration2]"))
                decoSeen = true;
        // Missing deco keys first while a trailing deco section
        // is still the open one; appending [Effect-glass] first
        // would land them in the wrong section.
        if (decoSeen)
            for (auto it = wantDeco.cbegin();
                 it != wantDeco.cend(); ++it)
                if (!done.value(it.key()))
                    lines << it.key() + QLatin1Char('=')
                        + it.value();
        if (!sectionSeen)
            lines << QStringLiteral("[Effect-glass]");
        for (auto it = want.cbegin(); it != want.cend(); ++it)
            if (!done.value(it.key()))
                lines << it.key() + QLatin1Char('=') + it.value();
        if (!wantDeco.isEmpty() && !decoSeen) {
            lines << QStringLiteral("[org.kde.kdecoration2]");
            for (auto it = wantDeco.cbegin();
                 it != wantDeco.cend(); ++it)
                if (!done.value(it.key()))
                    lines << it.key() + QLatin1Char('=')
                        + it.value();
        }
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Text)) return;
        out.write(lines.join(QLatin1Char('\n')).toUtf8());
        if (!lines.isEmpty() && !lines.last().isEmpty())
            out.write("\n");
        if (!out.commit()) return;
        m_lastGlassAlpha = a;
        m_lastGlassRt = reduceTransparency;
        m_lastGlassIc = increaseContrast;
        m_lastGlassDark = darkAppearance;
        m_lastGlassStamp = fileStamp(path);
        // kwinrc write applies at next login; a live
        // reconfigure after a core update can make the
        // old KWin load new plugin code (compatguard.h).
        if (GlassCompat::coreUpdatePending()) return;
        QProcess proc;
        const QString busctl = GlassTrusted::resolveForSpawn(
            proc, QStringLiteral("busctl"));
        if (busctl.isEmpty()) return;
        proc.setProgram(busctl);
        proc.setArguments({QStringLiteral("--user"),
            QStringLiteral("call"), QStringLiteral("org.kde.KWin"),
            QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"),
            QStringLiteral("reconfigure")});
        proc.setStandardOutputFile(QProcess::nullDevice());
        proc.setStandardErrorFile(QProcess::nullDevice());
        qint64 pid = 0;
        proc.startDetached(&pid);
    }
    // Shared personalisation store (glass-ui.conf). See header comment.
    // Reads go through one cached QSettings re-synced only when the
    // file stamp moves: applyShared + nine refreshPrefs handlers
    // issue dozens of sharedGets per prefs change, and a fresh
    // QSettings per call re-parses the whole store every time.
    Q_INVOKABLE QVariant sharedGet(const QString& key,
                                   const QVariant& fallback) const {
        if (!m_sharedSettings)
            m_sharedSettings = new QSettings(
                QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
        const FileStamp stamp = fileStamp(sharedPath());
        if (!(stamp == m_sharedReadStamp)) {
            m_sharedSettings->sync();
            m_sharedReadStamp = stamp;
        }
        return m_sharedSettings->value(key, fallback);
    }
    Q_INVOKABLE void sharedSet(const QString& key, const QVariant& value) {
        GlassWallpaper::sharedSet(key, value);
        // Force the next sharedGet to re-sync even before the
        // watcher poke lands. m_sharedStamp is left alone so the
        // poke still emits sharedPrefsChanged as before.
        m_sharedReadStamp = {-2, -2, -2};
    }
    // Configured keyboard layouts for the menu-bar input menu
    // (Settings > Keyboard > Show input menu in menu bar):
    // kcminputrc LayoutList ("us,in"), repo convention [Keyboard]
    // with the KCM-written [Layout] section as fallback. Empty =
    // system default only; the live KWin layout is not claimed.
    Q_INVOKABLE QString inputLayouts() const {
        if (m_layoutsPath.isEmpty())
            m_layoutsPath = QStandardPaths::writableLocation(
                QStandardPaths::ConfigLocation)
                + QStringLiteral("/kcminputrc");
        const QString& path = m_layoutsPath;
        // Menu-bar refreshPrefs asks on every prefs change; the
        // file changes only when layouts are reconfigured.
        const FileStamp stamp = fileStamp(path);
        if (stamp == m_layoutsStamp) return m_layoutsCache;
        m_layoutsStamp = stamp;
        m_layoutsCache.clear();
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();
        QString section, keyboard, layout;
        const QStringList lines = QString::fromUtf8(f.readAll())
                                      .split(QLatin1Char('\n'));
        for (const QString& raw : lines) {
            const QString line = raw.trimmed();
            if (line.startsWith(QLatin1Char('['))
                && line.endsWith(QLatin1Char(']'))) {
                section = line.mid(1, line.size() - 2);
                continue;
            }
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            const QString key = line.left(eq).trimmed();
            if (key != QStringLiteral("LayoutList")
                && key != QStringLiteral("Layout"))
                continue;
            const QString value = line.mid(eq + 1).trimmed();
            if (value.isEmpty()) continue;
            if (section == QStringLiteral("Keyboard")
                && keyboard.isEmpty())
                keyboard = value;
            else if (section == QStringLiteral("Layout")
                     && layout.isEmpty())
                layout = value;
        }
        m_layoutsCache = !keyboard.isEmpty() ? keyboard : layout;
        return m_layoutsCache;
    }
    // logind session count for fast-user-switching "show when
    // active" (Settings > Menu Bar): one file per session under
    // /run/systemd/sessions; 1 when logind is not reporting.
    Q_INVOKABLE int sessionCount() const {
        // Menu-bar refreshPrefs asks on every prefs change;
        // session files appear/vanish rarely. Dir mtime moves
        // on create/remove, so cache the count behind it
        // instead of listing (allocating) every time.
        const FileStamp stamp =
            fileStamp(QStringLiteral("/run/systemd/sessions"));
        if (stamp == m_sessionStamp) return m_sessionCache;
        m_sessionStamp = stamp;
        const QStringList entries = QDir(QStringLiteral(
            "/run/systemd/sessions"))
            .entryList(QDir::Files | QDir::NoDotAndDotDot,
                       QDir::NoSort);
        m_sessionCache = entries.isEmpty() ? 1 : entries.size();
        return m_sessionCache;
    }
    // GECOS full name of the current user from /etc/passwd (the
    // fast-user menu's "Full name" style); empty when unset, in
    // which case QML falls back to the account name.
    Q_INVOKABLE QString userFullName() const {
        // Asked on every menu-bar refreshPrefs; /etc/passwd and
        // the uid identity do not change under a running
        // session. Stamp-keyed so an account rename still lands
        // without a restart. Identity from getpwuid, never
        // $USER (a forged env would display another account).
        QString user;
#ifdef __linux__
        if (const passwd* pw = getpwuid(getuid());
            pw && pw->pw_name)
            user = QString::fromUtf8(pw->pw_name);
#endif
        const FileStamp stamp =
            fileStamp(QStringLiteral("/etc/passwd"));
        if (user == m_fullNameUser && stamp == m_fullNameStamp)
            return m_fullNameCache;
        m_fullNameUser = user;
        m_fullNameStamp = stamp;
        m_fullNameCache.clear();
        QFile f(QStringLiteral("/etc/passwd"));
        if (user.isEmpty()
            || !f.open(QIODevice::ReadOnly | QIODevice::Text))
            return QString();
        const QStringList lines = QString::fromUtf8(f.readAll())
                                      .split(QLatin1Char('\n'));
        for (const QString& line : lines) {
            const QStringList fields = line.split(QLatin1Char(':'));
            if (fields.size() >= 5 && fields.at(0) == user) {
                m_fullNameCache = fields.at(4).split(QLatin1Char(','))
                                      .first().trimmed();
                break;
            }
        }
        return m_fullNameCache;
    }
    // Chosen wallpaper for a surface: file:// URL or "" (procedural
    // fallback). dirOverride is the QA wallpaper dir, "" in sessions.
    Q_INVOKABLE QString wallpaperSource(bool lock, bool light,
                                        const QString& dirOverride) const {
        return GlassWallpaper::resolveSource(lock, light, dirOverride);
    }
    Q_INVOKABLE QString wallpaperFill(bool lock) const {
        return GlassWallpaper::resolveFill(lock);
    }
    // Keep the SDDM greeter mirror on the effective lock
    // picture after a shell-side wallpaper change (shuffle
    // rotation writes wallpaper/desktopId directly).
    Q_INVOKABLE void syncGreeterWallpaper() const {
        GlassWallpaper::syncGreeterMirror();
    }
    // Average colour of the current desktop picture (Settings >
    // Appearance > Tint windows with wallpaper colour). The image
    // is decoded scaled to 8x8 and averaged; transparent when no
    // picture resolves or it cannot be decoded, so QML applies
    // no tint instead of inventing one.
    Q_INVOKABLE QColor wallpaperAverageColour(bool light) const {
        const QString src = GlassWallpaper::resolveSource(
            false, light, QString());
        if (src.isEmpty()) return QColor(Qt::transparent);
        const QString file = QUrl(src).toLocalFile();
        // applyShared asks on every prefs change; decoding the
        // full wallpaper each time to average 64 pixels was the
        // single most expensive line in the prefs path. Cache by
        // file stamp, and decode scaled (JPEG DCT scaling makes
        // the 8x8 read near-free; other formats still decode
        // once per wallpaper change, not per prefs change).
        const FileStamp stamp = fileStamp(file);
        if (file == m_avgColourFile && light == m_avgColourLight
            && stamp == m_avgColourStamp)
            return m_avgColourCache;
        m_avgColourFile = file;
        m_avgColourLight = light;
        QImageReader reader(file);
        reader.setScaledSize(QSize(8, 8));
        QImage img = reader.read();
        if (img.isNull()) {
            m_avgColourStamp = stamp;
            m_avgColourCache = QColor(Qt::transparent);
            return m_avgColourCache;
        }
        img = img.convertToFormat(QImage::Format_ARGB32);
        qint64 r = 0, g = 0, b = 0;
        const int n = img.width() * img.height();
        // scanLine QRgb reads: pixelColor built a QColor per
        // pixel (64 allocs to average an 8x8).
        for (int y = 0; y < img.height(); ++y) {
            const QRgb* row = reinterpret_cast<const QRgb*>(
                img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                r += qRed(row[x]); g += qGreen(row[x]);
                b += qBlue(row[x]);
            }
        }
        m_avgColourStamp = stamp;
        m_avgColourCache = n > 0
            ? QColor(int(r / n), int(g / n), int(b / n))
            : QColor(Qt::transparent);
        return m_avgColourCache;
    }
    // Appearance: shared appearance/dark is canonical (Settings writes
    // it via GlassPreferences). Legacy shell-local appearance/light is
    // read only when the shared key was never written, and kept in sync
    // on write so older surfaces/QA prefs keep agreeing.
    Q_INVOKABLE bool appearanceLight() const {
        const QVariant dark = sharedGet(
            QStringLiteral("appearance/dark"), QVariant());
        if (dark.isValid()) return !dark.toBool();
        return getString(QStringLiteral("appearance/light"),
                         QStringLiteral("0"))
               == QLatin1String("1");
    }
    Q_INVOKABLE void setAppearanceLight(bool light) {
        sharedSet(QStringLiteral("appearance/dark"), !light);
        setString(QStringLiteral("appearance/light"),
                  light ? QStringLiteral("1") : QStringLiteral("0"));
    }
    // First-run hello (WelcomeHello.qml, Pratik Dec 21 2026):
    // once per installed user. Marker lives in state, not
    // config -- deleting config must not replay the hello,
    // and the marker is written only on finish, so a shell
    // crash mid-hello shows it again next login (never a
    // trap). Live session never shows it: the live user is
    // ephemeral (tmpfs home) and the installer owns first
    // impressions there.
    static QString welcomeMarkerPath() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        return QStandardPaths::writableLocation(
                   QStandardPaths::GenericStateLocation)
               + QStringLiteral("/glass/welcome-done");
#else
        // Qt < 6.5 has no GenericStateLocation; XDG state dir
        // by hand (same path Qt 6.5+ resolves on Linux).
        QString state = qEnvironmentVariable("XDG_STATE_HOME");
        if (state.isEmpty())
            state = QDir::homePath()
                + QStringLiteral("/.local/state");
        return state + QStringLiteral("/glass/welcome-done");
#endif
    }
    Q_INVOKABLE bool welcomeDone() const {
        if (QFileInfo::exists(QStringLiteral("/run/archiso/bootmnt"))
            || QFileInfo::exists(
                   QStringLiteral("/run/archiso/airootfs")))
            return true; // live medium
        return QFileInfo::exists(welcomeMarkerPath());
    }
    Q_INVOKABLE void markWelcomeDone() {
        const QString path = welcomeMarkerPath();
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write("1\n");
            file.commit();
        }
    }
signals:
    void sharedPrefsChanged();
private:
    QFileSystemWatcher m_watcher;
    QMap<QString, QByteArray> m_lastRectJson;
    FileStamp m_sharedStamp;            // watcher emit gate
    mutable QSettings* m_sharedSettings = nullptr;
    mutable FileStamp m_sharedReadStamp; // sharedGet sync gate
    mutable QSettings* m_localSettings = nullptr;
    mutable QString m_localFile;
    mutable FileStamp m_localStamp;     // getString sync gate
    bool m_rectDirReady = false;
    QString m_rectDir;
    QString m_overlayMarker;
    QString m_centreMarker;
    bool m_markerKnown = false;
    QString m_markerCurrent;
    bool m_centreMarkerKnown = false;
    QString m_centreMarkerCurrent;
    QString m_glassRoot;
    QString m_glassPath;
    double m_lastGlassAlpha = -1;
    bool m_lastGlassRt = false, m_lastGlassIc = false;
    bool m_lastGlassDark = false;
    FileStamp m_lastGlassStamp;
    mutable QString m_layoutsPath;
    mutable FileStamp m_layoutsStamp;
    mutable QString m_layoutsCache;
    mutable FileStamp m_sessionStamp;
    mutable int m_sessionCache = 1;
    mutable QString m_fullNameUser;
    mutable FileStamp m_fullNameStamp;
    mutable QString m_fullNameCache;
    mutable QString m_avgColourFile;
    mutable bool m_avgColourLight = false;
    mutable FileStamp m_avgColourStamp;
    mutable QColor m_avgColourCache = QColor(Qt::transparent);
};
