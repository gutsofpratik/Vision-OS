#pragma once
#include <QString>
#include <QStringList>

// Security batch691: the dictation transcript handed to wtype
// must be typed as text, never parsed as a wtype option.
// wtype's grammar is [OPTION_OR_TEXT]... -- [TEXT]... with
// -M/-m modifier press/release, -P/-p/-k named keys, -d/-s
// timing, and a bare "-" meaning "read text to type from
// stdin" (wtype(1)). Passing the transcript as the sole argv
// meant a transcript that is exactly "-" made wtype read the
// shell's stdin -- blocking to the run timeout, or typing
// whatever that stdin carried into the focused app -- and
// option-shaped transcripts ("-k", "-M", "-s", ...) were
// consumed as options instead of being typed. The documented
// "--" separator makes every following argv plain text.
namespace GlassDictation {

inline QStringList wtypeArguments(const QString& text) {
    return {QStringLiteral("--"), text};
}

} // namespace GlassDictation
