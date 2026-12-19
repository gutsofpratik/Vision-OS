#include "glasspreferences.h"
#include <QColor>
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
// Settings rows write some toggles as "true"/"false" strings
// (row-kind dependent); QVariant::toBool on "false" is not the
// contract to lean on for every appearance/a11y flag.
bool readBool(const QSettings& s, const QString& key, bool fallback) {
    if (!s.contains(key))
        return fallback;
    const QVariant v = s.value(key);
    if (v.typeId() == QMetaType::Bool)
        return v.toBool();
    // String/numeric forms the shared store writes, parsed
    // honestly: "yes"/"on" used to read false, and a corrupt
    // value silently overrode the fallback (dark default lost).
    const QString t = v.toString().trimmed().toLower();
    if (t == QLatin1String("true") || t == QLatin1String("1")
            || t == QLatin1String("yes") || t == QLatin1String("on"))
        return true;
    if (t == QLatin1String("false") || t == QLatin1String("0")
            || t == QLatin1String("no") || t == QLatin1String("off"))
        return false;
    bool ok = false;
    const double n = v.toDouble(&ok);
    return ok ? n != 0.0 : fallback;
}
// Accent normalised to opaque #rrggbb: "transparent" and
// #aarrggbb are valid colour names, and a translucent accent
// washed every fill/selection/toggle in every app. Named
// colours ("red") normalise too, so the setter's same-value
// check is not fooled by format alone.
QString normaliseAccent(const QString& v) {
    const QColor c(v.trimmed()); // hand-edited conf padding
    return c.isValid() ? c.name(QColor::HexRgb) : QString();
}
}
GlassPreferences::GlassPreferences(QObject* parent) : QObject(parent),
    m_settings(std::make_unique<QSettings>(QStringLiteral("GlassOS"),
                                           QStringLiteral("glass-ui"))) {
    QSettings& s = *m_settings;
    m_dark = readBool(s, kDark, true);
    // Corrupt/hand-edited accent: an invalid colour string made
    // Theme.accent black/invalid in every app. Keep the default.
    m_accent = normaliseAccent(s.value(kAccent, m_accent).toString());
    if (m_accent.isEmpty())
        m_accent = QStringLiteral("#0a84ff");
    m_glassAlpha = s.value(kGlassAlpha, m_glassAlpha).toDouble();
    // A hand-edited/corrupt conf must not feed NaN into every
    // Theme token (all glass alphas go NaN, surfaces vanish).
    if (!std::isfinite(m_glassAlpha))
        m_glassAlpha = 0.2;
    m_glassAlpha = qBound(0.0, m_glassAlpha, 1.0);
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
    m_reduceTransparency = readBool(s, kReduceTransparency, false);
    m_reduceMotion = readBool(s, kReduceMotion, false);
    // Settings writes this toggle to the shared store as a
    // bool or "true"/"false" string depending on the row kind.
    m_increaseContrast = readBool(s, kIncreaseContrast, false);
}
GlassPreferences::~GlassPreferences() { if (m_dirtyKeys) writeNow(); }
// Slider drags (glassAlpha) fire setters per tick; writing QSettings
// to disk each tick stalls input. Coalesce to one write 250 ms after
// the last change; changed() still emits immediately for live repaint.
void GlassPreferences::save(quint32 keyBit) {
    m_dirtyKeys |= keyBit;
    // Signal dispatch table: glassAlpha setters fire per slider
    // tick and re-ran the switch each time.
    static constexpr void (GlassPreferences::*kSignals[])() = {
        &GlassPreferences::darkChanged,
        &GlassPreferences::accentChanged,
        &GlassPreferences::glassAlphaChanged,
        &GlassPreferences::reduceTransparencyChanged,
        &GlassPreferences::reduceMotionChanged,
        &GlassPreferences::increaseContrastChanged,
    };
    if (keyBit) {
        const int idx = __builtin_ctz(keyBit);
        if (idx < 6)
            emit (this->*kSignals[idx])();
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
    // Flush the coalesced write: without sync() QSettings may
    // buffer it, so other processes (shell vs apps) keep reading
    // the old appearance until this process exits.
    s.sync();
}
void GlassPreferences::setDark(bool v) { if (m_dark != v) { m_dark = v; save(1); } }
void GlassPreferences::setAccent(const QString& v) {
    const QString n = normaliseAccent(v);
    if (n.isEmpty())
        return; // never persist an accent Theme cannot parse
    if (m_accent != n) { m_accent = n; save(2); }
}
void GlassPreferences::setGlassAlpha(double v) {
    if (!std::isfinite(v))
        return;
    v = qBound(0.0, v, 1.0);
    // Slider ticks can repeat the same value at double precision;
    // a fuzzy-equal write must not emit + reschedule a disk flush.
    if (!qFuzzyCompare(m_glassAlpha + 1.0, v + 1.0)) {
        m_glassAlpha = v; save(4);
    }
}
void GlassPreferences::setReduceTransparency(bool v) { if (m_reduceTransparency != v) { m_reduceTransparency = v; save(8); } }
void GlassPreferences::setReduceMotion(bool v) { if (m_reduceMotion != v) { m_reduceMotion = v; save(16); } }
void GlassPreferences::setIncreaseContrast(bool v) { if (m_increaseContrast != v) { m_increaseContrast = v; save(32); } }
