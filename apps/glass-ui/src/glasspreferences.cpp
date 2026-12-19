#include "glasspreferences.h"
#include <QSettings>
#include <QTimer>
GlassPreferences::GlassPreferences(QObject* parent) : QObject(parent),
    m_settings(std::make_unique<QSettings>(QStringLiteral("GlassOS"),
                                           QStringLiteral("glass-ui"))) {
    QSettings& s = *m_settings;
    m_dark = s.value("appearance/dark", true).toBool();
    m_accent = s.value("appearance/accent", m_accent).toString();
    m_glassAlpha = s.value("appearance/glassAlpha", m_glassAlpha).toDouble();
    // One-time Clear migration: 0.55 was the old shipped default and
    // reads as Tinted in Settings; Clear is the default material now.
    // A user who deliberately re-picks 0.55 afterwards keeps it (the
    // version key is already set by then).
    if (!s.contains("appearance/glassAlphaVersion")) {
        if (qFuzzyCompare(m_glassAlpha, 0.55)) m_glassAlpha = 0.2;
        s.setValue("appearance/glassAlpha", m_glassAlpha);
        s.setValue("appearance/glassAlphaVersion", 2);
        s.sync(); // member outlives ctor: persist migration now
    }
    m_reduceTransparency = s.value("a11y/reduceTransparency", false).toBool();
    m_reduceMotion = s.value("a11y/reduceMotion", false).toBool();
    // Settings writes this toggle to the shared store as a
    // bool or "true"/"false" string depending on the row kind.
    const QVariant ic = s.value(
        "a11y/a11y-display-increase-contrast", false);
    m_increaseContrast = ic.toBool()
        || ic.toString() == QLatin1String("true")
        || ic.toString() == QLatin1String("1");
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
    if (dirty & 1) s.setValue("appearance/dark", m_dark);
    if (dirty & 2) s.setValue("appearance/accent", m_accent);
    if (dirty & 4) s.setValue("appearance/glassAlpha", m_glassAlpha);
    if (dirty & 8) s.setValue("a11y/reduceTransparency", m_reduceTransparency);
    if (dirty & 16) s.setValue("a11y/reduceMotion", m_reduceMotion);
    if (dirty & 32) s.setValue("a11y/a11y-display-increase-contrast", m_increaseContrast);
}
void GlassPreferences::setDark(bool v) { if (m_dark != v) { m_dark = v; save(1); } }
void GlassPreferences::setAccent(const QString& v) { if (m_accent != v) { m_accent = v; save(2); } }
void GlassPreferences::setGlassAlpha(double v) {
    // Slider ticks can repeat the same value at double precision;
    // a fuzzy-equal write must not emit + reschedule a disk flush.
    if (!qFuzzyCompare(m_glassAlpha + 1.0, v + 1.0)) {
        m_glassAlpha = v; save(4);
    }
}
void GlassPreferences::setReduceTransparency(bool v) { if (m_reduceTransparency != v) { m_reduceTransparency = v; save(8); } }
void GlassPreferences::setReduceMotion(bool v) { if (m_reduceMotion != v) { m_reduceMotion = v; save(16); } }
void GlassPreferences::setIncreaseContrast(bool v) { if (m_increaseContrast != v) { m_increaseContrast = v; save(32); } }
