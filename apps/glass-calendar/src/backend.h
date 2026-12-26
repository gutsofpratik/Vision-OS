#pragma once
#include "caldav.h"
#include <QObject>
#include <functional>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Local events persisted as JSON in AppDataLocation, plus optional
// CalDAV sync (RFC 4791): PROPFIND discovery, REPORT calendar-query
// pull, PUT/DELETE push guarded by ETags (If-Match / If-None-Match).
// Nothing is seeded or faked; offline/auth failures are reported
// verbatim in syncError and local data is left untouched.
//
// Synced event maps additionally carry: uid, href, etag,
// calendarHref, calendarName, kind (event|todo), organizer /
// organizerName, attendees [{email,name,partstat,role,rsvp}],
// selfPartstat, status, sequence, tzid ("" floating, "UTC", or a
// TZID name), endDate (multi-day), percentComplete, priority,
// dirty (local edits not yet pushed), conflict + conflictKind
// (modified|deleted) + conflictEtag, extraProps / rawSubcomponents /
// rawTimezones (unmodelled iCalendar data carried verbatim).
// Account config (server/user/email/calendars, never the password)
// lives in caldav.json. The password is never persisted in
// plaintext: QtKeychain when the build has it, else
// GLASS_CALDAV_PASSWORD, else memory-only for this session (typed
// again next launch) — passwordSource labels which, honestly. A
// plaintext password file left by an older build is read into
// memory once at startup and deleted.
//
// Event map fields: id, title, date (ISO), time / endTime ("HH:MM",
// empty = all day), endDate (ISO last day inclusive, "" = single
// day; a timed event may end at an earlier clock time on endDate),
// location, notes, color (blue|violet|green|orange|
// red|teal — the local "calendars"), allDay, created, updated,
// alertMinutes (-1 = no alert, else minutes before the start;
// all-day events anchor at 09:00 local on the start day, so
// 1440 = 09:00 the day before — the glass-calendard daemon fires
// it as a desktop notification, and it round-trips to CalDAV/.ics
// as a VALARM TRIGGER),
// rrule (canonical RRULE value, "" = one-off), exdates (ISO dates of
// skipped occurrences), recurrenceId + originalDate (set only on an
// edited single occurrence — an override of the series master).
// Occurrence maps additionally carry spanDays / isMultiDay and an
// occurrence-relative endDate; eventsOn adds viewDate / spanIndex /
// isSpanStart / isSpanEnd for the day being shown. A multi-day
// occurrence overlaps a range when any covered day falls in it, so
// it appears on every day it spans (month cells, all-day strip,
// agenda, upcoming while still running).
//
// Time zones: stored date/time/endDate are always LOCAL wall time;
// tzid names the zone the event was created in ("" = local/floating,
// "UTC", an IANA name, a Windows name from Outlook, or an
// unrecognised name kept verbatim). The editor's date/time fields
// are wall time IN tzid; add/updateEventEx convert them to the
// local stored form, and CalDAV/.ics export converts back, so the
// zone and its wall time are preserved. All-day events carry no
// zone (an iCalendar DATE has none). Recurrence expansion steps in
// local wall time, so a foreign-zone series crossing that zone's
// DST change can drift an hour from the origin zone's wall clock
// in local display (the exported RRULE + TZID DTSTART still expand
// correctly on a server); EXDATE/override anchors and RRULE UNTIL
// dates are local occurrence dates.
//
// Recurrence: FREQ=DAILY|WEEKLY|MONTHLY|YEARLY with INTERVAL, COUNT,
// UNTIL, BYDAY (incl. ordinal 2TU/-1FR for monthly/yearly),
// BYMONTHDAY (incl. negative), BYMONTH, BYSETPOS and WKST. DTSTART
// (the event date) is always the first occurrence. EXDATE removes
// occurrences (they still count toward COUNT, per RFC 5545);
// overrides replace one occurrence. Unsupported RRULE parts are
// rejected with a named error, never silently dropped. Occurrence
// maps returned by eventsOn/eventsInRange/upcoming/search carry
// date=occurrence date, seriesId, seriesDate, occurrenceDate,
// isRecurring, isOccurrence, isOverride; `events` stays the raw
// stored masters+overrides.
class CalendarBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Calendar)
    QML_SINGLETON
    Q_PROPERTY(QVariantList events READ events NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString today READ today CONSTANT)
    // CalDAV account + sync state (all NOTIFY changed).
    Q_PROPERTY(bool accountConfigured READ accountConfigured NOTIFY changed)
    Q_PROPERTY(QString accountServer READ accountServer NOTIFY changed)
    Q_PROPERTY(QString accountUser READ accountUser NOTIFY changed)
    Q_PROPERTY(QString accountEmail READ accountEmail NOTIFY changed)
    Q_PROPERTY(QString passwordSource READ passwordSource NOTIFY changed)
    Q_PROPERTY(bool syncing READ syncing NOTIFY changed)
    Q_PROPERTY(QString syncStatus READ syncStatus NOTIFY changed)
    Q_PROPERTY(QString syncError READ syncError NOTIFY changed)
    Q_PROPERTY(QString lastSync READ lastSync NOTIFY changed)
    Q_PROPERTY(QVariantList remoteCalendars READ remoteCalendars NOTIFY changed)
    Q_PROPERTY(QString defaultCalendarHref READ defaultCalendarHref NOTIFY changed)
    Q_PROPERTY(QVariantList invitations READ invitations NOTIFY changed)
    Q_PROPERTY(QVariantList conflicts READ conflicts NOTIFY changed)
public:
    explicit CalendarBackend(QObject* parent = nullptr);
    QVariantList events() const;
    QString error() const { return m_error; }
    QString today() const;
    bool accountConfigured() const;
    QString accountServer() const;
    QString accountUser() const;
    QString accountEmail() const;
    QString passwordSource() const {
        return m_loaded ? m_passwordSource : QString();
    }
    bool syncing() const { return m_syncing; }
    QString syncStatus() const { return m_syncStatus; }
    QString syncError() const { return m_syncError; }
    QString lastSync() const { return masterOn() ? m_lastSync : QString(); }
    QVariantList remoteCalendars() const {
        return masterOn() && m_loaded ? m_calendars : QVariantList();
    }
    QString defaultCalendarHref() const;
    // Events where someone else is ORGANIZER and the account identity
    // is an ATTENDEE; selfPartstat NEEDS-ACTION/"" = new invitation.
    QVariantList invitations() const;
    QVariantList conflicts() const;

    // Saves the account (empty password keeps the stored one) and
    // starts discovery + sync. Returns false with syncError set when
    // the fields themselves are unusable; network results are async.
    Q_INVOKABLE bool connectAccount(const QString& server,
                                    const QString& user,
                                    const QString& email,
                                    const QString& password);
    // Detaches the account; synced events stay as local copies.
    Q_INVOKABLE void removeAccount();
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void setDefaultCalendar(const QString& href);
    // response: accepted | declined | tentative. Writes PARTSTAT on
    // the account's ATTENDEE line and pushes (If-Match guarded).
    Q_INVOKABLE bool respondToInvitation(const QString& eventId,
                                         const QString& response);
    // keepLocal=true pushes the local copy over the server's;
    // false discards local edits and re-pulls the server copy.
    Q_INVOKABLE void resolveConflict(const QString& eventId, bool keepLocal);

    // Grid helpers so QML never reimplements calendar maths.
    Q_INVOKABLE QVariantMap monthInfo(int year, int month) const; // days, firstWeekday(1=Mon), label; empty if invalid
    Q_INVOKABLE QString monthLabel(int year, int month) const;
    Q_INVOKABLE int daysInMonth(int year, int month) const; // 0 if invalid, never an invented 30
    // 42 cells (6 weeks, Monday-first) incl. adjacent-month days:
    // {date, day, inMonth, isToday, weekday}
    Q_INVOKABLE QVariantList monthGrid(int year, int month, int firstDay = 1) const;
    // Monday..Sunday of the week containing `date`:
    // {date, day, weekdayName, isToday}
    // Invalid/oversize date: 7 blank entries, never the current week.
    Q_INVOKABLE QVariantList weekDates(const QString& date, int firstDay = 1) const;
    Q_INVOKABLE QString addDays(const QString& date, int days) const;
    Q_INVOKABLE int daysBetween(const QString& from, const QString& to) const; // 0 if either invalid/oversize
    // Empty for an invalid/oversize date or format; input never echoed.
    Q_INVOKABLE QString dateLabel(const QString& date, const QString& format) const;
    Q_INVOKABLE QString nowTime() const; // "HH:MM", for the week/day now-line
    // QA hook: GLASS_CAL_STATE env (month|calendars|invitations|day|
    // context|event|reminder|year|account) for screenshot states.
    Q_INVOKABLE QString initialState() const;

    Q_INVOKABLE QVariantList eventsOn(const QString& date) const; // occurrences, all-day first
    Q_INVOKABLE QVariantList eventsInRange(const QString& from, const QString& to) const;
    Q_INVOKABLE QVariantList upcoming(const QString& fromDate, int limit) const;
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE bool hasEvents(const QString& date) const;
    // Human summary, e.g. "Every 2 weeks on Mon, Wed · 10 times".
    // "" for a one-off; the parse error text for an invalid rule.
    Q_INVOKABLE QString describeRecurrence(const QString& rrule,
                                           const QString& date) const;
    // "" when valid (or empty), else the named problem.
    Q_INVOKABLE QString validateRecurrence(const QString& rrule,
                                           const QString& date) const;

    // Returns the new id, or "" with `error` set. Empty time = all day;
    // empty endTime with a start defaults to +1 hour.
    Q_INVOKABLE QString addEvent(const QString& title, const QString& date,
                                 const QString& time, const QString& endTime,
                                 const QString& location, const QString& notes,
                                 const QString& color);
    Q_INVOKABLE bool updateEvent(const QString& id, const QString& title,
                                 const QString& date, const QString& time,
                                 const QString& endTime, const QString& location,
                                 const QString& notes, const QString& color);
    Q_INVOKABLE void removeEvent(const QString& id);
    // Recurrence-aware variants. scope: "series" (whole series),
    // "occurrence" (only occurrenceDate — edit creates an override,
    // delete adds an EXDATE), "following" (occurrenceDate onward —
    // the series is split: master truncated, new series created).
    // endDate: last day inclusive ("" or == date = single day).
    // alertMinutes: -1 = none, else 0..40320 minutes before the
    // start (see the field comment above). Default keeps older
    // callers/tests compiling; the legacy add/updateEvent preserve
    // any existing alert instead of stripping it.
    // tzid: zone the date/time/endDate fields are wall time in
    // ("" = local/floating, the default for new events; "UTC" or an
    // IANA/Windows name converts to local storage and is kept for
    // export; an unrecognised name keeps its wall time verbatim,
    // matching import). A wall time inside a spring-forward gap is
    // refused by name; an ambiguous fall-back time is its second
    // occurrence. All-day events store no zone.
    Q_INVOKABLE QString addEventEx(const QString& title, const QString& date,
                                   const QString& time, const QString& endTime,
                                   const QString& location, const QString& notes,
                                   const QString& color, const QString& rrule,
                                   const QStringList& exdates,
                                   const QString& endDate,
                                   int alertMinutes = -1,
                                   const QString& tzid = QString());
    Q_INVOKABLE bool updateEventEx(const QString& id, const QString& title,
                                   const QString& date, const QString& time,
                                   const QString& endTime,
                                   const QString& location,
                                   const QString& notes, const QString& color,
                                   const QString& rrule,
                                   const QStringList& exdates,
                                   const QString& scope,
                                   const QString& occurrenceDate,
                                   const QString& endDate,
                                   int alertMinutes = -1,
                                   const QString& tzid = QString());
    // Time-zone picker support. timeZones: [{id, label}] IANA zones
    // (tzdata plumbing hidden, UTC kept), label "City — Region/Id"
    // style for search; the local entry is the caller's "" value.
    Q_INVOKABLE QVariantList timeZones() const;
    Q_INVOKABLE QString localTimeZoneId() const;
    // "" -> "Local (Asia/Kolkata)"; a known zone -> its id; an
    // unrecognised name -> itself + " (unrecognised)".
    Q_INVOKABLE QString timeZoneLabel(const QString& tzid) const;
    // Convert a wall date/time between zones, preserving the
    // instant ("" = local on either side). Returns
    // {ok, date, time, error}: ok=false with a named error when a
    // zone is unrecognised or the wall time does not exist in the
    // source zone (spring-forward gap). An ambiguous wall time
    // (fall-back) converts as its second occurrence; see
    // wallTimeIssue for the label the UI shows before saving.
    Q_INVOKABLE QVariantMap convertWallTime(const QString& date,
                                            const QString& time,
                                            const QString& fromTzid,
                                            const QString& toTzid) const;
    // "" when the wall time is ordinary in tzid ("" = local), else
    // a human sentence naming the spring-forward gap (the save is
    // refused) or the fall-back repeat (second occurrence used).
    Q_INVOKABLE QString wallTimeIssue(const QString& date,
                                      const QString& time,
                                      const QString& tzid) const;
    // "None" / "At time of event" / "15 minutes before" / … for an
    // alertMinutes value ("" only for out-of-range input).
    Q_INVOKABLE QString alertLabel(int alertMinutes) const;
    // True when glass-calendard currently owns its D-Bus name
    // (ListNames only — checking never activates the daemon).
    // False also when this build has no QtDBus or no session bus,
    // so the UI can label honestly that alerts will not fire.
    Q_INVOKABLE bool alertDaemonRunning() const;
    Q_INVOKABLE void removeEventEx(const QString& id, const QString& scope,
                                   const QString& occurrenceDate);
    // iCalendar file export/import (macOS File > Export/Import
    // grammar), through the same VEVENT/VTODO conversion CalDAV
    // uses — recurrence, EXDATEs, overrides, multi-day spans,
    // attendees and unmodelled properties round-trip. Export never
    // overwrites (next free "name 2.ics"); import adds local copies
    // (never pushed as someone else's resource), skips duplicates
    // by UID + RECURRENCE-ID, and counts broken components instead
    // of dropping them silently. Both return a result map:
    // export {ok, path, count, error},
    // import {ok, added, duplicates, skipped, error}.
    Q_INVOKABLE QVariant exportIcs(const QString& path);
    Q_INVOKABLE QVariant importIcs(const QString& path);
signals: void changed();
private:
    bool validate(const QString& title, const QString& date, const QString& time,
                  const QString& endTime, const QString& endDate,
                  const QString& tzid, QVariantMap& fields);
    bool validateRecurrenceFields(const QString& rrule, const QString& date,
                                  const QStringList& exdates,
                                  QVariantMap& fields);
    void persist();
    // CalDAV internals (backend.cpp).
    QString selfEmail() const;
    void loadSyncState() const;
    bool ensureLoaded() const;
    bool masterOn() const;
    bool saveSyncState();
    // Detaches synced events/tombstones/calendars from the account
    // (events stay as local copies). Used by removeAccount and by
    // connectAccount when the account identity changes, so one
    // account's events are never pushed with another's credentials.
    void detachSynced();
    // cb(password, error): error names a keychain failure (locked,
    // no backend) distinctly from "no password stored" (both empty).
    void resolvePassword(
        std::function<void(const QString&, const QString&)> cb);
    void storePassword(const QString& password,
                       std::function<void(bool, const QString&)> cb);
    void startSync();
    // A stale run (account removed/changed mid-sync) unwinds here:
    // releases the syncing flag if it still owns it and honours a
    // queued rerun for the new account.
    void syncRunStale(int generation);
    // mutable: a master-OFF launch loads nothing; the first
    // read/write after the master returns ON reloads the stores
    // (batch940) instead of persisting an empty list over them.
    mutable QVariantList m_events; mutable QString m_error;
    mutable bool m_loaded = false;
    CalDavClient m_caldav;
    mutable QVariantMap m_account; // server,user,email,defaultCalendarHref
    mutable QVariantList m_calendars;   // {href,name,color,components}
    mutable QVariantList m_tombstones;  // {href,etag,calendarHref,uid}
    mutable QString m_lastSync, m_syncStatus, m_syncError,
        m_passwordSource;
    mutable QString m_sessionPassword; // memory only, never on disk
    bool m_syncing = false;
    bool m_syncQueued = false; // syncNow/connect during a run: rerun
    // Bumped on remove/connect; a sync run whose generation no
    // longer matches must not touch state (its requests may still
    // be in flight with the old account's credentials).
    int m_syncGeneration = 0;
    int m_activeSyncGeneration = -1;
};
