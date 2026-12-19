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
    const QVariant v = s.value(key, fallback);
    if (v.toBool())
        return true;
    const QString t = v.toString();
    return t == QLatin1String("true") || t == QLatin1String("1");
}
}
GlassPreferences::GlassPreferences(QObject* parent) : QObject(parent),
    m_settings(std::make_unique<QSettings>(QStringLiteral("GlassOS"),
                                           QStringLiteral("glass-ui"))) {
    QSettings& s = *m_settings;
    m_dark = readBool(s, kDark, true);
    m_accent = s.value(kAccent, m_accent).toString();
    // Corrupt/hand-edited accent: an invalid colour string made
    // Theme.accent black/invalid in every app. Keep the default.
    if (!QColor::isValidColorName(m_accent))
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
    if (!QColor::isValidColorName(v))
        return; // never persist an accent Theme cannot parse
    if (m_accent != v) { m_accent = v; save(2); }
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
