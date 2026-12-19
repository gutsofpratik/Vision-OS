#pragma once
// Accessibility rows Settings writes to the shared store
// (Team1PersonalPane getPref/setPref): a11y/<row-key> in
// QSettings("GlassOS", "glass-ui") (~/.config/GlassOS/glass-ui.conf),
// with the pane's migration fallback to the Settings-local store
// ("GlassOS"/"glass-settings", glass-settings-team1/<row-key>) for
// values saved before the shared store existed. Consumers in the
// shell and apps mirror both reads exactly through here, so a row
// and its consumer can never disagree about where the value lives.
#include <QSettings>
#include <QString>
#include <QVariant>

namespace GlassA11y {

// Row keys (Settings > Accessibility), spelled once.
inline QString audioDescriptionsKey() {
    return QStringLiteral("accessibility-audio-descriptions");
}
inline QString switchControlKey() {
    return QStringLiteral("accessibility-switch-control");
}
inline QString preferCaptionsKey() {
    return QStringLiteral("a11y-captions-prefer-closed-captions-"
                          "and-subtitles");
}

// QSettings may hand back a bool or the strings "true"/"false"
// (the shell checks both); anything unrecognised keeps fallback.
inline bool boolFromValue(const QVariant& value, bool fallback) {
    if (!value.isValid() || value.isNull()) return fallback;
    if (value.typeId() == QMetaType::Bool) return value.toBool();
    const QString s = value.toString().trimmed().toLower();
    if (s == QStringLiteral("true") || s == QStringLiteral("1"))
        return true;
    if (s == QStringLiteral("false") || s == QStringLiteral("0"))
        return false;
    return fallback;
}

// Shared store first, Settings-local migration fallback second,
// exactly as the Settings pane reads its own a11y rows.
inline bool readBool(const QString& rowKey, bool fallback = false) {
    const QVariant shared =
        QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"))
            .value(QStringLiteral("a11y/") + rowKey);
    if (shared.isValid()) return boolFromValue(shared, fallback);
    const QVariant local =
        QSettings(QStringLiteral("GlassOS"),
                  QStringLiteral("glass-settings"))
            .value(QStringLiteral("glass-settings-team1/") + rowKey);
    return boolFromValue(local, fallback);
}

} // namespace GlassA11y
