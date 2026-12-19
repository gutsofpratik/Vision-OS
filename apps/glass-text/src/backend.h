#pragma once
#include "filedialog.h"
#include "goto.h"
#include "linemove.h"
#include "history.h"
#include "linesort.h"
#include <QHash>
#include <QMap>
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
class QSyntaxHighlighter;
// Plain-text load/save + basic syntax tint + recents/folder listing.
// loadFile/saveFile return {ok,path,text,error,format} so each tab owns
// its state. Encoding (UTF-8, UTF-8 BOM, UTF-16LE/BE by BOM) and the
// dominant line ending (LF/CRLF/CR) are detected on load, shown as
// `format` ("UTF-8 · CRLF"), and re-applied on save — opening and
// saving a Windows or UTF-16 file never silently rewrites its bytes.
// Binary / undecodable files are refused rather than damaged. Saves
// are atomic (QSaveFile), follow symlinks to their target (the link
// itself is never replaced), preserve the file's permissions, and
// write failures are reported, not hidden.
// Syntax tint is a real QSyntaxHighlighter on the editor's QTextDocument
// (markdown / code / plain rules by extension) — editing offsets untouched.
class TextBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Doc)
    QML_SINGLETON
    Q_PROPERTY(QString path READ path NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit TextBackend(QObject* parent = nullptr);
    QString path() const { return m_path; }
    QString status() const { return m_status; }
    Q_INVOKABLE QVariant loadFile(const QString& path);
    Q_INVOKABLE QVariant saveFile(const QString& path, const QString& text);
    Q_INVOKABLE QString load(const QString& path);
    Q_INVOKABLE bool save(const QString& path, const QString& text);
    Q_INVOKABLE QString defaultPath() const;
    // Attach/re-tint the highlighter; returns the language label shown in UI.
    Q_INVOKABLE QString attachHighlighter(QObject* quickDocument,
                                          const QString& path, bool dark);
    // Find/replace on the editor's QTextDocument itself (never by
    // assigning editor.text, which would wipe the undo stack):
    // replaceAll applies every non-overlapping match inside ONE
    // QTextCursor edit block, so a single Undo restores the whole
    // document and Redo replays it. Matches are located before any
    // edit, so a replacement containing the needle is not rescanned.
    // countMatches uses the same search, so the "n matches" label
    // always equals what Replace All would replace.
    // Return {ok, count, error}.
    Q_INVOKABLE QVariant replaceAll(QObject* quickDocument,
                                    const QString& needle,
                                    const QString& replacement,
                                    bool matchCase);
    Q_INVOKABLE QVariant replaceRange(QObject* quickDocument, int start,
                                      int end, const QString& replacement);
    Q_INVOKABLE int countMatches(QObject* quickDocument,
                                 const QString& needle, bool matchCase);
    // Next/previous match offset with wrap-around, or -1. Forward
    // searches from `from`; backward searches for a match starting
    // strictly before `from`. Same folding as count/replace.
    Q_INVOKABLE int findMatch(QObject* quickDocument, const QString& needle,
                              int from, bool backwards, bool matchCase);
    Q_INVOKABLE QVariantList recents() const;
    Q_INVOKABLE void noteRecent(const QString& path);
    // Text-ish files beside the given document (sidebar "In this folder").
    Q_INVOKABLE QVariantList folderFiles(const QString& docPath) const;
    // Per-tab undo/redo (src/history.h): snapshots keyed by the
    // tab id QML assigns, so history survives tab switches even
    // though one editor surface serves every tab. historyRecord
    // takes the text BEFORE the edit; force=true for Replace.
    Q_INVOKABLE void historyRecord(int tabId, const QString& beforeText,
                                   int beforeCursor, bool force);
    Q_INVOKABLE QVariant historyUndo(int tabId, const QString& currentText,
                                     int currentCursor);
    Q_INVOKABLE QVariant historyRedo(int tabId, const QString& currentText,
                                     int currentCursor);
    Q_INVOKABLE bool historyCanUndo(int tabId) const;
    Q_INVOKABLE bool historyCanRedo(int tabId) const;
    Q_INVOKABLE void historyBreakGroup(int tabId);
    Q_INVOKABLE void historyReset(int tabId); // load/open: fresh history
    Q_INVOKABLE void historyForget(int tabId); // tab closed
    // Go to Line (src/goto.h): resolve "12", "12:5", "+5"/"-2"
    // against the document text and cursor offset. Returns
    // {ok, error, line, column, hasColumn, clamped, offset,
    // lineStart, lineEnd, totalLines}; out-of-range targets clamp
    // (and say so) instead of failing.
    Q_INVOKABLE QVariant goToLineTarget(const QString& text,
                                        const QString& input,
                                        int cursorOffset) const;
    // Open / Save As dialogs (src/filedialog.h): the dialog speaks
    // file:// URLs, tabs speak paths. dialogSeed(path) returns
    // {folderUrl, fileUrl, name} to seed currentFolder/currentFile;
    // localPathFromUrl converts a chosen URL back ("" when it is
    // not a local file); samePath spots "~"/symlink aliases so a
    // file never opens twice or gets Save-As-clobbered by a tab
    // that is not editing it.
    Q_INVOKABLE QVariant dialogSeed(const QString& path) const;
    Q_INVOKABLE QString localPathFromUrl(const QString& url) const;
    Q_INVOKABLE QStringList dialogNameFilters() const;
    Q_INVOKABLE bool samePath(const QString& a, const QString& b) const;
    // Sort Lines (src/linesort.h): selection expands to whole
    // lines, no selection sorts the document; case-folded
    // natural order, stable both directions. Returns {changed,
    // lineCount, rangeStart, rangeEnd, replacement,
    // selectionStart, selectionEnd} — the caller applies the
    // range via replaceRange under one forced history snapshot
    // (single Undo), and records nothing when changed is false.
    Q_INVOKABLE QVariant sortLines(const QString& text,
                                   int selectionStart, int selectionEnd,
                                   bool descending) const;
    // Move / Duplicate Lines (src/linemove.h): op is "up",
    // "down", "duplicate-up" or "duplicate-down". Same block
    // scope as Sort Lines; a cursor-only move keeps its column,
    // a selected block stays selected. Returns the same shape
    // as sortLines — changed=false at the document edge, so
    // the caller records no phantom undo step.
    Q_INVOKABLE QVariant moveLines(const QString& text,
                                   int selectionStart, int selectionEnd,
                                   const QString& op) const;
    Q_INVOKABLE QString setting(const QString& key, const QString& fallback) const;
    Q_INVOKABLE void setSetting(const QString& key, const QString& value);
signals: void changed();
private:
    struct FileFormat {
        QString encoding = QStringLiteral("UTF-8"); // +BOM / UTF-16LE/BE
        QString lineEnding = QStringLiteral("\n");
        QString label() const {
            return encoding + QStringLiteral(" · ")
                + (lineEnding == QStringLiteral("\r\n")
                       ? QStringLiteral("CRLF")
                       : lineEnding == QStringLiteral("\r")
                             ? QStringLiteral("CR")
                             : QStringLiteral("LF"));
        }
    };
    QString expand(const QString& p) const;
    // Absolute, cleaned key for the format map (path as given and its
    // symlink target both map to the loaded format).
    QString formatKey(const QString& full) const;
    QString m_path, m_status;
    QMap<QString, FileFormat> m_formats;
    QSyntaxHighlighter* m_highlighter = nullptr;
    QHash<int, texthistory::History> m_histories;
};
