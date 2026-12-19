#include "dictation.h"
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

namespace GlassDictation {

QString languageCode(const QString& lang) {
    const QString code = lang.trimmed().toLower();
    if (code == QStringLiteral("en") || code == QStringLiteral("hi")
        || code == QStringLiteral("mr"))
        return code;
    return QString();
}

QString recorderCandidate() { return QStringLiteral("pw-record"); }
QString recogniserCandidate() { return QStringLiteral("whisper-cli"); }

bool isEnglishOnlyModel(const QString& modelPath) {
    // ggml-<size>.en.bin, optionally with a quantisation
    // suffix: ggml-base.en-q5_1.bin.
    static const QRegularExpression re(
        QStringLiteral("^ggml-.+\\.en(-[^.]+)?\\.bin$"),
        QRegularExpression::CaseInsensitiveOption);
    return re.match(QFileInfo(modelPath).fileName()).hasMatch();
}

bool modelSupports(const QString& modelPath, const QString& lang) {
    const QString code = languageCode(lang);
    if (code.isEmpty() || code == QStringLiteral("en")) return true;
    return !isEnglishOnlyModel(modelPath);
}

QStringList modelCandidates(const QStringList& fileNames) {
    QStringList models;
    for (const QString& name : fileNames) {
        if (name.startsWith(QStringLiteral("ggml-"))
            && name.endsWith(QStringLiteral(".bin")))
            models << name;
    }
    std::sort(models.begin(), models.end(),
              [](const QString& a, const QString& b) {
                  const bool aEn = isEnglishOnlyModel(a);
                  const bool bEn = isEnglishOnlyModel(b);
                  if (aEn != bEn) return bEn; // multilingual first
                  return a < b;
              });
    return models;
}

namespace {
QString toolName(const QString& tool) {
    return QFileInfo(tool).fileName();
}
// A relative path starting with '-' would be read as a flag.
QString guardedPath(const QString& path) {
    return path.startsWith(QLatin1Char('-'))
        ? QStringLiteral("./") + path
        : path;
}
} // namespace

Command recordCommandFor(const QString& tool, const QString& wavPath) {
    if (toolName(tool) != recorderCandidate()) return {};
    const QString path = wavPath.trimmed();
    if (path.isEmpty()) return {};
    Command cmd;
    cmd.program = tool;
    // Same capture the shell dictation uses: whisper.cpp
    // wants 16 kHz mono; pw-record infers WAV from .wav.
    cmd.arguments << QStringLiteral("--rate") << QStringLiteral("16000")
                  << QStringLiteral("--channels") << QStringLiteral("1")
                  << guardedPath(path);
    return cmd;
}

Command transcribeCommandFor(const QString& tool,
                             const QString& modelPath,
                             const QString& wavPath,
                             const QString& lang) {
    if (toolName(tool) != recogniserCandidate()) return {};
    const QString model = modelPath.trimmed();
    const QString wav = wavPath.trimmed();
    if (model.isEmpty() || wav.isEmpty()) return {};
    if (!modelSupports(model, lang)) return {};
    Command cmd;
    cmd.program = tool;
    cmd.arguments << QStringLiteral("-m") << guardedPath(model)
                  << QStringLiteral("-f") << guardedPath(wav);
    const QString code = languageCode(lang);
    if (!code.isEmpty())
        cmd.arguments << QStringLiteral("-l") << code;
    // -nt: no timestamps, -np: no progress chatter; what is
    // left on stdout is the transcript.
    cmd.arguments << QStringLiteral("-nt") << QStringLiteral("-np");
    return cmd;
}

QString cleanTranscript(const QString& raw) {
    QString text = raw;
    // Whisper annotates non-speech in brackets or parentheses
    // ("[BLANK_AUDIO]", "[MUSIC PLAYING]", "(silence)"); those
    // are notes about the audio, not words anyone said. Only
    // annotation-shaped spans go — all-caps/underscore tags or
    // a known non-speech word — so bracketed speech the model
    // chose to punctuate that way is kept as heard.
    static const QRegularExpression annotation(
        QStringLiteral("[\\[(][^\\]()]*[\\])]"));
    static const QRegularExpression tag(
        QStringLiteral("^(blank[ _]audio|silence|music|noise|"
                       "applause|laughter|inaudible|"
                       "foreign language)$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression capsTag(
        QStringLiteral("^[A-Z][A-Z_ ]*[A-Z]$"));
    QString kept;
    qsizetype at = 0;
    auto it = annotation.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        kept += text.mid(at, m.capturedStart() - at);
        const QString inner =
            m.captured(0).mid(1, m.capturedLength() - 2).trimmed();
        const bool tagShaped = tag.match(inner).hasMatch()
            || capsTag.match(inner).hasMatch();
        if (!tagShaped) kept += m.captured(0);
        at = m.capturedEnd();
    }
    kept += text.mid(at);
    return kept.simplified();
}

} // namespace GlassDictation
