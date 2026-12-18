#include "backend.h"
#include <QDateTime>
#include <algorithm>

#include <QColor>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickTextDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>
#include <QTextListFormat>
#include <QTextTable>
#include <QTextTableFormat>
#include <QUuid>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QUrl>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();
    QJsonParseError e;
    auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        // Never let a later save silently destroy a corrupt-but-recoverable
        // file: move it aside first (empty file = fresh start, no backup).
        if (!raw.trimmed().isEmpty())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
QString nowIso() { return QDateTime::currentDateTime().toString(Qt::ISODate); }
const QString kHome = QStringLiteral("Notes");
QString attachmentDir(const QString& noteId) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/attachments/") + noteId;
    QDir().mkpath(dir); return dir;
}
void deleteAttachments(const QVariantMap& m) {
    QDir(attachmentDir(m.value(QStringLiteral("id")).toString())).removeRecursively();
}
bool isPseudo(const QString& f) {
    return f == QStringLiteral("All Notes") || f == QStringLiteral("Pinned")
        || f == QStringLiteral("Recently Deleted");
}
} // namespace

NotesBackend::NotesBackend(QObject* parent) : QObject(parent) {
    for (const QVariant& v : loadList(QStringLiteral("folders.json"))) {
        const QString name = v.toString().trimmed();
        if (!name.isEmpty() && !isPseudo(name) && !m_folders.contains(name))
            m_folders << name;
    }
    if (!m_folders.contains(kHome)) m_folders.prepend(kHome);
    for (const QVariant& v : loadList(QStringLiteral("notes.json"))) {
        QVariantMap m = v.toMap();
        if (!m.contains(QStringLiteral("folder"))
            || !m_folders.contains(m.value(QStringLiteral("folder")).toString()))
            m[QStringLiteral("folder")] = kHome;
        if (!m.contains(QStringLiteral("deleted"))) m[QStringLiteral("deleted")] = false;
        if (!m.contains(QStringLiteral("created")))
            m[QStringLiteral("created")] = m.value(QStringLiteral("updated"));
        m_notes << m;
    }
    sortNotes(); // pinned first even before the first save
}
void NotesBackend::sortNotes() {
    std::stable_sort(m_notes.begin(), m_notes.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap ma = a.toMap(), mb = b.toMap();
        const bool da = ma.value(QStringLiteral("deleted")).toBool();
        const bool db = mb.value(QStringLiteral("deleted")).toBool();
        if (da != db) return db;
        const bool pa = ma.value(QStringLiteral("pinned")).toBool();
        const bool pb = mb.value(QStringLiteral("pinned")).toBool();
        if (!da && pa != pb) return pa;
        return ma.value(QStringLiteral("updated")).toString()
             > mb.value(QStringLiteral("updated")).toString();
    });
}
QString NotesBackend::plainText(const QString& body) const {
    if (!body.contains(QLatin1Char('<'))) return body;
    QTextDocument doc;
    doc.setHtml(body);
    return doc.toPlainText();
}
QVariantMap NotesBackend::enriched(const QVariantMap& m) const {
    QVariantMap out = m;
    QString plain = plainText(m.value(QStringLiteral("body")).toString());
    plain.replace(QRegularExpression(QStringLiteral("\\s+")), QStringLiteral(" "));
    out[QStringLiteral("preview")] = plain.trimmed().left(160);
    return out;
}
QVariantList NotesBackend::notes() const {
    QVariantList out;
    for (const QVariant& v : m_notes) out << enriched(v.toMap());
    return out;
}
void NotesBackend::persist() {
    sortNotes();
    m_error = saveList(QStringLiteral("notes.json"), m_notes)
        ? QString() : QStringLiteral("Could not write notes.json in the app data folder.");
    emit changed();
}
void NotesBackend::persistFolders() {
    QVariantList list;
    for (const QString& f : m_folders) list << f;
    if (!saveList(QStringLiteral("folders.json"), list))
        m_error = QStringLiteral("Could not write folders.json in the app data folder.");
    else
        m_error.clear();
    emit changed();
}
QString NotesBackend::createNote(const QString& folder) {
    const QString id = newId();
    m_notes.prepend(QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("title"), QString()},
        {QStringLiteral("body"), QString()},
        {QStringLiteral("folder"), m_folders.contains(folder) ? folder : kHome},
        {QStringLiteral("pinned"), false}, {QStringLiteral("deleted"), false},
        {QStringLiteral("created"), nowIso()}, {QStringLiteral("updated"), nowIso()}});
    persist();
    return id;
}
void NotesBackend::updateNote(const QString& id, const QString& title, const QString& body) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        if (m.value(QStringLiteral("title")).toString() == title
            && m.value(QStringLiteral("body")).toString() == body)
            return; // no-op: do not churn `updated` or re-sort under the typist
        m[QStringLiteral("title")] = title;
        m[QStringLiteral("body")] = body;
        m[QStringLiteral("updated")] = nowIso();
        v = m;
        break;
    }
    persist();
}
void NotesBackend::togglePin(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("pinned")] = !m.value(QStringLiteral("pinned")).toBool();
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::setFolder(const QString& id, const QString& folder) {
    if (!m_folders.contains(folder)) return;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("folder")] = folder;
            m[QStringLiteral("deleted")] = false;
            v = m; break;
        }
    }
    persist();
}
QString NotesBackend::duplicateNote(const QString& id) {
    for (const QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const QString title = m.value(QStringLiteral("title")).toString();
        m[QStringLiteral("id")] = newId();
        m[QStringLiteral("title")] = title.isEmpty()
            ? QStringLiteral("Untitled copy") : title + QStringLiteral(" copy");
        m[QStringLiteral("deleted")] = false;
        m[QStringLiteral("created")] = nowIso();
        m[QStringLiteral("updated")] = nowIso();
        QVariantList copied;
        for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
            QVariantMap a = av.toMap();
            const QString src = a.value(QStringLiteral("path")).toString();
            const QString dst = attachmentDir(m.value(QStringLiteral("id")).toString())
                + QLatin1Char('/') + QFileInfo(src).fileName();
            if (QFile::copy(src, dst)) { a[QStringLiteral("path")] = dst; copied << a; }
        }
        m[QStringLiteral("attachments")] = copied;
        m_notes.prepend(m);
        persist();
        return m.value(QStringLiteral("id")).toString();
    }
    return QString();
}
void NotesBackend::removeNote(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("deleted")] = true;
            m[QStringLiteral("updated")] = nowIso();
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::restoreNote(const QString& id) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("deleted")] = false;
            if (!m_folders.contains(m.value(QStringLiteral("folder")).toString()))
                m[QStringLiteral("folder")] = kHome;
            v = m; break;
        }
    }
    persist();
}
void NotesBackend::purgeNote(const QString& id) {
    for (int i = 0; i < m_notes.size(); ++i)
        if (m_notes[i].toMap().value(QStringLiteral("id")).toString() == id) {
            deleteAttachments(m_notes[i].toMap()); m_notes.removeAt(i); break;
        }
    persist();
}
void NotesBackend::emptyTrash() {
    for (const QVariant& v : m_notes)
        if (v.toMap().value(QStringLiteral("deleted")).toBool()) deleteAttachments(v.toMap());
    m_notes.erase(std::remove_if(m_notes.begin(), m_notes.end(),
        [](const QVariant& v) {
            return v.toMap().value(QStringLiteral("deleted")).toBool();
        }), m_notes.end());
    persist();
}
bool NotesBackend::createFolder(const QString& name) {
    const QString clean = name.trimmed().left(40);
    if (clean.isEmpty() || isPseudo(clean)) {
        m_error = QStringLiteral("That folder name cannot be used."); emit changed();
        return false;
    }
    for (const QString& f : m_folders)
        if (f.compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A folder with that name already exists.");
            emit changed(); return false;
        }
    m_folders << clean;
    persistFolders();
    return m_error.isEmpty();
}
bool NotesBackend::renameFolder(const QString& oldName, const QString& newName) {
    const QString clean = newName.trimmed().left(40);
    if (oldName == kHome || !m_folders.contains(oldName) || clean.isEmpty()
        || isPseudo(clean)) {
        m_error = QStringLiteral("That folder cannot be renamed to that name.");
        emit changed(); return false;
    }
    for (const QString& f : m_folders)
        if (f != oldName && f.compare(clean, Qt::CaseInsensitive) == 0) {
            m_error = QStringLiteral("A folder with that name already exists.");
            emit changed(); return false;
        }
    m_folders[m_folders.indexOf(oldName)] = clean;
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("folder")).toString() == oldName) {
            m[QStringLiteral("folder")] = clean; v = m;
        }
    }
    persistFolders();
    const QString folderError = m_error;
    persist();
    if (!folderError.isEmpty()) m_error = folderError;
    return m_error.isEmpty();
}
void NotesBackend::removeFolder(const QString& name) {
    if (name == kHome || !m_folders.contains(name)) return;
    m_folders.removeAll(name);
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("folder")).toString() == name) {
            m[QStringLiteral("folder")] = kHome; v = m;
        }
    }
    persistFolders();
    const QString folderError = m_error;
    persist();
    if (!folderError.isEmpty()) { m_error = folderError; emit changed(); }
}
int NotesBackend::folderCount(const QString& folder) const {
    int n = 0;
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        const bool deleted = m.value(QStringLiteral("deleted")).toBool();
        if (folder == QStringLiteral("Recently Deleted")) { if (deleted) ++n; }
        else if (deleted) continue;
        else if (folder == QStringLiteral("All Notes")) ++n;
        else if (folder == QStringLiteral("Pinned")) {
            if (m.value(QStringLiteral("pinned")).toBool()) ++n;
        } else if (m.value(QStringLiteral("folder")).toString() == folder) ++n;
    }
    return n;
}
QVariantList NotesBackend::search(const QString& query, const QString& folder) const {
    const QString q = query.trimmed();
    QVariantList out;
    for (const QVariant& v : m_notes) {
        const QVariantMap m = v.toMap();
        const bool deleted = m.value(QStringLiteral("deleted")).toBool();
        if (folder == QStringLiteral("Recently Deleted")) { if (!deleted) continue; }
        else if (deleted) continue;
        else if (folder == QStringLiteral("Pinned")) {
            if (!m.value(QStringLiteral("pinned")).toBool()) continue;
        } else if (folder != QStringLiteral("All Notes")
                   && m.value(QStringLiteral("folder")).toString() != folder) continue;
        if (!q.isEmpty()
            && !m.value(QStringLiteral("title")).toString().contains(q, Qt::CaseInsensitive)
            && !plainText(m.value(QStringLiteral("body")).toString())
                    .contains(q, Qt::CaseInsensitive)) {
            bool hit = false;
            for (const QVariant& av : m.value(QStringLiteral("attachments")).toList())
                hit = hit || av.toMap().value(QStringLiteral("name")).toString()
                                 .contains(q, Qt::CaseInsensitive);
            if (!hit) continue;
        }
        out << enriched(m);
    }
    return out;
}
QVariantMap NotesBackend::noteById(const QString& id) const {
    for (const QVariant& v : m_notes)
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return enriched(v.toMap());
    return {};
}

QVariantMap NotesBackend::addAttachment(const QString& id, const QString& url) {
    const QString src = QUrl(url).isLocalFile() ? QUrl(url).toLocalFile() : url;
    QFileInfo info(src);
    if (!info.isFile()) return {{QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("That file could not be read.")}};
    if (info.size() > 25 * 1024 * 1024) return {{QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("Attachments are limited to 25 MB.")}};
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        const QString aid = newId();
        const QString dst = attachmentDir(id) + QLatin1Char('/') + aid
            + QLatin1Char('-') + info.fileName();
        if (!QFile::copy(src, dst)) return {{QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("Could not copy the attachment.")}};
        QVariantMap a{{QStringLiteral("id"), aid}, {QStringLiteral("name"), info.fileName()},
            {QStringLiteral("mime"), QMimeDatabase().mimeTypeForFile(info).name()},
            {QStringLiteral("size"), info.size()}, {QStringLiteral("path"), dst}};
        QVariantList list = m.value(QStringLiteral("attachments")).toList();
        list << a; m[QStringLiteral("attachments")] = list;
        m[QStringLiteral("updated")] = nowIso(); v = m; persist();
        a[QStringLiteral("ok")] = true; return a;
    }
    return {{QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("Note not found.")}};
}
void NotesBackend::removeAttachment(const QString& id, const QString& attachmentId) {
    for (QVariant& v : m_notes) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != id) continue;
        QVariantList kept;
        for (const QVariant& av : m.value(QStringLiteral("attachments")).toList()) {
            const QVariantMap a = av.toMap();
            if (a.value(QStringLiteral("id")).toString() == attachmentId)
                QFile::remove(a.value(QStringLiteral("path")).toString());
            else kept << a;
        }
        m[QStringLiteral("attachments")] = kept;
        m[QStringLiteral("updated")] = nowIso(); v = m; persist(); return;
    }
}
void NotesBackend::formatSelection(QObject* document, int selStart,
                                   int selEnd, const QString& kind) {
    auto* quickDoc = qobject_cast<QQuickTextDocument*>(document);
    if (!quickDoc || !quickDoc->textDocument()) return;
    QTextDocument* doc = quickDoc->textDocument();
    QTextCursor cursor(doc);
    const int lo = qBound(0, qMin(selStart, selEnd), doc->characterCount());
    const int hi = qBound(0, qMax(selStart, selEnd), doc->characterCount());
    cursor.setPosition(lo);
    cursor.setPosition(hi, QTextCursor::KeepAnchor);
    const QTextCharFormat current = cursor.charFormat();

    if (kind == QStringLiteral("bold") || kind == QStringLiteral("italic")
        || kind == QStringLiteral("underline") || kind == QStringLiteral("strike")
        || kind == QStringLiteral("code")) {
        QTextCharFormat fmt;
        if (kind == QStringLiteral("bold"))
            fmt.setFontWeight(current.fontWeight() >= QFont::Bold
                              ? QFont::Normal : QFont::Bold);
        else if (kind == QStringLiteral("italic"))
            fmt.setFontItalic(!current.fontItalic());
        else if (kind == QStringLiteral("underline"))
            fmt.setFontUnderline(!current.fontUnderline());
        else if (kind == QStringLiteral("strike"))
            fmt.setFontStrikeOut(!current.fontStrikeOut());
        else
            fmt.setFontFamilies(QStringList{
                current.fontFamilies().toStringList().contains(QStringLiteral("JetBrains Mono"))
                    ? QStringLiteral("Inter")
                    : QStringLiteral("JetBrains Mono")});
        cursor.mergeCharFormat(fmt);
    } else if (kind == QStringLiteral("title")
               || kind == QStringLiteral("heading")
               || kind == QStringLiteral("body")) {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QTextCharFormat fmt;
        if (kind == QStringLiteral("title")) {
            fmt.setFontPointSize(20);
            fmt.setFontWeight(QFont::Bold);
            fmt.setFontFamilies(QStringList{QStringLiteral("Inter")});
        } else if (kind == QStringLiteral("heading")) {
            fmt.setFontPointSize(15);
            fmt.setFontWeight(QFont::Bold);
            fmt.setFontFamilies(QStringList{QStringLiteral("Inter")});
        } else {
            fmt.setFontPointSize(10.5); // ~14px at 96dpi, matches editor
            fmt.setFontWeight(QFont::Normal);
            fmt.setFontFamilies(QStringList{QStringLiteral("Inter")});
        }
        cursor.mergeCharFormat(fmt);
    } else if (kind == QStringLiteral("bullet")) {
        if (cursor.currentList()) {
            QTextBlockFormat blockFmt;
            blockFmt.setObjectIndex(-1);
            cursor.mergeBlockFormat(blockFmt);
        } else {
            QTextListFormat listFmt;
            listFmt.setStyle(QTextListFormat::ListDisc);
            listFmt.setIndent(1);
            cursor.createList(listFmt);
        }
    } else if (kind == QStringLiteral("quote")) {
        QTextBlockFormat blockFmt = cursor.blockFormat();
        const bool quoted = blockFmt.leftMargin() > 0;
        blockFmt.setLeftMargin(quoted ? 0 : 18);
        blockFmt.setRightMargin(quoted ? 0 : 18);
        cursor.mergeBlockFormat(blockFmt);
        QTextCharFormat fmt;
        fmt.setFontItalic(!quoted);
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        cursor.mergeCharFormat(fmt);
    } else if (kind == QStringLiteral("checklist")
               || kind == QStringLiteral("checkdone")) {
        cursor.setPosition(lo);
        cursor.movePosition(QTextCursor::StartOfBlock);
        const QString line = cursor.block().text();
        const QString open = QStringLiteral("☐ ");
        const QString done = QStringLiteral("☑ ");
        if (kind == QStringLiteral("checklist")) {
            if (line.startsWith(open) || line.startsWith(done)) {
                cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
                cursor.removeSelectedText();
            } else {
                cursor.insertText(open);
            }
        } else if (line.startsWith(open)) {
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            cursor.insertText(done);
        } else if (line.startsWith(done)) {
            cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, 2);
            cursor.insertText(open);
        } else {
            cursor.insertText(done);
        }
    } else if (kind == QStringLiteral("table")) {
        // Real 2x2 table at the cursor (macOS Notes inserts a table;
        // cells are editable rich text and round-trip through HTML).
        cursor.setPosition(hi);
        cursor.insertBlock();
        QTextTableFormat tableFmt;
        tableFmt.setBorder(1);
        tableFmt.setBorderBrush(QColor(0x8e, 0x8e, 0x93, 140));
        tableFmt.setCellPadding(7);
        tableFmt.setCellSpacing(0);
        tableFmt.setWidth(QTextLength(QTextLength::PercentageLength, 100));
        tableFmt.setColumnWidthConstraints(
            {QTextLength(QTextLength::PercentageLength, 50),
             QTextLength(QTextLength::PercentageLength, 50)});
        QTextTable* table = cursor.insertTable(2, 2, tableFmt);
        if (table) {
            for (int col = 0; col < 2; ++col) {
                QTextTableCell cell = table->cellAt(0, col);
                QTextCharFormat cellFmt = cell.format();
                cellFmt.setBackground(QColor(0x8e, 0x8e, 0x93, 36));
                cell.setFormat(cellFmt);
                QTextCharFormat fmt;
                fmt.setFontWeight(QFont::Bold);
                cell.firstCursorPosition().insertText(
                    QStringLiteral("Header"), fmt);
            }
        }
        cursor.insertBlock();
    } else if (kind.startsWith(QStringLiteral("table-"))) {
        // Row/column edits act on the table under the cursor; outside a
        // table they are a no-op (the menu labels say so).
        cursor.setPosition(lo);
        QTextTable* table = cursor.currentTable();
        if (!table) return;
        const QTextTableCell cell = table->cellAt(cursor);
        if (!cell.isValid()) return;
        if (kind == QStringLiteral("table-add-row"))
            table->insertRows(cell.row() + 1, 1);
        else if (kind == QStringLiteral("table-add-col"))
            table->insertColumns(cell.column() + 1, 1);
        else if (kind == QStringLiteral("table-del-row")
                 && table->rows() > 1)
            table->removeRows(cell.row(), 1);
        else if (kind == QStringLiteral("table-del-col")
                 && table->columns() > 1)
            table->removeColumns(cell.column(), 1);
    } else if (kind == QStringLiteral("numbered")) {
        if (cursor.currentList()) {
            QTextBlockFormat blockFmt;
            blockFmt.setObjectIndex(-1);
            cursor.mergeBlockFormat(blockFmt);
        } else {
            QTextListFormat listFmt;
            listFmt.setStyle(QTextListFormat::ListDecimal);
            listFmt.setIndent(1);
            cursor.createList(listFmt);
        }
    } else if (kind == QStringLiteral("subheading")
               || kind == QStringLiteral("monospaced")) {
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        QTextCharFormat fmt;
        if (kind == QStringLiteral("subheading")) {
            fmt.setFontPointSize(13.5);
            fmt.setFontWeight(QFont::Bold);
        } else {
            fmt.setFontFamilies(QStringList{QStringLiteral("JetBrains Mono")});
            fmt.setFontPointSize(10.5);
        }
        cursor.mergeCharFormat(fmt);
    }
}

QString NotesBackend::initialState() const {
    return QString::fromLocal8Bit(qgetenv("GLASS_NOTES_STATE"));
}
