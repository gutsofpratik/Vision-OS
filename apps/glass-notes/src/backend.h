#pragma once
#include <QHash>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Notes persisted as JSON in AppDataLocation (notes.json + folders.json).
// Nothing is seeded -- an empty library is shown as empty. Body is
// rich text (HTML from the editor; plain text from older builds still
// loads). Deleted notes go to Recently Deleted until restored or
// purged.
//
// Folder sync (user-chosen folder, e.g. one an external service such
// as Syncthing/Nextcloud/a cloud drive mirrors): one JSON file per
// note under <folder>/notes/<id>.json, attachments under
// <folder>/attachments/<id>/, folders.json, and purge tombstones
// under <folder>/tombstones/<id>.json. Folders themselves sync
// through folders.json: live names stay plain strings (readable by
// older builds), with {name, updated} metadata, {name, deleted:true,
// updated} tombstones and {from, to, renamed:true, updated} rename
// records alongside; newer wins, like smart folders. A rename moves
// the folder and its notes on the other device; a deletion removes
// the folder there and moves its notes to "Notes" -- note content
// is never deleted with a folder. Recreating (or renaming into) a
// deleted name after the deletion revives it and clears the
// tombstone. A three-way merge against the
// last-synced hash per note (sync-state.json in AppDataLocation)
// decides push/pull; a note changed on both sides is NEVER silently
// overwritten -- the incoming version is preserved as a visible
// "conflict copy" note and only then does the local version win the
// canonical file. All sync writes are atomic (QSaveFile). Locked
// notes sync as ciphertext only (the stored lock map + .enc
// attachment files); session plaintext never enters the sync folder,
// even while the note is unlocked here. Unlocked notes are readable
// files in the folder -- the UI says so. Sync is manual plus once at
// launch when a folder is configured; there is no account/server.
//
// Note map fields: id, title, body, preview (plain, computed), folder,
// pinned, deleted, created, updated, attachments[{id,name,mime,size,path}],
// tags (list of names, no leading '#'), locked, sessionUnlocked (both
// computed for QML).
//
// Tags (macOS Notes grammar): free-form labels on a note, shown in a
// sidebar Tags section; selecting one lists every non-deleted note
// carrying it, across folders. A tag name is 1-40 chars of letters
// (with their combining marks/joiners, stored NFC), digits, '-'
// and '_' with at least one letter (a leading '#' is
// stripped); matching is case-insensitive (the sidebar shows the
// most-used casing), at most 20 tags per note. Tags are metadata
// like title/folder: visible (and editable) on a locked note, never
// inside the ciphertext, and they travel with folder sync and
// duplicates. Invalid or duplicate tags in a hand-edited or synced
// file are dropped on load/import, never trusted.
//
// Hashtags typed in an unlocked note's body auto-tag it: on save,
// load and sync import (the latter two without bumping `updated`),
// '#name' runs in the plain-text body merge into the tags, existing
// tags first. Additive only: deleting the hashtag from the body
// does not remove the tag (remove the chip as well -- and a chip
// removed while its hashtag remains in the body reappears at the
// next save/load). A '#' counts only at the start or after
// whitespace/opening punctuation, immediately before tag
// characters, so "# Heading", "example.com/#frag" and "##double"
// never tag; "#123" is digits-only and rejected like any tag.
// Locked notes never extract, even while session-unlocked: tags
// are plaintext metadata (and sync as such), so extracting would
// leak decrypted body content into them. Tags already on a note
// stay visible when it is locked, manual and auto alike.
//
// Tag colours: each tag may carry one colour from a fixed palette
// (red/orange/yellow/green/blue/purple/pink/gray -- Finder grammar),
// stored in tagcolors.json as [{tag, color, updated}] where color
// "" is an explicit clear. The clear entry is kept (not deleted)
// so folder sync can tell "cleared here, later" from "never set":
// sync union-merges by tag name (case-insensitive), newer `updated`
// wins, a corrupt remote file is reported and left untouched.
// Colours are metadata like tags themselves -- visible on a locked
// note, never inside the ciphertext. Renaming a tag moves its
// colour (merging onto an already-coloured tag keeps the target's);
// deleting a tag clears its colour. A colour whose tag currently
// has no notes is simply not shown; re-adding the tag revives it.
//
// Smart folders (saved searches, macOS Notes grammar): a named set
// of criteria -- query text, tag, folder, pinned-only,
// has-attachments, tag colour ("" = any, "any" = has a coloured
// tag, else a palette name; colours are visible metadata, so a
// locked-and-shut note matches on its tags), modified-within-days
// (0 = any, else 1/7/30/90/365) -- persisted in smartfolders.json;
// at least one criterion is
// required. Selecting one ("smart:<id>" in the folder grammar)
// lists every non-deleted note matching ALL criteria, live as
// notes change; the toolbar search narrows it further. Composing
// from a smart folder applies the criteria a new note can carry
// (its folder, tag and pin). Renaming a folder/tag rewrites the
// criteria that point at it; deleting one clears that criterion,
// and a smart folder left with no criteria is removed rather than
// silently matching everything. A locked-and-shut note matches on
// visible metadata only (title/tags/folder/pin/date): its body and
// attachment names are ciphertext, so it never matches a body query
// or has-attachments until unlocked in this session. Smart folders
// travel with folder sync (smartfolders.json, union by id, newer
// `updated` wins). Deletion propagates too: deleting one (or a
// folder/tag deletion leaving it rule-less) records a tombstone
// {id, deleted:true, updated} kept in sync-state.json and written
// into the synced smartfolders.json alongside the live entries, so
// another device removes its copy instead of resurrecting it in
// the union. An edit made after the deletion elsewhere wins (its
// `updated` is newer than the tombstone) and clears the tombstone,
// like a note edited after a purge. Tombstones are kept
// indefinitely, like note purge tombstones.
//
// Locked notes: the stored map has NO body/attachments. Instead it
// carries lock{v,kdf,iter,salt,iv,tag,cipher} (base64): AES-256-GCM
// (OpenSSL EVP, see notecrypto.h) over JSON {body, attachments:[{id,
// name,mime,size,enc}]}, key from PBKDF2-HMAC-SHA256(password). Each
// attachment file is likewise encrypted at rest as attachments/<id>/
// <aid>.enc (iv|tag|cipher). Title/folder/dates stay visible, matching
// macOS Notes; the body and attachment names/contents do not. Unlock
// is session-only: the derived key + plaintext live in memory, edits
// re-encrypt on every autosave, and relock/quit drops them. A
// forgotten password is unrecoverable -- there is no reset.
class NotesBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Notes)
    QML_SINGLETON
    Q_PROPERTY(QVariantList notes READ notes NOTIFY changed)
    Q_PROPERTY(QStringList folders READ folders NOTIFY changed)
    // [{name, count, color, colorName}] for every tag on a
    // non-deleted note, sorted alphabetically (case-insensitive);
    // color is the palette hex or "" when the tag has no colour.
    Q_PROPERTY(QVariantList tags READ tags NOTIFY changed)
    // [{name, hex}] -- the fixed tag-colour palette, in menu order.
    Q_PROPERTY(QVariantList tagPalette READ tagPalette NOTIFY changed)
    // [{id, name, count, query, tag, folder, pinnedOnly,
    // hasAttachments, tagColor, modifiedWithinDays}] in creation order.
    Q_PROPERTY(QVariantList smartFolders READ smartFolders NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Folder-sync state (all NOTIFY changed). syncStatus is the honest
    // one-liner for the sidebar; syncError lists problems from the
    // last run (empty when clean); lastSync is ISO or empty.
    Q_PROPERTY(QString syncFolder READ syncFolder NOTIFY changed)
    Q_PROPERTY(bool syncConfigured READ syncConfigured NOTIFY changed)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY changed)
    Q_PROPERTY(QString syncError READ syncError NOTIFY changed)
    Q_PROPERTY(QString lastSync READ lastSync NOTIFY changed)
public:
    explicit NotesBackend(QObject* parent = nullptr);
    ~NotesBackend() override;
    QVariantList notes() const;
    QStringList folders() const { return m_folders; }
    QVariantList tags() const;
    QVariantList tagPalette() const;
    QVariantList smartFolders() const;
    QString error() const { return m_error; }
    QString syncFolder() const { return m_syncFolder; }
    bool syncConfigured() const { return !m_syncFolder.isEmpty(); }
    QString syncStatus() const;
    QString syncError() const { return m_syncError; }
    QString lastSync() const { return m_lastSync; }

    // folder: a real folder name; pseudo-folders ("All Notes", "Pinned",
    // "Recently Deleted") or unknown names fall back to "Notes".
    // "tag:<name>" creates the note in "Notes" carrying that tag, so
    // composing from a tag view keeps the new note in view.
    // "smart:<id>" applies that smart folder's folder/tag/pin.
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

    // ---- tags -----------------------------------------------------------
    // addTag/removeTag return {ok, error} (+tag, the stored name, on
    // add). Adding an existing tag (any casing) is a no-op success.
    // renameTag merges into the target when a note carries both, and
    // returns {ok, error, count} (non-deleted notes changed);
    // deleteTag strips the tag from every note, Recently Deleted
    // included, so a restore cannot resurrect it. Tag edits are
    // metadata: like pin/folder they do not bump `updated`.
    Q_INVOKABLE QVariantMap addTag(const QString& id, const QString& tag);
    Q_INVOKABLE QVariantMap removeTag(const QString& id, const QString& tag);
    Q_INVOKABLE QVariantMap renameTag(const QString& oldName,
                                      const QString& newName);
    Q_INVOKABLE QVariantMap deleteTag(const QString& name);
    Q_INVOKABLE int tagCount(const QString& name) const;
    // Tag colours (see header comment). setTagColor takes a palette
    // name (any casing) or ""/"none" to clear, and returns
    // {ok, error, color (hex), colorName}; the tag must exist on
    // some note (Recently Deleted included). tagColor returns the
    // hex or "", tagColorName the palette name or "".
    Q_INVOKABLE QVariantMap setTagColor(const QString& name,
                                        const QString& color);
    Q_INVOKABLE QString tagColor(const QString& name) const;
    Q_INVOKABLE QString tagColorName(const QString& name) const;

    // ---- smart folders --------------------------------------------------
    // criteria: {query, tag, folder, pinnedOnly, hasAttachments,
    // tagColor, modifiedWithinDays}; folder "" = every folder,
    // tag "" = any, tagColor "" = any / "any" / a palette name.
    // create/update return {ok, error} (+id on create). Names are
    // 1-60 chars, unique case-insensitively, and may not shadow a
    // pseudo-folder. At least one criterion must be set.
    Q_INVOKABLE QVariantMap createSmartFolder(const QString& name,
                                              const QVariantMap& criteria);
    Q_INVOKABLE QVariantMap updateSmartFolder(const QString& id,
                                              const QString& name,
                                              const QVariantMap& criteria);
    Q_INVOKABLE QVariantMap deleteSmartFolder(const QString& id);
    Q_INVOKABLE int smartFolderCount(const QString& id) const;
    // One-line human summary of the criteria, for the sidebar/sheet.
    Q_INVOKABLE QString describeSmartFolder(const QString& id) const;

    // folder: "All Notes" | "Pinned" | "Recently Deleted" | real folder
    // | "tag:<name>" | "smart:<id>". Pinned first, then most recently
    // updated. Query matches title, the plain-text body (HTML
    // stripped), attachment names and tag names ("#work" and "work"
    // both find #work).
    Q_INVOKABLE QVariantList search(const QString& query, const QString& folder) const;
    Q_INVOKABLE QVariantMap noteById(const QString& id) const;
    Q_INVOKABLE QString plainText(const QString& body) const;

    // ---- share / export -------------------------------------------------
    // All return {ok, error} (+path for export). A locked note that is
    // not unlocked in this session cannot be shared or exported.
    // format: "txt" | "md" | "pdf" (QPdfWriter). url: FileDialog file URL.
    Q_INVOKABLE QVariantMap exportNote(const QString& id, const QString& format,
                                       const QString& url);
    Q_INVOKABLE QString suggestedExportName(const QString& id,
                                            const QString& format) const;
    // file:// URL in Documents with the suggested name (FileDialog seed).
    Q_INVOKABLE QString suggestedExportUrl(const QString& id,
                                           const QString& format) const;
    Q_INVOKABLE QVariantMap copyNote(const QString& id);   // text + HTML mime
    Q_INVOKABLE QVariantMap mailNote(const QString& id);   // mailto: compose
    // PDF in a temp file handed to xdg-email --attach (the freedesktop
    // route to the user's mail client; there is no system share sheet).
    Q_INVOKABLE QVariantMap emailNotePdf(const QString& id);
    // Attachment chip: percent-encoded file:// via trusted
    // xdg-open + scrubbed env (batch66), {ok, error}.
    Q_INVOKABLE QVariantMap openAttachment(const QString& path);

    // ---- note lock --------------------------------------------------------
    // All return {ok, error}. lockNote leaves the note unlocked for this
    // session (macOS grammar: tap the lock to hide it); relockNote /
    // lockAll drop the session key + plaintext immediately.
    Q_INVOKABLE QVariantMap lockNote(const QString& id, const QString& password);
    Q_INVOKABLE QVariantMap unlockNote(const QString& id, const QString& password);
    Q_INVOKABLE QVariantMap relockNote(const QString& id);
    Q_INVOKABLE QVariantMap lockAll();
    Q_INVOKABLE QVariantMap removeLock(const QString& id, const QString& password);
    Q_INVOKABLE QVariantMap changeLockPassword(const QString& id,
                                               const QString& oldPassword,
                                               const QString& newPassword);
    Q_INVOKABLE bool anySessionUnlocked() const { return !m_session.isEmpty(); }

    // ---- folder sync ------------------------------------------------------
    // set/clear return success, with the reason in syncError on
    // failure. syncNow returns {ok, error, pushed, pulled,
    // conflicts, deleted, smartDeleted, unchanged, foldersAdded,
    // foldersDeleted, foldersRenamed, problems:[...]}.
    // Setting a different folder resets the merge base, so the first
    // sync merges (conflict copies on divergence) instead of
    // overwriting. Turning sync off deletes nothing, here or in
    // the folder.
    Q_INVOKABLE bool setSyncFolder(const QString& url);
    Q_INVOKABLE bool clearSyncFolder();
    Q_INVOKABLE QVariantMap syncNow();

    // Rich-text formatting on the editor's QQuickTextDocument.
    // kind: bold|italic|underline|strike|code|heading|subheading|body|
    //       monospaced|bullet|numbered|checklist|checkdone|quote|table
    Q_INVOKABLE void formatSelection(QObject* document, int selStart,
                                     int selEnd, const QString& kind);
    // Leading for the editor surface (TextEdit.lineHeight does not
    // exist in QML and is fatal); see backend.cpp.
    Q_INVOKABLE void applyLineHeight(QObject* document, qreal factor);
    // QA hook: GLASS_NOTES_STATE env
    // (empty|all|pinned|deleted|search|tags|smart|smart-edit)
    // for screenshot states; batch586: armed only offscreen +
    // GLASS_SCREENSHOT, empty in production.
    Q_INVOKABLE QString initialState() const;
signals: void changed();
private:
    // Session-only unlock state: never persisted, cleansed on relock.
    struct SessionUnlock {
        QByteArray key;              // derived AES-256 key
        QString body;                // decrypted rich-text body
        QVariantList attachments;    // payload metadata {id,name,mime,size,enc}
    };
    void sortNotes();
    void persist();
    void persistFolders();
    void persistSmartFolders();
    void persistTagColors();
    // Upsert one tagcolors entry (empty color = explicit clear).
    void storeTagColor(const QString& tag, const QString& colorName);
    // Validate + canonicalise one smart-folder map against the real
    // folders; empty map + *error set when it cannot be used. With
    // lenient=true (load/sync import) a criterion pointing at a
    // folder that no longer exists is cleared instead of refused.
    QVariantMap cleanSmartFolder(const QVariantMap& in, QString* error,
                                 bool lenient) const;
    QVariantMap smartFolderById(const QString& id) const;
    bool matchesQuery(const QVariantMap& stored, const QString& q) const;
    bool matchesSmartFolder(const QVariantMap& sf,
                            const QVariantMap& stored) const;
    // Folder/tag rename/delete keep criteria pointing at live names.
    void rewriteSmartCriteria(const QString& key, const QString& from,
                              const QString& to);
    // QML-facing view: strips lock cipher material, hides body/preview/
    // attachments of a locked note that is not session-unlocked.
    QVariantMap enriched(const QVariantMap& m) const;
    static bool isLocked(const QVariantMap& m);
    // Re-encrypt session plaintext into the stored map (fresh IV).
    bool sealSession(const QString& id);
    void dropSession(const QString& id); // cleanse key, delete temp files
    // Decrypted session copies live under a per-process
    // mkdtemp root (0700, created on first use, removed in
    // the destructor) -- never a predictable temp path an
    // attacker could pre-plant as a symlink. Empty when the
    // private root cannot be created/verified; callers must
    // refuse to write rather than fall back.
    QString sessionTempRoot() const;
    QString sessionTempDir(const QString& id) const;
    // Create (or verify) the per-note session dir as a real
    // 0700 directory owned by this user; false on a symlink
    // or anything else squatting on the path.
    bool ensureSessionTempDir(const QString& id) const;
    // Folder-sync internals (see the header comment). m_syncBase is
    // the last-synced content hash per note id; m_tombstones records
    // permanent deletions so a purge propagates instead of the note
    // resurrecting from the folder.
    void loadSyncState();
    bool saveSyncState();
    void recordTombstone(const QString& id);
    // Smart-folder deletion marker (see the header comment):
    // m_smartTombstones is id -> deletion time, persisted in
    // sync-state.json and merged through the synced
    // smartfolders.json as {id, deleted:true, updated} entries.
    void recordSmartFolderTombstone(const QString& id);
    // Folder rename/deletion propagation (see the header comment).
    // Folder identity is the name, case-insensitively (createFolder
    // already refuses case variants). m_folderUpdated is the last
    // create/rename-into/revival time per live folder -- the
    // "edit" a tombstone is compared against; a folder that
    // predates the records has no entry and loses to any
    // tombstone. m_folderTombstones is name -> deletion time;
    // m_folderRenames is lower(from) -> {from, to, updated}. All
    // three persist in sync-state.json and merge through the
    // synced folders.json. Renames/deletions are recorded even
    // with sync off, like note purges.
    struct FolderRename {
        QString from;
        QString to;
        QString updated;
    };
    QString folderCanonical(const QString& name) const;
    QString folderUpdatedAt(const QString& name) const;
    QString folderTombstoneAt(const QString& name) const;
    void setFolderUpdated(const QString& name, const QString& at);
    void setFolderTombstone(const QString& name, const QString& at);
    void clearFolderTombstone(const QString& name);
    // Where a note/smart criterion pointing at `name` belongs now:
    // the live folder (canonical casing), through rename records
    // to their target, "Notes" when the folder was deleted, or
    // the name itself when it is simply unknown here.
    QString resolveFolderName(const QString& name) const;
    // Apply a rename/deletion to the local folder list, its notes
    // (rename: notes follow; delete: notes move to "Notes", never
    // deleted) and smart-folder criteria. False when the folder
    // is not present. Callers persist folders/notes.
    bool applyFolderRename(const QString& from, const QString& to,
                           const QString& at);
    bool applyFolderDelete(const QString& name);
    // Resolve the recorded renames/tombstones against the local
    // folder list (newer wins; a folder recreated after its
    // deletion survives and clears the tombstone). Used at load
    // (crash between recording and persisting) and in sync after
    // merging the remote records. Counts are optional.
    void reconcileFolderRecords(int* renamed, int* deleted);
    QVariantList m_notes; QStringList m_folders; QString m_error;
    QVariantList m_smartFolders;
    QVariantList m_tagColors; // [{tag, color, updated}]
    QHash<QString, SessionUnlock> m_session;
    mutable QString m_sessionTempRoot; // mkdtemp root, lazy
    QString m_syncFolder, m_syncError, m_lastSync, m_lastSummary;
    QHash<QString, QString> m_syncBase, m_tombstones;
    QHash<QString, QString> m_smartTombstones;
    QHash<QString, QString> m_folderUpdated, m_folderTombstones;
    QHash<QString, FolderRename> m_folderRenames;
    bool m_syncing = false;
};
