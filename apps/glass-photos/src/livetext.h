#pragma once
#include <QString>
#include <QStringList>
#include <QVariant>
// Live Text (Settings > Language & Region > Live Text, key
// language-live-text) enforced in Photos. The Settings row's
// language- prefix puts it in the shared customize/* store
// (QSettings "GlassOS"/"glass-ui", ~/.config/GlassOS/glass-ui.conf;
// see Team1PersonalPane getPref/setPref), with Settings' own
// migration fallback to the Settings-local store
// ("GlassOS"/"glass-settings", glass-settings-team1/<key>) for
// values saved before the shared store existed. Photos mirrors
// both reads exactly, default ON (the row's default).
//
// Recognition is the system tesseract CLI, never a bundled or
// faked engine: languages come from `tesseract --list-langs` at
// runtime, so Hindi/Marathi are only offered when their
// traineddata is really installed.
namespace GlassLiveText {

// Shared-store key for the Settings toggle.
inline QString sharedKey() {
    return QStringLiteral("customize/language-live-text");
}
// Settings-local migration key (category/key as prefGet spells it).
inline QString localCategory() {
    return QStringLiteral("glass-settings-team1");
}
inline QString localKey() { return QStringLiteral("language-live-text"); }

// QSettings may hand back a bool or the strings "true"/"false"
// (the shell checks both); anything unrecognised keeps fallback.
bool enabledFromValue(const QVariant& value, bool fallback = true);

// Parse `tesseract --list-langs` output: a header line
// ("List of available languages in ... (3):") then one code per
// line. Codes never contain spaces; header/blank lines drop out.
QStringList parseListLangs(const QString& output);

// Tesseract code for a locale name ("hi_IN" -> "hin",
// "mr_IN" -> "mar", "en_IN" -> "eng"); "" when we have no
// mapping worth claiming.
QString localeTesseractCode(const QString& localeName);

// Languages to recognise with, from what is installed: the
// locale's language first, then English, then Hindi and Marathi
// when their traineddata is present (photos here routinely mix
// scripts). "osd" is orientation data, not a language, and is
// never selected. Empty when nothing usable is installed.
QStringList chooseLanguages(const QStringList& installed,
                            const QString& localeName);

// Honest failure text: names the missing tool and the install
// fix (Arch package names; Vision OS is pacman-based).
QString notInstalledMessage();
// Installed, but none of eng/hin/mar (or the locale language).
QString noLanguageMessage(const QStringList& installed);

} // namespace GlassLiveText
