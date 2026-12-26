#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QTimer>
#include <QFileSystemWatcher>
#include <QHash>
#include <QSet>
#include <QJsonDocument>
#include <QSocketNotifier>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
class QProcess;
// Honest system hooks: shell out to NetworkManager/BlueZ/PipeWire CLIs that
// ship in the ISO; every call reports success/failure to QML, never fakes state.
// Availability is reported separately from on/off so the UI can show
// "Unavailable" instead of a confident grey Off when a backend is missing.
// Lock authentication is real PAM (pam_unix via the system-auth stack, or a
// glass-shell service file when packaging ships one) when libpam was present
// at build time; otherwise authAvailable is false and locking is REFUSED
// (ShellState.requestLock) -- there is no click-to-unlock fallback, and
// authenticate() never fakes success. logind Lock / PrepareForSleep are
// honoured via lockRequested so `loginctl lock-session`, the voice lock
// command, and sleep-resume actually engage this lock.
class SystemController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(System)
    QML_SINGLETON
    Q_PROPERTY(bool wifiOn READ wifiOn NOTIFY changed)
    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY changed)
    // Active VPN/WireGuard connection from NetworkManager (empty
    // name = none active). MenuBar shows it only while Settings >
    // VPN > Show VPN status in menu bar is on.
    Q_PROPERTY(bool vpnActive READ vpnActive NOTIFY changed)
    Q_PROPERTY(QString vpnName READ vpnName NOTIFY changed)
    Q_PROPERTY(bool bluetoothOn READ bluetoothOn NOTIFY changed)
    Q_PROPERTY(bool bluetoothAvailable READ bluetoothAvailable NOTIFY changed)
    Q_PROPERTY(int volume READ volume NOTIFY changed)
    Q_PROPERTY(bool volumeMuted READ volumeMuted NOTIFY changed)
    Q_PROPERTY(int brightness READ brightness NOTIFY changed)
    Q_PROPERTY(int battery READ battery NOTIFY changed)
    Q_PROPERTY(QString userName READ userName CONSTANT)
    // Installer-written ~/.vision-hint (empty when none saved).
    Q_PROPERTY(QString passwordHint READ passwordHint CONSTANT)
    Q_PROPERTY(bool authAvailable READ authAvailable NOTIFY changed)
    Q_PROPERTY(bool authenticating READ authenticating NOTIFY changed)
    // Session/power action in flight (logout/restart/shutdown/
    // sleep, sessionAction below) and the honest line the lock
    // surface / Vision menu show for it: "Logging out…" while
    // pending, the failure (still signed in) when systemctl
    // exits non-zero. Never a silent unlocked desktop after a
    // confirmed power action (security batch25 P1-A).
    Q_PROPERTY(bool sessionActionPending READ sessionActionPending
               NOTIFY changed)
    Q_PROPERTY(QString sessionActionMessage
               READ sessionActionMessage NOTIFY changed)
    // Which action is in flight ("" when none), so the lock
    // notice can add the automatic-login caveat for logout.
    Q_PROPERTY(QString sessionActionName READ sessionActionName
               NOTIFY changed)
    // Caps Lock for the lock screen. Real state, honestly sourced:
    // keyboard LED via /sys/class/leds (*capslock*) first, then evdev
    // EVIOCGLED on readable /dev/input keyboards, then -- only when no
    // LED is readable -- inference from typed letters (Qt exposes no
    // Caps Lock modifier, so QML reports letter case XOR Shift).
    // capsLockKnown is false until one of those actually reports;
    // capsLockSource names which one, for the UI label. Never guessed.
    Q_PROPERTY(bool capsLock READ capsLock NOTIFY changed)
    Q_PROPERTY(bool capsLockKnown READ capsLockKnown NOTIFY changed)
    Q_PROPERTY(QString capsLockSource READ capsLockSource NOTIFY changed)
    // Settings > Nearby Sharing > Use watch/phone to unlock:
    // true while a paired KDE Connect device is reachable and
    // the row is on (an idle inhibitor is held then; a manual
    // lock still asks for the password).
    Q_PROPERTY(bool phoneNearby READ phoneNearby NOTIFY changed)
    // Settings > Keyboard > Dictation: idle | recording |
    // transcribing | unavailable. dictationStatus is the
    // human line the menu bar shows (missing tool/model named).
    Q_PROPERTY(QString dictationState READ dictationState
               NOTIFY changed)
    Q_PROPERTY(QString dictationStatus READ dictationStatus
               NOTIFY changed)
    // ======================================================
    // PANEL DATA API (panel rebuild Dec 22 2026) -- the
    // contract the fresh panel host binds to. Rules:
    //  * Every property below (and wifiOn/bluetoothOn/
    //    volume/volumeMuted/brightness/battery/vpn* above)
    //    is a CACHE read: instant, no process, no D-Bus, no
    //    file parse on the GUI thread. Panels paint from
    //    cache on open, always.
    //  * Probes (nmcli/bluetoothctl/wpctl/kscreen-doctor)
    //    run async in child processes; slices land via
    //    panelDataChanged + changed. *UpdatedAt is the
    //    epoch-ms the slice last landed (0 = never);
    //    panelDataAgeMs(kind)/panelDataStale(kind) judge it.
    //    kind: wifi|bluetooth|volume|brightness|battery|
    //          display|network (wifi list) |devices (bt list)
    //  * Refresh: refreshPanelData() on panel open
    //    (coalesced 10 s, never blocks open); a 60 s
    //    background timer refreshes stale slices only, with
    //    failure backoff 60->300 s (paneldata.h); NM/BlueZ/
    //    UPower D-Bus signals trigger a debounced refresh
    //    between ticks. No sub-60 s polling anywhere here.
    //  * Setters are optimistic: cache flips immediately,
    //    return = accepted; on tool failure the previous
    //    cached value is restored and setterFailed(kind)
    //    fires (kind: wifi|bluetooth|volume|brightness|
    //    display|network|devices). QML shows status, never
    //    needs its own revert copy.
    //  * Notifications/clock/calendar/widgets: Notifications
    //    singleton is in-memory (items/count/focusMode);
    //    clock is QML Date (no probe exists to cache);
    //    calendarToday + widgetsData below are stamp-cached
    //    snapshots of the same local files Search/Widgets
    //    already read. Mpris singleton is D-Bus-signal
    //    driven. None of these poll.
    // ======================================================
    // Wi-Fi networks in range (NM cached scan):
    // [{ssid, signal, security, secured, active, known}]
    Q_PROPERTY(QVariantList wifiNetworks READ wifiNetworks
               NOTIFY panelDataChanged)
    Q_PROPERTY(bool wifiScanning READ wifiScanning
               NOTIFY panelDataChanged)
    Q_PROPERTY(QString wifiSsid READ wifiSsid
               NOTIFY panelDataChanged) // active SSID or ""
    // Bluetooth devices: [{address, name, connected, paired}]
    Q_PROPERTY(QVariantList bluetoothDevices
               READ bluetoothDevices NOTIFY panelDataChanged)
    Q_PROPERTY(bool bluetoothScanning READ bluetoothScanning
               NOTIFY panelDataChanged)
    Q_PROPERTY(bool batteryCharging READ batteryCharging
               NOTIFY panelDataChanged)
    // Display modes for the menu-bar Display icon, cached:
    // [{output, id, label, current}] (empty while the
    // Settings row is off -- gate lives here, not in QML).
    Q_PROPERTY(QVariantList displayModeList READ displayModeList
               NOTIFY panelDataChanged)
    // Today's calendar rows [{title,date,time,location}]
    // and the widgets snapshot {weather, battery,
    // batteryCharging, wifiSsid, volume, brightness}.
    Q_PROPERTY(QVariantList calendarToday READ calendarToday
               NOTIFY panelDataChanged)
    Q_PROPERTY(QVariantMap widgetsData READ widgetsData
               NOTIFY panelDataChanged)
    Q_PROPERTY(qint64 wifiUpdatedAt READ wifiUpdatedAt
               NOTIFY panelDataChanged)
    Q_PROPERTY(qint64 bluetoothUpdatedAt READ bluetoothUpdatedAt
               NOTIFY panelDataChanged)
    Q_PROPERTY(qint64 volumeUpdatedAt READ volumeUpdatedAt
               NOTIFY panelDataChanged)
    Q_PROPERTY(qint64 brightnessUpdatedAt READ brightnessUpdatedAt
               NOTIFY panelDataChanged)
    Q_PROPERTY(qint64 batteryUpdatedAt READ batteryUpdatedAt
               NOTIFY panelDataChanged)
public:
    explicit SystemController(QObject* parent=nullptr);
    ~SystemController() override;
    bool wifiOn() const { return m_wifi; }
    bool wifiAvailable() const { return m_wifiAvail; }
    bool vpnActive() const { return !m_vpnName.isEmpty(); }
    QString vpnName() const { return m_vpnName; }
    bool bluetoothOn() const { return m_bt; }
    bool bluetoothAvailable() const { return m_btAvail; }
    int volume() const { return m_vol; }          // -1 = no sink / wpctl missing
    bool volumeMuted() const { return m_muted; }
    int brightness() const { return m_bright; }    // -1 = no backlight (desktop/VM)
    int battery() const { return m_batt; }         // -1 = no battery (desktop/VM)
    QString userName() const;
    QString passwordHint() const;
    bool authAvailable() const;
    bool authenticating() const { return m_authenticating; }
    bool sessionActionPending() const { return m_sessionProc != nullptr; }
    QString sessionActionMessage() const { return m_sessionMessage; }
    QString sessionActionName() const { return m_sessionAction; }
    bool capsLock() const { return m_capsLock; }
    bool capsLockKnown() const { return m_capsKnown; }
    QString capsLockSource() const { return m_capsSource; }
    bool phoneNearby() const { return m_phoneNearby; }
    QString dictationState() const { return m_dictState; }
    QString dictationStatus() const { return m_dictStatus; }
    Q_INVOKABLE void refresh();
    // Panel-open refresh (see PANEL DATA API above): kicks
    // async probes for slices past the coalesce window and
    // returns immediately; cache paints first.
    Q_INVOKABLE void refreshPanelData();
    Q_INVOKABLE qint64 panelDataAgeMs(const QString& kind) const;
    Q_INVOKABLE bool panelDataStale(const QString& kind) const;
    // Explicit radio scans (user tapped Scan / opened the
    // Wi-Fi or Bluetooth list): async, coalesced 30 s,
    // *Scanning properties cover the spinner. False =
    // tool missing or coalesced (cache still valid).
    Q_INVOKABLE bool scanWifi();
    Q_INVOKABLE bool scanBluetooth();
    // Join/leave from the panel list. Known or open networks
    // only: a secured unknown network needs a password,
    // which is never passed on a command line -- that path
    // returns false and the panel routes to Settings.
    // Optimistic active flag, revert + setterFailed on error.
    Q_INVOKABLE bool connectWifi(const QString& ssid);
    Q_INVOKABLE bool disconnectWifi();
    Q_INVOKABLE bool connectBluetooth(const QString& address);
    Q_INVOKABLE bool disconnectBluetooth(const QString& address);
    QVariantList wifiNetworks() const { return m_wifiNetworks; }
    bool wifiScanning() const { return m_wifiScanning; }
    QString wifiSsid() const;
    QVariantList bluetoothDevices() const { return m_btDevices; }
    bool bluetoothScanning() const { return m_btScanning; }
    bool batteryCharging() const { return m_battCharging; }
    QVariantList displayModeList() const { return m_displayModes; }
    QVariantList calendarToday() const;
    QVariantMap widgetsData() const;
    qint64 wifiUpdatedAt() const { return m_wifiAt; }
    qint64 bluetoothUpdatedAt() const { return m_btAt; }
    qint64 volumeUpdatedAt() const { return m_volAt; }
    qint64 brightnessUpdatedAt() const { return m_brightAt; }
    qint64 batteryUpdatedAt() const { return m_battAt; }
    Q_INVOKABLE void refreshBatteryOnly();
    Q_INVOKABLE void refreshCapsLock();
    // Caps state is only displayed by the lock screen. Poll the
    // LED only while that surface is active instead of waking
    // every 400 ms for the whole session; enabling refreshes now.
    Q_INVOKABLE void setCapsLockPolling(bool active);
    // QML typing inference (letter case XOR Shift, CapsLock key flip).
    // Ignored while a real LED source is reporting -- LED wins.
    Q_INVOKABLE void noteCapsLockInference(bool on);
    Q_INVOKABLE bool setWifi(bool on);
    Q_INVOKABLE bool setBluetooth(bool on);
    Q_INVOKABLE bool setVolume(int pct);
    Q_INVOKABLE bool setMuted(bool muted);
    Q_INVOKABLE bool setBrightness(int pct);       // clamped 5..100, never black-screen
    Q_INVOKABLE bool copyText(const QString& text);
    // batch677 F5: edit-menu Paste row shows only when the
    // clipboard actually holds text (inapplicable = removed).
    Q_INVOKABLE QString clipboardText() const;
    // Settings > Desktop & Dock > Click wallpaper to reveal
    // desktop: ask KWin (kglobalaccel "Show Desktop") to minimise
    // windows to the desktop. False when KWin/the shortcut is not
    // reachable -- never a faked reveal.
    Q_INVOKABLE bool showDesktop();
    // Settings > Trackpad/Mouse > Swipe between full-screen
    // apps: ask KWin (kglobalaccel "Switch to Next/Previous
    // Desktop") to move one Space. dir > 0 = next, < 0 =
    // previous. False when KWin/the shortcut is unreachable.
    Q_INVOKABLE bool switchDesktop(int dir);
    // Settings > Desktop & Dock > Minimise windows into
    // application icon: the Dock calls this when the front
    // app's icon is clicked while the row is on (KWin
    // "Window Minimize" via kglobalaccel). False when KWin is
    // unreachable -- the Dock then falls back to launching.
    Q_INVOKABLE bool minimiseFocusedWindow();
    // Settings > Desktop & Dock > Automatically rearrange
    // Spaces based on most recent use: while the row is on,
    // switchDesktop goes to the most recently used other
    // Space (MRU order tracked by polling KWin's current
    // desktop) instead of the numeric neighbour. KWin's own
    // desktop order is not rewritten; the row says so.
    // noteDesktopVisit/desktopMru are the tracker + QA probe.
    Q_INVOKABLE void noteDesktopVisit(int desktop);
    Q_INVOKABLE QVariantList desktopMru() const;
    // One phone-presence check (timer-driven; QA-invokable):
    // holds/releases the idle inhibitor per the handoff-unlock
    // row + kdeconnect-cli reachability.
    Q_INVOKABLE bool checkPhonePresence();
    // Dictation mic (menu bar, shown while the row is on):
    // first call records (pw-record), second stops, transcribes
    // (whisper-cli + a ggml model) in the Settings dictation
    // language and types the text (wtype) or copies it when
    // wtype is absent. Missing tool/model = unavailable state
    // naming the piece, never a fake transcript.
    Q_INVOKABLE bool dictationToggle();
    // Settings > Accessibility > Voice control (+ its
    // Accessibility Shortcut check): same on-device recorder +
    // whisper pipeline as dictation, but the transcript is
    // parsed as a command (lock, show desktop, next/previous
    // Space, mute/volume, brightness, Wi-Fi/Bluetooth, open a
    // named Vision app) and executed here, never typed. Gated
    // by a11y/accessibility-voice-control in this class, not
    // only in QML; missing tool/model = unavailable naming the
    // piece. voiceCommandFor is the pure parser (command id or
    // empty); runVoiceCommand executes one transcript (the
    // recorder path and QA both go through it).
    Q_INVOKABLE bool voiceControlToggle();
    Q_INVOKABLE QString voiceCommandFor(
        const QString& transcript) const;
    Q_INVOKABLE bool runVoiceCommand(const QString& transcript);
    // Settings > Keyboard > Press fn key to + Dictation
    // Shortcut, and Accessibility > Keyboard > Press the fn
    // key to show accessibility controls: the shell watches
    // readable evdev keyboards for fn/Control presses ONLY
    // (every other key code is discarded unread, nothing is
    // stored or logged; needs input-group read access, like
    // the Caps LED evdev path). fn runs the chosen action
    // (emoji Search / input-source switch / dictation / the
    // Accessibility panel when that row is on); a double fn or
    // double Control starts dictation when the Shortcut row
    // says so. noteModifierKey is that decision, invokable so
    // the harness can drive it with explicit timestamps;
    // returns the action id taken ("none"/"pending-double"
    // when a possible second press is being awaited).
    Q_INVOKABLE QString noteModifierKey(const QString& key,
                                        qint64 atMs);
    // Settings > Desktop & Dock > Hot Corners > Require
    // modifier key: while the row is on, KWin's own electric
    // borders are parked (labels saved to the shared store,
    // kwinrc ElectricBorders set to None) and the shell
    // desktop fires the corner action only with Option held;
    // turning it off restores the saved borders. Idempotent;
    // called by the desktop surface on pref changes and QA.
    Q_INVOKABLE bool applyHotCornerModifier();
    // Settings > Desktop & Dock > Hold Option while dragging
    // to tile: KWin edge tiling has no modifier option, so
    // while the row is on the shell parks the user's tiling
    // choice and sets ElectricBorderTiling only while Option
    // (Alt) is held on a readable evdev keyboard; turning
    // the row off restores the parked choice. Idempotent;
    // noteOptionKey is the held/released decision, invokable
    // so the harness can drive it without a keyboard.
    Q_INVOKABLE bool applyHoldOptionTiling();
    Q_INVOKABLE QString noteOptionKey(bool held);
    // Mission Control (Dec 23 2026, replaces stock KWin
    // Overview everywhere): toggles OUR glass-mission-control
    // effect -- loadEffect if needed, then the effect's
    // "Mission Control" kglobalaccel shortcut when registered,
    // else Effects.toggleEffect. NEVER invokes the stock
    // "Overview" shortcut/effect. False honestly when KWin or
    // the effect is unreachable/disabled. overview() is the
    // legacy QML name, kept as an alias with the new meaning.
    Q_INVOKABLE bool missionControl();
    Q_INVOKABLE bool overview();
    // One-time migration off stock Overview for existing
    // ~/.config/kwinrc (profile defaults cannot override a
    // user file): overviewEnabled=false, our effect + edge
    // script enabled when unset, ElectricBorders/TouchEdges
    // "Overview" corners become Mission Control (parked +
    // script config, never restored as stock). Idempotent;
    // called by the desktop surface on first pref apply.
    Q_INVOKABLE bool applyMissionControlDefaults();
    // Snap/alignment picker action: tile the focused window
    // to a zone ("left","right","top","bottom","top-left",
    // "top-right","bottom-left","bottom-right","maximize",
    // "centre") via KWin's Window Quick Tile shortcuts.
    // False for an unknown zone or unreachable KWin.
    Q_INVOKABLE bool tileFocusedWindow(const QString& zone);
    // Settings > Displays > Automatically adjust brightness:
    // ambient-light sensor (IIO illuminance) -> backlight, only
    // while the pref is on and a sensor exists. Returns true when
    // a brightness was applied. Timer-driven; invokable for QA.
    Q_INVOKABLE bool applyAutoBrightness();
    // Settings > Displays > True Tone: ambient-light sensor
    // (same IIO source) drives the display white point through
    // KWin NightColor (Constant mode, temperature from lux).
    // While on it overrides the Night Shift schedule; turning
    // it off restores the NightColor state from before it first
    // applied. No sensor = no change. Timer-driven; QA-invokable.
    Q_INVOKABLE bool applyTrueTone();
    // Clipboard history for Search (Settings > Search): captured on
    // clipboard change only while both clipboard-history prefs are
    // on, capped/deduped, stored shell-local. Turning either pref
    // off stops capture; Search clears the store on seeing it off.
    Q_INVOKABLE QStringList clipboardHistory() const;
    Q_INVOKABLE void clearClipboardHistory();
    // Calendar events for Search (Settings > Search > Calendar
    // events): read-only view of glass-calendar's local events.json
    // (title/date/time/location), matched case-insensitively.
    // Missing/corrupt file = no rows, never invented events.
    Q_INVOKABLE QVariantList calendarEvents(const QString& term,
                                            int limit) const;
    // Weather widget data: read-only view of glass-weather's
    // saved places.json snapshot (selected place, nickname-aware,
    // its fahrenheit pref, last forecast + updated stamp). The
    // shell never fetches weather itself and never invents a
    // temperature: no saved place / no forecast yet returns
    // available=false with hasPlace saying which.
    Q_INVOKABLE QVariantMap weatherWidget() const;
    // More Search sources (Settings > Search > Results From),
    // same read-only local-data pattern: glass-contacts
    // contacts.json (name/email/phone/org), glass-dictionary
    // user words (word/definition; the system wordlist has no
    // definitions and is not presented as if it did), and
    // glass-mail drafts + glass-messages conversations.
    // Missing/corrupt file = no rows.
    Q_INVOKABLE QVariantList contactResults(const QString& term,
                                            int limit) const;
    Q_INVOKABLE QVariantList dictionaryResults(const QString& term,
                                               int limit) const;
    Q_INVOKABLE QVariantList mailMessageResults(const QString& term,
                                                int limit) const;
    // Async PAM verify for the current user; result via authFinished().
    // The password copy is wiped after use; a second call while one is in
    // flight is refused through authFinished(false, ...), not queued.
    Q_INVOKABLE void authenticate(const QString& password);
    // Lock now: emits lockRequested (Main.qml raises the lock
    // surface) and asks logind to lock the session so other
    // apps see LockedHint. Previously this ONLY ran loginctl,
    // whose Lock signal nobody listened to -- voice "lock" and
    // every external lock request did nothing at all.
    Q_INVOKABLE bool lockSession();
    // Log out to the SDDM greeter: logind TerminateSession
    // with the REAL session id ($XDG_SESSION_ID, else the
    // logind D-Bus lookup) -- never "self", which terminate
    // rejects (see lockstate.h pickLogoutSessionId; that
    // rejection, hidden by a detached loginctl, was the
    // Dec 20 "logout does nothing" bug). Clears the lock
    // marker first so the next login cannot start covered.
    // If logind/the id is unreachable, falls back to a clean
    // shell exit: the supervisor ends the session and SDDM
    // shows the greeter either way. Idempotent.
    Q_INVOKABLE bool logoutSession();
    // True only for a passwordless account (passwd -S = NP,
    // the live session): the lock screen may then submit an
    // empty password to PAM (nullok). False otherwise, so
    // an empty Enter never burns a faillock attempt.
    Q_INVOKABLE bool passwordlessAccount() const;
    // Restart/shutdown/sleep with exit status CHECKED, logout
    // via logoutSession above (batch25 P1-A remainder): the
    // power actions were detached launchExec calls whose
    // spawn-bool was ignored, so an inhibited systemctl failed
    // silently. Fixed argv only (systemctl reboot|poweroff|
    // suspend), async so the lock surface QML raises BEFORE
    // calling this stays painted; result via
    // sessionActionFinished + sessionActionMessage, failure
    // also notified. Callers lock first (lockThen/requestLock)
    // and the lock stays up on failure -- unlocking again is
    // the user's PAM decision, never automatic. False return =
    // unknown action or one already in flight. Sleep has no
    // timeout: systemctl suspend returns on resume, and its
    // success clears the message so wake shows no stale line.
    Q_INVOKABLE bool sessionAction(const QString& action);
    // Drop a finished action's message (Main.qml on unlock, so
    // the next lock never shows a stale failure). No-op while
    // a systemctl action is in flight.
    Q_INVOKABLE void clearSessionActionMessage();
    // SDDM [Autologin] User= as SDDM resolves it (sddm.conf,
    // then sddm.conf.d/*.conf in name order, later wins), ""
    // when off. With autologin on, logout can land straight
    // back in an unlocked session, so the confirm/notice must
    // not claim a greeter is coming.
    // GLASS_SHELL_SDDM_ROOT is the harness fixture hook.
    Q_INVOKABLE QString autoLoginUser() const;
    // Mirror the shell's lock state into logind LockedHint
    // (called by Main.qml on ShellState.locked flips) so media
    // players / chat apps know the session is locked.
    Q_INVOKABLE void setLockedHint(bool locked);
    // Idle autolock decision (pure, harness-tested): due once the
    // user has been idle for the Settings screen-saver timeout
    // plus the require-password grace. timeoutMin <= 0 (Never)
    // is never due; negative grace counts as zero.
    Q_INVOKABLE static bool idleAutolockDue(qint64 idleMs,
                                            int timeoutMin,
                                            int graceSec);
    // Fail-closed lock persistence (lockstate.h): Main.qml calls
    // noteLockState on every ShellState.locked flip. Locking
    // writes the runtime-dir marker BEFORE the first locked
    // frame paints, so a shell crash restarts into the lock and
    // glass-lockguard covers every output meanwhile; unlocking
    // (PAM success only -- the only path that flips locked off)
    // clears it. noteLockSurfacePresented is called by each
    // per-output LockScreen after its window actually swaps a
    // frame on that output; only when every current output has
    // presented does the marker upgrade to locked-ready, which
    // is what lets the guard unmap (security P2-2: the old
    // one-frame Qt.callLater assumed mapping). An output
    // hotplugged while locked downgrades ready until its own
    // surface presents. lockRecoveryNeeded is the startup
    // decision: marker for this session, or logind LockedHint.
    Q_INVOKABLE void noteLockState(bool locked);
    Q_INVOKABLE void noteLockSurfacePresented(
        const QString& outputName);
    Q_INVOKABLE bool lockRecoveryNeeded();
    // Invisible-lock watchdog (Main.qml): true only once
    // every current output's lock surface has presented.
    Q_INVOKABLE bool lockSurfacePresented() const;
    // Shell event log line (journal) for watchdog actions QML
    // takes on its own, so a force-unlock is never silent.
    Q_INVOKABLE void logShellEvent(const QString& message);
    // Settings > Sound earcons, gated by the shared customize/*
    // prefs read at play time. kind: alert|volume|startup.
    // Returns false when disabled, set to None, or no player/tone.
    Q_INVOKABLE bool playEarcon(const QString& kind); // loginctl lock-session (external lockers)
    // Settings > Accessibility > Speak typing feedback: shell text
    // fields call this with each completed word; gated here by the
    // shared a11y pref, spoken with the shared voice/rate via
    // spd-say/espeak. Returns false when the row is off, the word
    // is empty/oversized, or no speech tool is installed.
    Q_INVOKABLE bool speakTypingFeedback(const QString& word);
    // Settings > Accessibility > Type to speak: the shell's
    // Accessibility panel calls this with the typed text; gated
    // here by the shared a11y pref, spoken with the shared
    // voice/rate via spd-say/espeak. False when the row is off,
    // the text is empty, or no speech tool is installed.
    Q_INVOKABLE bool speakTyped(const QString& text);
    // Settings > Accessibility > Accessibility Shortcut panel
    // toggles. Screen reader mirrors the Settings backend exactly
    // (kaccessrc flag + Orca autostart entry + start/stop Orca;
    // false when Orca is not installed). Zoom is the KWin zoom
    // effect (kwinrc [Plugins] zoomEnabled + reconfigure), the
    // same store the Settings Zoom row writes. State is re-read
    // from those stores, never cached or faked.
    Q_INVOKABLE bool screenReaderEnabled() const;
    Q_INVOKABLE bool setScreenReader(bool on);
    Q_INVOKABLE bool zoomEffectEnabled() const;
    Q_INVOKABLE bool setZoomEffect(bool on);
    // Settings > Accessibility > Accessibility Shortcut > Colour
    // filters: panel tile over the same kwinrc [Plugins]
    // colorblindnesscorrectionEnabled store the Settings Colour
    // filters row writes (PersonalInput setKwinToggle), re-read
    // after every write, KWin asked to reconfigure.
    Q_INVOKABLE bool colourFiltersEnabled() const;
    Q_INVOKABLE bool setColourFilters(bool on);
    // Control Centre > Display > Night Shift circle (video
    // f-0105 On/Off under the circle): same kwinrc [NightColor]
    // Active/Mode store Settings > Displays > Night Shift
    // writes. Enabled = Active true (schedule, Always on, or
    // True Tone's Constant override -- the display really is
    // warmed). Turning on mirrors Settings' until-tomorrow
    // override (Active + Mode Constant, temperature untouched);
    // turning off writes Active false only, so a saved schedule
    // Mode survives for Settings to resume. Re-read after every
    // write, KWin asked to reconfigure, never cached or faked
    // (batch97: the circle hardcoded "Off" and only opened
    // Settings, so an enabled Night Shift still read Off).
    Q_INVOKABLE bool nightShiftEnabled() const;
    Q_INVOKABLE bool setNightShift(bool on);
    // Settings > Displays > Allow resolution changes from the
    // menu bar: the menu-bar Display icon lists the primary
    // output's modes (kscreen-doctor -j, deduped by size keeping
    // the fastest refresh) and applies one (kscreen-doctor
    // output.<name>.mode.<id>, confirmed by re-reading
    // currentModeId). Both calls refuse while the row is off --
    // the gate lives here, not only in QML -- and return
    // empty/false when kscreen-doctor is absent or unreadable.
    // Entries: {output, id, label, current}.
    Q_INVOKABLE QVariantList displayModes();
    Q_INVOKABLE bool setDisplayMode(const QString& output,
                                    const QString& modeId);
signals:
    void changed();
    // A panel-data cache slice landed (see PANEL DATA API).
    // changed() fires alongside for legacy bindings.
    void panelDataChanged();
    // Async CC setter failure (kind: wifi/bluetooth/volume/
    // brightness): setters return "accepted" immediately, so
    // the honest failure arrives here for QML status/revert.
    void setterFailed(const QString& kind);
    // logind asked us to lock (loginctl lock-session, lid/idle
    // policy, another session tool) or lockSession() was called.
    void lockRequested();
    void colourFiltersChanged(bool on);
    void authFinished(bool ok, const QString& message);
    void sessionActionFinished(const QString& action, bool ok,
                               const QString& message);
    // fn-key actions the QML surfaces own (Main.qml listens):
    // open the Accessibility panel, or Search on the emoji
    // results. Emitted only from noteModifierKey's fn path.
    void accessibilityRequested();
    void emojiRequested();
private slots:
    void onLogindLock();
    void notePanelSignal(); // NM/BlueZ/UPower PropertiesChanged
private:
    bool run(const QString& prog,const QStringList& args,QString* out=nullptr,
             int timeoutMs=3000) const;
    QString backlightDir() const;
    // Targeted refreshes: a volume/brightness/Wi-Fi/Bluetooth
    // setter must not synchronously spawn every other backend
    // probe on the UI thread. refresh() remains the full panel-
    // open refresh and emits once after all five slices.
    // Async probes: refresh* never block the UI thread (see
    // .cpp -- synchronous nmcli/bluetoothctl/wpctl with 3 s
    // timeouts froze Control Centre's first open in the VM).
    void refreshWifi();
    void refreshBluetooth();
    void refreshVolume();
    QProcess* m_wifiProbe = nullptr;
    QProcess* m_btProbe = nullptr;
    QProcess* m_volProbe = nullptr;
    void refreshBrightness();
    void refreshBattery();
    void watchColourFilters();
private slots:
    void onPrepareForSleep(bool sleeping);
private:
    bool refreshColourFilters(bool force = false);
    // Search/widget JSON sources are parsed once per on-disk
    // stamp (size + mtime + birth time), not once per keystroke
    // or widget tick. A changed file is re-read on next use.
    QJsonDocument cachedJson(const QString& path) const;
    QVariantList glassAppList(const QString& app,
                              const QString& file) const;
    QVariantMap weatherWidgetUncached() const;
    void setCapsLock(bool on,bool known,const QString& source);
    void noteClipboard();
    void pollDesktop();       // MRU Spaces tracker (2s, pref-gated)
    void setPhoneNearby(bool near);
    // logind delay inhibitor: held so PrepareForSleep(true)
    // arrives BEFORE suspend and the lock surface is raised
    // first; released once lockRequested is emitted, letting
    // suspend proceed; reacquired on resume.
    void acquireSleepInhibitor();
    void releaseSleepInhibitor();
    // Idle autolock: Settings writes kscreenlockerrc
    // [Daemon] Autolock/Timeout/LockGrace, but kscreenlocker is
    // disabled in this ISO (its greeter cannot load), so the
    // shell itself must engage the lock or the row is a lie.
    // Activity = timestamps only from readable evdev devices
    // (event codes are discarded unread, never recorded) plus
    // logind IdleHint as the fallback when no evdev device is
    // readable. Config is watcher-reloaded; the check timer
    // runs only while autolock is on.
    void reloadIdleAutolock();
    void checkIdleAutolock();
    void openIdleEvdev();
    void closeIdleEvdev();
    void drainIdleEvdev();
    QTimer m_idleTimer;
    QFileSystemWatcher m_idleWatcher;
    QVector<int> m_idleFds;
    QVector<QString> m_idlePaths; // parallel to m_idleFds
    QVector<QSocketNotifier*> m_idleNotifiers;
    bool m_idleAutolockOn = false;
    int m_idleTimeoutMin = 0;
    int m_idleGraceSec = 0;
    qint64 m_lastActivityMs = 0;
    bool m_idleLockSent = false;
    int m_sleepInhibitFd=-1;
    bool m_sleepPreparing=false; // drop late Inhibit replies
    void setDictation(const QString& state, const QString& status);
    void finishDictation();   // recorder stopped -> transcribe
    bool startRecording(bool voice); // dictation/voice shared
    void cancelDictationForLock(); // batch1015: drop mic+audio
    void pollModifierKeys();  // pref/discovery check (1s stat)
    void drainModifierKeys(); // QSocketNotifier evdev drain
    void closeModifierKeys();
    void watchModifierKey(int fd);
    QString runFnAction();    // Press-fn-key-to choice, executed
    // 30s network poll: VPN state for the menu bar + the Settings >
    // Wi-Fi > Notify when a known network is available consumer.
    // Known = saved 802-11-wireless profile SSID (hotspot excluded);
    // available = in NetworkManager's cached scan, not the network
    // already joined. Edge-triggered: one notification when a known
    // SSID appears, re-armed only after it leaves range (or the
    // pref is switched on). First poll after start seeds silently
    // so a shell restart never re-notifies what is already here.
    void refreshNetwork();
    bool m_netBusy = false; // one async network chain at a time
    void checkKnownWifi();
    void notifyKnownNetworks(const QStringList& ssids);
    void notifyShell(const QString& summary, const QString& body);
    // Settings > Devices / Apps consumers, polled every 4s:
    // USB connection notifications (new /sys/bus/usb/devices entry)
    // and removable-media action (new mount under /run/media/<user>
    // or /media/<user>: Ask notifies, Open in Files opens it, Do
    // nothing ignores it). First scan seeds silently.
    void checkDevices();
    // Settings > Accessibility > Speak selection: selection
    // clipboard changes, debounced, spoken via spd-say/espeak
    // with the shared a11y voice/rate (same store as Settings).
    void noteSelection();
    void speakSelection();
    bool speakText(const QString& text); // shared voice/rate/tool
    bool m_wifi=false,m_wifiAvail=false,m_bt=false,m_btAvail=false,m_muted=false;
    bool m_authenticating=false;
    bool m_logoutStarted=false;    // logoutSession idempotence
    int m_authFailures=0;          // consecutive PAM failures
    qint64 m_authCooldownUntilMs=0; // backoff gate (epoch ms)
    bool m_capsLock=false,m_capsKnown=false;
    QString m_capsSource;
    QTimer m_capsTimer;
    QTimer m_netTimer;
    QTimer m_deviceTimer;
    QTimer m_speakTimer;
    QTimer m_autoBrightTimer;
    int m_lastAutoBright = -1; // last pct we set; -1 = none yet
    int m_lastTrueToneTemp = -1; // K we set; -1 = not applied
    QString m_trueTonePriorActive, m_trueTonePriorMode,
        m_trueTonePriorTemp; // NightColor before True Tone
    QStringList m_usbSeen, m_mountSeen;
    QStringList m_usbDirs; // last /sys/bus/usb/devices listing
    QStringList m_capsLedPaths; // cached capslock LED brightness files
    bool m_devicesSeeded = false;
    QString m_pendingSpeech, m_lastSpoken;
    QString m_vpnName;
    QStringList m_knownSsids;      // cached saved-profile SSIDs
    qint64 m_knownSsidsAt = 0;     // ms epoch of last cache fill
    QStringList m_knownInRange;    // last poll's available known set
    bool m_notifyPrefWas = false;
    bool m_netSeeded = false;
    QVector<int> m_desktopMru; // most-recent-first Space numbers
    QTimer m_spaceTimer;
    bool m_desktopPollBusy = false;
    QFileSystemWatcher m_kwinWatcher;
    mutable bool m_colourFilters = false;
    mutable QString m_colourFiltersPath;
    mutable QString m_colourFiltersStamp;
    mutable QString m_backlightRoot;
    mutable QString m_backlightDir;
    mutable QString m_batteryCapacityPath;
    struct CachedJson {
        QString stamp;
        QJsonDocument doc;
    };
    mutable QHash<QString, CachedJson> m_jsonCache;
    // glassAppList() deep-converted the whole JSON array to
    // QVariantList on every call (Search keystrokes, ghost
    // completion); cache the converted list per file stamp.
    struct CachedList {
        QString stamp;
        QVariantList list;
    };
    mutable QHash<QString, CachedList> m_listCache;
    // weatherWidget() likewise rebuilt its map (incl. a deep
    // toVariantMap of the selected place) on every widget tick.
    mutable QString m_weatherStamp;
    mutable QVariantMap m_weatherCache;
    // calendarEvents() converted every event to a QVariantMap
    // and rebuilt+lowercased its haystack on every Search
    // keystroke; cache sorted rows + haystack per file stamp.
    struct CachedEvent {
        QString hay;
        QString date;
        QString time;
        QVariantMap map;
    };
    mutable QVector<CachedEvent> m_calendarCache;
    mutable QString m_calendarStamp;
    // <GenericData>/GlassOS/ base, resolved once per instance
    // instead of a writableLocation call per search keystroke.
    mutable QString m_glassDataBase;
    // Screen-reader/zoom state streamed kaccessrc/kwinrc on
    // every Accessibility refresh (any shared-pref change);
    // stamp-cache like colour filters already were.
    mutable QString m_screenReaderStamp;
    mutable bool m_screenReader = false;
    mutable QString m_zoomStamp;
    mutable bool m_zoom = false;
    mutable QString m_clipboardHistoryRaw;
    mutable QStringList m_clipboardHistoryCache;
    mutable bool m_clipboardHistoryCached = false;
    // Lock-ready proof state (P2-2): outputs whose lock surface
    // has presented a frame in the current lock epoch. Cleared
    // on every lock/unlock flip, pruned on output removal.
    bool m_locked = false;
    QSet<QString> m_lockPresented;
    void reevaluateLockReady();
    // 1 s authoritative marker re-assertion (lockstate.h
    // staleUnlockedMarker/lockMarkerNeedsRewrite): a spoofed
    // or deleted same-uid marker self-heals instead of
    // covering the unlocked desktop or stranding a locked
    // crash restart. One small file read per tick.
    QTimer m_markerTimer;
    void reassertLockMarker();
    QTimer m_phoneTimer;
    QProcess* m_sessionProc = nullptr; // systemctl in flight
    QString m_sessionAction;           // logout|restart|shutdown|sleep
    QString m_sessionMessage;
    QProcess* m_inhibit = nullptr; // systemd-inhibit while phone near
    bool m_phoneNearby = false;
    QString m_dictState = QStringLiteral("idle");
    QString m_dictStatus;
    QString m_dictWav;
    QProcess* m_dictProc = nullptr; // pw-record, then whisper-cli
    bool m_voiceMode = false;  // recording is a voice command
    bool m_dictStopRequested = false; // user stop, not a crash
    // Dictation bounds (security batch596): recording cap +
    // transcription watchdog, mirroring Translate dictation
    // (60 s record cap, 5 min transcribe timeout). Without
    // them a forgotten mic stayed live while pw-record grew
    // the tmpfs wav without bound, and a hung whisper-cli
    // wedged Transcribing forever.
    QTimer m_dictCapTimer;
    QTimer m_dictTranscribeTimer;
    QVector<int> m_evdevFds;   // readable keyboards with a Caps LED
    int m_capsPolls=0;
    // fn/Control watcher: own fds (keyboards with fn or Control
    // in their EV_KEY bits) drained by QSocketNotifier only
    // while a fn/dictation-shortcut row needs it, and the last press
    // times the double-press decision compares against. The
    // pending single-fn action waits out the double window.
    QVector<int> m_keyFds;
    QVector<QSocketNotifier*> m_keyNotifiers;
    QString m_keyPrefStamp;
    qint64 m_keyDiscoveryAtMs = 0;
    QTimer m_keyTimer;
    QFileSystemWatcher m_keyPrefWatcher;
    QTimer m_fnSingleTimer;
    bool m_keyWatchActive = false;
    bool m_optionHeld = false;
    qint64 m_lastMissionControlMs = 0; // toggle debounce
    qint64 m_lastFnMs = -1, m_lastCtrlMs = -1;
    int m_vol=-1,m_bright=-1,m_batt=-1;
    // Panel-data cache (PANEL DATA API): slice values,
    // landed-at stamps, last-try stamps + failure counts
    // for backoff, and setter generations so a stale
    // failure cannot revert a newer optimistic value.
    QVariantList m_wifiNetworks, m_btDevices, m_displayModes;
    bool m_wifiScanning=false, m_btScanning=false;
    bool m_battCharging=false;
    bool m_displayProbeBusy=false, m_wifiListBusy=false,
         m_btListBusy=false;
    qint64 m_wifiAt=0, m_btAt=0, m_volAt=0, m_brightAt=0,
           m_battAt=0, m_displayAt=0, m_wifiListAt=0,
           m_btListAt=0;
    QHash<QString,qint64> m_sliceTryAt;
    QHash<QString,int> m_sliceFailures;
    QHash<QString,int> m_setterGen;
    QTimer m_panelTimer;      // 60 s stale-slice refresh
    QTimer m_panelDebounce;   // D-Bus signal coalesce
    void refreshWifiNetworks();
    void refreshBluetoothDevices();
    void refreshDisplayModes();
    void panelSliceLanded(const QString& kind, bool ok);
    bool panelSliceDue(const QString& kind, bool onDemand);
    int nextSetterGen(const QString& kind);
    bool setterGenCurrent(const QString& kind, int gen) const;
};
