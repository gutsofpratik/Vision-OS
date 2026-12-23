#pragma once
#include "filedialog.h"
#include "goto.h"
#include "linemove.h"
#include "history.h"
#include "linesort.h"
#include "recovery.h"
#include "transform.h"
#include "depth.h"
#include "depth2.h"
#include "depth3.h"
#include "depth4.h"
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
    // Markdown-preview link: trusted xdg-open detached +
    // scrubbed env (batch66), {ok, error}; fragment-only is
    // a silent no-op, schemeless/empty refused unlaunched.
    Q_INVOKABLE QVariant openLink(const QString& link);
    // Attach/re-tint the highlighter; returns the language label shown in UI.
    Q_INVOKABLE QString attachHighlighter(QObject* quickDocument,
                                          const QString& path, bool dark);
    // Leading for the editor surface (TextEdit.lineHeight does not
    // exist in QML and is fatal); see backend.cpp.
    Q_INVOKABLE void applyLineHeight(QObject* document, qreal factor);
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
    // Transforms / cleanup / statistics (src/transform.h):
    // case, trim, tabs<->spaces, join, unique, blank-line
    // squeeze/remove, reverse, indent/outdent, delete line,
    // ensure final newline. Same result shape as sortLines;
    // changed=false means no phantom undo step. textStats
    // feeds the Statistics sheet and the selection readout.
    Q_INVOKABLE QVariant transformText(const QString& text,
                                       int selectionStart,
                                       int selectionEnd,
                                       const QString& op,
                                       int tabWidth) const;
    Q_INVOKABLE QVariant duplicateSelection(const QString& text,
                                            int selectionStart,
                                            int selectionEnd) const;
    Q_INVOKABLE QVariant selectLineRange(const QString& text,
                                         int cursor) const;
    Q_INVOKABLE QVariant textStats(const QString& text) const;
    // Encoding / line-ending conversion: re-label the format
    // saveFile will write for this path (UTF-8, UTF-8 BOM,
    // UTF-16LE/BE x LF/CRLF/CR) and return the new label, ""
    // for an unknown encoding/ending. The caller marks the
    // tab dirty: the bytes on disk change on next save even
    // when the text does not.
    Q_INVOKABLE QString setFileFormat(const QString& path,
                                      const QString& encoding,
                                      const QString& lineEnding);
    // Find options beyond plain text: regular expressions
    // (multiline ^/$, Unicode classes), whole-word, and a
    // scope range for Find in Selection (scopeEnd < 0 = whole
    // document). The *Ex forms share one match engine with
    // the plain forms above, so count, find, preview and
    // Replace All always agree. Regex replacement expands
    // $1..$9, $& (whole match) and $$ (literal $).
    // findError returns "" or the regex compile error;
    // replacePreview returns {ok, count, error, sample} where
    // sample is the first match after replacement.
    Q_INVOKABLE QString findError(const QString& needle,
                                  bool useRegex) const;
    Q_INVOKABLE int countMatchesEx(QObject* quickDocument,
                                   const QString& needle,
                                   bool matchCase, bool useRegex,
                                   bool wholeWord, int scopeStart,
                                   int scopeEnd);
    Q_INVOKABLE int findMatchEx(QObject* quickDocument,
                                const QString& needle, int from,
                                bool backwards, bool matchCase,
                                bool useRegex, bool wholeWord,
                                int scopeStart, int scopeEnd);
    // {start, length} of the next/previous match (regex
    // matches vary in length; start is -1 when none).
    Q_INVOKABLE QVariant findMatchRangeEx(QObject* quickDocument,
                                          const QString& needle,
                                          int from, bool backwards,
                                          bool matchCase, bool useRegex,
                                          bool wholeWord, int scopeStart,
                                          int scopeEnd);
    Q_INVOKABLE QVariant replaceAllEx(QObject* quickDocument,
                                      const QString& needle,
                                      const QString& replacement,
                                      bool matchCase, bool useRegex,
                                      bool wholeWord, int scopeStart,
                                      int scopeEnd);
    Q_INVOKABLE QVariant replacePreview(QObject* quickDocument,
                                        const QString& needle,
                                        const QString& replacement,
                                        bool matchCase, bool useRegex,
                                        bool wholeWord, int scopeStart,
                                        int scopeEnd);
    // Unsaved-changes recovery (src/recovery.h): the editor
    // snapshots dirty tabs to AppData/recovery.json; launch
    // reads them back. Writing an empty/clean list clears
    // the snapshot, so a clean quit resurrects nothing.
    Q_INVOKABLE void writeRecovery(const QVariantList& docs);
    Q_INVOKABLE QVariantList readRecovery() const;
    Q_INVOKABLE void clearRecovery();
    Q_INVOKABLE void clearRecents();
    // Depth batch (src/depth.h): JSON/XML format+validate,
    // Base64/URL codecs, number increment/decrement (arg =
    // step), paragraph wrap (arg = width) / unwrap, sort
    // unique / by length, reverse selection. Same result
    // shape as transformText plus ok/error; an invalid input
    // changes nothing and says why.
    Q_INVOKABLE QVariant depthOp(const QString& text,
                                 int selectionStart,
                                 int selectionEnd,
                                 const QString& op, int arg) const;
    // Symbol outline (headings + code definitions, fence-aware):
    // [{level,title,kind,pos,line}].
    Q_INVOKABLE QVariantList outlineItems(const QString& text) const;
    // Bookmarks are per-tab 1-based line lists owned by QML;
    // toggle/next/prune are pure backend math.
    Q_INVOKABLE QVariantList bookmarkToggle(const QVariantList& marks,
                                            int line) const;
    Q_INVOKABLE int bookmarkNext(const QVariantList& marks, int line,
                                 bool backwards) const;
    Q_INVOKABLE QVariantList bookmarkPrune(const QVariantList& marks,
                                           int totalLines) const;
    // Find/replace on a plain string (the non-current tabs in
    // Replace in All Tabs) through the same match engine as
    // the document forms. replaceInText returns
    // {ok,count,error,text}.
    Q_INVOKABLE int countInText(const QString& text,
                                const QString& needle, bool matchCase,
                                bool useRegex, bool wholeWord) const;
    Q_INVOKABLE QVariant replaceInText(const QString& text,
                                       const QString& needle,
                                       const QString& replacement,
                                       bool matchCase, bool useRegex,
                                       bool wholeWord) const;
    // Hash of selection/document: {sha256, md5, characters}.
    Q_INVOKABLE QVariant hashText(const QString& text) const;
    Q_INVOKABLE void copyText(const QString& text) const;
    // Top words for the Statistics sheet: [{word,count}].
    Q_INVOKABLE QVariantList wordFrequency(const QString& text,
                                           int limit) const;
    // Unified diff of the editor text against the file on
    // disk: {ok,error,identical,added,removed,text}.
    Q_INVOKABLE QVariant diffAgainstDisk(const QString& path,
                                         const QString& text) const;
    Q_INVOKABLE bool fileExists(const QString& path) const;
    // Spell check via hunspell/aspell when installed; honest
    // {available:false,error} when neither is. Words are
    // unique with first-occurrence offsets for click-to-jump.
    Q_INVOKABLE QVariant spellCheck(const QString& text) const;
    // Export to PDF (QPdfWriter; markdown renders formatted).
    Q_INVOKABLE QVariant exportPdf(const QString& path,
                                   const QString& text,
                                   const QString& title,
                                   bool markdown) const;
    // Session restore: open tab paths + cursors + current tab
    // (AppData/session.json; dirty content stays recovery's job).
    Q_INVOKABLE void writeSession(const QVariantList& tabs);
    Q_INVOKABLE QVariantList readSession() const;
    Q_INVOKABLE void clearSession();
    // Depth batch 3 (src/depth2.h): comment/quote toggles,
    // numbering, align-equals, identifier cases, slugify,
    // surround, escape suite, table/epoch/colour/maths
    // converters, shuffle, collapse-spaces, sort-by-last-word.
    // argText carries the comment token / surround pair.
    Q_INVOKABLE QVariant depth2Op(const QString& text,
                                  int selectionStart,
                                  int selectionEnd,
                                  const QString& op, int arg,
                                  const QString& argText) const;
    // Expand selection one step (word/sentence/paragraph/
    // brackets/line/document): {start,end}.
    Q_INVOKABLE QVariant expandSelection(const QString& text,
                                         int start, int end) const;
    // Matching bracket offset for the bracket at/before pos, -1.
    Q_INVOKABLE int matchingBracket(const QString& text, int pos) const;
    // {balanced,error,offset,line,pairs} for () [] {}.
    Q_INVOKABLE QVariant bracketCheck(const QString& text) const;
    // URLs, emails and TODO/FIXME lines: [{kind,label,offset,line}].
    Q_INVOKABLE QVariantList extractItems(const QString& text) const;
    // {kind,width,tabLines,spaceLines} indentation detection.
    Q_INVOKABLE QVariant detectIndentation(const QString& text) const;
    // {ok,flesch,grade,words,sentences} for the Statistics sheet.
    Q_INVOKABLE QVariant readability(const QString& text) const;
    // Line-comment token for a path ("//", "#", …), "" if none known.
    Q_INVOKABLE QString commentToken(const QString& path) const;
    // Spell suggestions via hunspell/aspell pipe mode:
    // {available,checker,error,suggestions}. Ignored words
    // (remembered via ignoreSpellWord) are filtered out of
    // spellCheck results.
    Q_INVOKABLE QVariant spellSuggest(const QString& word) const;
    Q_INVOKABLE void ignoreSpellWord(const QString& word);
    Q_INVOKABLE int ignoredSpellCount() const;
    Q_INVOKABLE void clearIgnoredSpellWords();
    // Print through the platform print dialog (markdown files
    // render formatted, like PDF export): {ok,cancelled,error}.
    Q_INVOKABLE QVariant printDocument(const QString& text,
                                       const QString& title,
                                       bool markdown) const;
    // Vision print sheet (Dec 23 2026: no raw stock dialogs):
    // real CUPS queues for the GlassSheet picker, then print
    // to the chosen queue. printDocument above stays for the
    // platform-dialog fallback/tests; the UI uses these.
    Q_INVOKABLE QVariantList printers() const;
    Q_INVOKABLE QVariant printToPrinter(const QString& printerName,
                                        int copies, const QString& text,
                                        const QString& title,
                                        bool markdown) const;
    // Depth batch 4 (src/depth3.h): invert/smart-title case,
    // capitalise lines, numeric sort, paragraph dedupe/
    // numbering, line affixes, sentence split, accent fold,
    // wrap at a chosen column. Same one-Undo result shape;
    // arg carries the wrap column, argText the affix.
    Q_INVOKABLE QVariant depth3Op(const QString& text,
                                  int selectionStart,
                                  int selectionEnd,
                                  const QString& op, int arg,
                                  const QString& argText) const;
    // {count, firstOffset} non-overlapping, case-insensitive
    // like the find capsule's default.
    Q_INVOKABLE QVariant countOccurrences(const QString& text,
                                          const QString& needle) const;
    // Unique numbers / calendar-valid dates:
    // [{kind,label,offset,line}] like extractItems.
    Q_INVOKABLE QVariantList extractNumbers(const QString& text) const;
    Q_INVOKABLE QVariantList extractDates(const QString& text) const;
    // {ok,error,report,count,truncated} character-code report
    // for the selection (capped; truncation is reported).
    Q_INVOKABLE QVariant charCodes(const QString& text) const;
    // Line-start offset pct% through the document (clamped).
    Q_INVOKABLE int goToPercentOffset(const QString& text,
                                      int pct) const;
    // Checksum hex for "md5"/"sha1"/"sha256", "" otherwise.
    Q_INVOKABLE QString checksum(const QString& text,
                                 const QString& algorithm) const;
    // Password from the system CSPRNG (8-128 chars, all
    // classes, no ambiguous characters); "" when refused.
    Q_INVOKABLE QString generatePassword(int length) const;
    Q_INVOKABLE QString loremParagraphs(int count) const;
    Q_INVOKABLE QString newUuid() const;
    Q_INVOKABLE QString loremIpsum() const;
    // Depth batch 5 (src/depth4.h): paragraph join/sort/move,
    // quote/checklist/list-marker lines, trim-lines, dedupe
    // keep-last, key=value sort, repeated-word collapse,
    // punctuation normalise/smarten, PascalCase/CONSTANT_CASE,
    // reverse words, URL query parse/build, JSON flatten,
    // NDJSON <-> array. Same one-Undo result shape.
    Q_INVOKABLE QVariant depth4Op(const QString& text,
                                  int selectionStart,
                                  int selectionEnd,
                                  const QString& op, int arg,
                                  const QString& argText) const;
    // Next/previous paragraph start offset, -1 when none.
    Q_INVOKABLE int paragraphJump(const QString& text, int pos,
                                  bool forward) const;
    // Top words as TSV for the clipboard; "" when no words.
    Q_INVOKABLE QString wordFrequencyReport(const QString& text,
                                            int limit) const;
    // {totalWords,uniqueWords,averageWordLength,longestWord,
    // speakingMinutes} for the Statistics sheet.
    Q_INVOKABLE QVariant textInsights(const QString& text) const;
    // Unified diff of the given text against the clipboard
    // (clipboard is the old side): same shape as
    // diffAgainstDisk; ok=false when the clipboard has no text.
    Q_INVOKABLE QVariant compareWithClipboard(const QString& text) const;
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
