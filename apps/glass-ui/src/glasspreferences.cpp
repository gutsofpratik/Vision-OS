#include "glasspreferences.h"
#include <QSettings>
GlassPreferences::GlassPreferences(QObject* parent) : QObject(parent) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    m_dark = s.value("appearance/dark", true).toBool();
    m_accent = s.value("appearance/accent", m_accent).toString();
    m_glassAlpha = s.value("appearance/glassAlpha", m_glassAlpha).toDouble();
    m_reduceTransparency = s.value("a11y/reduceTransparency", false).toBool();
    m_reduceMotion = s.value("a11y/reduceMotion", false).toBool();
}
void GlassPreferences::save() {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.setValue("appearance/dark", m_dark);
    s.setValue("appearance/accent", m_accent);
    s.setValue("appearance/glassAlpha", m_glassAlpha);
    s.setValue("a11y/reduceTransparency", m_reduceTransparency);
    s.setValue("a11y/reduceMotion", m_reduceMotion);
    emit changed();
}
void GlassPreferences::setDark(bool v) { if (m_dark != v) { m_dark = v; save(); } }
void GlassPreferences::setAccent(const QString& v) { if (m_accent != v) { m_accent = v; save(); } }
void GlassPreferences::setGlassAlpha(double v) { if (m_glassAlpha != v) { m_glassAlpha = v; save(); } }
void GlassPreferences::setReduceTransparency(bool v) { if (m_reduceTransparency != v) { m_reduceTransparency = v; save(); } }
void GlassPreferences::setReduceMotion(bool v) { if (m_reduceMotion != v) { m_reduceMotion = v; save(); } }
