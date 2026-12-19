#include "glasspreferences.h"
#include <QSettings>
#include <QTimer>
GlassPreferences::GlassPreferences(QObject* parent) : QObject(parent) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    m_dark = s.value("appearance/dark", true).toBool();
    m_accent = s.value("appearance/accent", m_accent).toString();
    m_glassAlpha = s.value("appearance/glassAlpha", m_glassAlpha).toDouble();
    m_reduceTransparency = s.value("a11y/reduceTransparency", false).toBool();
    m_reduceMotion = s.value("a11y/reduceMotion", false).toBool();
}
GlassPreferences::~GlassPreferences() { if (m_dirty) writeNow(); }
// Slider drags (glassAlpha) fire setters per tick; writing QSettings
// to disk each tick stalls input. Coalesce to one write 250 ms after
// the last change; changed() still emits immediately for live repaint.
void GlassPreferences::save() {
    m_dirty = true;
    emit changed();
    if (!m_saveTimer) {
        m_saveTimer = new QTimer(this);
        m_saveTimer->setSingleShot(true);
        m_saveTimer->setInterval(250);
        connect(m_saveTimer, &QTimer::timeout, this,
                [this] { if (m_dirty) writeNow(); });
    }
    m_saveTimer->start();
}
void GlassPreferences::writeNow() {
    m_dirty = false;
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.setValue("appearance/dark", m_dark);
    s.setValue("appearance/accent", m_accent);
    s.setValue("appearance/glassAlpha", m_glassAlpha);
    s.setValue("a11y/reduceTransparency", m_reduceTransparency);
    s.setValue("a11y/reduceMotion", m_reduceMotion);
}
void GlassPreferences::setDark(bool v) { if (m_dark != v) { m_dark = v; save(); } }
void GlassPreferences::setAccent(const QString& v) { if (m_accent != v) { m_accent = v; save(); } }
void GlassPreferences::setGlassAlpha(double v) { if (m_glassAlpha != v) { m_glassAlpha = v; save(); } }
void GlassPreferences::setReduceTransparency(bool v) { if (m_reduceTransparency != v) { m_reduceTransparency = v; save(); } }
void GlassPreferences::setReduceMotion(bool v) { if (m_reduceMotion != v) { m_reduceMotion = v; save(); } }
