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
    if (!c.isLetter()) return QStringLiteral("#");
    return QString(c.toUpper());
}

static QString dateLabel(const QDateTime& date,
                             const QDateTime& now) {
    if (!date.isValid()) return QStringLiteral("Unknown Date");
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
    if (sizeBytes <= 0) return QStringLiteral("Zero Bytes");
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
static QString tagsLabel(const QStringList& tags) {
    // Earliest tag in Finder order wins: preset colours first
    // (canonical spelling, so "red" and "Red" share one group),
    // then the alphabetically first custom tag as stored.
    // Blank/duplicate entries in a hand-written xattr are ignored.
    // Presets first, scanned in Finder order so the order tags
    // happen to be stored in never decides the group.
    for (const QString& preset : presetTags())
        for (const QString& raw : tags)
            if (raw.trimmed().compare(preset, Qt::CaseInsensitive) == 0)
                return preset;
    QString custom;
    for (const QString& raw : tags) {
        const QString tag = raw.trimmed();
        if (tag.isEmpty()) continue;
        if (custom.isEmpty()
            || tag.compare(custom, Qt::CaseInsensitive) < 0)
            custom = tag;
    }
    return custom.isEmpty() ? QStringLiteral("No Tags") : custom;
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
        return 5; // Huge
    }
    return 0;
}

} // namespace grouping
