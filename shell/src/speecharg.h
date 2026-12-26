#pragma once
#include <QString>

// Security batch686: text handed to spd-say/espeak-ng/espeak as
// the final argv must never be parsed as a tool option. Shell
// speech text is attacker-influenced -- a notification summary
// any session-bus app supplies (speakAnnouncement), or text
// selected on a web page / typed for type-to-speak
// (SystemController::speakText). Dash-leading text reached the
// tools bare: espeak "-f/etc/passwd" reads and speaks that
// file, "-w<path>" writes/truncates a WAV at that path,
// spd-say "-S" cancels speech. Neither tool is trusted with a
// bare "--" separator here; a leading space stops dash-leading
// text being read as a flag and is inaudible. Same guard as
// Translate GlassSpeech::guarded and Photos batch188.
namespace GlassShellSpeech {
inline QString guardedSpeechArgument(const QString& text) {
    return text.startsWith(QLatin1Char('-'))
        ? QStringLiteral(" ") + text
        : text;
}
} // namespace GlassShellSpeech
