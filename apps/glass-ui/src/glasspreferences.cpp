#include "glasspreferences.h"
#include <QColor>
#include <QCoreApplication>
#include <QSettings>
#include <QTimer>
#include <cmath>
namespace {
// Settings keys as statics: QStringLiteral in the ctor + every
// coalesced flush re-allocated the same six key strings.
const QString kDark = QStringLiteral("appearance/dark");
const QString kAccent = QStringLiteral("appearance/accent");
const QString kGlassAlpha = QStringLiteral("appearance/glassAlpha");
const QString kGlassAlphaVersion =
    QStringLiteral("appearance/glassAlphaVersion");
const QString kReduceTransparency =
    QStringLiteral("a11y/reduceTransparency");
const QString kReduceMotion = QStringLiteral("a11y/reduceMotion");
const QString kIncreaseContrast =
    QStringLiteral("a11y/a11y-display-increase-contrast");

// batch458: stored values obey the same rules the setters
// enforce. The ctor loaded glass-ui.conf raw: glassAlpha
// 999/nan/inf reached Theme's Qt.rgba() alpha (setGlassAlpha
// clamps, load did not), an invalid or huge accent reached
// QML colour bindings (setAccent validates, load did not),
// and QVariant::toBool() invented a11y settings the user
// never set (reduceMotion=banana loaded as true). QSettings
// INI values arrive as strings, and Settings writes toggles
// as bool or "true"/"false" depending on the row kind, so
// those exact forms stay valid; anything else is drift and
// falls back to the shipped default, never a coerced guess.
bool storedBool(const QVariant& v, bool fallback) {
    if (v.typeId() == QMetaType::Bool) return v.toBool();
    if (v.typeId() == QMetaType::QString) {
        const QString t = v.toString().trimmed().toLower();
        if (t == QLatin1String("true") || t == QLatin1String("1"))
            return true;
        if (t == QLatin1String("false") || t == QLatin1String("0"))
            return false;
    }
    return fallback;
}
QString cleanAccent(const QString& v) {
    // A colour name/hex/rgb() spelling is short and printable;
    // a huge or bidi/control-carrying string is not an accent.
    if (v.size() > 64) return QStringLiteral("#0a84ff");
    for (const QChar c : v) {
        const ushort u = c.unicode();
        if (u < 0x20 || u == 0x7f || (u >= 0x202a && u <= 0x202e)
            || (u >= 0x2066 && u <= 0x2069) || u == 0x200e
            || u == 0x200f || u == 0x061c)
            return QStringLiteral("#0a84ff");
    }
    return QColor(v).isValid() ? v : QStringLiteral("#0a84ff");
}
double storedAlpha(const QVariant& v, double fallback) {
    bool ok = false;
    const double d = v.toDouble(&ok);
    if (!ok || !std::isfinite(d)) return fallback;
    return qBound(0.0, d, 1.0);
}
}
GlassPreferences::GlassPreferences(QObject* parent) : QObject(parent),
    m_settings(std::make_unique<QSettings>(QStringLiteral("GlassOS"),
                                           QStringLiteral("glass-ui"))) {
    QSettings& s = *m_settings;
    m_dark = storedBool(s.value(kDark, true), true);
    m_accent = cleanAccent(s.value(kAccent, m_accent).toString());
    m_glassAlpha = storedAlpha(s.value(kGlassAlpha, m_glassAlpha),
                               m_glassAlpha);
    // One-time Clear migration: 0.55 was the old shipped default and
    // reads as Tinted in Settings; Clear is the default material now.
    // A user who deliberately re-picks 0.55 afterwards keeps it (the
    // version key is already set by then).
    if (!s.contains(kGlassAlphaVersion)) {
        if (qFuzzyCompare(m_glassAlpha, 0.55)) m_glassAlpha = 0.2;
        s.setValue(kGlassAlpha, m_glassAlpha);
        s.setValue(kGlassAlphaVersion, 2);
        s.sync(); // member outlives ctor: persist migration now
    }
    m_reduceTransparency =
        storedBool(s.value(kReduceTransparency, false), false);
    m_reduceMotion =
        storedBool(s.value(kReduceMotion, false), false);
    // Settings writes this toggle to the shared store as a
    // bool or "true"/"false" string depending on the row kind;
    // storedBool accepts exactly those forms (batch458).
    m_increaseContrast =
        storedBool(s.value(kIncreaseContrast, false), false);
}
GlassPreferences::~GlassPreferences() { if (m_dirtyKeys) writeNow(); }
// Slider drags (glassAlpha) fire setters per tick; writing QSettings
// to disk each tick stalls input. Coalesce to one write 250 ms after
// the last change; changed() still emits immediately for live repaint.
void GlassPreferences::save(quint32 keyBit) {
    m_dirtyKeys |= keyBit;
    switch (keyBit) {
    case 1: emit darkChanged(); break;
    case 2: emit accentChanged(); break;
    case 4: emit glassAlphaChanged(); break;
    case 8: emit reduceTransparencyChanged(); break;
    case 16: emit reduceMotionChanged(); break;
    case 32: emit increaseContrastChanged(); break;
    default: break;
    }
    emit changed();
    if (!m_saveTimer) {
        m_saveTimer = new QTimer(this);
        m_saveTimer->setSingleShot(true);
        m_saveTimer->setInterval(250);
        connect(m_saveTimer, &QTimer::timeout, this,
                [this] { if (m_dirtyKeys) writeNow(); });
    }
    m_saveTimer->start();
}
void GlassPreferences::writeNow() {
    // Only keys that actually changed (a glassAlpha drag used to
    // rewrite all five on every coalesced flush).
    const quint32 dirty = m_dirtyKeys;
    m_dirtyKeys = 0;
    QSettings& s = *m_settings;
    if (dirty & 1) s.setValue(kDark, m_dark);
    if (dirty & 2) s.setValue(kAccent, m_accent);
    if (dirty & 4) s.setValue(kGlassAlpha, m_glassAlpha);
    if (dirty & 8) s.setValue(kReduceTransparency, m_reduceTransparency);
    if (dirty & 16) s.setValue(kReduceMotion, m_reduceMotion);
    if (dirty & 32) s.setValue(kIncreaseContrast, m_increaseContrast);
    // Land it now: without sync() appearance writes reached
    // disk only when another QSettings synced the same file
    // or the process exited, so Dark/RT/RM/IC could apply
    // late and stacked with the next toggle (batch214).
    s.sync();
}
void GlassPreferences::setDark(bool v) { if (m_dark != v) { m_dark = v; save(1); } }
void GlassPreferences::setAccent(const QString& v) {
    const QString valid = cleanAccent(v);
    if (m_accent != valid) { m_accent = valid; save(2); }
}
void GlassPreferences::setGlassAlpha(double v) {
    // A non-finite tick (broken QML binding) must not poison
    // the material alpha for every surface (batch458).
    if (!std::isfinite(v)) return;
    // Slider ticks can repeat the same value at double precision;
    // a fuzzy-equal write must not emit + reschedule a disk flush.
    const double clamped = qBound(0.0, v, 1.0);
    if (!qFuzzyCompare(m_glassAlpha + 1.0, clamped + 1.0)) {
        m_glassAlpha = clamped; save(4);
    }
}
void GlassPreferences::setReduceTransparency(bool v) { if (m_reduceTransparency != v) { m_reduceTransparency = v; save(8); } }
void GlassPreferences::setReduceMotion(bool v) { if (m_reduceMotion != v) { m_reduceMotion = v; save(16); } }
void GlassPreferences::setIncreaseContrast(bool v) { if (m_increaseContrast != v) { m_increaseContrast = v; save(32); } }

namespace {
// Sidebar keys live beside appearance in the shared conf, one
// pair per app (applicationName is set by every app main.cpp).
QString sidebarKey(const char* leaf) {
    QString app = QCoreApplication::applicationName();
    if (app.isEmpty()) app = QStringLiteral("unknown");
    return QStringLiteral("sidebar/") + app + QLatin1Char('/')
        + QLatin1String(leaf);
}
}
int GlassPreferences::sidebarState() const {
    const QVariant v = m_settings->value(sidebarKey("open"));
    if (!v.isValid()) return -1;
    return storedBool(v, true) ? 1 : 0;
}
void GlassPreferences::setSidebarState(bool open) {
    if (sidebarState() == (open ? 1 : 0)) return;
    m_settings->setValue(sidebarKey("open"), open);
    m_settings->sync();
}
int GlassPreferences::sidebarWidthState() const {
    bool ok = false;
    const int w = m_settings->value(sidebarKey("width")).toInt(&ok);
    return ok ? qBound(160, w, 340) : -1;
}
void GlassPreferences::setSidebarWidthState(int width) {
    const int w = qBound(160, width, 340);
    if (sidebarWidthState() == w) return;
    m_settings->setValue(sidebarKey("width"), w);
    m_settings->sync();
}
