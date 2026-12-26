#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Reminders persisted as JSON (reminders.json + reminder-lists.json) in
// the app data folder. Due/early/subtask notifications fire from
// glass-remindd (daemon/) while the app is closed; the UI labels
// honestly whether that daemon is actually running.
//
// Item: {id, title, notes, due "yyyy-MM-dd[ HH:mm]"|"", priority 0..3
//        (0 none, 1 low, 2 medium, 3 high), flagged, done, listId,
//        created, completedAt, repeat, early, location, tags, url,
//        sortOrder (manual order: one global sequence across lists,
//        renumbered 0..n-1 on every reorder; files predating it are
//        seeded from their stored order, which was due-date order),
//        subtasks: [{id, title, done, created, completedAt,
//                    due "yyyy-MM-dd[ HH:mm]"|"", flagged}]}
//        Subtasks are a nested checklist (macOS grammar) with their
//        own due date and flag: an open flagged subtask surfaces its
//        parent in Flagged, an open subtask due today/overdue in
//        Today (and any open subtask due date in Scheduled).
//        Completing the parent completes them; a repeating parent's
//        next occurrence starts with them all open again, flags kept
//        and due dates shifted by the same repeat cycles.
//        (early is consumed by glass-remindd; location is a saved
//        preference with no geofence backend -- labelled in the UI)
// List: {id, name, color} -- one default "Reminders" list is created on
//        first run so every item always has a home (structure, not data).
// Smart list: {id, name, color, flaggedOnly, priorityMin (0 = any,
//        else priority >= it), tag, dueMode (any|overdue|today|week|
//        month|none), listId ("" = any list), includeCompleted} in
//        reminder-smartlists.json. At least one rule is required;
//        matching is ALL rules, live. Open subtasks surface their
//        parent for the flag/due rules like the built-in lists.
//        Deleting a list clears that rule; a smart list left with
//        no rules is removed rather than matching everything.
class RemindersBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Reminders)
    QML_SINGLETON
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    // Lists decorated with openCount, in user order.
    Q_PROPERTY(QVariantList lists READ lists NOTIFY changed)
    // Open counts per smart list (completedCount counts done items).
    // Today includes overdue, like macOS.
    Q_PROPERTY(int todayCount READ todayCount NOTIFY changed)
    Q_PROPERTY(int scheduledCount READ scheduledCount NOTIFY changed)
    Q_PROPERTY(int flaggedCount READ flaggedCount NOTIFY changed)
    Q_PROPERTY(int allCount READ allCount NOTIFY changed)
    Q_PROPERTY(int completedCount READ completedCount NOTIFY changed)
    Q_PROPERTY(int overdueCount READ overdueCount NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    // Custom smart lists decorated with count (matching rows,
    // completed included only when the rule says so).
    Q_PROPERTY(QVariantList smartLists READ smartLists NOTIFY changed)
public:
    explicit RemindersBackend(QObject* parent = nullptr);
    QVariantList items() const;
    QVariantList lists() const;
    int todayCount() const { return counts().value(QStringLiteral("today")).toInt(); }
    int scheduledCount() const { return counts().value(QStringLiteral("scheduled")).toInt(); }
    int flaggedCount() const { return counts().value(QStringLiteral("flagged")).toInt(); }
    int allCount() const { return counts().value(QStringLiteral("all")).toInt(); }
    int completedCount() const { return counts().value(QStringLiteral("completed")).toInt(); }
    int overdueCount() const { return counts().value(QStringLiteral("overdue")).toInt(); }
    QString error() const { return m_error; }
    QVariantList smartLists() const;

    // Returns the new id, or "" with `error` set.
    Q_INVOKABLE QString addItem(const QString& title, const QString& due,
                             int priority, const QString& listId,
                             bool flagged, const QString& notes);
    // Organisation extras (repeat/early/location/tags/url), saved on
    // the item; empty strings clear them.
    Q_INVOKABLE void setItemExtras(const QString& id, const QString& repeat,
                                   const QString& early,
                                   const QString& location,
                                   const QString& tags, const QString& url);
    // QA hook: GLASS_REM_STATE env (today|scheduled|all|flagged|
    // completed|list|new) for screenshot states; batch586:
    // armed only offscreen + GLASS_SCREENSHOT, empty in prod.
    Q_INVOKABLE QString initialState() const;
    // Small UI preferences (sidebar visibility) in QSettings,
    // same shape as Text Editor's Doc.setting/setSetting.
    Q_INVOKABLE QString setting(const QString& key,
                                const QString& fallback) const;
    Q_INVOKABLE void setSetting(const QString& key,
                                const QString& value);
    // True when glass-remindd currently owns its D-Bus name
    // (ListNames only — checking never activates the daemon).
    // False also when this build has no QtDBus or no session bus,
    // so the UI can label honestly that notifications will not fire.
    Q_INVOKABLE bool notificationDaemonRunning() const;
    Q_INVOKABLE void updateItem(const QString& id, const QString& title,
                                const QString& due, int priority,
                                const QString& listId, bool flagged,
                                const QString& notes);
    // Manual reorder: move `id` to just before (placeAfter=false)
    // or just after (true) `targetId` in the global manual order;
    // an empty targetId means the very start/end respectively.
    // The UI passes the visible neighbour, so dragging inside a
    // filtered view (Today, a smart list) slots the reminder next
    // to that neighbour and leaves hidden reminders' relative
    // order untouched. Returns false with `error` set for an
    // unknown id/target; moving onto itself or into the slot it
    // already occupies is a successful no-op.
    Q_INVOKABLE bool reorderItem(const QString& id,
                                 const QString& targetId,
                                 bool placeAfter);
    Q_INVOKABLE void toggleDone(const QString& id);
    Q_INVOKABLE void toggleFlag(const QString& id);
    Q_INVOKABLE void removeItem(const QString& id);
    Q_INVOKABLE void clearDone(); // every completed reminder, all lists

    // Subtasks (nested checklist on one reminder). addSubtask returns
    // the new subtask id, or "" with `error` set. moveSubtask takes a
    // delta (-1 up, +1 down) and clamps at the ends.
    Q_INVOKABLE QVariantList subtasks(const QString& parentId) const;
    Q_INVOKABLE QString addSubtask(const QString& parentId,
                                   const QString& title);
    Q_INVOKABLE void toggleSubtask(const QString& parentId,
                                   const QString& subtaskId);
    Q_INVOKABLE void renameSubtask(const QString& parentId,
                                   const QString& subtaskId,
                                   const QString& title);
    Q_INVOKABLE void removeSubtask(const QString& parentId,
                                   const QString& subtaskId);
    Q_INVOKABLE void moveSubtask(const QString& parentId,
                                 const QString& subtaskId, int delta);
    // Drag reorder: move `subtaskId` to just before
    // (placeAfter=false) or just after (true) `targetId` within
    // the same parent's checklist; an empty targetId means the
    // very start/end respectively (mirrors reorderItem). Returns
    // false with `error` set for an unknown parent/subtask/target;
    // dropping onto itself or into its current slot is a
    // successful no-op. Order is the stored list order -- due,
    // flag and done state travel with the subtask.
    Q_INVOKABLE bool reorderSubtask(const QString& parentId,
                                    const QString& subtaskId,
                                    const QString& targetId,
                                    bool placeAfter);
    // Per-subtask due date ("" clears) and flag. subtasks() rows are
    // decorated with dueLabel / overdue / dueToday, computed live.
    Q_INVOKABLE void setSubtaskDue(const QString& parentId,
                                   const QString& subtaskId,
                                   const QString& due);
    Q_INVOKABLE void toggleSubtaskFlag(const QString& parentId,
                                       const QString& subtaskId);
    Q_INVOKABLE void clearCompletedSubtasks(const QString& parentId);

    Q_INVOKABLE void addList(const QString& name, const QString& color);
    Q_INVOKABLE void editList(const QString& id, const QString& name,
                              const QString& color);
    // Deleting a list moves its reminders to the first remaining list;
    // the last list cannot be deleted.
    Q_INVOKABLE void removeList(const QString& id);

    // Smart lists: criteria {flaggedOnly, priorityMin, tag, dueMode,
    // listId, includeCompleted}; create/update return {ok, error}
    // (+id on create). Names 1-40 chars, unique case-insensitively,
    // may not shadow a built-in list.
    Q_INVOKABLE QVariantMap createSmartList(const QString& name,
                                            const QString& color,
                                            const QVariantMap& criteria);
    Q_INVOKABLE QVariantMap updateSmartList(const QString& id,
                                            const QString& name,
                                            const QString& color,
                                            const QVariantMap& criteria);
    Q_INVOKABLE QVariantMap deleteSmartList(const QString& id);
    Q_INVOKABLE QString describeSmartList(const QString& id) const;

    // mode: today|scheduled|flagged|all|completed|overdue|list|smart
    // listId applies to mode "list" ("" = first list) and carries
    // the smart-list id for mode "smart". query matches
    // title, notes, subtask titles and list name, case-insensitive.
    // Rows are decorated: overdue, dueToday, dueLabel, listName,
    // listColor, subtaskTotal, subtaskDone, subtaskOpen,
    // subtaskFlagged (open), subtaskOverdue (open),
    // subtaskNextDueLabel (earliest open subtask due, "" if none).
    Q_INVOKABLE QVariantList filtered(const QString& mode,
                                      const QString& listId,
                                      const QString& query) const;
    // Natural-language quick add. parseQuickAdd recognises date /
    // time / repeat / flag / priority / #tag phrases at the START or
    // END of the text only ("Buy milk tomorrow 9am flagged #food",
    // "Remind me to call mom next Friday", "Water plants every
    // Friday") and returns {title, due, repeat, flagged, priority,
    // tags, matched, summary} with the phrases stripped from the
    // title. Conservative by design: a phrase buried mid-title is
    // left alone ("Tomorrowland tickets" is just a title), invalid
    // dates ("Feb 30", "at 25:00") are never stripped or invented,
    // and repeats the model cannot represent ("every other week")
    // stay in the title. Date-only phrases stay date-only (due end
    // of day); a bare time means today, rolling to tomorrow once
    // past; "next Friday" is strictly future, bare "Friday" includes
    // today. parseQuickAddAt takes an ISO "now" for deterministic
    // tests; empty/invalid means the real clock.
    Q_INVOKABLE QVariantMap parseQuickAdd(const QString& text) const;
    Q_INVOKABLE QVariantMap parseQuickAddAt(const QString& text,
                                            const QString& nowIso) const;
    // Quick-add entry point: parsed fields win; defaultDue /
    // defaultFlagged (from the current smart list) apply only where
    // the text said nothing. Returns the new id, or "" with `error`
    // set (e.g. the text was only a date, no title).
    Q_INVOKABLE QString addQuickItem(const QString& text,
                                     const QString& defaultDue,
                                     const QString& defaultListId,
                                     bool defaultFlagged);
    // Due-date helpers for the editor's quick chips.
    Q_INVOKABLE QString dueToday() const;     // today 09:00 (or +1h if past)
    Q_INVOKABLE QString dueTomorrow() const;  // tomorrow 09:00
    Q_INVOKABLE QString dueNextWeek() const;  // +7 days 09:00
signals:
    void changed();
private:
    // Settings > Privacy > Reminders master switch (batch945):
    // Reminders has no portal table, so the app reads the shared
    // store itself. ensureLoaded() is the gated lazy load: while
    // the master is OFF nothing is read, and re-enabling reloads
    // before any persist() can overwrite the stores.
    bool ensureLoaded() const;
    QVariantMap counts() const;
    QVariantMap cleanSmartList(const QVariantMap& in, QString* error,
                               bool lenient) const;
    QVariantMap smartListById(const QString& id) const;
    bool matchesSmartList(const QVariantMap& sl,
                          const QVariantMap& item) const;
    void persist();
    bool validDue(const QString& due);
    QString firstListId() const;
    mutable QVariantList m_items;
    mutable QVariantList m_lists;
    mutable QVariantList m_smartLists;
    mutable QString m_error;
    mutable bool m_loaded = false;
    mutable bool m_dirtyPending = false; // load-time normalisation to persist
};
