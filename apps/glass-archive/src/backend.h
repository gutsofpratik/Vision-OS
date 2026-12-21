#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QProcess>
#include <QTimer>
#include <QStringList>
#include <QHash>
#include <QSet>
#include <QVariantList>
// List / extract / create via the real tools (unzip+zip, tar, 7z).
// Contents are parsed into table rows (name / kind / size) from each
// tool's verbose listing. Create refuses to overwrite an existing
// archive; extract first lists entries and refuses absolute, drive-
// letter, backslash or ".." component paths, divergent names
// (control characters / trailing space-dot components the tool
// would write under a different name than the listing shows, so
// the listed-only monitor/cleanup scope would miss the file),
// device/fifo/socket
// entries in any format, link entries that point outside or that
// entries write through (judged on normalised paths, so
// "./a/evil" through a link "a" refuses), a zip whose link
// entries cannot be verified, and entries whose destination
// parent is a pre-existing symlink. Tar extracts
// with --no-same-owner/--no-same-permissions (the Files rule).
// Zip-bomb limits (the Files a27d990 rule): the scoped raw
// listing (duplicates counted) is judged before writing against
// entry-count / total / per-file / expansion-ratio / free-space
// caps, the tree landing on disk is size-monitored while the
// tool runs and re-judged after (declared sizes can lie), and a
// failed, cancelled or limit-breaking extract removes the
// partial files it wrote (a fresh destination folder goes
// whole; pre-existing items the user kept are never removed).
// Tool-option environment (UNZIP/UNZIPOPT/ZIPINFO/ZIPINFOOPT/
// ZIPOPT/TAR_OPTIONS) is scrubbed from every child: the
// argument list is the whole extraction policy. GNU tar also
// gets --no-acls/--no-xattrs, and a restored
// security.capability xattr is stripped with the special bits
// — on unopenable (0000/04000) items too, parent-relative,
// with a failed removal reported rather than ignored.
// Extracted items never keep setuid/setgid/sticky or world-writable
// bits (tar as root would restore them, and a world-writable
// extracted file/folder lets any local account modify it): after
// every extract — success, failure or cancel, since partial files
// remain — the listed entries that were written have those bits
// removed and the status says how many of each; items the user
// chose to skip are not touched; a special item that lands
// despite the probe is removed. Other permission bits (group-
// writable, exec) are restored as recorded.
// Extract never overwrites silently either: when entries already exist
// in the destination it pauses with the real conflict list
// (extractConflicts) until the user picks Replace, Skip Existing or
// Cancel via resolveExtractConflict()/cancelExtractConflict().
// Jobs are async with line/percent progress and a real cancel; a failed
// or cancelled create removes its partial archive, a failed or
// cancelled extract removes the partial files it wrote. The
// extract safety/conflict probe
// (listing, plus the zip symlink/encryption checks and the 7z
// symlink-target reads) is async too: it
// runs as a child process off the UI thread with busy/probing set, a
// listing-lines progress count and the same Cancel, and nothing is
// written until it passes. Create stores entry paths relative to
// the sources' common parent folder (never absolute home paths) for
// every format, and refuses a destination inside a source folder.
// Missing tool or non-zero exit is
// reported with the tool's own stderr — never a silent success.
// Password-protected zip/7z archives pause with passwordPending
// (list/extract/verify) until submitPassword()/cancelPassword().
// The password is fed to 7z on stdin — never on a command line,
// never logged, never persisted; it is kept in memory per archive
// path for this session only so list -> extract does not re-ask,
// and forgotten on cancel or a wrong attempt. Encrypted zip
// extraction/verification also runs through 7z for the same reason
// (unzip would need -P on argv). Creating encrypted archives is
// offered for .zip (AES-256 via 7z) and .7z (header-encrypted, so
// even the entry names need the password): the password reaches 7z
// on stdin only, never argv/logged/persisted, and is remembered for
// the session so the new archive lists/extracts without re-asking.
class ArchiveBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Arc)
    QML_SINGLETON
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool isError READ isError NOTIFY changed)
    Q_PROPERTY(QStringList entries READ entries NOTIFY changed)
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // True while the extract safety/conflict probe runs (busy is set
    // too, so Cancel/progress show; nothing has been written yet).
    Q_PROPERTY(bool probing READ probing NOTIFY changed)
    Q_PROPERTY(QString jobLabel READ jobLabel NOTIFY changed)
    Q_PROPERTY(int progressLines READ progressLines NOTIFY changed)
    Q_PROPERTY(int progressPercent READ progressPercent NOTIFY changed)
    Q_PROPERTY(QString archiveName READ archiveName NOTIFY changed)
    Q_PROPERTY(QString archiveInfo READ archiveInfo NOTIFY changed)
    Q_PROPERTY(QString totalText READ totalText NOTIFY changed)
    Q_PROPERTY(int unsafeCount READ unsafeCount NOTIFY changed)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY changed)
    Q_PROPERTY(QString sourcesTotalText READ sourcesTotalText NOTIFY changed)
    // Extract conflict pause: entry names that already exist in the
    // destination, and that destination, while a choice is pending.
    Q_PROPERTY(QStringList extractConflicts READ extractConflicts NOTIFY changed)
    Q_PROPERTY(bool extractConflictPending READ extractConflictPending NOTIFY changed)
    Q_PROPERTY(QString extractConflictDestination READ extractConflictDestination NOTIFY changed)
    // Password pause: an encrypted archive needs its password before
    // the pending list/extract/verify can run. passwordError is set
    // when the last attempt was wrong (dialog stays up for a retry).
    Q_PROPERTY(bool passwordPending READ passwordPending NOTIFY changed)
    Q_PROPERTY(QString passwordArchiveName READ passwordArchiveName NOTIFY changed)
    Q_PROPERTY(QString passwordError READ passwordError NOTIFY changed)
    Q_PROPERTY(bool archiveEncrypted READ archiveEncrypted NOTIFY changed)
public:
    explicit ArchiveBackend(QObject* parent = nullptr);
    QString status() const { return m_status; }
    bool isError() const { return m_isError; }
    QStringList entries() const { return m_entries; }
    QVariantList rows() const { return m_rows; }
    bool busy() const { return m_busy; }
    bool probing() const { return m_probing; }
    QString jobLabel() const { return m_job; }
    int progressLines() const { return m_progressLines; }
    int progressPercent() const { return m_progressPercent; }
    QString archiveName() const { return m_archiveName; }
    QString archiveInfo() const { return m_archiveInfo; }
    QString totalText() const { return m_totalText; }
    int unsafeCount() const { return m_unsafeCount; }
    QVariantList sources() const { return m_sourceRows; }
    QString sourcesTotalText() const { return m_sourcesTotalText; }
    QStringList extractConflicts() const { return m_extractConflicts; }
    bool extractConflictPending() const { return m_conflictPending; }
    QString extractConflictDestination() const { return m_pendingDest; }
    bool passwordPending() const { return m_passwordPending; }
    QString passwordArchiveName() const;
    QString passwordError() const { return m_passwordError; }
    bool archiveEncrypted() const { return m_archiveEncrypted; }
    Q_INVOKABLE void list(const QString& path);
    // Probes asynchronously (probing/busy, cancellable via cancel());
    // then extracts at once when nothing would be overwritten, or
    // pauses (extractConflictPending / passwordPending) writing
    // nothing until the user resolves it.
    Q_INVOKABLE void extract(const QString& path, bool intoNewFolder);
    // Extract one listed entry (a folder entry brings everything
    // under it) through the same probe/conflict/password path,
    // with the safety checks scoped to the entries that would
    // actually be written — an unsafe sibling elsewhere in the
    // archive does not block a clean item, and is never written.
    // Member names reach the tool literally (unzip patterns
    // escaped, tar --no-wildcards, 7z -spd), so "a*b.txt" and
    // "-dash.txt" extract as themselves, not as patterns/switches.
    Q_INVOKABLE void extractEntry(const QString& path,
                                  const QString& entryName,
                                  bool intoNewFolder);
    // Extract several listed entries at once (folder entries bring
    // their subtrees; overlapping selections write each entry
    // once). Same scoped probe/conflict/password path as
    // extractEntry: an unsafe selected entry refuses the whole
    // selection naming it, an unsafe unselected sibling neither
    // blocks nor is written, and the password retry remembers
    // the full selection.
    Q_INVOKABLE void extractEntries(const QString& path,
                                    const QStringList& entryNames,
                                    bool intoNewFolder);
    // replace=true overwrites the conflicting items; false keeps the
    // existing items and extracts everything else (unzip -n /
    // tar --skip-old-files / 7z -aos).
    Q_INVOKABLE void resolveExtractConflict(bool replace);
    Q_INVOKABLE void cancelExtractConflict();
    // Answer the password pause; retries the pending action. An
    // empty password is a real attempt (some archives use one).
    Q_INVOKABLE void submitPassword(const QString& password);
    Q_INVOKABLE void cancelPassword();
    // Integrity test with the format's own tool (unzip -t / tar read
    // through / 7z t); on success the status carries the SHA-256.
    Q_INVOKABLE void verify(const QString& path);
    // Format from extension: .zip, .tar, .tar.gz/.tgz, .tar.xz,
    // .tar.bz2, .tar.zst/.tzst, .tar.lz4/.tlz4, .tar.lzma, .7z
    // A non-empty password encrypts (.zip AES-256 / .7z header-
    // encrypted, both via 7z with the password on stdin); tar
    // formats refuse a password by name instead of ignoring it.
    Q_INVOKABLE void create(const QString& archivePath, const QStringList& sources,
                            const QString& password = QString());
    Q_INVOKABLE void createFromSources(const QString& archivePath,
                                       const QString& password = QString());
    Q_INVOKABLE void addSources(const QStringList& paths); // paths or file:// URLs
    Q_INVOKABLE void removeSource(int index);
    Q_INVOKABLE void clearSources();
    Q_INVOKABLE bool isArchivePath(const QString& path) const;
    // The create format picker, owned here so QML can never drift
    // from what create() accepts again (tar.zst/lz4/lzma shipped
    // in the backend while the picker still hid them):
    // [{label, value, detail}] in picker order, value = extension.
    Q_INVOKABLE QVariantList createFormats() const;
    // Every extension create()/isArchivePath() recognise, longest
    // first (aliases .tgz/.tzst/.tlz4 included, .rar excluded — it
    // is read-only), so switching format strips the old suffix
    // instead of stacking ".tar.zst.zip".
    Q_INVOKABLE QStringList createExtensions() const;
    // Exact folder extract() would write into (new-folder suffix
    // resolved against the real filesystem), for an honest preview.
    Q_INVOKABLE QString extractDestination(const QString& path,
                                           bool intoNewFolder) const;
    Q_INVOKABLE bool destinationExists(const QString& path) const;
    Q_INVOKABLE void cancel();
signals: void changed();
private:
    enum class Job { None, List, Extract, Create, Verify };
    enum class PwAction { None, List, Extract, Verify };
    // Extract probe stages, run one child process at a time: the
    // entry listing, then for zip the symlink scan and (when no
    // password is stored) the encryption scan, or for 7z one
    // target read per symbolic link (the listing shows the link
    // but not where it points; the target is the entry's content).
    enum class ProbeStage { None, List, ZipLinks, ZipEncryption,
                            SevenZipLink };
    QString expand(const QString& p) const;
    QString formatOf(const QString& path) const; // zip | tar | 7z
    bool toolFor(const QString& path, QString& exe, QStringList& listArgs,
                 QStringList& extractArgs, const QString& dest,
                 bool skipExisting = false) const;
    // Entry names (deduped, listing order) that already exist under
    // dest and would be overwritten or blocked. A folder entry over an
    // existing folder merges and is not a conflict; a file/folder kind
    // mismatch, an existing link, or an ancestor that is a plain file
    // is.
    QStringList conflictsIn(const QVariantList& rows,
                            const QString& dest) const;
    void extractImpl(const QString& path, bool intoNewFolder,
                     const QStringList& selection);
    void startExtract(const QString& full, QString dest,
                      bool intoNewFolder, int entryCount,
                      bool skipExisting, int conflictCount,
                      const QStringList& entryNames,
                      const QStringList& skipNames,
                      const QStringList& selection = QStringList(),
                      const QStringList& memberNames = QStringList());
    // Remove setuid/setgid and world-writable from the
    // just-extracted entries (m_jobExtractNames under
    // m_jobExtractDest, plus m_jobImplicitParents — folders the
    // listing never named that the tool created on the way;
    // symlinks, skipped items and pre-existing folders
    // untouched). Refuses outright when the destination
    // folder's identity no longer matches the job's.
    // Returns the status-line note ("" when nothing carried the
    // bits) and clears the job list.
    QString stripExtractedSpecialBits();
    // Zip-bomb pre-check on the scoped raw rows (duplicates
    // counted): "" when within limits, else the refusal detail.
    QString bombRefusal(const QVariantList& rows,
                        const QString& archivePath,
                        const QString& dest) const;
    // Judge the bytes actually landing (monitor + post-check):
    // only paths this job wrote or created count, never the
    // destination's pre-existing contents. Traversal is
    // fd-relative O_NOFOLLOW per component, so a parent
    // folder swapped for a symlink is never followed, and
    // the destination fd is identity-checked against the
    // job's recorded folder (a real-folder swap trips the
    // monitor); in
    // skip mode the first identity seen at a listed path is
    // pinned (m_jobSeenIdentities) and a later replacement
    // by another app is not counted. Non-const for the pin.
    bool extractTreeWithinLimits(QString* why);
    // Remove the partial files this job wrote/created (never a
    // pre-existing folder or a skipped item), fd-relative
    // O_NOFOLLOW like the monitor, and only inside the
    // destination folder whose identity the job recorded.
    // Returns the status note;
    // clears the name scope (the strip sweep follows and
    // clears the rest).
    QString cleanupPartialExtract();
    // Async extract probe. startProbeStage runs one stage (30 s
    // timeout, same as the old blocking wait); finishProbeStage
    // advances or ends it; finishProbeChecks applies the parsed
    // listing (encryption pause, safety refusal, conflict pause, or
    // startExtract). endProbe clears busy/probing before any pause
    // or extract job takes over. The generation guards against a
    // stale finished/error signal from a previous stage.
    void startProbeStage(ProbeStage stage, const QString& exe,
                         const QStringList& args,
                         const QString& stdinData = QString());
    void finishProbeStage(int generation, int code,
                          QProcess::ExitStatus exitStatus,
                          const QString& startError = QString());
    // Read the current 7z link's target to stdout (`7z e -so -spd`,
    // wildcards off, `--` before the entry name; a stored password
    // goes on stdin as everywhere else). Nothing is written.
    void startSevenZipLinkStage();
    void finishProbeChecks();
    void endProbe();
    void clearConflict();
    // Pause for a password (wrong=true after a failed attempt).
    void askPassword(PwAction action, const QString& path,
                     bool intoNewFolder, bool wrong,
                     const QStringList& selection = QStringList());
    void clearPasswordPause();
    // True when tool output shows a password was needed/wrong.
    static bool passwordFailure(const QString& output);
    // Parse a verbose listing into rows/entries; returns unsafe count.
    int parseListing(const QString& format, const QString& output,
                     QVariantList& rows, QStringList& names,
                     qint64& totalBytes) const;
    QString unsafeReason(const QVariantList& rows) const; // "" when safe
    void setStatus(const QString& text, bool error);
    // Drop the on-screen listing whole (rows, name, info): a
    // failed list must never leave the previous archive's
    // contents up with Extract still enabled against them.
    void clearListing();
    // stdinData (the archive password + newline) is written to the
    // tool's stdin pipe; empty means stdin is /dev/null as before.
    void runJob(Job job, const QString& exe, const QStringList& args,
                const QString& what, const QString& successStatus,
                const QString& workingDirectory = QString(),
                const QString& stdinData = QString());
    void rebuildSourceRows();
    QString m_status, m_job, m_success, m_archiveName, m_archiveInfo;
    QString m_totalText, m_sourcesTotalText, m_pendingArchive;
    QString m_partialPath; // create target to remove on failure/cancel
    QString m_outBuffer, m_errBuffer;
    QStringList m_entries, m_sourcePaths, m_extractConflicts;
    QVariantList m_rows, m_sourceRows;
    // Paused extract awaiting the Replace / Skip / Cancel choice.
    QString m_pendingExtractPath, m_pendingDest;
    QVariantList m_pendingRows; // listing kept across the pause
    int m_pendingEntryCount = 0;
    bool m_pendingIntoNewFolder = false, m_conflictPending = false;
    bool m_busy = false, m_isError = false, m_cancelled = false;
    // Password pause + session-only passwords by archive path.
    bool m_passwordPending = false, m_archiveEncrypted = false;
    bool m_pwIntoNewFolder = false;
    PwAction m_pwAction = PwAction::None;
    // Running job's archive, so a password failure can pause + retry
    // the exact action (extract keeps its new-folder choice).
    QString m_jobArchivePath;
    bool m_jobIntoNewFolder = false, m_jobHadPassword = false;
    // Selected-entry extract selection, carried across the probe,
    // the conflict pause, the password pause and the job itself
    // so a retry never widens into a whole-archive extract.
    QStringList m_probeSelection, m_pendingSelection;
    QStringList m_pwSelection, m_jobSelection;
    // Running extract's destination + written entry names, for
    // the special/world-writable strip when the job ends.
    QString m_jobExtractDest;
    QStringList m_jobExtractNames;
    // Ancestor folders of written entries that the listing does
    // not name and that did not exist before the job started:
    // the tool creates them with its default mode (0777 under a
    // zero umask), so the strip covers them too. A parent that
    // already existed is the user's own folder, never listed.
    QStringList m_jobImplicitParents;
    // Written entry names (normalised) are the whole scope of
    // the size monitor and partial cleanup, plus the implicit
    // parents above: only paths the archive listing named (and
    // the folders the tool must create for them) count toward
    // the bomb limits or are removed on cancel/failure. A file
    // another app creates in the destination mid-extract is not
    // in the listing, so it is never counted or deleted.
    // m_jobPreExistingFolders records which written names were
    // already real folders before the job (merged into), so
    // cleanup never rmdirs the user's own folder.
    QSet<QString> m_jobPreExistingFolders;
    QSet<QString> m_jobExtractNameSet;
    // Skip-existing job: the tool never rewrites a listed
    // path (duplicates included), so the first identity
    // (dev:ino) the monitor sees at a listed non-folder path
    // is this job's file. A different identity there later
    // is another app's replacement after the tool wrote —
    // monitor/cleanup/strip leave it alone. (An arrival
    // before the tool reaches the entry and before the first
    // monitor scan is still indistinguishable from the
    // tool's own write; startExtract already excludes every
    // arrival up to job start.)
    bool m_jobSkipExisting = false;
    QHash<QString, QString> m_jobSeenIdentities;
    // Destination identity (dev:ino) at job start. The
    // monitor, cleanup and strip sweeps fstat-compare the
    // destination fd they open by path against it and
    // refuse to judge, unlink or chmod when it differs —
    // a destination renamed away and replaced by another
    // real folder mid-job is a foreign folder, however
    // cleanly it opens no-follow. Empty (recording failed)
    // is unknown, never a pass, fresh folder included;
    // cleanup likewise only rmdirs the fresh folder this
    // job actually created when the identity matches.
    QString m_jobDestIdentity;
    QTimer m_extractMonitor;
    bool m_limitTripped = false;
    QString m_limitWhy;
    QString m_pwPath, m_passwordError;
    QHash<QString, QString> m_passwords;
    int m_progressLines = 0, m_progressPercent = -1, m_unsafeCount = 0;
    Job m_jobKind = Job::None;
    QProcess m_proc;
    // Running extract probe (m_probing while a stage process runs).
    // No password copy is kept here: it is read from m_passwords when
    // the listing stage starts and fed on stdin, as before.
    QProcess m_probeProc;
    QTimer m_probeTimer;
    ProbeStage m_probeStage = ProbeStage::None;
    int m_probeGeneration = 0;
    bool m_probing = false, m_probeIntoNewFolder = false;
    bool m_probeHavePassword = false, m_probeCancelled = false;
    bool m_probeTimedOut = false;
    QString m_probePath, m_probeDest, m_probeExe;
    QByteArray m_probeOut, m_probeErr;
    QVariantList m_probeRows; // parsed listing, kept across stages
    int m_probeRawRows = 0; // rows before selection scoping
    // 7z symbolic links still to verify, and the one being read.
    QStringList m_probeLinkNames;
    int m_probeLinkIndex = 0;
};
