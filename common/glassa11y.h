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

namespace detail {
// Backend batch773: whether a stored value is a choice at all.
// readBool used to treat any present shared value as the answer,
// so an unrecognised one ("maybe", 2, a list) shadowed the real
// Settings-local migration value behind it and the consumer
// (Photos audio descriptions, Music prefer-captions) silently
// read the fallback instead of the user's stored choice.
inline bool recognisedBool(const QVariant& value, bool* out) {
    if (!value.isValid() || value.isNull()) return false;
    if (value.typeId() == QMetaType::Bool) {
        *out = value.toBool();
        return true;
    }
    const QString s = value.toString().trimmed().toLower();
    if (s == QStringLiteral("true") || s == QStringLiteral("1")) {
        *out = true;
        return true;
    }
    if (s == QStringLiteral("false") || s == QStringLiteral("0")) {
        *out = false;
        return true;
    }
    return false;
}
} // namespace detail

// Shared store first, Settings-local migration fallback second,
// exactly as the Settings pane reads its own a11y rows. Only a
// recognised shared value wins; junk there falls through to the
// local value instead of masking it (batch773).
inline bool readBool(const QString& rowKey, bool fallback = false) {
    bool value = fallback;
    const QVariant shared =
        QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"))
            .value(QStringLiteral("a11y/") + rowKey);
    if (detail::recognisedBool(shared, &value)) return value;
    const QVariant local =
        QSettings(QStringLiteral("GlassOS"),
                  QStringLiteral("glass-settings"))
            .value(QStringLiteral("glass-settings-team1/") + rowKey);
    if (detail::recognisedBool(local, &value)) return value;
    return fallback;
}

} // namespace GlassA11y
