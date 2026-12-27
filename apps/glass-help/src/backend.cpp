#include "backend.h"
namespace {
QVariantMap topic(const QString& title, const QString& body) {
    return {{QStringLiteral("title"), title}, {QStringLiteral("body"), body}};
}
} // namespace
HelpBackend::HelpBackend(QObject* parent) : QObject(parent) {
    m_topics = {
        topic(QStringLiteral("Welcome to Vision"),
            QStringLiteral("Vision is a Linux-based desktop with an original "
            "Liquid Glass-inspired design: translucent panels, a Dock, a menu bar, "
            "and first-party apps that all share one look (13px density, traffic-light "
            "window buttons, blue switches).\n\nIt is under active development. Some "
            "apps are deep, some are honest first versions, and each app says plainly "
            "what is not built yet instead of pretending.")),
        topic(QStringLiteral("Desktop, Dock and windows"),
            QStringLiteral("The Dock holds your apps; the menu bar sits at the top. "
            "Windows use traffic lights: red closes, yellow minimises, green zooms "
            "(maximise/restore).\n\nGlass appearance (light/dark, accent, transparency) "
            "is set in Settings and shared by every Glass app.")),
        topic(QStringLiteral("Your apps"),
            QStringLiteral("First-party apps today: Files, Settings, Terminal, Text, "
            "Calculator, Screenshot, Activity Monitor, Store, Photos, Archive, "
            "Calendar, Notes, Clock, Music, Camera, Reminders, Contacts, Mail, "
            "Browser, Books, Translate, Passwords, Voice Memos, Stickies, "
            "Dictionary, Font Book and this Help.\n\nMore are on the way toward the "
            "full set. An app that is not finished yet labels its gaps in its own "
            "window.")),
        topic(QStringLiteral("Your data stays local"),
            QStringLiteral("Glass apps store their data on this device (in each app's "
            "data folder) unless an app clearly says otherwise. Notes, Calendar, "
            "Reminders, Contacts, Stickies and your Dictionary words are local files.\n\n"
            "Cloud sync is not built yet. Passwords is not encrypted yet and says so "
            "in big letters — do not store real secrets there until encryption lands.")),
        topic(QStringLiteral("Books, Dictionary and Translate"),
            QStringLiteral("Books reads .txt and .md files from your ~/Books folder; "
            "EPUB/PDF reading is not built yet.\n\nDictionary uses the system wordlist "
            "when one is installed (spelling only, no definitions) plus words you add "
            "yourself.\n\nTranslate is a small offline English–Hindi word dictionary. "
            "It is word-by-word, not sentence translation, and unknown words are "
            "marked rather than guessed.")),
        topic(QStringLiteral("Voice Memos"),
            QStringLiteral("Voice Memos records real WAV files to ~/Recordings using "
            "PipeWire (pw-record) or ALSA (arecord). If neither is available, or no "
            "microphone produces audio, the app shows the error instead of faking a "
            "recording.\n\nPlayback inside the app is not built yet; open memos from "
            "Files.")),
        topic(QStringLiteral("Running other apps"),
            QStringLiteral("Vision aims to run Linux apps natively, Android apps "
            "through a compatibility lane, and Windows apps through Wine/Proton. "
            "macOS app support is experimental and limited.\n\nNo compatibility lane "
            "is 100%: if an app does not run, that is a real limit, not a setting "
            "you missed.")),
        topic(QStringLiteral("Troubleshooting"),
            QStringLiteral("An empty app usually means empty data, not a crash: "
            "Glass apps never seed fake content. Check the note inside the app — it "
            "names the folder or tool it needs.\n\nIf a recording fails, check the "
            "microphone is connected and unmuted. If fonts look wrong, open Font "
            "Book to see what is actually installed.")),
        topic(QStringLiteral("About this build"),
            QStringLiteral("Vision v0.1 development build. First-party apps are "
            "Qt6/QML on the shared glass-ui toolkit, with original icons and "
            "legally licensed fonts only (Inter, Noto, JetBrains Mono).\n\nThis "
            "handbook works fully offline and describes the system as it is, "
            "including the unfinished parts.")),
    };
}
namespace {
// Backend batch1188 (helpfold1188): batch843 tokenised on
// whitespace only and compared each word raw, so punctuation
// joining words defeated the match -- "voice-memos" missed
// "Voice Memos", "english-hindi" missed the en-dash body,
// "qt6-qml" missed "Qt6/QML", "voice_memos"/"dock/windows"
// found nothing. Fold both sides Books-style: case-fold, NFD,
// combining marks dropped after Latin bases only (a Hindi mark
// is part of the word), Latin expansions, and punctuation /
// symbols as word separators. Token semantics (every word must
// substring-match title or body) are unchanged; a punctuation-
// only query folds to no words and matches nothing.
QString helpSearchKey(const QString& in) {
    const QString decomposed =
        in.toCaseFolded().normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (!latinBase) out += c;
            continue;
        }
        if (!c.isLetterOrNumber()) {
            if (!out.isEmpty() && !out.endsWith(QLatin1Char(' ')))
                out += QLatin1Char(' ');
            lastBase = 0;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break;
        case 0x0153: out += QStringLiteral("oe"); break;
        case 0x00df: out += QStringLiteral("ss"); break;
        case 0x00f8: out += QLatin1Char('o'); break;
        case 0x0111: out += QLatin1Char('d'); break;
        case 0x0142: out += QLatin1Char('l'); break;
        case 0x00fe: out += QStringLiteral("th"); break;
        case 0x00f0: out += QLatin1Char('d'); break;
        case 0x0131: out += QLatin1Char('i'); break;
        default: out += c; break;
        }
    }
    return out.trimmed();
}
} // namespace
QVariantList HelpBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_topics;
    // Backend batch843: match every word, not the whole query
    // as one substring ("memo recording" / "dock windows").
    // Batch1188 folds punctuation to separators first, so
    // "voice-memos" tokenises like "voice memos".
    const QStringList words = helpSearchKey(query).split(
        QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) return {};
    QVariantList out;
    for (const QVariant& v : m_topics) {
        const QVariantMap m = v.toMap();
        const QString title = helpSearchKey(
            m.value(QStringLiteral("title")).toString());
        const QString body = helpSearchKey(
            m.value(QStringLiteral("body")).toString());
        bool all = true;
        for (const QString& word : words) {
            if (!title.contains(word) && !body.contains(word)) {
                all = false;
                break;
            }
        }
        if (all) out << v;
    }
    return out;
}
