#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Notes persisted as JSON in AppDataLocation (notes.json + folders.json).
// No sync yet (honest gap); nothing is seeded -- an empty library is
// shown as empty. Body is rich text (HTML from the editor; plain text
// from older builds still loads). Deleted notes go to Recently Deleted
// until restored or purged.
//
// Note map fields: id, title, body, preview (plain, computed), folder,
// pinned, deleted, created, updated, attachments[{id,name,mime,size,path}].
class NotesBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Notes)
    QML_SINGLETON
    Q_PROPERTY(QVariantList notes READ notes NOTIFY changed)
    Q_PROPERTY(QStringList folders READ folders NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit NotesBackend(QObject* parent = nullptr);
    QVariantList notes() const;
    QStringList folders() const { return m_folders; }
    QString error() const { return m_error; }

    // folder: a real folder name; pseudo-folders ("All Notes", "Pinned",
    // "Recently Deleted") or unknown names fall back to "Notes".
    Q_INVOKABLE QString createNote(const QString& folder);
    Q_INVOKABLE void updateNote(const QString& id, const QString& title,
                                const QString& body);
    Q_INVOKABLE void togglePin(const QString& id);
    Q_INVOKABLE void setFolder(const QString& id, const QString& folder);
    Q_INVOKABLE QString duplicateNote(const QString& id);
    Q_INVOKABLE void removeNote(const QString& id);   // -> Recently Deleted
    Q_INVOKABLE void restoreNote(const QString& id);
    Q_INVOKABLE void purgeNote(const QString& id);    // permanent
    Q_INVOKABLE void emptyTrash();
    // Copies file into AppDataLocation/attachments/<noteId>/ (25 MB cap).
    Q_INVOKABLE QVariantMap addAttachment(const QString& id, const QString& url);
    Q_INVOKABLE void removeAttachment(const QString& id, const QString& attachmentId);

    Q_INVOKABLE bool createFolder(const QString& name);
    Q_INVOKABLE bool renameFolder(const QString& oldName, const QString& newName);
    Q_INVOKABLE void removeFolder(const QString& name); // notes move to "Notes"
    Q_INVOKABLE int folderCount(const QString& folder) const;

    // folder: "All Notes" | "Pinned" | "Recently Deleted" | real folder.
    // Pinned first, then most recently updated. Query matches title and
    // the plain-text body (HTML stripped).
    Q_INVOKABLE QVariantList search(const QString& query, const QString& folder) const;
    Q_INVOKABLE QVariantMap noteById(const QString& id) const;
    Q_INVOKABLE QString plainText(const QString& body) const;

    // Rich-text formatting on the editor's QQuickTextDocument.
    // kind: bold|italic|underline|strike|code|heading|subheading|body|
    //       monospaced|bullet|numbered|checklist|checkdone|quote|table
    Q_INVOKABLE void formatSelection(QObject* document, int selStart,
                                     int selEnd, const QString& kind);
    // QA hook: GLASS_NOTES_STATE env (empty|all|pinned|deleted|search)
    // for screenshot states; empty normally.
    Q_INVOKABLE QString initialState() const;
signals: void changed();
private:
    void sortNotes();
    void persist();
    void persistFolders();
    QVariantMap enriched(const QVariantMap& m) const;
    QVariantList m_notes; QStringList m_folders; QString m_error;
};
