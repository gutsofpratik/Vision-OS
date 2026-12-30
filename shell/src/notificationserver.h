#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QVariantList>
#include <QVector>
#include <QSet>
#include <QHash>
class NotificationAdaptor;
// Notification centre + banner store, and the shell's
// org.freedesktop.Notifications D-Bus server (via NotificationAdaptor).
// Real implementation, honest limits:
//  - Capabilities advertised: "body" and "actions" only. Body markup is
//    NOT claimed; tags are stripped for display instead of rendered.
//  - No image-data / icon-static / sound hints, no inline reply.
//  - CloseNotification on an unknown id is ignored (spec suggests an
//    error reply; clients in the wild tolerate silence better).
//  - Registration never steals the name: if another daemon (mako, dunst,
//    Plasma) already owns org.freedesktop.Notifications, serviceRegistered
//    stays false and the centre shows why banners from apps won't arrive.
// Focus: effective mode from the shared focus/* store (glass-ui.conf,
// written by Settings, watched live) — manual activeMode or a mode
// whose schedule window is running. While effective, non-critical
// banners are held except allowed apps and (when enabled)
// time-sensitive categories; critical always banners. hideBadges /
// dimLockScreen mirror the active mode's options for MenuBar/Lock.
// Per-app policy (Settings > Notifications > app, shared store
// notifications/notif-app-<slug>-*): allow / desktop banner / centre /
// lock screen / alert style / time-sensitive / previews override /
// grouping, badge (menu-bar badge count) and sound (banner earcon),
// read fresh at notify() so a Settings change applies to the next
// notification without a shell restart. Speak announcements
// (Settings > Accessibility > Spoken Content, shared a11y/*) speaks
// the summary of notifications that break through Focus, via
// spd-say/espeak when installed.
// Snoozed items leave the centre list until they wake.
// Scheduled summary (Settings > Notifications): low/normal,
// non-time-sensitive banners are held and delivered together at
// the top of the hour (critical/time-sensitive/call/IM banner
// immediately; turning the row off releases held banners).
// Display sleeping: while every connected DRM connector reports
// DPMS off, non-critical banners wait for wake unless the
// "when the display is sleeping" row allows them.
// Login items: a new ~/.config/autostart entry posts a banner
// when Settings > Login Items > Notify is on (default).
// Restart-needed: glass-shell's post_upgrade writes
// /run/glassos/restart-needed when an update lands inside a
// running session (old QML stays in memory until relogin, so
// the update looks like "nothing changed"). A marker newer
// than this shell's start banners once, persistently, "log
// out or restart to apply"; an older marker (relogin already
// applied it, reboot clears /run) stays silent. The session
// is never force-restarted. GLASS_SHELL_RESTART_MARKER
// overrides the path for the harness.
// Verification-code AutoFill (Settings > AutoFill & Passwords >
// Verification codes + Passwords & Keys > AutoFill verification
// codes, shared customize/*): a notification whose text carries
// a code (keyword + 4-8 digits, e.g. an SMS relayed by KDE
// Connect) has the code copied to the clipboard for pasting,
// while the AutoFill toggle is on. The picker decides the rest:
// "Delete after use" clears the clipboard 30s later if it still
// holds the code, "Keep" leaves it, "Ask" copies nothing until
// the item's Copy code action is tapped (then the same 30s
// clear applies). No code is ever typed into another app.
// Screen sharing / mirroring (Settings > Notifications): while a
// screencast (PipeWire Stream/Output/Video node from KWin/the
// portal), a mirrored output pair (kscreen-doctor: two enabled
// outputs at one position) or a remote-desktop server (wayvnc /
// gnome-remote-desktop process) is active, "Hide previews while
// screen sharing" blanks notification bodies on every shell
// surface and "When mirroring or sharing the display" off holds
// non-critical banners until sharing ends (critical still
// banners, preview-hidden). Detection polls every 5s and only
// while a pref needs it; a missing tool means "not sharing",
// never a guessed hold. GLASS_SHELL_SHARING_FIXTURE=1/0 is the
// harness fixture hook (same pattern as the IIO/backlight ones).
class NotificationServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Notifications)
    QML_SINGLETON
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(QVariantList lockItems READ lockItems NOTIFY itemsChanged)
    Q_PROPERTY(QVariantList banners READ banners NOTIFY bannersChanged)
    Q_PROPERTY(int count READ count NOTIFY itemsChanged)
    // Centre items whose app allows badging (per-app Badge row);
    // count stays the full centre count for the centre itself.
    Q_PROPERTY(int badgeCount READ badgeCount NOTIFY itemsChanged)
    Q_PROPERTY(int snoozedCount READ snoozedCount NOTIFY itemsChanged)
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY focusModeChanged)
    Q_PROPERTY(QString focusModeName READ focusModeName NOTIFY focusModeChanged)
    Q_PROPERTY(bool hideBadges READ hideBadges NOTIFY focusModeChanged)
    Q_PROPERTY(bool dimLockScreen READ dimLockScreen NOTIFY focusModeChanged)
    Q_PROPERTY(bool serviceRegistered READ serviceRegistered NOTIFY serviceChanged)
    Q_PROPERTY(QString serviceError READ serviceError NOTIFY serviceChanged)
public:
    explicit NotificationServer(QObject* parent = nullptr);
    QVariantList items() const;    // centre list, newest first, snoozed excluded
    QVariantList lockItems() const; // lock list: previews policy applied
    QVariantList banners() const;  // live toasts, newest first
    int count() const;
    int badgeCount() const;
    int snoozedCount() const;
    bool focusMode() const { return !m_effectiveMode.isEmpty(); }
    QString focusModeName() const { return m_effectiveName; }
    bool hideBadges() const { return m_hideBadges; }
    bool dimLockScreen() const { return m_dimLock; }
    bool serviceRegistered() const { return m_registered; }
    QString serviceError() const { return m_serviceError; }

    // Called by the D-Bus adaptor (freedesktop spec signatures).
    // Security batch671: sender is the D-Bus unique name of the
    // calling connection (empty only for in-process callers --
    // test notification, login-item and restart banners). A
    // replaces_id / CloseNotification from a different sender
    // must never replace or withdraw another sender's item:
    // ids are sequential, so any session process could guess
    // one and hijack or delete e.g. a mail/bank notification.
    uint notify(const QString& appName, uint replacesId, const QString& appIcon,
                const QString& summary, const QString& body,
                const QStringList& actions, const QVariantMap& hints,
                int expireTimeoutMs,
                const QString& sender = QString());
    void closeNotification(uint id,
                           const QString& sender = QString()); // reason 3

    Q_INVOKABLE void setFocusMode(bool on);
    // Timed Focus (menu-bar Focus dropdown: For 1 hour / Until
    // this evening): same mode, auto-expires; indefinite
    // setFocusMode clears the deadline.
    Q_INVOKABLE void setFocusForMinutes(int minutes);
    Q_INVOKABLE void dismiss(uint id);          // reason 2 (user)
    Q_INVOKABLE void dismissGroup(const QString& app,
                                  const QString& desktopEntry = QString());
    Q_INVOKABLE void clearAll();
    Q_INVOKABLE void snooze(uint id, int minutes);
    Q_INVOKABLE void dismissBanner(uint id);    // toast only; stays in centre
    // Batch652 F1/F8: hover/press and lock hold a banner's
    // expiry (mac holds while hovered / on the lock screen);
    // remaining time is stored and resumed, never reset.
    Q_INVOKABLE void setBannerHeld(uint id, bool held);
    Q_INVOKABLE void setBannersLocked(bool locked);
    Q_INVOKABLE void invokeAction(uint id, const QString& key);
    // Card-body click: invoke the sender's "default" action (opens the
    // app) when it declared one. Returns false when there is none, so
    // the caller can fall back (banner -> open centre) instead of
    // pretending a click did something.
    Q_INVOKABLE bool invokeDefaultAction(uint id);
    // Explicitly labelled self-test so the banner path can be verified
    // without another app; never seeded silently.
    Q_INVOKABLE void sendTestNotification();
    // Verification-code extraction (see header note); empty when
    // the text carries no keyword+digits code. Invokable so the
    // harness and QA can probe the exact matcher notify() uses.
    Q_INVOKABLE QString verificationCodeIn(const QString& text) const;
signals:
    void itemsChanged();
    void bannersChanged();
    void focusModeChanged();
    void serviceChanged();
    // Forwarded to the adaptor, which re-emits them on the bus.
    void notificationClosed(uint id, uint reason);
    void actionInvoked(uint id, const QString& actionKey);
private:
    struct Item {
        uint id = 0;
        QString app, icon, summary, body;
        QVariantList actions; // [{key,label}]
        qint64 createdMs = 0;
        qint64 bannerDeadlineMs = 0; // 0 = banner does not auto-expire
        qint64 bannerRemainingMs = -1; // >=0 while expiry held (F1/F8)
        bool hoverHeld = false, lockHeld = false;
        qint64 lastInvokeMs = 0; QString lastInvokeKey; // F7 debounce
        qint64 snoozedUntilMs = 0;   // 0 = not snoozed
        int urgency = 1;             // 0 low, 1 normal, 2 critical
        bool resident = false;
        QString category, desktopEntry;
        QString sender; // D-Bus unique name; "" = in-process (batch671)
        bool timeSensitive = false;
        // Per-app policy snapshot taken at notify() (see header note).
        bool showDesktop = true;   // banner surface allowed
        bool showCentre = true;    // listed in Notification Centre
        bool showLock = true;      // listed on the lock screen
        bool appTimeSensitive = true; // may break through Focus when urgent
        bool badge = true;            // counts in the menu-bar badge
        bool sound = true;            // banner plays the alert earcon
        QString previews;          // "" = inherit the global policy
        QString grouping = QStringLiteral("Automatic");
        QString code;              // detected verification code, if any
        bool summaryHeld = false;  // waiting for the hourly summary
        bool sleepHeld = false;    // waiting for the display to wake
        bool sharingHeld = false;  // waiting for sharing to end
    };
    struct AppPolicy {
        bool allow = true;
        bool desktop = true, centre = true, lock = true;
        bool timeSensitive = true;
        bool badge = true, sound = true;
        QString style = QStringLiteral("Temporary"); // Temporary|Persistent|None
        QString previews;          // "" = inherit global
        QString grouping = QStringLiteral("Automatic");
    };
    AppPolicy appPolicy(const QString& appName,
                        const QString& desktopEntry) const;
    Item* find(uint id);
    uint nextId(); // never 0 (spec-invalid)
    QVariantMap toMap(const Item& it, bool forLock = false) const;
    void addBanner(uint id);
    void applyBannerHold(Item& it); // F1/F8 deadline pause/resume
    bool m_bannersLocked = false;
    void removeBanner(uint id);
    void removeItem(uint id, uint reason);
    void tick();
    // One-shot deadline timer: banner/snooze deadlines, the
    // next Focus/summary minute, sleep-held checks and the 60 s
    // sharing probe schedule the next wakeup. No 1 s idle tick.
    void scheduleTick();
    void reloadFocus(bool force = false); // shared store -> mode
    bool displaySleeping() const;
    void releaseHeld(bool summary, bool sleep, bool sharing = false);
    // Sharing/mirroring detection (see header note): async poll,
    // cached in m_sharingActive; transitions pull/release banners
    // and re-render previews.
    friend struct NotificationProbeTest;
    void pollSharing();
    void setSharingActive(bool active);
    void pullSharingBanners();
    void checkLoginItems();
    void checkRestartMarker();
    bool breakthrough(const Item& it) const;
    void speakAnnouncement(const Item& it) const;
    // AutoFill verification codes: apply the shared-store policy
    // to a freshly stored item (copy now / offer Copy code).
    void autofillCode(Item& item);
    void copyCode(const QString& code, bool clearAfterUse);
    QVector<Item> m_items;      // newest first
    QVector<uint> m_bannerIds;  // newest first
    uint m_nextId = 1;
    QString m_effectiveMode, m_effectiveName;
    QStringList m_allowedApps;
    // Focus Allowed people / Focus filters (Settings > Focus):
    // sender names that break through, apps held even when
    // time-sensitive (critical urgency still breaks through).
    QStringList m_allowedPeople;
    QStringList m_filteredApps;
    bool m_timeSensitive = true, m_hideBadges = false, m_dimLock = false;
    QString m_showPreviews = QStringLiteral("When unlocked");
    bool m_showOnLock = true;
    bool m_scheduledSummary = false;
    int m_summaryIntervalHours = 1; // Settings > Summary schedule
    bool m_allowWhileSleeping = false;
    bool m_hidePreviewsSharing = true;
    bool m_allowWhileSharing = false;
    bool m_sharingActive = false;
    bool m_sharingPollBusy = false;
    int m_sharingFailStreak = 0; // probe failure backoff
    // Last successful sharing-probe results. A crashed/nonzero
    // probe is unknown, not "not sharing": it keeps the last
    // known state instead of unhiding previews mid-share, and
    // the next clean probe recovers (no stuck state).
    bool m_lastCast = false, m_lastMirror = false;
    qint64 m_pwProbeWarnMs = 0, m_ksProbeWarnMs = 0;
    qint64 m_nextSharingPollMs = 0;
    int m_lastSummaryHour = -1;
    // Parsed shared-store snapshot. reloadFocus() stats the
    // file and only re-parses QSettings when its stamp changes;
    // minute-boundary schedule evaluation uses this snapshot.
    struct FocusModePrefs {
        QStringList allowedApps, allowedPeople, filteredApps;
        bool timeSensitive = true;
        bool hideBadges = false, dimLock = false;
        bool shareStatus = true;
        bool scheduleEnabled = false;
        QString scheduleDays = QStringLiteral("everyday");
        QString scheduleStart = QStringLiteral("22:00");
        QString scheduleEnd = QStringLiteral("07:00");
    };
    bool m_focusParsed = false;
    QString m_focusStamp;
    qint64 m_focusMinute = -1;
    QString m_focusActiveMode;
    QString m_focusManualOverrideUntil;
    QString m_focusTimedUntil;
    QStringList m_focusCustomModes;
    QHash<QString, FocusModePrefs> m_focusModes;
    QString m_focusStatusMode;
    bool m_focusMasterOn = true; // Privacy > Focus (batch980)
    QString m_notifPreviews = QStringLiteral("When unlocked");
    bool m_notifOnLock = true;
    bool m_notifScheduledSummary = false;
    QString m_notifSummarySchedule = QStringLiteral("Every hour");
    bool m_notifAllowSleeping = false;
    bool m_notifHidePreviewsSharing = true;
    bool m_notifAllowSharing = false;
    // Per-app policy cache, invalidated by shared-store stamp:
    // appPolicy() used to construct/parse QSettings for every
    // notification and again for every stored item on each
    // Settings change.
    mutable QString m_policyStamp;
    mutable QHash<QString, AppPolicy> m_policyCache;
    QFileSystemWatcher m_autostartWatcher;
    QSet<QString> m_knownAutostart;
    QFileSystemWatcher m_restartWatcher;
    qint64 m_shellStartMs = 0;
    qint64 m_restartMarkerShownMs = 0;
    QFileSystemWatcher m_focusWatcher;
    bool m_registered = false;
    QString m_serviceError;
    // Code currently on the clipboard by AutoFill, cleared by
    // m_codeClearTimer when the policy says delete after use.
    QString m_copiedCode;
    QTimer m_codeClearTimer;
    QTimer m_tick;
    NotificationAdaptor* m_adaptor = nullptr;
};
