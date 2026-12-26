#include "grouping.h"

namespace grouping {

QString normalisedKey(const QString& key) {
    const QString k = key.trimmed().toLower();
    if (k == QStringLiteral("name") || k == QStringLiteral("kind")
        || k == QStringLiteral("modified") || k == QStringLiteral("added")
        || k == QStringLiteral("size")
        || k == QStringLiteral("tags"))
        return k;
    return QStringLiteral("none");
}

static QString nameLabel(const QString& name) {
    // First letter of the name, upper-cased; leading dots (hidden
    // files) and punctuation/digits fall into "#" so ".config"
    // groups with the other non-letter names, not under "C".
    if (name.isEmpty()) return QStringLiteral("#");
    const QChar c = name.at(0);
    // Astral-plane letters arrive as a surrogate pair: the high
    // surrogate alone is not a letter, so decode the code point
    // instead of filing every such name under "#".
    if (c.isHighSurrogate() && name.size() > 1
        && name.at(1).isLowSurrogate()) {
        const char32_t cp = QChar::surrogateToUcs4(c, name.at(1));
        if (!QChar::isLetter(cp)) return QStringLiteral("#");
        const char32_t up = QChar::toUpper(cp);
        return QString::fromUcs4(&up, 1);
    }
    if (!c.isLetter()) return QStringLiteral("#");
    // Backend batch1023: an accented Latin letter groups under
    // its ASCII base letter, on the A-Z ladder rankFor promises.
    // Before, composed "Émile" grouped under "É" (sorting after
    // Z) while the decomposed spelling E + combining acute
    // grouped under "E" -- one visible name, two groups, split
    // by byte encoding. Only a canonical decomposition whose
    // base is an ASCII letter and whose remainder is combining
    // marks folds (É/Á/Å/Ñ/Ü/Ç/İ -> E/A/A/N/U/C/I); letters
    // with no ASCII base (Ø, Æ, ß, Greek, Cyrillic Й, Hangul
    // syllables) keep their own group, never a transliteration.
    const QString decomposed =
        QString(c).normalized(QString::NormalizationForm_D);
    if (decomposed.size() > 1) {
        const QChar base = decomposed.at(0);
        bool marksOnly = base.unicode() < 0x80 && base.isLetter();
        for (int i = 1; marksOnly && i < decomposed.size(); ++i) {
            const QChar::Category cat = decomposed.at(i).category();
            marksOnly = cat == QChar::Mark_NonSpacing
                || cat == QChar::Mark_SpacingCombining
                || cat == QChar::Mark_Enclosing;
        }
        if (marksOnly) return QString(base.toUpper());
    }
    return QString(c.toUpper());
}

static QString dateLabel(const QDateTime& date,
                             const QDateTime& now) {
    // No valid "now" means no bucket can be claimed: daysTo() on
    // an invalid date returns 0, which fabricated "Today".
    if (!date.isValid() || !now.isValid())
        return QStringLiteral("Unknown Date");
    // Calendar-day distance, not 24-hour distance: a file touched
    // at 23:59 yesterday is "Yesterday" at 00:01 today (Finder
    // buckets by day, and a 24h window would call it "Today").
    // Future dates (clock skew, extracted archives) count as
    // Today rather than falling off the end of the list.
    const qint64 days = date.date().daysTo(now.date());
    if (days <= 0) return QStringLiteral("Today");
    if (days == 1) return QStringLiteral("Yesterday");
    if (days <= 7) return QStringLiteral("Previous 7 Days");
    if (days <= 30) return QStringLiteral("Previous 30 Days");
    if (date.date().year() == now.date().year())
        return QStringLiteral("This Year");
    return QStringLiteral("Earlier");
}

static QString sizeLabel(bool isDir, qint64 sizeBytes) {
    if (isDir) return QStringLiteral("Folders");
    // A negative size is unknown (crafted archive listing, failed
    // stat), never a claim that the file is empty.
    if (sizeBytes < 0) return QStringLiteral("Unknown Size");
    if (sizeBytes == 0) return QStringLiteral("Zero Bytes");
    if (sizeBytes < 100 * 1024) return QStringLiteral("Small (< 100 KB)");
    if (sizeBytes < 10 * 1024 * 1024)
        return QStringLiteral("Medium (< 10 MB)");
    if (sizeBytes < 100 * 1024 * 1024)
        return QStringLiteral("Large (< 100 MB)");
    return QStringLiteral("Huge (≥ 100 MB)");
}

// Preset tag colours in Finder order (the same seven the
// inspector offers); index in this list is the group rank.
static const QStringList& presetTags() {
    static const QStringList presets = {
        QStringLiteral("Red"), QStringLiteral("Orange"),
        QStringLiteral("Yellow"), QStringLiteral("Green"),
        QStringLiteral("Blue"), QStringLiteral("Purple"),
        QStringLiteral("Grey")};
    return presets;
}
// One stored tag as a group header may show it. Tags come from a
// hand-writable xattr, so bidi/format characters (which reorder
// or blank the header text) are stripped and control/line-break
// characters become a space; ZWJ/ZWNJ stay, they carry real
// script and emoji joining. A tag with nothing visible left is
// no tag at all for grouping.
static QString cleanTag(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    bool visible = false;
    for (const QChar c : raw) {
        if (c == QChar(0x200C) || c == QChar(0x200D)) {
            out += c;
            continue;
        }
        const QChar::Category cat = c.category();
        if (cat == QChar::Other_Format) continue;
        if (cat == QChar::Other_Control
            || cat == QChar::Separator_Line
            || cat == QChar::Separator_Paragraph) {
            out += QLatin1Char(' ');
            continue;
        }
        out += c;
        if (!c.isSpace()) visible = true;
    }
    return visible ? out.simplified() : QString();
}

static QString tagsLabel(const QStringList& tags) {
    // Earliest tag in Finder order wins: preset colours first
    // (canonical spelling, so "red" and "Red" share one group),
    // then the alphabetically first custom tag as stored.
    // Blank/duplicate entries in a hand-written xattr are ignored.
    // One pass, so the order tags happen to be stored in never
    // decides the group — including custom tags that differ only
    // by case, where the case-sensitive order breaks the tie.
    int bestPreset = -1;
    QString custom;
    for (const QString& raw : tags) {
        const QString tag = cleanTag(raw);
        if (tag.isEmpty()) continue;
        int preset = -1;
        for (int i = 0; i < presetTags().size(); ++i)
            if (tag.compare(presetTags().at(i),
                            Qt::CaseInsensitive) == 0) {
                preset = i;
                break;
            }
        if (preset >= 0) {
            if (bestPreset < 0 || preset < bestPreset)
                bestPreset = preset;
            continue;
        }
        const int ci = custom.isEmpty()
            ? -1 : tag.compare(custom, Qt::CaseInsensitive);
        if (custom.isEmpty() || ci < 0
            || (ci == 0 && tag.compare(custom) < 0))
            custom = tag;
    }
    if (bestPreset >= 0) return presetTags().at(bestPreset);
    if (custom.isEmpty()) return QStringLiteral("No Tags");
    // A real tag literally named "No Tags" (any case, with any
    // number of the disambiguating suffixes already on it) is a
    // tagged group, never the untagged one it would merge into.
    QString probe = custom.toLower();
    if (probe.startsWith(QStringLiteral("no tags"))) {
        probe = probe.mid(7);
        while (probe.startsWith(QStringLiteral(" (tag)")))
            probe = probe.mid(6);
        if (probe.isEmpty()) custom += QStringLiteral(" (tag)");
    }
    return custom;
}

QString labelFor(const QString& key, const QString& name,
                 const QString& kind, bool isDir, qint64 sizeBytes,
                 const QDateTime& date, const QDateTime& now,
                 const QStringList& tags) {
    const QString k = normalisedKey(key);
    if (k == QStringLiteral("tags")) return tagsLabel(tags);
    if (k == QStringLiteral("name")) return nameLabel(name);
    if (k == QStringLiteral("kind"))
        return kind.isEmpty() ? QStringLiteral("File") : kind;
    if (k == QStringLiteral("modified") || k == QStringLiteral("added"))
        return dateLabel(date, now);
    if (k == QStringLiteral("size")) return sizeLabel(isDir, sizeBytes);
    return {};
}

int rankFor(const QString& key, const QString& label) {
    const QString k = normalisedKey(key);
    if (k == QStringLiteral("name"))
        return label == QStringLiteral("#") ? 1 : 0;
    if (k == QStringLiteral("kind"))
        return label == QStringLiteral("Folder") ? 0 : 1;
    if (k == QStringLiteral("modified")
            || k == QStringLiteral("added")) {
        if (label == QStringLiteral("Today")) return 0;
        if (label == QStringLiteral("Yesterday")) return 1;
        if (label == QStringLiteral("Previous 7 Days")) return 2;
        if (label == QStringLiteral("Previous 30 Days")) return 3;
        if (label == QStringLiteral("This Year")) return 4;
        if (label == QStringLiteral("Earlier")) return 5;
        return 6; // Unknown Date
    }
    if (k == QStringLiteral("tags")) {
        const int preset = presetTags().indexOf(label);
        if (preset >= 0) return preset;
        // Custom tags share a rank and order A–Z by label text;
        // untagged items always come last.
        return label == QStringLiteral("No Tags")
            ? int(presetTags().size()) + 1
            : int(presetTags().size());
    }
    if (k == QStringLiteral("size")) {
        if (label == QStringLiteral("Folders")) return 0;
        if (label == QStringLiteral("Zero Bytes")) return 1;
        if (label.startsWith(QStringLiteral("Small"))) return 2;
        if (label.startsWith(QStringLiteral("Medium"))) return 3;
        if (label.startsWith(QStringLiteral("Large"))) return 4;
        if (label.startsWith(QStringLiteral("Huge"))) return 5;
        return 6; // Unknown Size, last like Unknown Date
    }
    return 0;
}

} // namespace grouping
