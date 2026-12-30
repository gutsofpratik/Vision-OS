#include "systemcontroller.h"
#include "clipboardconceal.h"
#include "compatguard.h"
#include "paneldata.h"
#include "controlprivacy.h"
#include "glasswallpaper.h"
#include "inputprivacy.h"
#include "lockstate.h"
#include "dictationarg.h"
#include "trustedtool.h"
#include "speecharg.h"
#include <QCoreApplication>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QClipboard>
#include <QMimeData>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QMetaObject>
#include <QProcess>
#include <QSettings>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QRegularExpression>
#include <cmath>
#include <functional>
#include <memory>
#include <ctime>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusConnection>
#include <QDBusUnixFileDescriptor>
#include <QDBusObjectPath>
#include <cstdio>
#include <iterator>
#include <QFileInfo>
#ifdef __linux__
#include <cerrno>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef __linux__
#include <pwd.h> // getpwuid identity (never $USER)
#endif
#ifdef GLASS_HAVE_PAM
#include <security/pam_appl.h>
#include <cstdlib>
#include <string.h> // strdup for PAM responses
#include <thread>
#include <unistd.h>
#endif
SystemController::SystemController(QObject* p):QObject(p){
    // Lane F Dec 22: no process probes in the ctor. This runs
    // inside engine.load(); refresh() spawned nmcli +
    // bluetoothctl + wpctl before first paint/heartbeat, and
    // on a starved VM each burns seconds competing with load
    // (zombie probes, GUI thread starved, watchdog kill).
    // Sysfs slices are free and seed the UI now; the process
    // slices land 20 s in, or immediately on the first panel
    // open (refresh() gate starts open).
    refreshBrightness();
    refreshBattery();
    QTimer::singleShot(20000, this, [this] { refresh(); });
    watchColourFilters();
    // Caps LED poll: 400 ms only while the lock screen is active
    // (setCapsLockPolling from LockScreen). The indicator is not
    // displayed anywhere else, so polling it for the whole
    // session was a permanent idle wakeup; enabling refreshes
    // immediately, so the state is known when the lock appears.
    connect(&m_capsTimer,&QTimer::timeout,this,
            &SystemController::refreshCapsLock);
    refreshCapsLock();
    if (QClipboard* clip = QGuiApplication::clipboard()) {
        connect(clip, &QClipboard::dataChanged, this,
                &SystemController::noteClipboard);
        connect(clip, &QClipboard::selectionChanged, this,
                &SystemController::noteSelection);
    }
    // Output hotplug while locked: a new output has presented
    // nothing, so ready must downgrade until its lock surface
    // swaps a frame; a removed output's proof is pruned.
    if (auto* gui = qobject_cast<QGuiApplication*>(
            QCoreApplication::instance())) {
        connect(gui, &QGuiApplication::screenAdded, this,
                [this](QScreen*) { reevaluateLockReady(); });
        connect(gui, &QGuiApplication::screenRemoved, this,
                [this](QScreen*) {
                    reevaluateLockReady();
                    // Security batch30 P2: Qt may still list the
                    // removed screen during this signal, so an
                    // unpresented removed output blocks ready
                    // with no later trigger and the guard stays
                    // mapped (fail-closed, availability wedge).
                    // Re-check once the output list settles;
                    // reevaluateLockReady is epoch-gated, so a
                    // late tick after unlock is a no-op.
                    QTimer::singleShot(250, this,
                        [this] { reevaluateLockReady(); });
                });
    }
    connect(&m_markerTimer, &QTimer::timeout, this,
            &SystemController::reassertLockMarker);
    m_markerTimer.setTimerType(Qt::VeryCoarseTimer);
    m_markerTimer.start(1000);
    m_dictCapTimer.setParent(this);
    m_dictCapTimer.setObjectName(
        QStringLiteral("glassDictationCap"));
    m_dictCapTimer.setSingleShot(true);
    m_dictCapTimer.setInterval(60000);
    connect(&m_dictCapTimer, &QTimer::timeout, this, [this] {
        // Cap reached: stop exactly like a user stop, so the
        // minute already spoken is still transcribed/typed.
        if (m_dictState != QLatin1String("recording")
                || !m_dictProc)
            return;
        m_dictStopRequested = true;
        QProcess* rec = m_dictProc;
        rec->terminate(); // pw-record finalises the wav
        // A recorder ignoring SIGTERM must not keep the mic
        // (or the growing wav) alive past the cap.
        QTimer::singleShot(3000, this, [this, rec] {
            if (m_dictProc == rec
                    && m_dictState == QLatin1String("recording")
                    && rec->state() != QProcess::NotRunning)
                rec->kill();
        });
    });
    m_dictTranscribeTimer.setParent(this);
    m_dictTranscribeTimer.setObjectName(
        QStringLiteral("glassDictationTranscribeTimeout"));
    m_dictTranscribeTimer.setSingleShot(true);
    m_dictTranscribeTimer.setInterval(300000);
    connect(&m_dictTranscribeTimer, &QTimer::timeout, this,
            [this] {
        if (m_dictState != QLatin1String("transcribing")
                || !m_dictProc)
            return;
        // Kill only the read-only recogniser; its finished
        // handler sees itself stale (m_dictProc cleared) and
        // must not overwrite this honest timeout status.
        QProcess* wh = m_dictProc;
        m_dictProc = nullptr;
        wh->kill();
        wh->deleteLater();
        QFile::remove(m_dictWav);
        m_voiceMode = false;
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("Transcription timed out -- "
                           "nothing was typed"));
    });
    m_speakTimer.setSingleShot(true);
    m_speakTimer.setInterval(700);
    connect(&m_speakTimer, &QTimer::timeout, this,
            &SystemController::speakSelection);
    // Desktop-freeze P0 (gen739 gate FAIL): all six 60 s
    // probe timers started in this ctor at the same
    // instant, VeryCoarse-aligned -- every minute a
    // synchronized storm (sysfs walk + nmcli + brightness
    // + Spaces D-Bus + phone + wifi/bluetooth/volume
    // spawns + changed() binding churn across every
    // hidden panel) landed on the one GUI thread and the
    // 2-vCPU VM at once. Same 60 s cadence each, first
    // ticks staggered 7 s apart; the 20 s refresh() above
    // still seeds panel data after login.
    connect(&m_deviceTimer, &QTimer::timeout, this,
            &SystemController::checkDevices);
    m_deviceTimer.setTimerType(Qt::VeryCoarseTimer);
    QTimer::singleShot(0, this, [this] { m_deviceTimer.start(60000); }); // staggered, see below
    // No immediate checkDevices() seed (Lane F Dec 22): the
    // 4 s timer's first tick seeds identically (first call
    // never notifies) without a /sys walk inside engine.load().
    // Network poll (VPN menu-bar state + known-network notify).
    // 30s matches NetworkManager's own background scan cadence
    // closely enough without waking the radio ourselves: the scan
    // list read below is NM's cache, never a forced rescan.
    connect(&m_netTimer,&QTimer::timeout,this,
            &SystemController::refreshNetwork);
    m_netTimer.setTimerType(Qt::VeryCoarseTimer);
    QTimer::singleShot(7000, this, [this] { m_netTimer.start(60000); });
    // Auto-brightness poll: sensor + backlight sysfs reads are
    // trivial; 20s tracks room light without visible stepping.
    // Inert while the pref is off or no sensor exists.
    connect(&m_autoBrightTimer,&QTimer::timeout,this,
            [this]{ applyAutoBrightness(); applyTrueTone(); });
    m_autoBrightTimer.setTimerType(Qt::VeryCoarseTimer);
    QTimer::singleShot(14000, this, [this] { m_autoBrightTimer.start(60000); });
    // MRU Spaces tracker + phone-presence inhibitor: both
    // inert while their Settings row is off (checked per tick).
    connect(&m_spaceTimer,&QTimer::timeout,this,
            &SystemController::pollDesktop);
    m_spaceTimer.setTimerType(Qt::VeryCoarseTimer);
    QTimer::singleShot(21000, this, [this] { m_spaceTimer.start(60000); });
    connect(&m_phoneTimer,&QTimer::timeout,this,
            [this]{ checkPhonePresence(); });
    m_phoneTimer.setTimerType(Qt::VeryCoarseTimer);
    QTimer::singleShot(28000, this, [this] { m_phoneTimer.start(60000); });
    // First checkPhonePresence rides the 20 s timer, not
    // engine.load() (Lane F Dec 22 startup probe deferral).
    // fn/Control watcher (Settings fn + dictation-shortcut
    // rows): evdev fds are drained by QSocketNotifier, so key
    // watching costs no periodic wakeup at all.
    connect(&m_keyTimer,&QTimer::timeout,this,
            &SystemController::pollModifierKeys);
    // Pref changes arrive via watcher, not a 1 Hz stat: the
    // timer now runs only while the watch is active but no
    // keyboard fd is open yet (discovery retry, gated to 10 s
    // in pollModifierKeys). Steady state -- feature off, or
    // fds open and notifiers draining -- has no periodic
    // wakeup at all. Directory watched too: QSettings may
    // replace the file, dropping a file-only watch.
    {
        const QString shared=GlassWallpaper::sharedConfigPath();
        m_keyPrefWatcher.addPath(QFileInfo(shared).absolutePath());
        if(QFileInfo::exists(shared)) m_keyPrefWatcher.addPath(shared);
        auto poke=[this,shared]{
            if(QFileInfo::exists(shared)
               && !m_keyPrefWatcher.files().contains(shared))
                m_keyPrefWatcher.addPath(shared);
            pollModifierKeys(); // stamp gate inside dedupes
        };
        connect(&m_keyPrefWatcher,
                &QFileSystemWatcher::fileChanged,this,poke);
        connect(&m_keyPrefWatcher,
                &QFileSystemWatcher::directoryChanged,this,poke);
    }
    m_fnSingleTimer.setSingleShot(true);
    connect(&m_fnSingleTimer,&QTimer::timeout,this,
            [this]{ runFnAction(); });
    pollModifierKeys(); // seed pref state + discovery
    // Panel data: 60 s background refresh of stale slices
    // only (backoff in paneldata.h); NM/BlueZ/UPower signals
    // debounce into an on-demand refresh between ticks, so
    // state changes land fast without any fast polling.
    connect(&m_panelTimer,&QTimer::timeout,this,[this]{
        if(panelSliceDue(QStringLiteral("wifi"),false)) refreshWifi();
        if(panelSliceDue(QStringLiteral("bluetooth"),false))
            refreshBluetooth();
        if(panelSliceDue(QStringLiteral("volume"),false))
            refreshVolume();
        // Wifi-network / BT-device lists render only inside
        // Control Centre detail views and refresh on open
        // (System.refresh); probing them every 60 s with no
        // panel open was 3 wasted spawns/min (perf Dec 23).
        refreshBrightness(); refreshBattery();
        emit panelDataChanged(); emit changed();
    });
    m_panelTimer.setTimerType(Qt::VeryCoarseTimer);
    QTimer::singleShot(35000, this, [this] { m_panelTimer.start(60000); });
    m_panelDebounce.setSingleShot(true);
    m_panelDebounce.setInterval(2000);
    connect(&m_panelDebounce,&QTimer::timeout,this,
            [this]{ refreshPanelData(); });
    {
        QDBusConnection sys=QDBusConnection::systemBus();
        if(sys.isConnected()){
            // Empty path = any object of that interface
            // (BlueZ adapters/devices, UPower devices).
            sys.connect(QStringLiteral("org.freedesktop.NetworkManager"),
                QStringLiteral("/org/freedesktop/NetworkManager"),
                QStringLiteral("org.freedesktop.DBus.Properties"),
                QStringLiteral("PropertiesChanged"),this,
                SLOT(notePanelSignal()));
            sys.connect(QStringLiteral("org.bluez"),QString(),
                QStringLiteral("org.freedesktop.DBus.Properties"),
                QStringLiteral("PropertiesChanged"),this,
                SLOT(notePanelSignal()));
            sys.connect(QStringLiteral("org.freedesktop.UPower"),
                QString(),
                QStringLiteral("org.freedesktop.DBus.Properties"),
                QStringLiteral("PropertiesChanged"),this,
                SLOT(notePanelSignal()));
        }
    }
    // logind lock bridge: kscreenlocker is disabled (it cannot
    // load in this ISO), so the shell itself must answer
    // org.freedesktop.login1 Session Lock signals -- otherwise
    // loginctl lock-session / lid-close lock policy silently
    // does nothing. "session/auto" is logind's alias for the
    // caller's own session object.
    QDBusConnection sys = QDBusConnection::systemBus();
    if (sys.isConnected()) {
        sys.connect(QStringLiteral("org.freedesktop.login1"),
                    QStringLiteral("/org/freedesktop/login1/session/auto"),
                    QStringLiteral("org.freedesktop.login1.Session"),
                    QStringLiteral("Lock"), this,
                    SLOT(onLogindLock()));
        // Sleep-resume: lock BEFORE suspend when the user's
        // Require-password row (kscreenlockerrc LockOnResume)
        // is on, so resume lands on the lock screen. Unlock is
        // never taken from logind: only PAM success clears it.
        sys.connect(QStringLiteral("org.freedesktop.login1"),
                    QStringLiteral("/org/freedesktop/login1"),
                    QStringLiteral("org.freedesktop.login1.Manager"),
                    QStringLiteral("PrepareForSleep"), this,
                    SLOT(onPrepareForSleep(bool)));
        acquireSleepInhibitor();
    }
    // Idle autolock (see header): reload on config change so a
    // Settings edit engages/disengages without a shell restart.
    m_lastActivityMs = [] {
        struct timespec ts {};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return (qint64)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    }();
    connect(&m_idleTimer, &QTimer::timeout, this,
            &SystemController::checkIdleAutolock);
    m_idleTimer.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_idleWatcher, &QFileSystemWatcher::fileChanged,
            this, [this] { reloadIdleAutolock(); });
    connect(&m_idleWatcher, &QFileSystemWatcher::directoryChanged,
            this, [this] { reloadIdleAutolock(); });
    reloadIdleAutolock();
}
void SystemController::acquireSleepInhibitor(){
    if(m_sleepInhibitFd>=0) return;
    QDBusMessage call=QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"),
        QStringLiteral("/org/freedesktop/login1"),
        QStringLiteral("org.freedesktop.login1.Manager"),
        QStringLiteral("Inhibit"));
    call<<QStringLiteral("sleep")<<QStringLiteral("Vision Shell")
        <<QStringLiteral("Lock the screen before sleep")
        <<QStringLiteral("delay");
    auto* watcher=new QDBusPendingCallWatcher(
        QDBusConnection::systemBus().asyncCall(call),this);
    connect(watcher,&QDBusPendingCallWatcher::finished,this,
            [this,watcher]{
        watcher->deleteLater();
        const QDBusMessage reply=watcher->reply();
        if(reply.type()!=QDBusMessage::ReplyMessage
           ||reply.arguments().isEmpty())
            return; // no inhibitor: PrepareForSleep still locks,
                    // suspend just is not delayed for it
        const QDBusUnixFileDescriptor fd=
            reply.arguments().first()
                .value<QDBusUnixFileDescriptor>();
#ifdef __linux__
        if(fd.isValid()&&m_sleepInhibitFd<0&&!m_sleepPreparing)
            m_sleepInhibitFd=::dup(fd.fileDescriptor());
        // Late reply during PrepareForSleep: fd closes with the
        // descriptor, reacquired on resume instead.
#endif
    });
}
void SystemController::releaseSleepInhibitor(){
#ifdef __linux__
    if(m_sleepInhibitFd>=0){ ::close(m_sleepInhibitFd);
                             m_sleepInhibitFd=-1; }
#endif
}
void SystemController::onLogindLock(){ emit lockRequested(); }
void SystemController::setLockedHint(bool locked){
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"),
        QStringLiteral("/org/freedesktop/login1/session/auto"),
        QStringLiteral("org.freedesktop.login1.Session"),
        QStringLiteral("SetLockedHint"));
    call << locked;
    QDBusConnection::systemBus().asyncCall(call);
}
void SystemController::noteLockState(bool locked){
    setLockedHint(locked);
    // New epoch either way: presented proof from a previous
    // lock (or the unlock fade) must never carry over.
    m_locked = locked;
    m_lockPresented.clear();
    if(locked){
        // Security batch1015: dictation/voice must not run
        // pre-auth. The fn/Control evdev watcher bypasses the
        // compositor lock grab, so without this a double-fn/
        // Control at the lock screen opened the mic and the
        // transcript was typed/copied, and a recording started
        // unlocked executed its voice command after locking
        // (Main.qml already gates the fn emoji/accessibility
        // actions on !locked; this path had no gate at all).
        m_fnSingleTimer.stop();
        m_lastFnMs = -1; m_lastCtrlMs = -1;
        cancelDictationForLock();
    }
    if(locked)
        GlassLock::writeMarker(false,
            QCoreApplication::applicationPid(),
            GlassLock::currentSession());
    else
        GlassLock::clearMarker();
}
void SystemController::noteLockSurfacePresented(
        const QString& outputName){
    if(!m_locked) return; // unlock-fade frame: not proof
    m_lockPresented.insert(outputName);
    reevaluateLockReady();
}
void SystemController::reevaluateLockReady(){
    if(!m_locked) return;
    // Only touch a marker that still says locked: an unlock
    // racing a presented callback must not resurrect it.
    const GlassLock::Marker m = GlassLock::readMarker();
    if(!GlassLock::markerApplies(m, GlassLock::currentSession()))
        return;
    QStringList all;
    for(QScreen* s : QGuiApplication::screens())
        all << s->name();
    // Prune proof for outputs that went away, so the same
    // connector reappearing later must present again.
    for(auto it = m_lockPresented.begin();
        it != m_lockPresented.end();)
        it = all.contains(*it) ? std::next(it)
                               : m_lockPresented.erase(it);
    const bool proven = GlassLock::lockReadyProven(
        all, QStringList(m_lockPresented.begin(),
                         m_lockPresented.end()));
    // Upgrade only on full per-output proof; downgrade a
    // ready marker when a hotplugged output has not presented
    // yet, so the guard re-covers until it does. No proof =
    // marker stays locked and the guard stays mapped
    // (fail-closed, never a timed assumption).
    // Write on ready flip OR proven-set change: the guard
    // checks its own outputs against the marker's outputs
    // line (hung-shell hotplug), so the set must track the
    // current outputs even when ready itself does not flip
    // (output removed while ready, legacy marker w/o line).
    QStringList provenOutputs;
    if(proven) provenOutputs = all;
    provenOutputs.sort();
    QStringList markerOutputs = m.outputs;
    markerOutputs.sort();
    if(proven != m.ready || provenOutputs != markerOutputs)
        GlassLock::writeMarker(proven,
            QCoreApplication::applicationPid(),
            GlassLock::currentSession(), provenOutputs);
}
void SystemController::reassertLockMarker(){
    // The shell owns its lock state; the runtime-dir marker is
    // only its crash-recovery record, writable by any same-uid
    // process. Re-assert it so a one-shot spoof/delete cannot
    // cover the unlocked desktop (guard exclusive keyboard) or
    // strand a locked crash restart unlocked. Another
    // session's marker is never cleared from here.
    const qint64 ownPid = QCoreApplication::applicationPid();
    const QString session = GlassLock::currentSession();
    const GlassLock::Marker m = GlassLock::readMarker();
    if(m_locked){
        if(GlassLock::lockMarkerNeedsRewrite(m, session, ownPid))
            GlassLock::writeMarker(false, ownPid, session);
        // Security batch35: re-evaluate EVERY tick, not only
        // after a rewrite. A spoof carrying our own pid +
        // ready + all outputs needed no rewrite, so the guard
        // unmapped before this epoch's surfaces presented and
        // nothing ever downgraded it. reevaluateLockReady
        // writes only on a ready/proven-set flip, so the
        // steady state stays write-free; presented proof
        // re-upgrades at once, no proof keeps the guard up.
        reevaluateLockReady();
    }else if(GlassLock::staleUnlockedMarker(m, session, ownPid)){
        GlassLock::clearMarker();
    }
}
bool SystemController::lockSurfacePresented() const{
    // F6 (batch994): EVERY output must have presented. Any
    // one surface satisfying the watchdog left other outputs
    // uncovered/usable while locked (security P2-2).
    if(!m_locked) return false;
    const auto screens = QGuiApplication::screens();
    if(screens.isEmpty()) return false;
    for (QScreen* screen : screens)
        if(!m_lockPresented.contains(screen->name()))
            return false;
    return true;
}
void SystemController::logShellEvent(const QString& message){
    qWarning() << "glass-shell:" << message;
    // Readable-file diagnostic (Dec 23 panel root hunt):
    // shell stderr never reached the journal in the VM, so
    // panel toggle/visible/first-frame lines were invisible
    // exactly when needed. Append to a plain file the user
    // (or a diag script) can cat: ~/.local/state/glass-shell.log
    // Capped: rotate to .old past 256 KiB, never grow forever.
    static QString path;
    if(path.isEmpty()){
        // Qt<6.5 has no GenericStateLocation; XDG state
        // dir is ~/.local/state (XDG_STATE_HOME honoured).
        QString dir=qEnvironmentVariable("XDG_STATE_HOME");
        if(dir.isEmpty())
            dir=QDir::homePath()+QStringLiteral("/.local/state");
        if(dir.isEmpty()) return;
        QDir().mkpath(dir);
        path=dir+QStringLiteral("/glass-shell.log");
    }
    if(QFileInfo(path).size()>256*1024){
        QFile::remove(path+QStringLiteral(".old"));
        QFile::rename(path,path+QStringLiteral(".old"));
    }
    QFile f(path);
    if(f.open(QIODevice::Append|QIODevice::Text)){
        f.write(QDateTime::currentDateTime().toString(
            Qt::ISODate).toUtf8());
        f.write(" glass-shell: ");
        f.write(message.toUtf8());
        f.write("\n");
    }
}
bool SystemController::lockRecoveryNeeded(){
    const bool marker = GlassLock::markerApplies(
        GlassLock::readMarker(), GlassLock::currentSession());
    if(marker) return true;
    // Belt: logind LockedHint (set by the previous shell, or by
    // loginctl lock-session while the shell was dead). Short
    // synchronous read at startup only; a dead logind must not
    // stall first paint, and the marker is the primary record.
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.login1"),
        QStringLiteral("/org/freedesktop/login1/session/auto"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    call << QStringLiteral("org.freedesktop.login1.Session")
         << QStringLiteral("LockedHint");
    const QDBusMessage reply = QDBusConnection::systemBus()
        .call(call, QDBus::Block, 250);
    bool hint = false;
    if(reply.type() == QDBusMessage::ReplyMessage
       && !reply.arguments().isEmpty())
        hint = reply.arguments().first()
            .value<QDBusVariant>().variant().toBool();
    return GlassLock::startLocked(marker, hint);
}
SystemController::~SystemController(){
    qDeleteAll(m_keyNotifiers);
    m_keyNotifiers.clear();
    if(m_inhibit){ m_inhibit->kill(); m_inhibit->waitForFinished(500); }
    if(m_dictProc){ m_dictProc->kill(); m_dictProc->waitForFinished(500); }
    releaseSleepInhibitor();
    closeIdleEvdev();
#ifdef __linux__
    for(int fd:m_evdevFds) ::close(fd);
    for(int fd:m_keyFds) ::close(fd);
#endif
}
void SystemController::setCapsLock(bool on,bool known,const QString& source){
    if(m_capsLock==on && m_capsKnown==known && m_capsSource==source) return;
    m_capsLock=on; m_capsKnown=known; m_capsSource=source;
    emit changed();
}
void SystemController::noteCapsLockInference(bool on){
    // A real LED outranks inference; only fill the gap when no LED
    // source has ever reported (or the last source was inference).
    if(m_capsKnown && m_capsSource!=QLatin1String("inferred from typing"))
        return;
    setCapsLock(on,true,QStringLiteral("inferred from typing"));
}
void SystemController::setCapsLockPolling(bool active){
    if(active){
        refreshCapsLock();
        if(!m_capsTimer.isActive()) m_capsTimer.start(400);
    }else{
        m_capsTimer.stop();
    }
}
void SystemController::refreshCapsLock(){
    ++m_capsPolls;
    // 1) /sys/class/leds: input*::capslock / *capslock* brightness.
    //    World-readable, no permissions needed; any keyboard on = on.
    bool sysfsSeen=false, sysfsOn=false;
    // LED paths are cached: listing /sys/class/leds every 400ms
    // tick forever is pure waste. Rediscover every 25 ticks
    // (10s, catches a plugged keyboard) or when a cached path
    // stops reading.
    if(m_capsLedPaths.isEmpty() || (m_capsPolls%25)==0){
        m_capsLedPaths.clear();
        for(const QString& e:QDir(QStringLiteral("/sys/class/leds"))
                .entryList(QDir::Dirs|QDir::NoDotAndDotDot))
            if(e.contains(QStringLiteral("capslock"),
                          Qt::CaseInsensitive))
                m_capsLedPaths<<QStringLiteral(
                    "/sys/class/leds/%1/brightness").arg(e);
    }
    for(const QString& path:m_capsLedPaths){
        QFile f(path);
        if(f.open(QIODevice::ReadOnly)){
            sysfsSeen=true;
            if(QString::fromUtf8(f.readAll()).trimmed().toInt()>0)
                sysfsOn=true;
        }
    }
    if(!sysfsSeen && !m_capsLedPaths.isEmpty())
        m_capsLedPaths.clear(); // stale (unplugged): rediscover
    if(sysfsSeen){
        setCapsLock(sysfsOn,true,QStringLiteral("keyboard LED"));
        return;
    }
#ifdef __linux__
    // 2) evdev EVIOCGLED on readable keyboards (needs input-group
    //    read access; absent that, open fails and we stay unknown).
    //    Discovery is throttled; known fds are polled every tick.
    if(m_evdevFds.isEmpty() && (m_capsPolls%10)==1){
        for(const QString& e:QDir(QStringLiteral("/dev/input"))
                .entryList({QStringLiteral("event*")},
                           QDir::AllEntries|QDir::System
                           |QDir::NoDotAndDotDot)){
            const int fd=::open(
                (QStringLiteral("/dev/input/")+e).toUtf8().constData(),
                O_RDONLY|O_NONBLOCK|O_CLOEXEC);
            if(fd<0) continue;
            unsigned char ledBits[(LED_MAX+7)/8]={};
            if(::ioctl(fd,EVIOCGBIT(EV_LED,sizeof(ledBits)),ledBits)>=0
               && (ledBits[LED_CAPSL/8]>>(LED_CAPSL%8))&1)
                m_evdevFds.push_back(fd);
            else
                ::close(fd);
        }
    }
    bool evdevSeen=false, evdevOn=false;
    for(int i=m_evdevFds.size()-1;i>=0;--i){
        unsigned char leds[(LED_MAX+7)/8]={};
        if(::ioctl(m_evdevFds[i],EVIOCGLED(sizeof(leds)),leds)<0){
            ::close(m_evdevFds[i]);       // device unplugged; rediscover
            m_evdevFds.removeAt(i);
            continue;
        }
        evdevSeen=true;
        if((leds[LED_CAPSL/8]>>(LED_CAPSL%8))&1) evdevOn=true;
    }
    if(evdevSeen){
        setCapsLock(evdevOn,true,QStringLiteral("keyboard LED (evdev)"));
        return;
    }
#endif
    // 3) No LED readable: keep any typing inference, else unknown.
    //    Deliberately do not clear to a confident "off".
    if(m_capsKnown && m_capsSource!=QLatin1String("inferred from typing"))
        setCapsLock(m_capsLock,false,QString());
}
bool SystemController::run(const QString& prog,const QStringList& args,QString* out,
                           int timeoutMs) const {
    // Trusted tools (nmcli/systemctl/passwd/...) never PATH-
    // resolved: a ~/.local/bin shadow must not fake their
    // result (trustedtool.h). Absent trusted = honest false.
    QProcess pr;
    const QString exe=GlassTrusted::resolveForSpawn(pr,prog);
    if(exe.isEmpty()) return false;
    pr.start(exe,args);
    if(!pr.waitForFinished(timeoutMs)) return false;
    if(out) *out=QString::fromUtf8(pr.readAllStandardOutput()).trimmed();
    return pr.exitStatus()==QProcess::NormalExit && pr.exitCode()==0;
}
// nmcli -t escapes ':' and '\' inside fields with a backslash.
static QStringList splitTerseLine(const QString& line){
    QStringList fields; QString cur;
    for(int i=0;i<line.size();++i){
        const QChar c=line.at(i);
        if(c==QLatin1Char('\\') && i+1<line.size()){ cur+=line.at(++i); continue; }
        if(c==QLatin1Char(':')){ fields.append(cur); cur.clear(); continue; }
        cur+=c;
    }
    fields.append(cur);
    return fields;
}
// Stamp-cached shared-store reads. GlassWallpaper::sharedGet
// constructs a fresh QSettings, which re-parses the whole INI
// file -- and the idle polls below (Spaces 2 s, devices 4 s,
// auto-brightness/True Tone/phone 20 s, network 30 s) each read
// one or two prefs per tick, so the shell was parsing that file
// roughly once a second forever. Cache raw values per key and
// invalidate only when the file stamp (path+size+mtime+birth)
// changes; a Settings write lands within one poll, as before.
static QVariant sharedPrefRaw(const QString& fullKey){
    static QHash<QString,QVariant> cache;
    static QString cacheStamp;
    const QString path=GlassWallpaper::sharedConfigPath();
    const QFileInfo fi(path);
    const QString stamp=path+QLatin1Char('/')
        +(fi.exists()
            ? QString::number(fi.size())+QLatin1Char('/')
              +QString::number(fi.lastModified()
                                   .toMSecsSinceEpoch())
              +QLatin1Char('/')
              +QString::number(fi.birthTime().toMSecsSinceEpoch())
            : QStringLiteral("missing"));
    if(stamp!=cacheStamp){ cache.clear(); cacheStamp=stamp; }
    const auto it=cache.constFind(fullKey);
    if(it!=cache.constEnd()) return it.value();
    const QVariant v=GlassWallpaper::sharedGet(fullKey,QVariant());
    cache.insert(fullKey,v);
    return v;
}
static bool sharedPrefOn(const char* key,bool fallback){
    const QVariant v=sharedPrefRaw(
        QStringLiteral("customize/")+QLatin1String(key));
    if(!v.isValid() || v.toString().isEmpty()) return fallback;
    return v.toBool() || v.toString()==QLatin1String("true")
        || v.toString()==QLatin1String("1");
}
// Settings Privacy master switch (batch1050): mirrors Settings
// privacyMasterOn() -- shared store first, legacy
// glass-settings-team1 copy second, default on. Batch935/940
// gated the Contacts/Calendar apps, but shell Search/AutoFill
// read contacts.json/events.json directly, so the masters OFF
// still exposed address-book and event rows in Spotlight.
static bool privacyMasterOn(const char* slug){
    const QString key=QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-")
        +QLatin1String(slug);
    const QVariant v=sharedPrefRaw(key);
    if(v.isValid() && !v.toString().isEmpty())
        return v.toBool() || v.toString()==QLatin1String("true")
            || v.toString()==QLatin1String("1");
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral("glass-settings-team1/")
                       +key.mid(10),true).toBool();
}
// Panel-open refresh probes run ASYNC. They used to be
// synchronous run() calls (3 s timeout each) on the UI thread
// from ControlCentre.onVisibleChanged -> System.refresh():
// in the VM, where nmcli/bluetoothctl/wpctl can stall on
// missing NetworkManager/BlueZ/PipeWire, first CC open froze
// the shell for up to ~9 s before painting -- "icon dabane
// par khulta hi nahi" (Pratik, Dec 20 2026), and a second
// impatient click then toggled it shut. Now the panel paints
// immediately with last-known state; each probe updates its
// slice + emits changed() when it lands (killed at 3 s, same
// bound as before). Setters still run() synchronously so
// their ok/failure answer stays honest, then re-probe async.
static QProcess* startProbe(QObject* parent, const QString& prog,
                            const QStringList& args) {
    auto* pr = new QProcess(parent);
    pr->setStandardErrorFile(QProcess::nullDevice());
    QObject::connect(pr, &QProcess::errorOccurred, pr,
                     [pr](QProcess::ProcessError err) {
                         // ONLY FailedToStart never emits
                         // finished(); report it through the same
                         // path once. Every other error (Crashed
                         // after the 3 s kill below, Timedout,
                         // Read/WriteError) is followed by the
                         // real finished() -- synthesising one
                         // here too ran the caller's handler
                         // TWICE, and the second run dereferenced
                         // the member the first had just nulled:
                         // SIGSEGV ~3 s after startup whenever a
                         // probe stalled in the VM (nmcli /
                         // bluetoothctl / wpctl on missing
                         // NM/BlueZ/PipeWire), restart, repeat --
                         // Pratik Dec 20 signal 11 x8, breaker.
                         // Same guard as the session-action proc.
                         if (err == QProcess::FailedToStart)
                             emit pr->finished(-1,
                                 QProcess::CrashExit);
                     });
    QTimer::singleShot(3000, pr, [pr] {
        if (pr->state() != QProcess::NotRunning) pr->kill();
    });
    const QString exe = GlassTrusted::resolveForSpawn(*pr, prog);
    if (exe.isEmpty()) {
        // No trusted tool: report through finished() once,
        // async so the caller has connected its handler --
        // same contract as FailedToStart above.
        QTimer::singleShot(0, pr, [pr] {
            emit pr->finished(-1, QProcess::CrashExit);
        });
        return pr;
    }
    pr->start(exe, args);
    return pr;
}
// Async one-shot tool run: same trusted-exe + 3 s kill
// contract as startProbe, callback with (ok, stdout).
// Setters and the network poll use this so no nmcli /
// bluetoothctl / wpctl / brightnessctl waitForFinished
// ever blocks the GUI thread (bug hunt Dec 22: panel
// clicks blacked the screen while the shell sat in a
// synchronous CLI run on a stalled VM backend).
static void startAsync(QObject* parent, const QString& prog,
                       const QStringList& args,
                       std::function<void(bool, const QString&)> done) {
    auto* probe = startProbe(parent, prog, args);
    QObject::connect(probe, &QProcess::finished, parent,
                     [probe, done](int code, QProcess::ExitStatus st) {
        const QString out = QString::fromUtf8(
            probe->readAllStandardOutput()).trimmed();
        probe->deleteLater();
        done(st == QProcess::NormalExit && code == 0, out);
    });
}
// Wi-Fi availability = a wifi DEVICE exists (Dec 23: VM
// ethernet-only, no wifi device, yet menu-bar Wi-Fi icon
// showed/flapped -- `nmcli radio wifi` exits 0 printing
// enabled/disabled even with no wifi hardware, so exit-0
// was never availability). Probe device types once per
// refresh chain; no wifi line = not available, no icon.
static void probeWifiDevice(QObject* parent,
        std::function<void(bool)> done){
    startAsync(parent, QStringLiteral("nmcli"),
        {QStringLiteral("-t"),QStringLiteral("-f"),
         QStringLiteral("TYPE"),QStringLiteral("device"),
         QStringLiteral("status")},
        [done](bool ok, const QString& out){
            bool has=false;
            if(ok) for(const QString& line:
                    out.split(QLatin1Char('\n'),
                              Qt::SkipEmptyParts))
                if(line.trimmed()==QLatin1String("wifi"))
                    has=true;
            done(has);
        });
}
void SystemController::refreshNetwork(){
    // Async end to end (bug hunt Dec 22): this 30 s poll used
    // to run up to 2 + N synchronous nmcli calls (3 s timeout
    // each) on the GUI thread -- on a VM with a stalled
    // NetworkManager that froze the shell, panels included,
    // for seconds at a time. One chain in flight at a time.
    if (m_netBusy) return;
    // No nmcli = no NetworkManager to ask: spawning two failing
    // processes every 30 s forever is pure waste. Presence is
    // re-probed every 20th poll (10 min) so installing NM later
    // is still picked up without a shell restart.
    static int polls=0;
    static bool nmcliPresent=false;
    if(polls%20==0)
        nmcliPresent=!GlassTrusted::trustedExe(
            QStringLiteral("nmcli")).isEmpty();
    ++polls;
    if(!nmcliPresent){
        const bool dirty=m_wifiAvail || m_wifi
            || !m_vpnName.isEmpty();
        m_wifiAvail=false; m_wifi=false; m_vpnName.clear();
        if(dirty) emit changed();
        checkKnownWifi();
        return;
    }
    m_netBusy=true;
    startAsync(this, QStringLiteral("nmcli"),
        {QStringLiteral("radio"),QStringLiteral("wifi")},
        [this](bool radioOk, const QString& o){
        const bool radioOn=radioOk
            && o==QLatin1String("enabled");
        probeWifiDevice(this,[this,radioOn](bool hasDevice){
        const bool avail=hasDevice;
        const bool wifi=avail && radioOn;
        startAsync(this, QStringLiteral("nmcli"),
            {QStringLiteral("-t"),QStringLiteral("-f"),
             QStringLiteral("NAME,TYPE"),QStringLiteral("connection"),
             QStringLiteral("show"),QStringLiteral("--active")},
            [this, avail, wifi](bool ok, const QString& out){
            QString vpn;
            if(ok){
                for(const QString& line:out.split(QLatin1Char('\n'),
                                                Qt::SkipEmptyParts)){
                    const QStringList f=splitTerseLine(line);
                    if(f.size()>=2 && (f.at(1)==QLatin1String("vpn")
                                       || f.at(1)==QLatin1String("wireguard"))){
                        vpn=f.at(0); break;
                    }
                }
            }
            m_netBusy=false;
            const bool dirty = avail!=m_wifiAvail || wifi!=m_wifi
                || vpn!=m_vpnName;
            m_wifiAvail=avail; m_wifi=wifi; m_vpnName=vpn;
            panelSliceLanded(QStringLiteral("wifi"),avail);
            if(dirty) emit changed();
            checkKnownWifi();
        });
        });
    });
}
void SystemController::checkKnownWifi(){
    const bool pref=sharedPrefOn(
        "wi-fi-notify-when-a-known-network-is-available",false);
    if(!pref){
        m_notifyPrefWas=false; m_knownInRange.clear();
        m_netSeeded=true; // enabling later notifies what is here
        return;
    }
    if(!m_notifyPrefWas) m_knownInRange.clear(); // just switched on
    m_notifyPrefWas=true;
    if(!m_wifi){ m_knownInRange.clear(); m_netSeeded=true; return; }
    auto finishList=[this]{
        startAsync(this, QStringLiteral("nmcli"),
            {QStringLiteral("-t"),QStringLiteral("-f"),
             QStringLiteral("SSID,IN-USE"),QStringLiteral("device"),
             QStringLiteral("wifi"),QStringLiteral("list")},
            [this](bool ok, const QString& o){
            if(!ok) return; // NM unreadable: keep last state
            QStringList inRange;
            for(const QString& line:o.split(QLatin1Char('\n'),
                                            Qt::SkipEmptyParts)){
                const QStringList f=splitTerseLine(line);
                if(f.size()<2) continue;
                const QString ssid=f.at(0);
                // Already joined is not "available"; hidden
                // (empty) SSIDs cannot be matched by name.
                if(ssid.isEmpty() || f.at(1).trimmed()==QLatin1String("*"))
                    continue;
                if(m_knownSsids.contains(ssid) && !inRange.contains(ssid))
                    inRange.append(ssid);
            }
            QStringList fresh;
            for(const QString& ssid:inRange)
                if(!m_knownInRange.contains(ssid)) fresh.append(ssid);
            const bool seed=!m_netSeeded;
            m_knownInRange=inRange; m_netSeeded=true;
            if(!seed && !fresh.isEmpty()) notifyKnownNetworks(fresh);
        });
    };
    // Saved-profile SSIDs, cached 5 minutes: profile name is not
    // always the SSID, and the hotspot profile (mode ap) is our own
    // network, never a "known network available" to join.
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(now-m_knownSsidsAt<=300000){
        if(m_knownSsids.isEmpty()){
            m_knownInRange.clear(); m_netSeeded=true; return;
        }
        finishList();
        return;
    }
    startAsync(this, QStringLiteral("nmcli"),
        {QStringLiteral("-t"),QStringLiteral("-f"),
         QStringLiteral("NAME,UUID,TYPE"),
         QStringLiteral("connection"),
         QStringLiteral("show")},
        [this, finishList](bool ok, const QString& o){
        if(!ok) return; // NM unreadable: keep last state, never guess
        auto uuids=std::make_shared<QStringList>();
        for(const QString& line:o.split(QLatin1Char('\n'),
                                        Qt::SkipEmptyParts)){
            const QStringList f=splitTerseLine(line);
            if(f.size()>=3 && f.at(2)==QLatin1String("802-11-wireless"))
                uuids->append(f.at(1));
        }
        auto ssids=std::make_shared<QStringList>();
        auto idx=std::make_shared<int>(0);
        auto step=std::make_shared<std::function<void()>>();
        *step=[this, uuids, ssids, idx, step, finishList]{
            if(*idx>=uuids->size()){
                m_knownSsids=*ssids;
                m_knownSsidsAt=QDateTime::currentMSecsSinceEpoch();
                if(m_knownSsids.isEmpty()){
                    m_knownInRange.clear(); m_netSeeded=true; return;
                }
                finishList();
                return;
            }
            const QString uuid=uuids->at((*idx)++);
            startAsync(this, QStringLiteral("nmcli"),
                {QStringLiteral("-g"),
                 QStringLiteral("802-11-wireless.ssid,"
                                "802-11-wireless.mode"),
                 QStringLiteral("connection"),
                 QStringLiteral("show"),QStringLiteral("uuid"),
                 uuid},
                [ssids, step](bool ok2, const QString& g){
                if(ok2){
                    const QStringList vals=g.split(QLatin1Char('\n'));
                    const QString ssid=vals.value(0);
                    if(!ssid.isEmpty()
                       && vals.value(1).trimmed()!=QLatin1String("ap")
                       && !ssids->contains(ssid))
                        ssids->append(ssid);
                }
                (*step)();
            });
        };
        (*step)();
    });
}
void SystemController::notifyShell(const QString& summary,
                                   const QString& body){
    // Through org.freedesktop.Notifications like any app: the
    // shell's own NotificationServer normally owns it (banners +
    // centre + Focus policy all apply); if another daemon owns it,
    // that daemon shows it instead. No owner = no notification,
    // never a fake banner drawn behind the server's back.
    QDBusInterface bus(QStringLiteral("org.freedesktop.Notifications"),
                       QStringLiteral("/org/freedesktop/Notifications"),
                       QStringLiteral("org.freedesktop.Notifications"),
                       QDBusConnection::sessionBus());
    if(!bus.isValid()) return;
    bus.asyncCall(QStringLiteral("Notify"),QStringLiteral("Vision"),
                  uint(0),QString(),summary,body,QStringList(),
                  QVariantMap(),-1);
}
void SystemController::notifyKnownNetworks(const QStringList& ssids){
    const QString summary=ssids.size()==1
        ? tr("Known Wi-Fi network available")
        : tr("Known Wi-Fi networks available");
    const QString body=ssids.size()==1
        ? tr("\u201C%1\u201D is in range.").arg(ssids.first())
        : tr("%1 are in range.").arg(ssids.join(QStringLiteral(", ")));
    notifyShell(summary, body);
}
void SystemController::checkDevices(){
    // USB devices: vendor:product:serial (dir name when no serial).
    QStringList usbNow;
    QMap<QString,QString> usbNames;
    const QDir usbDir(QStringLiteral("/sys/bus/usb/devices"));
    const QStringList usbDirs=usbDir.entryList(
        QDir::Dirs|QDir::NoDotAndDotDot,QDir::NoSort);
    // Fingerprint first: same device dirs as last tick = same
    // devices, skip the 4 sysfs reads per device every 4s.
    const bool usbSame = m_devicesSeeded && usbDirs==m_usbDirs;
    m_usbDirs=usbDirs;
    if(usbSame) usbNow=m_usbSeen;
    for(const QString& e:usbSame?QStringList():usbDirs){
        auto read=[&](const char* f){
            QFile file(usbDir.filePath(e+QLatin1Char('/')
                                       +QLatin1String(f)));
            return file.open(QIODevice::ReadOnly)
                ? QString::fromUtf8(file.readAll()).trimmed()
                : QString(); };
        const QString vendor=read("idVendor");
        if(vendor.isEmpty()) continue; // interface node, not a device
        QString key=vendor+QLatin1Char(':')+read("idProduct")
            +QLatin1Char(':')+read("serial");
        if(key.endsWith(QLatin1Char(':'))) key+=e;
        usbNow<<key;
        const QString product=read("product");
        usbNames.insert(key, product.isEmpty()
            ? tr("USB device") : product);
    }
    // Removable mounts (udisks2 layout).
    QStringList mountNow;
    const QString user=userName(); // uid identity, never $USER
    // No passwd entry: scan nothing rather than every account's
    // /run/media/ directory.
    const QStringList bases=user.isEmpty()?QStringList()
        :QStringList{QStringLiteral("/run/media/")+user,
                     QStringLiteral("/media/")+user};
    for(const QString& base:bases)
        for(const QString& e:QDir(base).entryList(
                QDir::Dirs|QDir::NoDotAndDotDot,QDir::NoSort))
            mountNow<<base+QLatin1Char('/')+e;
    if(!m_devicesSeeded){
        m_devicesSeeded=true;
        m_usbSeen=usbNow; m_mountSeen=mountNow;
        return;
    }
    // Prefs are read only when a device/mount actually appeared,
    // not on every 4 s tick (stamp-cached above, but still).
    for(const QString& key:usbNow)
        if(!m_usbSeen.contains(key)
           && sharedPrefOn("devices-usb-connection-notifications",
                           true))
            notifyShell(tr("USB device connected"),
                        tr("%1 is ready to use.")
                            .arg(usbNames.value(key)));
    QString action;
    for(const QString& path:mountNow){
        if(m_mountSeen.contains(path)) continue;
        if(action.isEmpty()){
            const QVariant actionV=sharedPrefRaw(QStringLiteral(
                "customize/apps-removable-media-action"));
            action=actionV.isValid()
                    && !actionV.toString().isEmpty()
                ? actionV.toString() : QStringLiteral("Ask");
        }
        const QString name=path.section(QLatin1Char('/'),-1);
        if(action==QStringLiteral("Open in Files")){
            // Trusted only (batch58): this fires automatically
            // on mount, so a PATH xdg-open shadow would run
            // unprompted. Absent trusted xdg-open = no launch.
            // A failed launch must not read as opened (batch62):
            // fall back to the Ask notification so the user
            // knows the volume mounted and can open it by hand.
            // m_mountSeen still advances below, so this fires
            // once per mount, never every 4 s tick.
            if(!GlassTrusted::startDetachedTrusted(
                   QStringLiteral("xdg-open"),{path})){
                qWarning()<<"glass-shell: removable media:"
                             " xdg-open failed to start for"
                          <<path;
                notifyShell(
                    tr("Removable volume mounted"),
                    tr("\u201C%1\u201D is mounted but could not "
                       "be opened automatically. Open it from "
                       "Files when you are ready.").arg(name));
            }
        } else if(action!=QStringLiteral("Do nothing")){
            notifyShell(tr("Removable volume mounted"),
                        tr("\u201C%1\u201D is mounted. Open it from "
                           "Files when you are ready.").arg(name));
        }
    }
    m_usbSeen=usbNow; m_mountSeen=mountNow;
}
void SystemController::noteSelection(){
    const QVariant v=sharedPrefRaw(
        QStringLiteral("a11y/a11y-speech-speak-selection"));
    if(!v.isValid() || !(v.toBool()
                         || v.toString()==QLatin1String("true")))
        return;
    QClipboard* clip=QGuiApplication::clipboard();
    if(!clip || !clip->supportsSelection()) return;
    // Security batch616: a concealed selection (password
    // manager hint / concealed / transient type) is never
    // spoken aloud -- the marker means do not persist or
    // broadcast this string.
    const QMimeData* md=clip->mimeData(QClipboard::Selection);
    if(md && glassClipboardConcealed(md->formats())) return;
    QString text=clip->text(QClipboard::Selection).trimmed();
    if(text.isEmpty() || text==m_lastSpoken) return;
    if(text.size()>500) text=text.left(500);
    m_pendingSpeech=text;
    m_speakTimer.start(); // debounce a drag-selection
}
void SystemController::speakSelection(){
    const QString text=m_pendingSpeech;
    m_pendingSpeech.clear();
    if(text.isEmpty() || text==m_lastSpoken) return;
    m_lastSpoken=text;
    speakText(text);
}
bool SystemController::speakTypingFeedback(const QString& word){
    const QVariant v=GlassWallpaper::sharedGet(
        QStringLiteral("a11y/a11y-speech-speak-typing-feedback"),
        QVariant());
    if(!v.isValid() || !(v.toBool()
                         || v.toString()==QLatin1String("true")))
        return false;
    const QString text=word.trimmed();
    if(text.isEmpty() || text.size()>64) return false;
    return speakText(text);
}
bool SystemController::speakTyped(const QString& text){
    const QVariant v=GlassWallpaper::sharedGet(
        QStringLiteral("a11y/accessibility-type-to-speak"),
        QVariant());
    if(!v.isValid() || !(v.toBool()
                         || v.toString()==QLatin1String("true")))
        return false;
    const QString trimmed=text.trimmed();
    if(trimmed.isEmpty()) return false;
    return speakText(trimmed.left(500));
}
namespace {
// Config root for kwinrc/kaccessrc/autostart. GLASS_SHELL_CONFIG_ROOT
// is the harness fixture hook (inert when unset), same pattern as
// GLASS_SHELL_BACKLIGHT_ROOT above.
QString a11yConfigRoot(){
    // Batch511: fixture root only under harness+temp gate.
    return GlassTrusted::fixtureRoot(
        "GLASS_SHELL_CONFIG_ROOT",
        QStandardPaths::writableLocation(
            QStandardPaths::ConfigLocation));
}
QString iniGet(const QString& path,const QString& section,
               const QString& key){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly|QIODevice::Text)) return QString();
    QString current;
    // Streamed, not readAll+split: kwinrc can be large.
    // Bail once our section ends.
    while(!f.atEnd()){
        const QString line=QString::fromUtf8(f.readLine()).trimmed();
        if(line.startsWith(QLatin1Char('['))
           && line.endsWith(QLatin1Char(']'))){
            if(current==section) return QString();
            current=line.mid(1,line.size()-2); continue;
        }
        if(current!=section) continue;
        const int eq=line.indexOf(QLatin1Char('='));
        if(eq>0 && line.left(eq).trimmed()==key)
            return line.mid(eq+1).trimmed();
    }
    return QString();
}
// Rewrite one key in place, preserving every other line; appends
// the section/key when absent. False only on a real I/O failure.
bool iniSet(const QString& path,const QString& section,
            const QString& key,const QString& value){
    QStringList lines;
    QFile in(path);
    if(in.open(QIODevice::ReadOnly|QIODevice::Text))
        lines=QString::fromUtf8(in.readAll())
                  .split(QLatin1Char('\n'));
    QString current;
    bool done=false, sectionSeen=false;
    for(QString& raw:lines){
        const QString line=raw.trimmed();
        if(line.startsWith(QLatin1Char('['))
           && line.endsWith(QLatin1Char(']'))){
            if(current==section && !done){
                raw=key+QLatin1Char('=')+value
                    +QStringLiteral("\n[")
                    +line.mid(1,line.size()-2)
                    +QLatin1Char(']');
                done=true;
            }
            current=line.mid(1,line.size()-2);
            if(current==section) sectionSeen=true;
            continue;
        }
        if(current==section && !done){
            const int eq=line.indexOf(QLatin1Char('='));
            if(eq>0 && line.left(eq).trimmed()==key){
                raw=key+QLatin1Char('=')+value; done=true;
            }
        }
    }
    if(!done){
        if(!sectionSeen)
            lines<<QStringLiteral("[")+section+QLatin1Char(']');
        lines<<key+QLatin1Char('=')+value;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile out(path);
    if(!out.open(QIODevice::WriteOnly|QIODevice::Truncate
                 |QIODevice::Text))
        return false;
    out.write(lines.join(QLatin1Char('\n')).toUtf8());
    if(!lines.isEmpty() && !lines.last().isEmpty())
        out.write("\n");
    return out.error()==QFileDevice::NoError;
}
void kwinReconfigure(){
    // Detached and silenced: no session bus / no KWin is a normal
    // state (value applies at next sign-in), not a panel error.
    QProcess p;
    const QString busctl=GlassTrusted::resolveForSpawn(
        p,QStringLiteral("busctl"));
    if(busctl.isEmpty()) return;
    p.setProgram(busctl);
    p.setArguments({QStringLiteral("--user"),QStringLiteral("call"),
                    QStringLiteral("org.kde.KWin"),
                    QStringLiteral("/KWin"),
                    QStringLiteral("org.kde.KWin"),
                    QStringLiteral("reconfigure")});
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    qint64 pid=0;
    p.startDetached(&pid);
}
QString fileStamp(const QString& path){
    const QFileInfo fi(path);
    if(!fi.exists()) return QStringLiteral("missing");
    return QString::number(fi.size())+QLatin1Char('/')
        +QString::number(fi.lastModified().toMSecsSinceEpoch())
        +QLatin1Char('/')
        +QString::number(fi.birthTime().toMSecsSinceEpoch());
}
QString screenReaderAutostart(){
    return a11yConfigRoot()
        +QStringLiteral("/autostart/org.glassos.screen-reader.desktop");
}
} // namespace
bool SystemController::screenReaderEnabled() const{
    // On only when both halves agree, as in Settings: the
    // kaccessrc flag and the autostart entry that runs Orca.
    // Stamp-cached (both files): the Accessibility panel
    // refreshes on any shared-pref change, and streaming
    // kaccessrc each time was pure waste between edits.
    const QString path=a11yConfigRoot()
        +QStringLiteral("/kaccessrc");
    const QString stamp=path+QLatin1Char('|')+fileStamp(path)
        +QLatin1Char('|')+fileStamp(screenReaderAutostart());
    if(stamp==m_screenReaderStamp) return m_screenReader;
    m_screenReaderStamp=stamp;
    m_screenReader=iniGet(path,QStringLiteral("ScreenReader"),
                          QStringLiteral("Enabled"))
               .toLower()==QLatin1String("true")
        && QFile::exists(screenReaderAutostart());
    return m_screenReader;
}
bool SystemController::setScreenReader(bool on){
    if(on){
        // Trusted only (batch58): the path is baked into the
        // autostart Exec, so a PATH orca shadow would persist
        // across sign-ins reading the whole screen.
        const QString orca=GlassTrusted::trustedExe(
            QStringLiteral("orca"));
        if(orca.isEmpty()) return false; // nothing to turn on
        QDir().mkpath(QFileInfo(screenReaderAutostart())
                          .absolutePath());
        QFile f(screenReaderAutostart());
        if(!f.open(QIODevice::WriteOnly|QIODevice::Truncate
                   |QIODevice::Text))
            return false;
        f.write(QStringLiteral("[Desktop Entry]\nType=Application\n"
                               "Name=Screen Reader\nExec=")
                    .toUtf8()
                +orca.toUtf8()
                +QStringLiteral("\nX-GNOME-Autostart-enabled=true\n")
                     .toUtf8());
        f.close();
        if(f.error()!=QFileDevice::NoError) return false;
        if(!iniSet(a11yConfigRoot()+QStringLiteral("/kaccessrc"),
                   QStringLiteral("ScreenReader"),
                   QStringLiteral("Enabled"),QStringLiteral("true")))
            return false;
        if(!GlassTrusted::startDetachedTrusted(
               QStringLiteral("orca"),{})){
            // Launch failure is not success (batch62): the
            // panel showed the reader on with nothing speaking
            // until (maybe) next sign-in. Roll the persisted
            // state back so the toggle re-reads off and the
            // panel surfaces its couldn't-change status; the
            // user can retry once orca actually runs.
            qWarning()<<"glass-shell: screen reader: orca failed to start";
            QFile::remove(screenReaderAutostart());
            iniSet(a11yConfigRoot()+QStringLiteral("/kaccessrc"),
                   QStringLiteral("ScreenReader"),
                   QStringLiteral("Enabled"),
                   QStringLiteral("false"));
            return false;
        }
    }else{
        QFile::remove(screenReaderAutostart());
        if(!iniSet(a11yConfigRoot()+QStringLiteral("/kaccessrc"),
                   QStringLiteral("ScreenReader"),
                   QStringLiteral("Enabled"),QStringLiteral("false")))
            return false;
        // Stop honesty (batch69, Translate-stop class): the
        // pkill result was ignored, so a missing/unstartable
        // pkill, nonzero exit, or hang read as off while the
        // running Orca kept speaking. Owned + awaited, trusted
        // + scrubbed env (resolveForSpawn), bounded waits;
        // only pkill exit 0 (signalled) / 1 (none running)
        // confirm the stop. Persisted off stays either way;
        // unconfirmed returns false so the panel surfaces its
        // couldn't-change status instead of a clean off.
        QProcess p;
        const QString pkill=GlassTrusted::resolveForSpawn(
            p,QStringLiteral("pkill"));
        bool stopped=false;
        if(!pkill.isEmpty()){
            p.setProgram(pkill);
            p.setArguments({QStringLiteral("-x"),
                            QStringLiteral("orca")});
            p.setStandardOutputFile(QProcess::nullDevice());
            p.setStandardErrorFile(QProcess::nullDevice());
            p.start();
            if(!p.waitForStarted(3000)){
                p.kill(); p.waitForFinished(1000);
            }else if(!p.waitForFinished(3000)){
                p.kill(); p.waitForFinished(1000);
            }else{
                stopped=p.exitStatus()==QProcess::NormalExit
                    && (p.exitCode()==0 || p.exitCode()==1);
            }
        }
        if(!stopped){
            qWarning()<<"glass-shell: screen reader: orca stop"
                         " unconfirmed, it may keep speaking";
            return false;
        }
    }
    return screenReaderEnabled()==on;
}
bool SystemController::zoomEffectEnabled() const{
    const QString path=a11yConfigRoot()
        +QStringLiteral("/kwinrc");
    const QString stamp=path+QLatin1Char('|')+fileStamp(path);
    if(stamp==m_zoomStamp) return m_zoom;
    m_zoomStamp=stamp;
    m_zoom=iniGet(path,QStringLiteral("Plugins"),
                  QStringLiteral("zoomEnabled"))
               .toLower()==QLatin1String("true");
    return m_zoom;
}
bool SystemController::setZoomEffect(bool on){
    if(!iniSet(a11yConfigRoot()+QStringLiteral("/kwinrc"),
               QStringLiteral("Plugins"),
               QStringLiteral("zoomEnabled"),
               on?QStringLiteral("true"):QStringLiteral("false")))
        return false;
    kwinReconfigure();
    return zoomEffectEnabled()==on;
}
void SystemController::watchColourFilters(){
    // Event-driven replacement for Main.qml's old 4 s kwinrc
    // poll: watch kwinrc and its directory (the file may be
    // replaced by rename, or not exist until first written).
    const QString path=a11yConfigRoot()+QStringLiteral("/kwinrc");
    const QString dir=QFileInfo(path).absolutePath();
    QDir().mkpath(dir); // watchable even before kwinrc exists
    if(QFileInfo::exists(dir)) m_kwinWatcher.addPath(dir);
    if(QFileInfo::exists(path)) m_kwinWatcher.addPath(path);
    auto poke=[this,path]{
        if(QFileInfo::exists(path)
                && !m_kwinWatcher.files().contains(path))
            m_kwinWatcher.addPath(path);
        refreshColourFilters();
    };
    connect(&m_kwinWatcher,&QFileSystemWatcher::fileChanged,
            this,[poke](const QString&){ poke(); });
    connect(&m_kwinWatcher,&QFileSystemWatcher::directoryChanged,
            this,[poke](const QString&){ poke(); });
    refreshColourFilters(true);
}
bool SystemController::refreshColourFilters(bool force){
    const QString path=a11yConfigRoot()+QStringLiteral("/kwinrc");
    const QString stamp=fileStamp(path);
    if(!force && path==m_colourFiltersPath
            && stamp==m_colourFiltersStamp)
        return m_colourFilters;
    const bool on=iniGet(path,QStringLiteral("Plugins"),
                         QStringLiteral(
                             "colorblindnesscorrectionEnabled"))
                      .toLower()==QLatin1String("true");
    const bool changed=on!=m_colourFilters
        || m_colourFiltersPath.isEmpty();
    m_colourFilters=on;
    m_colourFiltersPath=path;
    m_colourFiltersStamp=stamp;
    if(changed) emit colourFiltersChanged(on);
    return on;
}
bool SystemController::colourFiltersEnabled() const{
    // Stamp-cached: repeated reads stat the file instead of
    // streaming/parsing kwinrc. The watcher above emits the
    // change signal; this getter also self-heals if the config
    // root moved (harness fixture) without a watch event.
    const QString path=a11yConfigRoot()+QStringLiteral("/kwinrc");
    const QString stamp=fileStamp(path);
    if(path==m_colourFiltersPath && stamp==m_colourFiltersStamp)
        return m_colourFilters;
    m_colourFilters=iniGet(path,QStringLiteral("Plugins"),
                           QStringLiteral(
                               "colorblindnesscorrectionEnabled"))
                        .toLower()==QLatin1String("true");
    m_colourFiltersPath=path;
    m_colourFiltersStamp=stamp;
    return m_colourFilters;
}
bool SystemController::setColourFilters(bool on){
    if(!iniSet(a11yConfigRoot()+QStringLiteral("/kwinrc"),
               QStringLiteral("Plugins"),
               QStringLiteral("colorblindnesscorrectionEnabled"),
               on?QStringLiteral("true"):QStringLiteral("false")))
        return false;
    kwinReconfigure();
    return refreshColourFilters(true)==on;
}
bool SystemController::nightShiftEnabled() const{
    // Direct re-read (CC Display detail only, no poll): the
    // same Active key Settings' Night Shift pane derives its
    // Off/Sunset/Always-on label from.
    return iniGet(a11yConfigRoot()+QStringLiteral("/kwinrc"),
                  QStringLiteral("NightColor"),
                  QStringLiteral("Active"))
               .toLower()==QLatin1String("true");
}
bool SystemController::setNightShift(bool on){
    const QString kwin=a11yConfigRoot()
        +QStringLiteral("/kwinrc");
    if(!iniSet(kwin,QStringLiteral("NightColor"),
               QStringLiteral("Active"),
               on?QStringLiteral("true"):QStringLiteral("false")))
        return false;
    // On = Settings' until-tomorrow override (Constant now);
    // off leaves Mode alone so a saved schedule can resume.
    // NightTemperature is never touched either way.
    if(on && !iniSet(kwin,QStringLiteral("NightColor"),
                     QStringLiteral("Mode"),
                     QStringLiteral("Constant")))
        return false;
    kwinReconfigure();
    return nightShiftEnabled()==on;
}
// Primary (priority 1) enabled+connected output from
// kscreen-doctor -j, else the first enabled+connected one;
// empty object when the tool is absent/unreadable or no output
// qualifies. Same JSON shape Settings' refreshKScreen parses.
static QJsonObject primaryKscreenOutput(const QString& json){
    const QJsonDocument doc=QJsonDocument::fromJson(json.toUtf8());
    if(!doc.isObject()) return QJsonObject();
    QJsonObject first;
    for(const QJsonValue& v:doc.object()
             .value(QStringLiteral("outputs")).toArray()){
        const QJsonObject o=v.toObject();
        if(!o.value(QStringLiteral("connected")).toBool()
           || !o.value(QStringLiteral("enabled")).toBool())
            continue;
        if(o.value(QStringLiteral("priority")).toInt()==1) return o;
        if(first.isEmpty()) first=o;
    }
    return first;
}
void SystemController::refreshDisplayModes(){
    // Async kscreen-doctor (was synchronous run() up to 10 s
    // on the GUI thread from the menu-bar Display icon).
    if(!sharedPrefOn(
            "displays-allow-resolution-changes-from-the-menu-bar",
            false)){
        if(!m_displayModes.isEmpty()){
            m_displayModes.clear();
            emit panelDataChanged(); emit changed();
        }
        // An opt-out is not a completed query. Re-enabling the menu
        // must request the current output immediately.
        m_sliceTryAt.remove(QStringLiteral("display"));
        return;
    }
    if(m_displayProbeBusy) return;
    if(GlassTrusted::trustedExe(
            QStringLiteral("kscreen-doctor")).isEmpty()){
        panelSliceLanded(QStringLiteral("display"),false);
        return;
    }
    m_displayProbeBusy=true;
    startAsync(this,QStringLiteral("kscreen-doctor"),
        {QStringLiteral("-j")},
        [this](bool ok,const QString& json){
            m_displayProbeBusy=false;
            bool landed=false;
            if(ok){
                const QJsonObject output=primaryKscreenOutput(json);
                if(!output.isEmpty()){
                    const QString name=output.value(
                        QStringLiteral("name")).toString();
                    const QString currentId=output.value(
                        QStringLiteral("currentModeId")).toString();
                    struct Mode{QString id;int w=0,h=0,refresh=0;
                                bool current=false;};
                    QVector<Mode> modes;
                    for(const QJsonValue& mv:output.value(
                            QStringLiteral("modes")).toArray()){
                        const QJsonObject m=mv.toObject();
                        const QJsonObject size=m.value(
                            QStringLiteral("size")).toObject();
                        Mode mode;
                        mode.id=m.value(QStringLiteral("id"))
                            .toString();
                        mode.w=size.value(QStringLiteral("width"))
                            .toInt();
                        mode.h=size.value(QStringLiteral("height"))
                            .toInt();
                        mode.refresh=qRound(m.value(
                            QStringLiteral("refreshRate")).toDouble());
                        mode.current=mode.id==currentId;
                        if(mode.id.isEmpty()||mode.w<=0||mode.h<=0)
                            continue;
                        bool merged=false;
                        for(Mode& kept:modes){
                            if(kept.w!=mode.w||kept.h!=mode.h)
                                continue;
                            if(mode.current||(!kept.current
                                    &&mode.refresh>kept.refresh))
                                kept=mode;
                            merged=true; break;
                        }
                        if(!merged) modes.append(mode);
                    }
                    QVariantList out;
                    for(const Mode& mode:modes)
                        out.append(QVariantMap{
                            {QStringLiteral("output"),name},
                            {QStringLiteral("id"),mode.id},
                            {QStringLiteral("label"),
                             QStringLiteral("%1 \u00d7 %2 \u00b7 %3 Hz")
                                 .arg(mode.w).arg(mode.h)
                                 .arg(mode.refresh)},
                            {QStringLiteral("current"),mode.current}});
                    m_displayModes=out;
                    landed=true;
                }
            }
            panelSliceLanded(QStringLiteral("display"),landed);
            emit panelDataChanged(); emit changed();
        });
}
QVariantList SystemController::displayModes(){
    // Cache read (PANEL DATA API): instant, kicks the async
    // probe when due; panelDataChanged delivers the fresh
    // list. Gate first: row off = no list at all.
    if(!sharedPrefOn(
            "displays-allow-resolution-changes-from-the-menu-bar",
            false)) {
        m_sliceTryAt.remove(QStringLiteral("display"));
        return {};
    }
    if(panelSliceDue(QStringLiteral("display"),true))
        refreshDisplayModes();
    return m_displayModes;
}
bool SystemController::setDisplayMode(const QString& output,
                                      const QString& modeId){
    if(!sharedPrefOn(
            "displays-allow-resolution-changes-from-the-menu-bar",
            false))
        return false; // row off: menu bar may not change modes
    static const QRegularExpression nameRe(
        QStringLiteral("^[A-Za-z0-9._-]{1,40}$"));
    static const QRegularExpression modeRe(
        QStringLiteral("^[A-Za-z0-9._@-]{1,40}$"));
    if(!nameRe.match(output).hasMatch()
       || !modeRe.match(modeId).hasMatch())
        return false;
    if(GlassTrusted::trustedExe(
            QStringLiteral("kscreen-doctor")).isEmpty())
        return false;
    // Optimistic current flag; async apply + confirm probe
    // (was two synchronous run() calls, 15 s + 10 s timeouts,
    // on the GUI thread). Failure reverts + setterFailed.
    const QVariantList before=m_displayModes;
    const int gen=nextSetterGen(QStringLiteral("display"));
    for(QVariant& v:m_displayModes){
        QVariantMap row=v.toMap();
        if(row.value(QStringLiteral("output")).toString()==output)
            row[QStringLiteral("current")]
                =row.value(QStringLiteral("id")).toString()==modeId;
        v=row;
    }
    emit panelDataChanged(); emit changed();
    startAsync(this,QStringLiteral("kscreen-doctor"),
        {QStringLiteral("output.")+output
         +QStringLiteral(".mode.")+modeId},
        [this,before,gen,output,modeId](bool ok,const QString&){
            if(!ok){
                if(setterGenCurrent(QStringLiteral("display"),gen)){
                    m_displayModes=before;
                    emit setterFailed(QStringLiteral("display"));
                    emit panelDataChanged(); emit changed();
                }
                return;
            }
            // Confirm on compositor truth, not exit code alone.
            startAsync(this,QStringLiteral("kscreen-doctor"),
                {QStringLiteral("-j")},
                [this,before,gen,output,modeId](
                        bool ok2,const QString& json){
                    const QJsonObject after
                        =ok2?primaryKscreenOutput(json):QJsonObject();
                    const bool confirmed
                        =after.value(QStringLiteral("name"))
                             .toString()==output
                        &&after.value(QStringLiteral("currentModeId"))
                              .toString()==modeId;
                    if(!confirmed && setterGenCurrent(
                            QStringLiteral("display"),gen)){
                        m_displayModes=before;
                        emit setterFailed(QStringLiteral("display"));
                    }
                    m_sliceTryAt.remove(QStringLiteral("display"));
                    refreshDisplayModes();
                    emit panelDataChanged(); emit changed();
                });
        });
    return true;
}
bool SystemController::speakText(const QString& text){
    const double rate=qBound(0.0,GlassWallpaper::sharedGet(
        QStringLiteral("a11y/a11y-speech-speaking-rate"),0.5)
        .toDouble(),1.0);
    const QString voice=GlassWallpaper::sharedGet(
        QStringLiteral("a11y/a11y-speech-system-voice"),
        QStringLiteral("Default")).toString();
    const QString lang=voice==QStringLiteral("Hindi")
            ? QStringLiteral("hi")
        : voice==QStringLiteral("Marathi") ? QStringLiteral("mr")
                                           : QString();
    // Trusted only (batch58): the text is typed/selected
    // content, so a PATH speech-tool shadow would receive it.
    // Launch failure falls through (batch63): a present but
    // broken spd-say must not silence speech while a working
    // espeak-ng/espeak is installed.
    for(const QString& tool:{QStringLiteral("spd-say"),
                             QStringLiteral("espeak-ng"),
                             QStringLiteral("espeak")}){
        if(GlassTrusted::trustedExe(tool).isEmpty()) continue;
        QStringList args;
        if(tool==QStringLiteral("spd-say")){
            args<<QStringLiteral("-r")
                <<QString::number(int(rate*200-100));
            if(!lang.isEmpty()) args<<QStringLiteral("-l")<<lang;
        }else{
            args<<QStringLiteral("-s")
                <<QString::number(int(80+rate*240));
            if(!lang.isEmpty()) args<<QStringLiteral("-v")<<lang;
        }
        args<<GlassShellSpeech::guardedSpeechArgument(text);
        if(GlassTrusted::startDetachedTrusted(tool,args))
            return true;
        qWarning()<<"glass-shell: speech tool"<<tool
                  <<"failed to start, trying next speech tool";
    }
    return false; // no trusted speech tool ran: silent, never faked
}
QString SystemController::backlightDir() const {
    // GLASS_SHELL_BACKLIGHT_ROOT is the harness fixture hook
    // (inert when unset), same pattern as the settings hooks.
    // The chosen device is cached per root: listing
    // /sys/class/backlight on every refresh is pure waste, and
    // a vanished device clears the cache in refreshBrightness().
    const QString root=GlassTrusted::fixtureRoot(
        "GLASS_SHELL_BACKLIGHT_ROOT",
        QStringLiteral("/sys/class/backlight"));
    if(root==m_backlightRoot && !m_backlightDir.isEmpty())
        return m_backlightDir;
    const QStringList entries=QDir(root)
        .entryList(QDir::Dirs|QDir::NoDotAndDotDot);
    m_backlightRoot=root;
    m_backlightDir=entries.isEmpty() ? QString()
        : root+QLatin1Char('/')+entries.first();
    return m_backlightDir;
}
void SystemController::refreshWifi(){
    if (m_wifiProbe) return; // one in flight; it will land
    m_wifiProbe = startProbe(this, QStringLiteral("nmcli"),
        {QStringLiteral("radio"), QStringLiteral("wifi")});
    auto* probe = m_wifiProbe;
    connect(probe, &QProcess::finished, this,
            [this, probe](int code, QProcess::ExitStatus st) {
        if (m_wifiProbe != probe) return; // stale/double finish
        const QString o = QString::fromUtf8(
            probe->readAllStandardOutput()).trimmed();
        const bool radioOn = st == QProcess::NormalExit
            && code == 0 && o == QLatin1String("enabled");
        probe->deleteLater(); m_wifiProbe = nullptr;
        probeWifiDevice(this,[this,radioOn](bool hasDevice){
            m_wifiAvail = hasDevice;
            m_wifi = m_wifiAvail && radioOn;
            panelSliceLanded(QStringLiteral("wifi"),
                             m_wifiAvail);
            emit panelDataChanged(); emit changed();
        });
    });
}
void SystemController::refreshBluetooth(){
    if (m_btProbe) return;
    m_btProbe = startProbe(this, QStringLiteral("bluetoothctl"),
        {QStringLiteral("show")});
    auto* probe = m_btProbe;
    connect(probe, &QProcess::finished, this,
            [this, probe](int code, QProcess::ExitStatus st) {
        if (m_btProbe != probe) return; // stale/double finish
        const QString o = QString::fromUtf8(
            probe->readAllStandardOutput()).trimmed();
        m_btAvail = st == QProcess::NormalExit && code == 0;
        m_bt = m_btAvail
            && o.contains(QStringLiteral("Powered: yes"));
        probe->deleteLater(); m_btProbe = nullptr;
        panelSliceLanded(QStringLiteral("bluetooth"), m_btAvail);
        emit panelDataChanged(); emit changed();
    });
}
void SystemController::refreshVolume(){
    if (m_volProbe) return;
    m_volProbe = startProbe(this, QStringLiteral("wpctl"),
        {QStringLiteral("get-volume"),
         QStringLiteral("@DEFAULT_AUDIO_SINK@")});
    auto* probe = m_volProbe;
    connect(probe, &QProcess::finished, this,
            [this, probe](int code, QProcess::ExitStatus st) {
        if (m_volProbe != probe) return; // stale/double finish
        const QString o = QString::fromUtf8(
            probe->readAllStandardOutput()).trimmed();
        const bool ok = st == QProcess::NormalExit && code == 0;
        m_vol = ok ? GlassPanel::parseWpctlVolume(o, &m_muted) : -1;
        if (!ok) m_muted = false;
        probe->deleteLater(); m_volProbe = nullptr;
        panelSliceLanded(QStringLiteral("volume"), ok && m_vol >= 0);
        emit panelDataChanged(); emit changed();
    });
}
void SystemController::refreshBrightness(){
    m_bright=-1;
    const QString bl=backlightDir();
    if(bl.isEmpty()) return;
    QFile cur(bl+QStringLiteral("/brightness")),
          max(bl+QStringLiteral("/max_brightness"));
    if(cur.open(QIODevice::ReadOnly)
            && max.open(QIODevice::ReadOnly)){
        const int maxVal=QString::fromUtf8(max.readAll())
                             .trimmed().toInt();
        const int curVal=QString::fromUtf8(cur.readAll())
                             .trimmed().toInt();
        if(maxVal>0)
            m_bright=qBound(0,qRound(100.0*curVal/maxVal),100);
    }else{
        m_backlightDir.clear(); // device vanished: rediscover
    }
    m_brightAt = QDateTime::currentMSecsSinceEpoch();
}
void SystemController::refreshBattery(){
    m_batt=-1;
    // Cache the battery capacity path; the full power_supply
    // scan (type+capacity reads per supply) runs only until a
    // battery is found or the cached path stops reading.
    if(!m_batteryCapacityPath.isEmpty()){
        QFile c(m_batteryCapacityPath);
        if(c.open(QIODevice::ReadOnly)){
            m_batt=QString::fromUtf8(c.readAll()).trimmed().toInt();
            QFile st(m_batteryCapacityPath.left(
                m_batteryCapacityPath.size()-8)
                +QStringLiteral("status"));
            m_battCharging=st.open(QIODevice::ReadOnly)
                && QString::fromUtf8(st.readAll()).trimmed()
                       ==QLatin1String("Charging");
            m_battAt=QDateTime::currentMSecsSinceEpoch();
            return;
        }
        m_batteryCapacityPath.clear();
    }
    for(const QString& e: QDir(QStringLiteral(
            "/sys/class/power_supply"))
            .entryList(QDir::Dirs|QDir::NoDotAndDotDot)){
        QFile t(QStringLiteral("/sys/class/power_supply/%1/type")
                    .arg(e));
        const QString capacity=QStringLiteral(
            "/sys/class/power_supply/%1/capacity").arg(e);
        QFile c(capacity);
        if(t.open(QIODevice::ReadOnly)
                && QString::fromUtf8(t.readAll()).trimmed()
                       ==QLatin1String("Battery")
                && c.open(QIODevice::ReadOnly)){
            m_batt=QString::fromUtf8(c.readAll()).trimmed().toInt();
            m_batteryCapacityPath=capacity;
            break;
        }
    }
    if(!m_batteryCapacityPath.isEmpty()){
        QFile st(m_batteryCapacityPath.left(
            m_batteryCapacityPath.size()-8)
            +QStringLiteral("status"));
        m_battCharging=st.open(QIODevice::ReadOnly)
            && QString::fromUtf8(st.readAll()).trimmed()
                   ==QLatin1String("Charging");
    } else m_battCharging=false;
    m_battAt=QDateTime::currentMSecsSinceEpoch();
}
void SystemController::refreshBatteryOnly(){
    // Widgets shows battery only; its open used to run the
    // full refresh() -- nmcli + bluetoothctl + wpctl spawned
    // synchronously on the entrance frame for state the panel
    // never displays.
    const int before=m_batt;
    refreshBattery();
    if(m_batt!=before) emit changed();
}
void SystemController::refresh(){
    // Panel-open / startup refresh: cache paints instantly,
    // async probes land slice by slice. Each process slice
    // is coalesced (paneldata.h kCoalesceMs) so reopening
    // panels in a loop can never spawn a probe storm;
    // sysfs slices (brightness/battery) always run -- two
    // small file reads, no process.
    if(panelSliceDue(QStringLiteral("wifi"),true)) refreshWifi();
    if(panelSliceDue(QStringLiteral("bluetooth"),true))
        refreshBluetooth();
    if(panelSliceDue(QStringLiteral("volume"),true)) refreshVolume();
    if(panelSliceDue(QStringLiteral("network"),true))
        refreshWifiNetworks();
    if(panelSliceDue(QStringLiteral("devices"),true))
        refreshBluetoothDevices();
    if(panelSliceDue(QStringLiteral("display"),true))
        refreshDisplayModes();
    refreshBrightness();
    refreshBattery();
    emit panelDataChanged(); emit changed();
}
void SystemController::refreshPanelData(){ refresh(); }
void SystemController::notePanelSignal(){
    // NM/BlueZ/UPower PropertiesChanged: coalesce bursts
    // (a connect fires dozens) into one refresh 2 s later;
    // slice coalescing inside refresh() bounds the rest.
    if(!m_panelDebounce.isActive()) m_panelDebounce.start();
}
bool SystemController::panelSliceDue(const QString& kind,
                                     bool onDemand){
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    const qint64 updated = kind==QLatin1String("wifi") ? m_wifiAt
        : kind==QLatin1String("bluetooth") ? m_btAt
        : kind==QLatin1String("volume") ? m_volAt
        : kind==QLatin1String("network") ? m_wifiListAt
        : kind==QLatin1String("devices") ? m_btListAt
        : kind==QLatin1String("display") ? m_displayAt : 0;
    const qint64 lastTry=m_sliceTryAt.value(kind,0);
    const bool due = onDemand
        ? GlassPanel::onDemandDue(lastTry,now)
        : GlassPanel::backgroundDue(updated,lastTry,
              m_sliceFailures.value(kind,0),now);
    if(due) m_sliceTryAt.insert(kind,now);
    return due;
}
void SystemController::panelSliceLanded(const QString& kind,
                                        bool ok){
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(kind==QLatin1String("wifi")) m_wifiAt=now;
    else if(kind==QLatin1String("bluetooth")) m_btAt=now;
    else if(kind==QLatin1String("volume")) m_volAt=now;
    else if(kind==QLatin1String("network")) m_wifiListAt=now;
    else if(kind==QLatin1String("devices")) m_btListAt=now;
    else if(kind==QLatin1String("display")) m_displayAt=now;
    if(ok) m_sliceFailures.remove(kind);
    else m_sliceFailures.insert(kind,
             m_sliceFailures.value(kind,0)+1);
}
qint64 SystemController::panelDataAgeMs(const QString& kind) const{
    const qint64 at = kind==QLatin1String("wifi") ? m_wifiAt
        : kind==QLatin1String("bluetooth") ? m_btAt
        : kind==QLatin1String("volume") ? m_volAt
        : kind==QLatin1String("brightness") ? m_brightAt
        : kind==QLatin1String("battery") ? m_battAt
        : kind==QLatin1String("network") ? m_wifiListAt
        : kind==QLatin1String("devices") ? m_btListAt
        : kind==QLatin1String("display") ? m_displayAt : 0;
    return GlassPanel::ageMs(at,
        QDateTime::currentMSecsSinceEpoch());
}
bool SystemController::panelDataStale(const QString& kind) const{
    const qint64 age=panelDataAgeMs(kind);
    return age<0 || age>=GlassPanel::kStaleMs;
}
int SystemController::nextSetterGen(const QString& kind){
    const int gen=m_setterGen.value(kind,0)+1;
    m_setterGen.insert(kind,gen);
    return gen;
}
bool SystemController::setterGenCurrent(const QString& kind,
                                        int gen) const{
    return m_setterGen.value(kind,0)==gen;
}
QString SystemController::wifiSsid() const{
    for(const QVariant& v:m_wifiNetworks){
        const QVariantMap row=v.toMap();
        if(row.value(QStringLiteral("active")).toBool())
            return row.value(QStringLiteral("ssid")).toString();
    }
    return QString();
}
void SystemController::refreshWifiNetworks(){
    if(m_wifiListBusy) return;
    if(GlassTrusted::trustedExe(QStringLiteral("nmcli")).isEmpty()){
        panelSliceLanded(QStringLiteral("network"),false);
        return;
    }
    m_wifiListBusy=true;
    // NM's cached scan list -- never a forced rescan here;
    // scanWifi() is the explicit radio-waking path.
    startAsync(this,QStringLiteral("nmcli"),
        {QStringLiteral("-t"),QStringLiteral("-f"),
         QStringLiteral("IN-USE,SSID,SIGNAL,SECURITY"),
         QStringLiteral("device"),QStringLiteral("wifi"),
         QStringLiteral("list")},
        [this](bool ok,const QString& out){
            m_wifiListBusy=false;
            if(ok){
                QVariantList rows=GlassPanel::parseWifiList(out);
                for(QVariant& v:rows){
                    QVariantMap row=v.toMap();
                    row[QStringLiteral("known")]=m_knownSsids.contains(
                        row.value(QStringLiteral("ssid")).toString());
                    v=row;
                }
                m_wifiNetworks=rows;
            }
            panelSliceLanded(QStringLiteral("network"),ok);
            emit panelDataChanged(); emit changed();
        });
}
// Security batch970: Settings Privacy > Bluetooth master.
// Bluetooth's portal table (devices/bluetooth in kPrivacyCaps)
// only lets Settings deny recorded flatpak apps in the ledger;
// this shell -- the native Bluetooth consumer -- never read
// the master, so with Privacy > Bluetooth OFF Control Centre
// still ran discovery, listed paired device names/addresses,
// connected and powered the radio on. Mirror Settings
// privacyMasterOn() exactly: shared store first, legacy
// glass-settings copy second, default on. Teardown
// (disconnect, power off) and the Powered-state probe stay
// allowed while OFF; only new Bluetooth use is gated.
static bool bluetoothMasterOn(){
    const QVariant v=sharedPrefRaw(QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-bluetooth"));
    if(v.isValid() && !v.toString().isEmpty())
        return v.toBool()
            || v.toString()==QLatin1String("true")
            || v.toString()==QLatin1String("1");
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral(
        "glass-settings-team1/"
        "privacy-cap-allow-apps-to-request-app-bluetooth"),
        true).toBool();
}
void SystemController::refreshBluetoothDevices(){
    if(m_btListBusy) return;
    if(!bluetoothMasterOn()){
        // Security batch970: no device names/addresses while
        // the Bluetooth master is OFF; drop any stale list.
        if(!m_btDevices.isEmpty()){
            m_btDevices.clear();
            emit panelDataChanged(); emit changed();
        }
        panelSliceLanded(QStringLiteral("devices"),false);
        return;
    }
    if(GlassTrusted::trustedExe(
            QStringLiteral("bluetoothctl")).isEmpty()){
        panelSliceLanded(QStringLiteral("devices"),false);
        return;
    }
    m_btListBusy=true;
    startAsync(this,QStringLiteral("bluetoothctl"),
        {QStringLiteral("devices")},
        [this](bool ok,const QString& out){
            if(!ok){
                m_btListBusy=false;
                panelSliceLanded(QStringLiteral("devices"),false);
                emit panelDataChanged(); emit changed();
                return;
            }
            QVariantList rows=GlassPanel::parseBluetoothDevices(out);
            startAsync(this,QStringLiteral("bluetoothctl"),
                {QStringLiteral("devices"),QStringLiteral("Connected")},
                [this,rows](bool ok2,const QString& out2) mutable{
                    m_btListBusy=false;
                    QSet<QString> connected;
                    if(ok2)
                        for(const QVariant& v:
                                GlassPanel::parseBluetoothDevices(out2))
                            connected.insert(v.toMap().value(
                                QStringLiteral("address")).toString());
                    for(QVariant& v:rows){
                        QVariantMap row=v.toMap();
                        const bool conn=connected.contains(
                            row.value(QStringLiteral("address"))
                                .toString());
                        row[QStringLiteral("connected")]=conn;
                        // `devices` lists known (paired/cached)
                        // devices; paired detail needs a per-
                        // device info probe -- not spawned per
                        // row. Connected implies paired.
                        row[QStringLiteral("paired")]=conn;
                        v=row;
                    }
                    m_btDevices=rows;
                    panelSliceLanded(QStringLiteral("devices"),true);
                    emit panelDataChanged(); emit changed();
                });
        });
}
bool SystemController::scanWifi(){
    static qint64 lastScan=0;
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(m_wifiScanning || now-lastScan<GlassPanel::kScanCoalesceMs)
        return false;
    if(GlassTrusted::trustedExe(QStringLiteral("nmcli")).isEmpty())
        return false;
    lastScan=now; m_wifiScanning=true;
    emit panelDataChanged(); emit changed();
    startAsync(this,QStringLiteral("nmcli"),
        {QStringLiteral("device"),QStringLiteral("wifi"),
         QStringLiteral("rescan")},
        [this](bool ok,const QString&){
            m_wifiScanning=false;
            if(!ok) emit setterFailed(QStringLiteral("network"));
            m_sliceTryAt.remove(QStringLiteral("network"));
            refreshWifiNetworks();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
bool SystemController::scanBluetooth(){
    // Security batch970: refused before the coalesce stamp so
    // re-enabling the master is not blocked by a denied scan.
    if(!bluetoothMasterOn()) return false;
    static qint64 lastScan=0;
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(m_btScanning || now-lastScan<GlassPanel::kScanCoalesceMs)
        return false;
    if(GlassTrusted::trustedExe(
            QStringLiteral("bluetoothctl")).isEmpty())
        return false;
    lastScan=now; m_btScanning=true;
    emit panelDataChanged(); emit changed();
    // Bounded discovery: bluetoothctl exits after --timeout.
    // startProbe kills at 3 s, so use 2 s of discovery --
    // enough to surface nearby known devices; the list
    // refresh after it is the visible result.
    startAsync(this,QStringLiteral("bluetoothctl"),
        {QStringLiteral("--timeout"),QStringLiteral("2"),
         QStringLiteral("scan"),QStringLiteral("on")},
        [this](bool ok,const QString&){
            m_btScanning=false;
            if(!ok) emit setterFailed(QStringLiteral("devices"));
            m_sliceTryAt.remove(QStringLiteral("devices"));
            refreshBluetoothDevices();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
bool SystemController::connectWifi(const QString& ssid){
    if(ssid.isEmpty() || ssid.size()>64) return false;
    if(GlassTrusted::trustedExe(QStringLiteral("nmcli")).isEmpty())
        return false;
    // Secured + unknown = password needed; never on argv.
    for(const QVariant& v:m_wifiNetworks){
        const QVariantMap row=v.toMap();
        if(row.value(QStringLiteral("ssid")).toString()==ssid
                && row.value(QStringLiteral("secured")).toBool()
                && !row.value(QStringLiteral("known")).toBool()
                && !m_knownSsids.contains(ssid))
            return false;
    }
    const QVariantList before=m_wifiNetworks;
    const int gen=nextSetterGen(QStringLiteral("network"));
    for(QVariant& v:m_wifiNetworks){
        QVariantMap row=v.toMap();
        row[QStringLiteral("active")]
            =row.value(QStringLiteral("ssid")).toString()==ssid;
        v=row;
    }
    emit panelDataChanged(); emit changed();
    startAsync(this,QStringLiteral("nmcli"),
        {QStringLiteral("device"),QStringLiteral("wifi"),
         QStringLiteral("connect"),ssid},
        [this,before,gen](bool ok,const QString&){
            if(!ok && setterGenCurrent(
                    QStringLiteral("network"),gen)){
                m_wifiNetworks=before; // revert optimistic
                emit setterFailed(QStringLiteral("network"));
            }
            m_sliceTryAt.remove(QStringLiteral("network"));
            refreshWifiNetworks();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
bool SystemController::disconnectWifi(){
    const QString ssid=wifiSsid();
    if(ssid.isEmpty()) return false;
    if(GlassTrusted::trustedExe(QStringLiteral("nmcli")).isEmpty())
        return false;
    const QVariantList before=m_wifiNetworks;
    const int gen=nextSetterGen(QStringLiteral("network"));
    for(QVariant& v:m_wifiNetworks){
        QVariantMap row=v.toMap();
        row[QStringLiteral("active")]=false;
        v=row;
    }
    emit panelDataChanged(); emit changed();
    startAsync(this,QStringLiteral("nmcli"),
        {QStringLiteral("connection"),QStringLiteral("down"),
         QStringLiteral("id"),ssid},
        [this,before,gen](bool ok,const QString&){
            if(!ok && setterGenCurrent(
                    QStringLiteral("network"),gen)){
                m_wifiNetworks=before;
                emit setterFailed(QStringLiteral("network"));
            }
            m_sliceTryAt.remove(QStringLiteral("network"));
            refreshWifiNetworks();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
static bool validBtAddress(const QString& a){
    static const QRegularExpression re(
        QStringLiteral("^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$"));
    return re.match(a).hasMatch();
}
bool SystemController::connectBluetooth(const QString& address){
    if(!bluetoothMasterOn()) return false; // batch970
    if(!validBtAddress(address)) return false;
    if(GlassTrusted::trustedExe(
            QStringLiteral("bluetoothctl")).isEmpty())
        return false;
    const QVariantList before=m_btDevices;
    const int gen=nextSetterGen(QStringLiteral("devices"));
    for(QVariant& v:m_btDevices){
        QVariantMap row=v.toMap();
        if(row.value(QStringLiteral("address")).toString()==address)
            row[QStringLiteral("connected")]=true;
        v=row;
    }
    emit panelDataChanged(); emit changed();
    startAsync(this,QStringLiteral("bluetoothctl"),
        {QStringLiteral("connect"),address},
        [this,before,gen](bool ok,const QString&){
            if(!ok && setterGenCurrent(
                    QStringLiteral("devices"),gen)){
                m_btDevices=before;
                emit setterFailed(QStringLiteral("devices"));
            }
            m_sliceTryAt.remove(QStringLiteral("devices"));
            refreshBluetoothDevices();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
bool SystemController::disconnectBluetooth(const QString& address){
    if(!validBtAddress(address)) return false;
    if(GlassTrusted::trustedExe(
            QStringLiteral("bluetoothctl")).isEmpty())
        return false;
    const QVariantList before=m_btDevices;
    const int gen=nextSetterGen(QStringLiteral("devices"));
    for(QVariant& v:m_btDevices){
        QVariantMap row=v.toMap();
        if(row.value(QStringLiteral("address")).toString()==address)
            row[QStringLiteral("connected")]=false;
        v=row;
    }
    emit panelDataChanged(); emit changed();
    startAsync(this,QStringLiteral("bluetoothctl"),
        {QStringLiteral("disconnect"),address},
        [this,before,gen](bool ok,const QString&){
            if(!ok && setterGenCurrent(
                    QStringLiteral("devices"),gen)){
                m_btDevices=before;
                emit setterFailed(QStringLiteral("devices"));
            }
            m_sliceTryAt.remove(QStringLiteral("devices"));
            refreshBluetoothDevices();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
QVariantList SystemController::calendarToday() const{
    const QString today=QDate::currentDate()
        .toString(QStringLiteral("yyyy-MM-dd"));
    (void)calendarEvents(today,1); // stamp-cached cache fill
    QVariantList out;
    for(const CachedEvent& row:m_calendarCache)
        if(row.date==today) out.append(row.map);
    return out;
}
QVariantMap SystemController::widgetsData() const{
    return QVariantMap{
        {QStringLiteral("weather"),weatherWidget()},
        {QStringLiteral("battery"),m_batt},
        {QStringLiteral("batteryCharging"),m_battCharging},
        {QStringLiteral("wifiSsid"),wifiSsid()},
        {QStringLiteral("wifiOn"),m_wifi},
        {QStringLiteral("volume"),m_vol},
        {QStringLiteral("brightness"),m_bright},
        {QStringLiteral("calendarToday"),calendarToday()}};
}
// CC setters run ASYNC (bug hunt Dec 22): each used to be a
// synchronous run() -- up to 3 s of waitForFinished on the
// GUI thread per click/slider commit, freezing the panel
// (and, with the supervisor heartbeat starved, looking like
// a black-screen shell restart) whenever nmcli/
// bluetoothctl/wpctl/brightnessctl stalled in the VM.
// Return value now means "accepted" (trusted tool exists,
// command spawned); state updates optimistically, the
// targeted re-probe confirms it, and a real failure emits
// setterFailed(kind) so QML can surface it + revert.
bool SystemController::setWifi(bool on){
    if(GlassTrusted::trustedExe(QStringLiteral("nmcli")).isEmpty())
        return false;
    const bool prev=m_wifi;
    const int gen=nextSetterGen(QStringLiteral("wifi"));
    m_wifi=on; m_wifiAvail=true; emit changed();
    startAsync(this, QStringLiteral("nmcli"),
        {QStringLiteral("radio"),QStringLiteral("wifi"),
         on?QStringLiteral("on"):QStringLiteral("off")},
        [this,prev,gen](bool ok, const QString&){
            if(!ok && setterGenCurrent(QStringLiteral("wifi"),gen)){
                m_wifi=prev; // revert optimistic
                emit setterFailed(QStringLiteral("wifi"));
                emit panelDataChanged(); emit changed();
            }
            refreshWifi();
        });
    return true;
}
bool SystemController::setBluetooth(bool on){
    // Security batch970: powering the radio ON is new
    // Bluetooth use; powering OFF always stays allowed.
    if(on && !bluetoothMasterOn()) return false;
    if(GlassTrusted::trustedExe(
            QStringLiteral("bluetoothctl")).isEmpty())
        return false;
    const bool prev=m_bt;
    const int gen=nextSetterGen(QStringLiteral("bluetooth"));
    m_bt=on; m_btAvail=true; emit changed();
    startAsync(this, QStringLiteral("bluetoothctl"),
        {QStringLiteral("power"),
         on?QStringLiteral("on"):QStringLiteral("off")},
        [this,prev,gen](bool ok, const QString&){
            if(!ok && setterGenCurrent(
                    QStringLiteral("bluetooth"),gen)){
                m_bt=prev;
                emit setterFailed(QStringLiteral("bluetooth"));
                emit panelDataChanged(); emit changed();
            }
            refreshBluetooth();
        });
    return true;
}
bool SystemController::setVolume(int pct){
    pct=qBound(0,pct,100);
    if(GlassTrusted::trustedExe(QStringLiteral("wpctl")).isEmpty())
        return false;
    const int prev=m_vol;
    const int gen=nextSetterGen(QStringLiteral("volume"));
    m_vol=pct; emit changed();
    startAsync(this, QStringLiteral("wpctl"),
        {QStringLiteral("set-volume"),
         QStringLiteral("@DEFAULT_AUDIO_SINK@"),
         QStringLiteral("%1%").arg(pct)},
        [this,prev,gen](bool ok, const QString&){
            if(!ok && setterGenCurrent(QStringLiteral("volume"),gen)){
                m_vol=prev;
                emit setterFailed(QStringLiteral("volume"));
                emit panelDataChanged(); emit changed();
            }
            refreshVolume();
        });
    return true;
}
bool SystemController::setMuted(bool muted){
    if(GlassTrusted::trustedExe(QStringLiteral("wpctl")).isEmpty())
        return false;
    const bool prev=m_muted;
    const int gen=nextSetterGen(QStringLiteral("volume"));
    m_muted=muted; emit changed();
    startAsync(this, QStringLiteral("wpctl"),
        {QStringLiteral("set-mute"),
         QStringLiteral("@DEFAULT_AUDIO_SINK@"),
         muted?QStringLiteral("1"):QStringLiteral("0")},
        [this,prev,gen](bool ok, const QString&){
            if(!ok && setterGenCurrent(QStringLiteral("volume"),gen)){
                m_muted=prev;
                emit setterFailed(QStringLiteral("volume"));
                emit panelDataChanged(); emit changed();
            }
            refreshVolume();
        });
    return true;
}
bool SystemController::setBrightness(int pct){
    pct=qBound(5,pct,100); // floor: never drive the panel fully black from here
    auto sysfsWrite=[this, pct]{
        // Direct sysfs write; succeeds only with write permission
        // (video group / udev rule). Failure is reported, never masked.
        const QString bl=backlightDir();
        if(bl.isEmpty()) return false;
        QFile max(bl+QStringLiteral("/max_brightness"));
        if(!max.open(QIODevice::ReadOnly)) return false;
        const int maxVal=QString::fromUtf8(max.readAll()).trimmed().toInt();
        QFile cur(bl+QStringLiteral("/brightness"));
        if(maxVal<=0||!cur.open(QIODevice::WriteOnly|QIODevice::Truncate))
            return false;
        const QByteArray raw=QByteArray::number(qMax(1,pct*maxVal/100));
        return cur.write(raw)==raw.size();
    };
    if(GlassTrusted::trustedExe(
            QStringLiteral("brightnessctl")).isEmpty()){
        const bool ok=sysfsWrite();
        refreshBrightness(); emit changed(); return ok;
    }
    const int prev=m_bright;
    const int gen=nextSetterGen(QStringLiteral("brightness"));
    m_bright=pct; emit changed();
    startAsync(this, QStringLiteral("brightnessctl"),
        {QStringLiteral("-q"),QStringLiteral("set"),
         QStringLiteral("%1%").arg(pct)},
        [this, sysfsWrite, prev, gen](bool ok, const QString&){
            if(!ok && !sysfsWrite()){
                if(setterGenCurrent(
                        QStringLiteral("brightness"),gen))
                    m_bright=prev;
                emit setterFailed(QStringLiteral("brightness"));
            }
            refreshBrightness();
            emit panelDataChanged(); emit changed();
        });
    return true;
}
QString SystemController::clipboardText() const{
    QClipboard* clip=QGuiApplication::clipboard();
    return clip ? clip->text() : QString();
}
bool SystemController::copyText(const QString& text){
    QClipboard* clip=QGuiApplication::clipboard();
    if(!clip) return false;
    clip->setText(text);
    return true;
}
// Async dispatch only (Dec 25 crash audit): both verbs are
// invoked from inside MouseArea click delivery (Wallpaper
// desktop click-away -> showDesktop, Dock icon click ->
// minimiseFocusedWindow). The synchronous QDBusInterface::call
// blocked the GUI thread in that stack while KWin minimised /
// refocused windows and FocusedApp churn queued behind it --
// the delegate-destruction-mid-handler family of the Dec 23
// crash audits. Return value now means "dispatched", not
// "KWin confirmed"; the showDesktop fallback to the direct
// KWin method still runs, from the watcher's finished slot.
bool SystemController::showDesktop(){
    QDBusInterface accel(QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QDBusConnection::sessionBus());
    if(!accel.isValid()){
        QDBusInterface kwin(QStringLiteral("org.kde.KWin"),
            QStringLiteral("/KWin"),QStringLiteral("org.kde.KWin"),
            QDBusConnection::sessionBus());
        if(!kwin.isValid()) return false;
        kwin.asyncCall(QStringLiteral("showDesktop"),true);
        return true;
    }
    auto* watcher=new QDBusPendingCallWatcher(
        accel.asyncCall(QStringLiteral("invokeShortcut"),
                        QStringLiteral("Show Desktop")),this);
    connect(watcher,&QDBusPendingCallWatcher::finished,this,
            [watcher]{
        watcher->deleteLater();
        if(!watcher->isError()) return;
        QDBusInterface kwin(QStringLiteral("org.kde.KWin"),
            QStringLiteral("/KWin"),QStringLiteral("org.kde.KWin"),
            QDBusConnection::sessionBus());
        if(kwin.isValid())
            kwin.asyncCall(QStringLiteral("showDesktop"),true);
    });
    return true;
}
bool SystemController::minimiseFocusedWindow(){
    QDBusInterface accel(QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QDBusConnection::sessionBus());
    if(!accel.isValid()) return false;
    accel.asyncCall(QStringLiteral("invokeShortcut"),
                    QStringLiteral("Window Minimize"));
    return true;
}
void SystemController::noteDesktopVisit(int desktop){
    if(desktop<=0) return;
    m_desktopMru.removeAll(desktop);
    m_desktopMru.prepend(desktop);
    while(m_desktopMru.size()>16) m_desktopMru.removeLast();
}
QVariantList SystemController::desktopMru() const {
    QVariantList out;
    for(int d:m_desktopMru) out.append(d);
    return out;
}
static int kwinCurrentDesktop(){
    QDBusInterface kwin(QStringLiteral("org.kde.KWin"),
        QStringLiteral("/KWin"),QStringLiteral("org.kde.KWin"),
        QDBusConnection::sessionBus());
    if(!kwin.isValid()) return -1;
    const QDBusMessage reply=kwin.call(
        QStringLiteral("currentDesktop"));
    if(reply.type()==QDBusMessage::ErrorMessage
            || reply.arguments().isEmpty()) return -1;
    return reply.arguments().first().toInt();
}
void SystemController::pollDesktop(){
    if(m_desktopPollBusy
            || !sharedPrefOn("desktop-dock-automatically-rearrange-"
                             "spaces-based-on-most-recent-use",true))
        return;
    // Async D-Bus: the old synchronous call blocked the UI
    // thread every 2 s for as long as KWin took to answer.
    // switchDesktop() still reads synchronously at action time,
    // where the answer decides the target Space.
    // Bare message, not QDBusInterface: constructing the
    // interface introspects KWin synchronously on the UI
    // thread every 2 s, defeating the async call (mpris and
    // focusedapp already use bare messages for this reason).
    // An absent KWin answers with an error reply, handled in
    // the watcher below exactly as before.
    m_desktopPollBusy=true;
    auto* watcher=new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(
            QDBusMessage::createMethodCall(
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("/KWin"),
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("currentDesktop"))),this);
    connect(watcher,&QDBusPendingCallWatcher::finished,this,
            [this,watcher]{
        m_desktopPollBusy=false;
        const QDBusMessage reply=watcher->reply();
        watcher->deleteLater();
        if(reply.type()==QDBusMessage::ErrorMessage
                || reply.arguments().isEmpty()) return;
        const int cur=reply.arguments().first().toInt();
        if(cur>0) noteDesktopVisit(cur);
    });
}
bool SystemController::switchDesktop(int dir){
    // Rearrange Spaces by most recent use: go to the most
    // recently used other Space instead of the numeric
    // neighbour. Any D-Bus miss falls through to the plain
    // next/previous shortcut below.
    if(sharedPrefOn("desktop-dock-automatically-rearrange-"
                    "spaces-based-on-most-recent-use",true)){
        const int cur=kwinCurrentDesktop();
        if(cur>0){
            noteDesktopVisit(cur);
            int target=-1;
            for(int d:m_desktopMru) if(d!=cur){ target=d; break; }
            if(target>0){
                QDBusInterface kwin(QStringLiteral("org.kde.KWin"),
                    QStringLiteral("/KWin"),
                    QStringLiteral("org.kde.KWin"),
                    QDBusConnection::sessionBus());
                if(kwin.isValid()){
                    const QDBusMessage reply=kwin.call(
                        QStringLiteral("setCurrentDesktop"),target);
                    if(reply.type()!=QDBusMessage::ErrorMessage){
                        noteDesktopVisit(target);
                        return true;
                    }
                }
            }
        }
    }
    if(dir==0) return false;
    QDBusInterface accel(QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QDBusConnection::sessionBus());
    if(!accel.isValid()) return false;
    const QDBusMessage reply=accel.call(
        QStringLiteral("invokeShortcut"),
        dir>0 ? QStringLiteral("Switch to Next Desktop")
              : QStringLiteral("Switch to Previous Desktop"));
    return reply.type()!=QDBusMessage::ErrorMessage;
}
// IIO ambient-light sensor: in_illuminance_input (lux) on some
// drivers, in_intensity_both_raw on others. -1 = no sensor.
// GLASS_SHELL_IIO_ROOT is the harness fixture hook.
static double ambientLux(){
    // Called twice per 20 s tick (auto-brightness + True Tone),
    // each call listing every IIO device and probing two files
    // per device. Cache the sensor path once found, and the
    // reading for 5 s so both consumers share one sysfs read.
    // No sensor: rediscover at most every 30 calls (10 min at
    // the tick cadence) instead of scanning forever. The
    // fixture root is part of the cache key, so the harness
    // pointing GLASS_SHELL_IIO_ROOT elsewhere still works.
    static QString sensorPath, sensorRoot;
    static double cachedLux=-1;
    static qint64 cachedAtMs=0, lastScanMs=0;
    const QString root=GlassTrusted::fixtureRoot(
        "GLASS_SHELL_IIO_ROOT",
        QStringLiteral("/sys/bus/iio/devices"));
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(root!=sensorRoot){
        sensorRoot=root; sensorPath.clear();
        cachedLux=-1; cachedAtMs=0; lastScanMs=0;
    }
    if(cachedAtMs>0 && now-cachedAtMs<5000) return cachedLux;
    auto readSensor=[&](const QString& path)->double{
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly)) return -1;
        bool ok=false;
        const double v=QString::fromUtf8(f.readAll())
            .trimmed().toDouble(&ok);
        return ok ? v : -1;
    };
    if(!sensorPath.isEmpty()){
        const double v=readSensor(sensorPath);
        if(v>=0){ cachedLux=v; cachedAtMs=now; return v; }
        sensorPath.clear(); // unplugged/driver gone: rescan below
    }
    if(now-lastScanMs<600000 && lastScanMs>0){
        cachedLux=-1; cachedAtMs=now; return -1;
    }
    lastScanMs=now;
    for(const QString& dev:QDir(root).entryList(
            {QStringLiteral("iio:device*")},
            QDir::Dirs|QDir::NoDotAndDotDot,QDir::NoSort)){
        for(const char* name:{"in_illuminance_input",
                               "in_intensity_both_raw"}){
            const QString path=root+QLatin1Char('/')+dev
                +QLatin1Char('/')+QLatin1String(name);
            const double v=readSensor(path);
            if(v>=0){
                sensorPath=path;
                cachedLux=v; cachedAtMs=now;
                return v;
            }
        }
    }
    cachedLux=-1; cachedAtMs=now;
    return -1;
}
bool SystemController::applyAutoBrightness(){
    if(!sharedPrefOn("displays-automatically-adjust-brightness",true)){
        m_lastAutoBright=-1;
        return false;
    }
    const double lux=ambientLux();
    if(lux<0) return false; // no sensor: nothing honest to apply
    // Log curve: dark room ~20%, office ~70%, daylight 100%.
    const int pct=qBound(20,
        int(20+25*std::log10(lux+1.0)),100);
    refreshBrightness();
    if(m_bright<0) return false; // no backlight to drive
    // Hysteresis + manual override respect: if the user moved
    // brightness away from our last setting, leave it alone
    // until the sensor target moves well past it.
    if(qAbs(pct-m_bright)<8) return false;
    if(m_lastAutoBright>=0
       && qAbs(m_bright-m_lastAutoBright)>10
       && qAbs(pct-m_bright)<20)
        return false;
    if(!setBrightness(pct)) return false;
    m_lastAutoBright=pct;
    return true;
}
bool SystemController::applyTrueTone(){
    const QString kwin=a11yConfigRoot()+QStringLiteral("/kwinrc");
    if(!sharedPrefOn("displays-true-tone",true)){
        if(m_lastTrueToneTemp<0) return false;
        // Restore the NightColor state from before True Tone
        // first applied (Night Shift schedule included).
        iniSet(kwin,QStringLiteral("NightColor"),
               QStringLiteral("Active"),
               m_trueTonePriorActive.isEmpty()
                   ? QStringLiteral("false") : m_trueTonePriorActive);
        if(!m_trueTonePriorMode.isEmpty())
            iniSet(kwin,QStringLiteral("NightColor"),
                   QStringLiteral("Mode"),m_trueTonePriorMode);
        if(!m_trueTonePriorTemp.isEmpty())
            iniSet(kwin,QStringLiteral("NightColor"),
                   QStringLiteral("NightTemperature"),
                   m_trueTonePriorTemp);
        m_lastTrueToneTemp=-1;
        kwinReconfigure();
        return true;
    }
    const double lux=ambientLux();
    if(lux<0) return false; // no sensor: nothing honest to apply
    // Warm in a dim room, neutral in daylight.
    const int temp=qBound(3800,
        int(3800+900*std::log10(lux+1.0)),6500);
    if(m_lastTrueToneTemp>=0 && qAbs(temp-m_lastTrueToneTemp)<150)
        return false; // hysteresis: no visible stepping
    if(m_lastTrueToneTemp<0){
        m_trueTonePriorActive=iniGet(kwin,QStringLiteral("NightColor"),
                                     QStringLiteral("Active"));
        m_trueTonePriorMode=iniGet(kwin,QStringLiteral("NightColor"),
                                   QStringLiteral("Mode"));
        m_trueTonePriorTemp=iniGet(kwin,QStringLiteral("NightColor"),
                                   QStringLiteral("NightTemperature"));
    }
    if(!iniSet(kwin,QStringLiteral("NightColor"),
               QStringLiteral("Active"),QStringLiteral("true"))
       || !iniSet(kwin,QStringLiteral("NightColor"),
                  QStringLiteral("Mode"),QStringLiteral("Constant"))
       || !iniSet(kwin,QStringLiteral("NightColor"),
                  QStringLiteral("NightTemperature"),
                  QString::number(temp)))
        return false;
    kwinReconfigure();
    if(iniGet(kwin,QStringLiteral("NightColor"),
              QStringLiteral("NightTemperature")).toInt()!=temp)
        return false; // re-read disagrees: never claim applied
    m_lastTrueToneTemp=temp;
    return true;
}
// Security batch965: Settings Privacy > Clipboard master.
// Clipboard has no portal table in kPrivacyCaps, so Settings
// enforces the master switch against nothing -- saved choice
// only -- and this archiver never read it: with the master OFF
// every plain copy was still archived into the persistent
// Search history on disk and handed back out by
// clipboardHistory(). Mirror Settings privacyMasterOn()
// exactly: shared store first, legacy glass-settings copy
// second, default on.
static bool clipboardMasterOn(){
    const QVariant v=sharedPrefRaw(QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-clipboard"));
    if(v.isValid() && !v.toString().isEmpty())
        return v.toBool()
            || v.toString()==QLatin1String("true")
            || v.toString()==QLatin1String("1");
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    return s.value(QStringLiteral(
        "glass-settings-team1/"
        "privacy-cap-allow-apps-to-request-app-clipboard"),
        true).toBool();
}
static bool clipboardHistoryEnabled(){
    auto pref=[](const char* key){
        const QVariant v=sharedPrefRaw(
            QStringLiteral("customize/")+QLatin1String(key));
        return !v.isValid() || v.toBool(); }; // rows default on
    return clipboardMasterOn()
        && pref("search-clipboard-history-in-search")
        && pref("search-clipboard-history");
}
void SystemController::noteClipboard(){
    QClipboard* clip=QGuiApplication::clipboard();
    if(!clip) return;
    // Security batch616: a concealed copy (password-manager
    // hint / concealed / transient type, clipboardconceal.h)
    // is never archived into the persistent Search history --
    // and it purges the same string if an earlier plain copy
    // archived it, since the marker is the source saying this
    // string is a secret. Runs even when history is off, so a
    // stale entry cannot survive behind the toggle.
    const QMimeData* md=clip->mimeData();
    if(md && glassClipboardConcealed(md->formats())){
        QString secret=clip->text().trimmed();
        if(secret.size()>500) secret=secret.left(500);
        if(secret.isEmpty()) return;
        QStringList hist=clipboardHistory();
        if(hist.removeAll(secret)==0) return;
        QJsonArray arr;
        for(const QString& h:hist) arr.append(h);
        const QString raw=QString::fromUtf8(
            QJsonDocument(arr).toJson(QJsonDocument::Compact));
        QSettings settings;
        settings.setValue(QStringLiteral("search/clipboardHistory"),raw);
        settings.sync();
        m_clipboardHistoryRaw=raw;
        m_clipboardHistoryCache=hist;
        m_clipboardHistoryCached=true;
        return;
    }
    if(!clipboardHistoryEnabled()) return;
    QString text=clip->text().trimmed();
    if(text.isEmpty()) return;
    // Verification codes AutoFill copied (or the user copied)
    // must not outlive delete-after-use inside Search history:
    // a bare 4-8 digit string is never archived while the
    // AutoFill row is on and the policy is not Keep.
    static const QRegularExpression codeOnly(
        QStringLiteral("^[0-9]{4,8}$"));
    if(codeOnly.match(text).hasMatch()
            && sharedPrefOn("passwords-keys-autofill-"
                            "verification-codes",true)
            && sharedPrefRaw(QStringLiteral(
                   "customize/autofill-codes")).toString()
                   != QLatin1String("Keep"))
        return;
    if(text.size()>500) text=text.left(500);
    QStringList hist=clipboardHistory();
    hist.removeAll(text);
    hist.prepend(text);
    while(hist.size()>20) hist.removeLast();
    QJsonArray arr;
    for(const QString& h:hist) arr.append(h);
    const QString raw=QString::fromUtf8(
        QJsonDocument(arr).toJson(QJsonDocument::Compact));
    QSettings settings;
    settings.setValue(QStringLiteral("search/clipboardHistory"),raw);
    settings.sync();
    m_clipboardHistoryRaw=raw;
    m_clipboardHistoryCache=hist;
    m_clipboardHistoryCached=true;
}
QStringList SystemController::clipboardHistory() const {
    // Security batch965: while the Privacy > Clipboard master
    // is OFF the archive is not handed out either (Search
    // renders whatever this returns). The cache/disk copy is
    // left untouched, so flipping the master back on restores
    // the earlier archive, as Settings promises for the saved
    // per-app choices.
    if(!clipboardMasterOn()) return {};
    // Search calls this per keystroke. The shell is the only
    // writer (noteClipboard/clearClipboardHistory both refresh
    // the cache), so once populated the cache is authoritative
    // -- constructing QSettings here re-parsed the whole shell
    // store per keystroke just to compare against it.
    if(m_clipboardHistoryCached) return m_clipboardHistoryCache;
    const QString raw=QSettings().value(
        QStringLiteral("search/clipboardHistory")).toString();
    QStringList out;
    for(const QJsonValue& v:QJsonDocument::fromJson(raw.toUtf8()).array())
        if(v.isString() && !v.toString().isEmpty()) out.append(v.toString());
    m_clipboardHistoryRaw=raw;
    m_clipboardHistoryCache=out;
    m_clipboardHistoryCached=true;
    return out;
}
void SystemController::clearClipboardHistory(){
    QSettings settings;
    settings.remove(QStringLiteral("search/clipboardHistory"));
    settings.sync();
    m_clipboardHistoryRaw.clear();
    m_clipboardHistoryCache.clear();
    m_clipboardHistoryCached=true;
}
QJsonDocument SystemController::cachedJson(const QString& path) const {
    const QString stamp=fileStamp(path);
    const auto it=m_jsonCache.constFind(path);
    if(it!=m_jsonCache.constEnd() && it->stamp==stamp)
        return it->doc;
    QJsonDocument doc;
    QFile f(path);
    if(f.open(QIODevice::ReadOnly))
        doc=QJsonDocument::fromJson(f.readAll());
    m_jsonCache.insert(path,{stamp,doc});
    return doc;
}
QVariantList SystemController::glassAppList(const QString& app,
                                            const QString& file) const {
    // Read-only JSON list from a Glass app's data folder
    // (<GenericData>/GlassOS/<app>/<file>), [] when
    // absent/corrupt; parsed once per on-disk stamp.
    if (m_glassDataBase.isEmpty())
        m_glassDataBase = QStandardPaths::writableLocation(
                              QStandardPaths::GenericDataLocation)
            + QStringLiteral("/GlassOS/");
    const QString path = m_glassDataBase + app + QLatin1Char('/')
        + file;
    const QString stamp=fileStamp(path);
    const auto it=m_listCache.constFind(path);
    if(it!=m_listCache.constEnd() && it->stamp==stamp)
        return it->list;
    const QJsonDocument doc = cachedJson(path);
    QVariantList list = doc.isArray()
        ? doc.array().toVariantList() : QVariantList();
    m_listCache.insert(path,{stamp,list});
    return list;
}
QVariantList SystemController::calendarEvents(const QString& term,
                                              int limit) const {
    QVariantList out;
    const QString needle = term.trimmed().toLower();
    if (needle.size() < 2 || limit <= 0) return out;
    // Batch1050: Calendars master OFF means no event rows in
    // Search/widgets either, cache or no cache.
    if (!privacyMasterOn("calendars")) return out;
    // glass-calendar: org GlassOS, app glass-calendar, AppDataLocation
    // = <GenericData>/GlassOS/glass-calendar/events.json.
    if (m_glassDataBase.isEmpty())
        m_glassDataBase = QStandardPaths::writableLocation(
                              QStandardPaths::GenericDataLocation)
            + QStringLiteral("/GlassOS/");
    const QString path = m_glassDataBase
        + QStringLiteral("glass-calendar/events.json");
    // Rows + lowercase haystacks are cached per file stamp and
    // pre-sorted: a keystroke now substring-scans strings
    // instead of deep-converting every event to a QVariantMap
    // and rebuilding its haystack. Filtering the pre-sorted
    // rows yields the same order the old match-then-sort did.
    const QString stamp = fileStamp(path);
    if (stamp != m_calendarStamp) {
        m_calendarStamp = stamp;
        m_calendarCache.clear();
        const QJsonDocument doc = cachedJson(path);
        if (doc.isArray()) {
            for (const QJsonValue& v : doc.array()) {
                if (!v.isObject()) continue;
                const QVariantMap m = v.toObject().toVariantMap();
                const QString title =
                    m.value(QStringLiteral("title")).toString();
                if (title.isEmpty()) continue;
                CachedEvent row;
                row.hay = (title + QLatin1Char(' ')
                    + m.value(QStringLiteral("location")).toString()
                    + QLatin1Char(' ')
                    + m.value(QStringLiteral("notes")).toString())
                    .toLower();
                row.date = m.value(QStringLiteral("date")).toString();
                row.time = m.value(QStringLiteral("time")).toString();
                row.map = {{QStringLiteral("title"), title},
                           {QStringLiteral("date"), row.date},
                           {QStringLiteral("time"), row.time},
                           {QStringLiteral("location"),
                            m.value(QStringLiteral("location"))
                                .toString()}};
                m_calendarCache.append(row);
            }
            std::sort(m_calendarCache.begin(), m_calendarCache.end(),
                      [](const CachedEvent& a, const CachedEvent& b) {
                          return a.date != b.date ? a.date < b.date
                                                  : a.time < b.time;
                      });
        }
    }
    for (const CachedEvent& row : m_calendarCache) {
        if (!row.hay.contains(needle)) continue;
        out.append(row.map);
        if (out.size() >= limit) break;
    }
    return out;
}
QVariantMap SystemController::weatherWidget() const {
    const QString path = QStandardPaths::writableLocation(
                             QStandardPaths::GenericDataLocation)
        + QStringLiteral("/GlassOS/glass-weather/places.json");
    const QString stamp=path+QLatin1Char('|')+fileStamp(path);
    if(stamp==m_weatherStamp) return m_weatherCache;
    m_weatherStamp=stamp;
    m_weatherCache=weatherWidgetUncached();
    return m_weatherCache;
}
QVariantMap SystemController::weatherWidgetUncached() const {
    QVariantMap out{{QStringLiteral("available"), false},
                    {QStringLiteral("hasPlace"), false}};
    // glass-weather: org GlassOS, app glass-weather, AppDataLocation
    // = <GenericData>/GlassOS/glass-weather/places.json.
    const QString path = QStandardPaths::writableLocation(
                             QStandardPaths::GenericDataLocation)
        + QStringLiteral("/GlassOS/glass-weather/places.json");
    const QJsonDocument doc = cachedJson(path);
    if (doc.isNull()) return out;
    QJsonArray places;
    bool fahrenheit = false;
    int selected = 0;
    if (doc.isArray()) {
        places = doc.array(); // v1 format: bare array
    } else if (doc.isObject()) {
        const QJsonObject root = doc.object();
        places = root.value(QStringLiteral("places")).toArray();
        fahrenheit = root.value(QStringLiteral("fahrenheit")).toBool();
        selected = root.value(QStringLiteral("selected")).toInt();
    } else {
        return out;
    }
    if (places.isEmpty()) return out;
    out[QStringLiteral("hasPlace")] = true;
    if (selected < 0 || selected >= places.size()) selected = 0;
    const QVariantMap place =
        places.at(selected).toObject().toVariantMap();
    const QString nickname =
        place.value(QStringLiteral("nickname")).toString().trimmed();
    out[QStringLiteral("name")] = nickname.isEmpty()
        ? place.value(QStringLiteral("name")).toString() : nickname;
    out[QStringLiteral("fahrenheit")] = fahrenheit;
    if (!place.value(QStringLiteral("hasData")).toBool()) return out;
    out[QStringLiteral("available")] = true;
    out[QStringLiteral("condition")] =
        place.value(QStringLiteral("condition")).toString();
    out[QStringLiteral("temp")] =
        place.value(QStringLiteral("temp")).toDouble();
    out[QStringLiteral("hi")] =
        place.value(QStringLiteral("hi")).toDouble();
    out[QStringLiteral("lo")] =
        place.value(QStringLiteral("lo")).toDouble();
    out[QStringLiteral("updated")] =
        place.value(QStringLiteral("updated")).toString();
    // A saved snapshot is last-known until Weather refreshes it;
    // the widget labels it with the updated stamp, never as live.
    out[QStringLiteral("stale")] = true;
    return out;
}
namespace {
bool termIn(const QVariantMap& m, const QStringList& keys,
            const QString& needle) {
    for (const QString& k : keys)
        if (m.value(k).toString().contains(needle,
                                           Qt::CaseInsensitive))
            return true;
    return false;
}
} // namespace
QVariantList SystemController::contactResults(const QString& term,
                                              int limit) const {
    QVariantList out;
    const QString needle = term.trimmed().toLower();
    if (needle.size() < 2 || limit <= 0) return out;
    // Batch1050: Contacts master OFF means no address-book rows
    // in Search or contact AutoFill either.
    if (!privacyMasterOn("contacts")) return out;
    for (const QVariant& v : glassAppList(
             QStringLiteral("glass-contacts"),
             QStringLiteral("contacts.json"))) {
        if (out.size() >= limit) break;
        const QVariantMap m = v.toMap();
        const QString name = m.value(QStringLiteral("name")).toString();
        static const QStringList keys = {
            QStringLiteral("name"), QStringLiteral("email"),
            QStringLiteral("phone"), QStringLiteral("org")};
        if (name.isEmpty() || !termIn(m, keys, needle))
            continue;
        QString detail = m.value(QStringLiteral("org")).toString();
        if (detail.isEmpty())
            detail = m.value(QStringLiteral("email")).toString();
        if (detail.isEmpty())
            detail = m.value(QStringLiteral("phone")).toString();
        out.append(QVariantMap{{QStringLiteral("name"), name},
                               {QStringLiteral("detail"), detail},
                               // AutoFill contact information:
                               // shell fields complete the e-mail.
                               {QStringLiteral("email"),
                                m.value(QStringLiteral("email"))
                                    .toString()}});
    }
    return out;
}
QVariantList SystemController::dictionaryResults(const QString& term,
                                                 int limit) const {
    QVariantList out;
    const QString needle = term.trimmed().toLower();
    if (needle.size() < 2 || limit <= 0) return out;
    for (const QVariant& v : glassAppList(
             QStringLiteral("glass-dictionary"),
             QStringLiteral("dictionary.json"))) {
        if (out.size() >= limit) break;
        const QVariantMap m = v.toMap();
        const QString word = m.value(QStringLiteral("word")).toString();
        if (word.isEmpty()
                || !word.startsWith(needle, Qt::CaseInsensitive))
            continue;
        out.append(QVariantMap{
            {QStringLiteral("word"), word},
            {QStringLiteral("definition"),
             m.value(QStringLiteral("definition")).toString()}});
    }
    return out;
}
QVariantList SystemController::mailMessageResults(const QString& term,
                                                  int limit) const {
    QVariantList out;
    const QString needle = term.trimmed().toLower();
    if (needle.size() < 2 || limit <= 0) return out;
    for (const QVariant& v : glassAppList(
             QStringLiteral("glass-mail"),
             QStringLiteral("drafts.json"))) {
        if (out.size() >= limit) break;
        const QVariantMap m = v.toMap();
        static const QStringList keys = {
            QStringLiteral("subject"), QStringLiteral("to"),
            QStringLiteral("body")};
        if (!termIn(m, keys, needle))
            continue;
        const QString subject =
            m.value(QStringLiteral("subject")).toString();
        out.append(QVariantMap{
            {QStringLiteral("label"),
             subject.isEmpty() ? QStringLiteral("(no subject)")
                               : subject},
            {QStringLiteral("detail"),
             QStringLiteral("Mail draft")},
            {QStringLiteral("app"), QStringLiteral("glass-mail")}});
    }
    // Conversations: list, or {conversations:[...]} wrapper.
    QVariantList convs = glassAppList(
        QStringLiteral("glass-messages"),
        QStringLiteral("conversations.json"));
    if (convs.isEmpty()) {
        const QString path = QStandardPaths::writableLocation(
                                 QStandardPaths::GenericDataLocation)
            + QStringLiteral("/GlassOS/glass-messages/"
                             "conversations.json");
        const QJsonDocument doc = cachedJson(path);
        if (doc.isObject())
            convs = doc.object()
                        .value(QStringLiteral("conversations"))
                        .toArray().toVariantList();
    }
    for (const QVariant& v : convs) {
        if (out.size() >= limit) break;
        const QVariantMap m = v.toMap();
        const QString name = m.value(QStringLiteral("name")).toString();
        QString hit;
        for (const QVariant& mv :
             m.value(QStringLiteral("messages")).toList()) {
            const QString text = mv.toMap()
                .value(QStringLiteral("text")).toString();
            if (text.contains(needle, Qt::CaseInsensitive)) {
                hit = text; break; }
        }
        if (hit.isEmpty()
                && !name.contains(needle, Qt::CaseInsensitive))
            continue;
        out.append(QVariantMap{
            {QStringLiteral("label"),
             name.isEmpty() ? QStringLiteral("Conversation") : name},
            {QStringLiteral("detail"),
             hit.isEmpty() ? QStringLiteral("Messages")
                           : hit.left(80)},
            {QStringLiteral("app"),
             QStringLiteral("glass-messages")}});
    }
    return out;
}
bool SystemController::lockSession(){
    emit lockRequested();
    // Also tell logind (LockedHint + Lock signal for other
    // listeners); our own signal above already raised the lock
    // surface, so a missing loginctl is not a failed lock.
    run(QStringLiteral("loginctl"),{QStringLiteral("lock-session")});
    return true;
}
bool SystemController::passwordlessAccount() const {
    const QString user = userName();
    if (user.isEmpty()) return false;
    QString out;
    if (!run(QStringLiteral("passwd"),
             {QStringLiteral("-S"), user}, &out, 2000))
        return false;
    return GlassLock::passwdStatusPasswordless(out);
}
bool SystemController::logoutSession() {
    if (m_logoutStarted) return true;
    m_logoutStarted = true;
    // The menu locks first (batch25 P1-A), so a lock marker
    // exists during teardown and must stay until the session
    // is actually ending: clearing it up front would let a
    // shell crash mid-logout restart unlocked. It is cleared
    // below only once TerminateSession is accepted or the
    // fallback quit is issued -- a marker left behind in the
    // per-user runtime dir must not cover/black the next
    // login (its session id differs, but an empty-id session
    // honours stale markers fail-closed -- lockstate.h).
    QDBusConnection sys = QDBusConnection::systemBus();
    QString dbusId;
    if (sys.isConnected()) {
        // Resolve our own session object, then read its Id:
        // GetSessionByPID is authoritative even when
        // $XDG_SESSION_ID was scrubbed from the environment.
        QDBusMessage byPid = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.login1"),
            QStringLiteral("/org/freedesktop/login1"),
            QStringLiteral("org.freedesktop.login1.Manager"),
            QStringLiteral("GetSessionByPID"));
        byPid << quint32(QCoreApplication::applicationPid());
        QDBusMessage reply = sys.call(byPid, QDBus::Block, 2000);
        QString path;
        if (reply.type() == QDBusMessage::ReplyMessage
            && !reply.arguments().isEmpty())
            path = reply.arguments().first()
                       .value<QDBusObjectPath>().path();
        if (path.isEmpty())
            path = QStringLiteral(
                "/org/freedesktop/login1/session/auto");
        QDBusMessage get = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.login1"), path,
            QStringLiteral("org.freedesktop.DBus.Properties"),
            QStringLiteral("Get"));
        get << QStringLiteral("org.freedesktop.login1.Session")
            << QStringLiteral("Id");
        reply = sys.call(get, QDBus::Block, 2000);
        if (reply.type() == QDBusMessage::ReplyMessage
            && !reply.arguments().isEmpty())
            dbusId = reply.arguments().first()
                         .value<QDBusVariant>().variant()
                         .toString();
    }
    const QString id = GlassLock::pickLogoutSessionId(
        GlassLock::currentSession(), dbusId);
    if (sys.isConnected() && !id.isEmpty()) {
        QDBusMessage term = QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.login1"),
            QStringLiteral("/org/freedesktop/login1"),
            QStringLiteral("org.freedesktop.login1.Manager"),
            QStringLiteral("TerminateSession"));
        term << id;
        // logind kills the session scope (us included) as it
        // honours this; dying mid-call is success in effect.
        const QDBusMessage reply =
            sys.call(term, QDBus::Block, 5000);
        if (reply.type() == QDBusMessage::ReplyMessage) {
            GlassLock::clearMarker();
            setLockedHint(false);
            std::fprintf(stderr,
                "glass-shell: logout: logind "
                "TerminateSession(%s) accepted, greeter next\n",
                qPrintable(id));
            return true;
        }
        std::fprintf(stderr,
            "glass-shell: logout: TerminateSession(%s) "
            "failed: %s\n",
            qPrintable(id), qPrintable(reply.errorMessage()));
    } else {
        std::fprintf(stderr,
            "glass-shell: logout: no logind session id "
            "(env/dbus both empty or bus down)\n");
    }
    // Fallback, never a silent no-op (the original bug): a
    // clean shell exit ends glass-session-shell, KWin exits
    // with its session client, glass-session exits, and SDDM
    // shows the greeter. Relogin=false (profile + Settings
    // autologin drop-in) keeps autologin from bouncing
    // straight back to the desktop.
    std::fprintf(stderr,
        "glass-shell: logout: falling back to clean shell "
        "exit to end the session\n");
    // Tell the supervisor this clean exit is intentional:
    // without the marker it restarts the shell (crash/hang
    // recovery), with it the session ends to the greeter.
    // Mark FIRST and honour failure (security batch29): if
    // the marker cannot be written (no runtime dir, full or
    // pre-planted path), quitting anyway would restart the
    // shell with the lock marker already cleared -- logout
    // silently failing into an unlocked desktop. Stay locked
    // and say so instead; the user can unlock and retry.
    if (!GlassLock::markSessionEnd()) {
        std::fprintf(stderr,
            "glass-shell: logout: session-end marker "
            "unwritable; staying locked\n");
        m_logoutStarted = false;
        m_sessionAction.clear();
        m_sessionMessage = tr(
            "Couldn't log out — you're still signed in");
        emit changed();
        notifyShell(m_sessionMessage, QString());
        emit sessionActionFinished(
            QStringLiteral("logout"), false, m_sessionMessage);
        return false;
    }
    GlassLock::clearMarker();
    setLockedHint(false);
    QTimer::singleShot(0, this,
                       [] { QCoreApplication::quit(); });
    return true;
}
bool SystemController::sessionAction(const QString& action){
    // Fixed argv per action -- nothing from QML reaches the
    // command line beyond choosing one of these four.
    QString prog; QStringList args; QString doing; QString failed;
    if(action==QLatin1String("logout")){
        // logoutSession() is the checked path: logind
        // TerminateSession with the real session id, marker
        // cleared only once accepted, clean-exit fallback to
        // the greeter if logind refuses -- never the invalid
        // loginctl terminate-session self. Surface the line
        // on the lock the menu already raised; the session
        // ends either way, so there is no failure return to
        // hide. (No QProcess: sessionActionPending stays
        // false, sessionActionName carries "logout" for the
        // automatic-login caveat.)
        if(m_sessionProc || !m_sessionAction.isEmpty())
            return false;
        m_sessionAction=action;
        m_sessionMessage=tr("Logging out…");
        emit changed();
        return logoutSession();
    }else if(action==QLatin1String("restart")){
        prog=QStringLiteral("systemctl");
        args={QStringLiteral("reboot")};
        doing=tr("Restarting…");
        failed=tr("Couldn't restart — you're still signed in");
    }else if(action==QLatin1String("shutdown")){
        prog=QStringLiteral("systemctl");
        args={QStringLiteral("poweroff")};
        doing=tr("Shutting down…");
        failed=tr("Couldn't shut down — you're still signed in");
    }else if(action==QLatin1String("sleep")){
        prog=QStringLiteral("systemctl");
        args={QStringLiteral("suspend")};
        doing=tr("Sleeping…");
        failed=tr("Couldn't sleep — you're still signed in");
    }else return false;
    if(m_sessionProc || !m_sessionAction.isEmpty()){
        // One at a time: a second confirm while the first is
        // in flight must not queue a surprise power action
        // behind it. The pending message already says so.
        return false;
    }
    auto* proc=new QProcess(this);
    m_sessionProc=proc; m_sessionAction=action;
    m_sessionMessage=doing; emit changed();
    connect(proc,&QProcess::finished,this,
            [this,proc,action,failed](int code,
                                      QProcess::ExitStatus status){
        if(m_sessionProc!=proc) return;
        m_sessionProc=nullptr; m_sessionAction.clear();
        proc->deleteLater();
        const bool ok=status==QProcess::NormalExit && code==0;
        if(ok){
            // Logout/restart/shutdown success: the session is
            // ending, keep the doing-line up. Sleep success
            // means we just woke -- clear it, no stale line.
            if(action==QLatin1String("sleep"))
                m_sessionMessage.clear();
            emit changed();
            emit sessionActionFinished(action,true,m_sessionMessage);
            return;
        }
        QString detail=QString::fromUtf8(
            proc->readAllStandardError()).trimmed();
        if(detail.size()>160) detail=detail.left(160)+QStringLiteral("…");
        m_sessionMessage=failed
            +(proc->property("visionTimedOut").toBool()
                  ? tr(" (timed out)")
                  : status==QProcess::NormalExit
                        ? tr(" (exit %1)").arg(code)
                        : tr(" (crashed)"))
            +(detail.isEmpty() ? QString()
                               : QStringLiteral(": ")+detail);
        emit changed();
        // Summary carries the whole line: locked notifications
        // hide bodies, and the no-PAM path has no lock surface.
        notifyShell(m_sessionMessage, QString());
        emit sessionActionFinished(action,false,m_sessionMessage);
    });
    connect(proc,&QProcess::errorOccurred,this,
            [this,proc,action,failed](QProcess::ProcessError err){
        // Spawn failure (tool missing) never emits finished().
        if(err!=QProcess::FailedToStart || m_sessionProc!=proc)
            return;
        m_sessionProc=nullptr; m_sessionAction.clear();
        proc->deleteLater();
        m_sessionMessage=failed+tr(" (couldn't run the command)");
        emit changed();
        notifyShell(m_sessionMessage, QString());
        emit sessionActionFinished(action,false,m_sessionMessage);
    });
    const QString exe=GlassTrusted::resolveForSpawn(*proc,prog);
    if(exe.isEmpty()){
        // No trusted systemctl: surface through the same
        // FailedToStart path (async: handler connected above).
        QTimer::singleShot(0,proc,[proc]{
            emit proc->errorOccurred(QProcess::FailedToStart);
        });
    }else proc->start(exe,args);
    if(action!=QLatin1String("sleep")){
        // loginctl/systemctl answer in well under this; a hung
        // one must surface as failure behind the lock, not
        // pending forever. Sleep is exempt (above).
        QTimer::singleShot(20000,this,[this,proc]{
            if(m_sessionProc==proc){
                proc->setProperty("visionTimedOut",true);
                proc->kill();
            }
        });
    }
    return true;
}
void SystemController::clearSessionActionMessage(){
    if(m_sessionProc) return;
    if(m_sessionMessage.isEmpty() && m_sessionAction.isEmpty())
        return;
    m_sessionMessage.clear(); m_sessionAction.clear();
    emit changed();
}
QString SystemController::autoLoginUser() const{
    // SDDM resolution order: sddm.conf, then sddm.conf.d/*.conf
    // in name order, later files win (99-vision-autologin.conf
    // is Settings' drop-in; the live ISO's glass.conf counts
    // too -- logging out of the live session really does
    // autologin straight back).
    const QString root=GlassTrusted::fixtureRoot(
        "GLASS_SHELL_SDDM_ROOT", QStringLiteral("/etc"));
    auto autologinUserIn=[](const QString& path){
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly|QIODevice::Text))
            return QString();
        QString section;
        while(!f.atEnd()){
            const QString line=QString::fromUtf8(f.readLine())
                                   .trimmed();
            if(line.startsWith(QLatin1Char('['))
               && line.endsWith(QLatin1Char(']'))){
                section=line.mid(1,line.size()-2); continue;
            }
            if(section!=QLatin1String("Autologin")) continue;
            const int eq=line.indexOf(QLatin1Char('='));
            if(eq>0 && line.left(eq).trimmed()
                           ==QLatin1String("User"))
                return line.mid(eq+1).trimmed();
        }
        return QString();
    };
    QString user=autologinUserIn(root+QStringLiteral("/sddm.conf"));
    QDir dropins(root+QStringLiteral("/sddm.conf.d"));
    const QStringList files=dropins.entryList(
        {QStringLiteral("*.conf")},QDir::Files,QDir::Name);
    for(const QString& name:files){
        const QString u=autologinUserIn(dropins.filePath(name));
        if(!u.isEmpty()) user=u;
    }
    return user;
}
bool SystemController::idleAutolockDue(qint64 idleMs,
                                       int timeoutMin,
                                       int graceSec){
    if(timeoutMin<=0 || idleMs<0) return false;
    const qint64 dueMs=(qint64)timeoutMin*60000
        +(qint64)qMax(graceSec,0)*1000;
    return idleMs>=dueMs;
}
static qint64 monoNowMs(){
    struct timespec ts {};
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (qint64)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
void SystemController::reloadIdleAutolock(){
    // Security batch1135: cascade PER KEY (user, then shipped
    // /etc/xdg Autolock=false, then Settings defaults on /
    // 5 minutes / no grace). Picking one whole file meant a
    // partial user file (setting only Require password)
    // dropped the shipped false and the shell autolocked
    // after 5 minutes the user never enabled.
    const QString cfg=qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString userPath=(cfg.isEmpty()
        ? QDir::homePath()+QStringLiteral("/.config") : cfg)
        +QStringLiteral("/kscreenlockerrc");
    QSettings userLocker(userPath,QSettings::IniFormat);
    QSettings etcLocker(QStringLiteral("/etc/xdg/kscreenlockerrc"),
                        QSettings::IniFormat);
    auto lockerValue=[&](const QString& key,
                         const QVariant& fallback){
        return userLocker.contains(key) ? userLocker.value(key)
            : etcLocker.contains(key) ? etcLocker.value(key)
                                      : fallback;
    };
    auto truthy=[](const QVariant& v,bool fallback){
        if(!v.isValid()) return fallback;
        const QString s=v.toString().trimmed().toLower();
        return s==QStringLiteral("true")||s==QStringLiteral("1");
    };
    const bool on=truthy(lockerValue(
        QStringLiteral("Daemon/Autolock"),true),true);
    const int timeout=lockerValue(
        QStringLiteral("Daemon/Timeout"),5).toInt();
    const int grace=lockerValue(
        QStringLiteral("Daemon/LockGrace"),0).toInt();
    const bool wasOn=m_idleAutolockOn;
    m_idleAutolockOn=on&&timeout>0;
    m_idleTimeoutMin=timeout;
    m_idleGraceSec=qMax(grace,0);
    // Watch both the file and its directory (Settings may
    // replace the file, dropping a file-only watch).
    const QString dir=QFileInfo(userPath).absolutePath();
    if(!m_idleWatcher.directories().contains(dir)
       && QFileInfo::exists(dir))
        m_idleWatcher.addPath(dir);
    if(QFileInfo::exists(userPath)
       && !m_idleWatcher.files().contains(userPath))
        m_idleWatcher.addPath(userPath);
    if(m_idleAutolockOn){
        if(!wasOn){
            // Enabling starts the idle clock now: never lock
            // instantly because the user was already idle
            // before they turned the row on.
            m_lastActivityMs=monoNowMs();
            m_idleLockSent=false;
        }
        openIdleEvdev();
        if(!m_idleTimer.isActive()) m_idleTimer.start(10000);
    }else{
        m_idleTimer.stop();
        closeIdleEvdev();
        m_idleLockSent=false;
    }
}
void SystemController::openIdleEvdev(){
#ifdef __linux__
    // Rescan (called on every 10 s idle check), adding only
    // devices not already open: partial loss is the dangerous
    // case -- keyboard unplugged/replugged while the mouse fd
    // stays open used to leave typing invisible to the idle
    // clock, so autolock could fire mid-typing. A device that
    // is unreadable (no seat ACL) is retried next scan and the
    // logind IdleHint fallback covers the all-unreadable case.
    for(const QString& e:QDir(QStringLiteral("/dev/input"))
            .entryList({QStringLiteral("event*")},
                       QDir::AllEntries|QDir::System
                       |QDir::NoDotAndDotDot)){
        const QString path=QStringLiteral("/dev/input/")+e;
        if(m_idlePaths.contains(path)) continue;
        const int fd=::open(path.toUtf8().constData(),
            O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd<0) continue;
        m_idleFds.push_back(fd);
        m_idlePaths.push_back(path);
        auto* notifier=new QSocketNotifier(
            fd,QSocketNotifier::Read,this);
        m_idleNotifiers.push_back(notifier);
        connect(notifier,&QSocketNotifier::activated,this,
                [this]{ drainIdleEvdev(); });
    }
    drainIdleEvdev(); // clear anything queued before the watch
#endif
}
void SystemController::closeIdleEvdev(){
#ifdef __linux__
    for(QSocketNotifier* notifier:m_idleNotifiers){
        notifier->setEnabled(false);
        notifier->deleteLater();
    }
    m_idleNotifiers.clear();
    for(int fd:m_idleFds) ::close(fd);
    m_idleFds.clear();
    m_idlePaths.clear();
#endif
}
void SystemController::drainIdleEvdev(){
#ifdef __linux__
    bool activity=false;
    for(int i=m_idleFds.size()-1;i>=0;--i){
        struct input_event ev;
        ssize_t n;
        bool dead=false;
        while((n=::read(m_idleFds[i],&ev,sizeof(ev)))
              ==(ssize_t)sizeof(ev)){
            // Timestamp only: which key/button/axis moved is
            // discarded here and never recorded.
            if(ev.type==EV_KEY||ev.type==EV_REL
               ||ev.type==EV_ABS)
                activity=true;
        }
        // EOF (n==0) is a dead device too (batch32 P2): left
        // open, its path stays in m_idlePaths so a replugged
        // device reusing the same eventN is never rescanned
        // (typing invisible to idle clock) and the notifier
        // refires on EOF forever.
        if(n==0 || (n<0 && errno!=EAGAIN && errno!=EWOULDBLOCK))
            dead=true;
        if(dead){
            if(i<m_idleNotifiers.size()){
                m_idleNotifiers[i]->setEnabled(false);
                m_idleNotifiers[i]->deleteLater();
                m_idleNotifiers.removeAt(i);
            }
            ::close(m_idleFds[i]);
            m_idleFds.removeAt(i);
            if(i<m_idlePaths.size()) m_idlePaths.removeAt(i);
        }
    }
    if(activity){
        m_lastActivityMs=monoNowMs();
        m_idleLockSent=false;
    }
#endif
}
void SystemController::checkIdleAutolock(){
    if(!m_idleAutolockOn) return;
    // Phone-presence holds an idle inhibitor on purpose (the
    // screen must not auto-lock while the phone is near).
    if(m_phoneNearby) return;
    qint64 idleMs=-1;
    openIdleEvdev(); // hotplug rescan: adds new devices only
    if(!m_idleFds.isEmpty()){
        idleMs=monoNowMs()-m_lastActivityMs;
    }else{
        // No readable evdev device (not in the input group):
        // logind's IdleHint is the only trustworthy source.
        // IdleHint false / unreadable never locks -- failing
        // open here beats locking mid-work on a guessed clock.
        QDBusInterface props(
            QStringLiteral("org.freedesktop.login1"),
            QStringLiteral("/org/freedesktop/login1/session/auto"),
            QStringLiteral("org.freedesktop.DBus.Properties"),
            QDBusConnection::systemBus());
        if(props.isValid()){
            const QDBusMessage hint=props.call(
                QStringLiteral("Get"),
                QStringLiteral("org.freedesktop.login1.Session"),
                QStringLiteral("IdleHint"));
            const QDBusMessage since=props.call(
                QStringLiteral("Get"),
                QStringLiteral("org.freedesktop.login1.Session"),
                QStringLiteral("IdleSinceHintMono"));
            if(hint.type()==QDBusMessage::ReplyMessage
               && !hint.arguments().isEmpty()
               && hint.arguments().first()
                      .value<QDBusVariant>().variant().toBool()
               && since.type()==QDBusMessage::ReplyMessage
               && !since.arguments().isEmpty()){
                const qulonglong sinceUs=since.arguments().first()
                    .value<QDBusVariant>().variant()
                    .toULongLong();
                if(sinceUs>0)
                    idleMs=monoNowMs()-(qint64)(sinceUs/1000);
            }
        }
    }
    if(idleMs<0) return;
    if(!idleAutolockDue(idleMs,m_idleTimeoutMin,m_idleGraceSec)){
        m_idleLockSent=false;
        return;
    }
    if(m_idleLockSent) return;
    m_idleLockSent=true;
    // Main.qml -> ShellState.requestLock() still refuses when
    // PAM is unavailable, so this can never strand the user
    // behind an unlockable screen.
    emit lockRequested();
}
void SystemController::onPrepareForSleep(bool sleeping){
    if(!sleeping){ m_sleepPreparing=false;
                   acquireSleepInhibitor(); return; }
    m_sleepPreparing=true;
    // Settings > Lock Screen > Require password writes
    // kscreenlockerrc [Daemon] LockOnResume. Security
    // batch1135: cascade per key like Settings (user under
    // XDG_CONFIG_HOME, then shipped /etc/xdg
    // LockOnResume=false, then on) -- reading only the user
    // file defaulted true, so a fresh install whose Settings
    // row read Never still demanded a password on resume.
    // LockGrace is the post-saver window and does not apply
    // to a sleep the user already chose: resume asks at once.
    const QString cfg=qEnvironmentVariable("XDG_CONFIG_HOME");
    QSettings userLocker((cfg.isEmpty()
        ? QDir::homePath()+QStringLiteral("/.config") : cfg)
        +QStringLiteral("/kscreenlockerrc"),
        QSettings::IniFormat);
    QSettings etcLocker(QStringLiteral("/etc/xdg/kscreenlockerrc"),
                        QSettings::IniFormat);
    const QString key=QStringLiteral("Daemon/LockOnResume");
    const QString v=(userLocker.contains(key)
            ? userLocker.value(key)
            : etcLocker.contains(key) ? etcLocker.value(key)
                                      : QStringLiteral("true"))
        .toString().trimmed().toLower();
    if(v==QStringLiteral("true")||v==QStringLiteral("1"))
        emit lockRequested();
    // Lock surface raised (or not required): drop the delay
    // inhibitor so suspend proceeds now instead of waiting out
    // logind's InhibitDelayMaxSec.
    releaseSleepInhibitor();
}
QString SystemController::userName() const {
    // Identity from the uid, never $USER/$LOGNAME: the lock
    // screen authenticates this name via PAM and /run/media/<user>
    // is scanned from it, so a forged environment must not aim
    // either at another account. Empty when the uid has no
    // passwd entry (QML falls back; PAM refuses).
#ifdef __linux__
    if(const passwd* pw=getpwuid(getuid());
       pw&&pw->pw_name&&pw->pw_name[0])
        return QString::fromUtf8(pw->pw_name);
#endif
    return QString();
}
bool SystemController::playEarcon(const QString& kind){
    // Coalesce repeats (Pratik Dec 26): volume feedback used
    // to fire every 50 ms through a slider drag, stacking
    // dozens of detached players into continuous sound (and
    // a process storm on the shell). QML now pings once on
    // release; this floor is the belt for every caller --
    // banner bursts likewise get one alert, not a chorus.
    // Startup is once per session, never throttled.
    {
        static QHash<QString,qint64> lastEarconMs;
        const qint64 floorMs=kind==QStringLiteral("volume") ? 350
            : kind==QStringLiteral("alert") ? 1200 : 0;
        if(floorMs>0){
            const qint64 now=QDateTime::currentMSecsSinceEpoch();
            if(now-lastEarconMs.value(kind,0)<floorMs)
                return false;
            lastEarconMs.insert(kind,now);
        }
    }
    auto pref=[](const char* key,const QVariant& fb){
        return GlassWallpaper::sharedGet(
            QStringLiteral("customize/")+QLatin1String(key),fb); };
    if(kind==QStringLiteral("startup")
       && !pref("sound-play-sound-on-startup",false).toBool())
        return false;
    if(kind==QStringLiteral("volume")
       && !pref("sound-play-feedback-when-volume-is-changed",true).toBool())
        return false;
    if(kind==QStringLiteral("alert")
       && !pref("sound-play-user-interface-sound-effects",true).toBool())
        return false;
    const QString alert=pref("sound-alert-sound",
                             QStringLiteral("Glass")).toString();
    if(alert==QStringLiteral("None")) return false;
    // Volume feedback is ONE short ping (glass-ping, 0.22 s),
    // never the 2.6 s four-pulse alarm tone it used to reuse
    // (Dec 26 continuous-sound report). Alert/startup keep
    // the chosen alert tone. An older glass-clock without
    // glass-ping falls back to the alert tone, still once.
    const QString alertTone=alert==QStringLiteral("Chime")
        ? QStringLiteral("glass-chime")
        : QStringLiteral("glass-pulse");
    const QStringList tones=kind==QStringLiteral("startup")
        ? QStringList{QStringLiteral("glass-dawn")}
        : kind==QStringLiteral("volume")
            ? QStringList{QStringLiteral("glass-ping"),alertTone}
            : QStringList{alertTone};
    QString file;
    const QStringList dirs={
        QStringLiteral("/usr/share/glass-clock/sounds"),
        QStandardPaths::writableLocation(
            QStandardPaths::GenericDataLocation)
            +QStringLiteral("/glass-clock/sounds")};
    for(const QString& tone:tones){
        for(const QString& d:dirs){
            const QString cand=d+QLatin1Char('/')+tone
                +QStringLiteral(".wav");
            if(QFile::exists(cand)){ file=cand; break; }
        }
        if(!file.isEmpty()) break;
    }
    if(file.isEmpty()) return false;
    const double vol=qBound(0.0,
        pref("sound-alert-volume",0.7).toDouble(),1.0);
    // Settings > Sound > Play sound effects through: "Internal
    // speakers" routes earcons to the built-in analog sink (found
    // via pactl, HDMI/Bluetooth/virtual sinks excluded); anything
    // else, or no such sink, plays on the selected output device.
    // The pactl probe is ASYNC (Dec 26 crash audit): it used to
    // run() synchronously -- up to 3 s waitForFinished on the GUI
    // thread per earcon, repeated through a volume drag. The
    // player spawns from the probe callback; return value is
    // "accepted", same contract as the async setters.
    auto spawn=[file,vol](const QString& device){
        // Detached, argv-only; volume honoured where supported.
        QStringList paplayArgs{QStringLiteral("--volume=%1")
                                   .arg(int(vol*65536))};
        if(!device.isEmpty())
            paplayArgs<<QStringLiteral("--device=")+device;
        paplayArgs<<file;
        if(QProcess::startDetached(QStringLiteral("paplay"),
                                   paplayArgs))
            return true;
        QStringList pwArgs{QStringLiteral("--volume=%1")
                               .arg(vol,0,'f',2)};
        if(!device.isEmpty())
            pwArgs<<QStringLiteral("--target=")+device;
        pwArgs<<file;
        if(QProcess::startDetached(QStringLiteral("pw-play"),
                                   pwArgs))
            return true;
        return QProcess::startDetached(
            QStringLiteral("aplay"),{file});
    };
    if(pref("sound-play-sound-effects-through",
            QStringLiteral("Selected sound output device")).toString()
           !=QStringLiteral("Internal speakers"))
        return spawn(QString());
    startAsync(this,QStringLiteral("pactl"),
        {QStringLiteral("list"),QStringLiteral("short"),
         QStringLiteral("sinks")},
        [spawn](bool ok,const QString& sinks){
            QString device,fallback;
            if(ok) for(const QString& line:
                    sinks.split(QLatin1Char('\n'),
                                Qt::SkipEmptyParts)){
                const QString name=line.section(
                    QLatin1Char('\t'),1,1).trimmed();
                const QString lower=name.toLower();
                if(name.isEmpty()
                   || lower.contains(QStringLiteral("hdmi"))
                   || lower.contains(QStringLiteral("bluez"))
                   || lower.contains(QStringLiteral("virtual"))
                   || lower.contains(QStringLiteral("combine"))
                   || lower.contains(QStringLiteral("remap"))
                   || lower.contains(QStringLiteral("null")))
                    continue;
                if(lower.contains(QStringLiteral("analog"))
                   || lower.contains(QStringLiteral("speaker"))){
                    device=name; break;
                }
                if(fallback.isEmpty()
                   && lower.startsWith(
                       QStringLiteral("alsa_output")))
                    fallback=name;
            }
            spawn(device.isEmpty() ? fallback : device);
        });
    return true;
}
QString SystemController::passwordHint() const {
    // Security batch386: this text is shown on the
    // unauthenticated lock screen, so only the exact file the
    // installer writes (regular, 0600, never a link) may be
    // read. QFile-opening whatever sat at ~/.vision-hint
    // blocked forever on a planted FIFO, freezing the lock
    // surface, and followed a planted symlink to any readable
    // file, showing its first 200 chars as the "hint".
    // O_NOFOLLOW + O_NONBLOCK + fstat on the opened fd
    // (swap-proof): link/non-regular/missing = no hint.
    const QString path =
        QDir::homePath() + QStringLiteral("/.vision-hint");
#ifdef __linux__
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_NOFOLLOW
                              | O_CLOEXEC);
    if(fd < 0) return {};
    struct stat st {};
    QByteArray data;
    bool ok = ::fstat(fd, &st) == 0 && S_ISREG(st.st_mode);
    while(ok && data.size() < 512){
        char buf[512];
        const ssize_t n =
            ::read(fd, buf, sizeof buf - size_t(data.size()));
        if(n > 0) data.append(buf, int(n));
        else if(n == 0) break;
        else if(errno != EINTR) ok = false;
    }
    ::close(fd);
    if(!ok) return {};
    return QString::fromUtf8(data).trimmed().left(200);
#else
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.read(512)).trimmed().left(200);
#endif
}
bool SystemController::authAvailable() const {
#ifdef GLASS_HAVE_PAM
    // A dedicated service file wins when packaging ships one; until then the
    // stock Arch system-auth stack (pam_unix) is the verifier.
    return QFile::exists(QStringLiteral("/etc/pam.d/glass-shell"))
        || QFile::exists(QStringLiteral("/etc/pam.d/system-auth"));
#else
    return false;
#endif
}
#ifdef GLASS_HAVE_PAM
namespace {
struct AuthCtx { std::string password; QString message; };
int pamConversation(int numMsg,const pam_message** msg,pam_response** resp,void* appdata){
    auto* ctx=static_cast<AuthCtx*>(appdata);
    auto* responses=static_cast<pam_response*>(std::calloc(size_t(numMsg),sizeof(pam_response)));
    if(!responses) return PAM_BUF_ERR;
    for(int i=0;i<numMsg;++i){
        switch(msg[i]->msg_style){
        case PAM_PROMPT_ECHO_OFF:
        case PAM_PROMPT_ECHO_ON:
            responses[i].resp=strdup(ctx->password.c_str());
            if(!responses[i].resp){
                for(int j=0;j<i;++j) std::free(responses[j].resp);
                std::free(responses);
                return PAM_BUF_ERR;
            }
            break;
        case PAM_ERROR_MSG:
        case PAM_TEXT_INFO:
            if(msg[i]->msg) ctx->message=QString::fromUtf8(msg[i]->msg);
            break;
        default:
            for(int j=0;j<i;++j) std::free(responses[j].resp);
            std::free(responses);
            return PAM_CONV_ERR;
        }
    }
    *resp=responses; // PAM frees the responses and their strings.
    return PAM_SUCCESS;
}
} // namespace
#endif
void SystemController::authenticate(const QString& password){
    if(m_authenticating){
        emit authFinished(false,QStringLiteral("Verification already in progress"));
        return;
    }
    if(!authAvailable()){
        // Never fake success: no libpam at build time or no PAM service on
        // this system means the lock stays locked on this path.
        emit authFinished(false,QStringLiteral("PAM authentication unavailable in this build"));
        return;
    }
    const qint64 nowMs=QDateTime::currentMSecsSinceEpoch();
    if(nowMs<m_authCooldownUntilMs){
        // Own backoff on top of any pam_unix delay: the stock
        // system-auth stack is not guaranteed to impose one, and
        // the lock must not be an unlimited guessing oracle.
        const qint64 wait=(m_authCooldownUntilMs-nowMs+999)/1000;
        emit authFinished(false,QStringLiteral(
            "Too many attempts. Try again in %1 seconds").arg(wait));
        return;
    }
#ifdef GLASS_HAVE_PAM
    m_authenticating=true;
    emit changed();
    const QString user=userName();
    // The shell process outlives the lock screen, so capturing `this` in the
    // worker thread is safe for the session's lifetime. pam_unix may impose
    // a failure delay; it must not block the UI thread.
    std::thread([this,user,pw=password.toStdString()]() mutable {
        bool ok=false;
        QString message;
        AuthCtx ctx{pw,QString()};
        pam_conv conv{&pamConversation,&ctx};
        pam_handle_t* pamh=nullptr;
        const QString service=QFile::exists(QStringLiteral("/etc/pam.d/glass-shell"))
            ? QStringLiteral("glass-shell") : QStringLiteral("system-auth");
        int rc=pam_start(service.toUtf8().constData(),user.toUtf8().constData(),&conv,&pamh);
        if(rc==PAM_SUCCESS){
            rc=pam_authenticate(pamh,0);
            if(rc==PAM_SUCCESS) rc=pam_acct_mgmt(pamh,0);
            ok=(rc==PAM_SUCCESS);
            message=ctx.message;
            if(!ok&&message.isEmpty())
                message=QString::fromUtf8(pam_strerror(pamh,rc));
            pam_end(pamh,rc);
        } else {
            message=QStringLiteral("Could not start PAM verification");
        }
        pw.assign(pw.size(),'\0');
        ctx.password.assign(ctx.password.size(),'\0');
        QMetaObject::invokeMethod(this,[this,ok,message]{
            m_authenticating=false;
            if(ok){ m_authFailures=0; m_authCooldownUntilMs=0; }
            else if(++m_authFailures>=3){
                // 2s, 4s, 8s ... capped at 30s.
                const int shift=qMin(m_authFailures-3,4);
                m_authCooldownUntilMs=
                    QDateTime::currentMSecsSinceEpoch()
                    +qMin(30000,2000<<shift);
            }
            emit changed();
            emit authFinished(ok,message);
        },Qt::QueuedConnection);
    }).detach();
#else
    Q_UNUSED(password);
#endif
}

// --- Use watch/phone to unlock (KDE Connect presence) ---------
void SystemController::setPhoneNearby(bool near){
    if(m_phoneNearby==near) return;
    m_phoneNearby=near;
    emit changed();
}
bool SystemController::checkPhonePresence(){
    // Async (panel rebuild): was a synchronous kdeconnect-cli
    // run() with a 6 s timeout on the GUI thread every tick.
    // Returns last-known presence; the probe lands via
    // changed() and holds/releases the inhibitor then.
    if(!sharedPrefOn("handoff-unlock",false)){
        if(m_inhibit){ m_inhibit->kill(); m_inhibit->deleteLater();
                       m_inhibit=nullptr; }
        setPhoneNearby(false);
        return false;
    }
    // GLASS_SHELL_KDECONNECT_CLI is a harness fixture hook
    // only (security batch641, the sibling batch331 noted for
    // Mirror): honoured ONLY under explicit
    // GLASS_SHELL_TEST_HARNESS=1 and only for a canonical
    // temp path. Ungated, a planted session-env value ran
    // verbatim every presence tick -- resolveForSpawn returns
    // a non-trusted path as-is, so the trusted-tool gate
    // never saw it -- and its "(paired and reachable)" line
    // held the idle inhibitor, suppressing auto-lock.
    // Production always resolves the real kdeconnect-cli in
    // trusted dirs via startProbe.
    QString cli=QStringLiteral("kdeconnect-cli");
    if(qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")
           ==QStringLiteral("1")){
        const QString canon=QFileInfo(qEnvironmentVariable(
            "GLASS_SHELL_KDECONNECT_CLI")).canonicalFilePath();
        if(!canon.isEmpty()
           && GlassTrusted::exeIsHarnessFake(canon)
           && QFileInfo(canon).isExecutable())
            cli=canon;
    }
    startAsync(this,cli,{QStringLiteral("--list-available")},
        [this](bool ok,const QString& out){
            bool reachable=false;
            if(ok){
                for(const QString& line:out.split(
                        QLatin1Char('\n'),Qt::SkipEmptyParts)){
                    const QString t=line.trimmed();
                    // Security batch736: --list-available also
                    // lists unpaired LAN strangers ("(reachable)"
                    // / "(not paired)"), and Settings promises
                    // only the PAIRED phone suppresses auto-lock.
                    // Any colon line used to count, so a stranger
                    // in radio/LAN range held the idle inhibitor
                    // indefinitely. Only the exact trailing
                    // status counts; anchoring at the line tail
                    // also defeats a peer-chosen name embedding
                    // "(paired and reachable)" earlier in the line
                    // (the real status parenthetical comes last).
                    if(t.startsWith(QLatin1String("- "))
                       && t.endsWith(QLatin1String(
                              "(paired and reachable)")))
                        reachable=true;
                }
            }
            if(reachable && !m_inhibit){
                // Hold an idle inhibitor while the phone is
                // near: no auto-lock/sleep on idle. A manual
                // lock still asks for the password.
                m_inhibit=new QProcess(this);
                const QString inhibit=GlassTrusted::resolveForSpawn(
                    *m_inhibit,QStringLiteral("systemd-inhibit"));
                if(inhibit.isEmpty()){
                    m_inhibit->deleteLater(); m_inhibit=nullptr;
                    reachable=false; // could not hold it: say so
                }else{
                    connect(m_inhibit,&QProcess::errorOccurred,this,
                        [this](QProcess::ProcessError err){
                            if(err==QProcess::FailedToStart
                                    && m_inhibit){
                                m_inhibit->deleteLater();
                                m_inhibit=nullptr;
                                setPhoneNearby(false);
                            }
                        });
                    m_inhibit->start(inhibit,
                        {QStringLiteral("--what=idle"),
                         QStringLiteral("--who=Vision OS"),
                         QStringLiteral("--why=Phone nearby (Use "
                                        "watch/phone to unlock)"),
                         QStringLiteral("sleep"),
                         QStringLiteral("infinity")});
                }
            }else if(!reachable && m_inhibit){
                m_inhibit->kill(); m_inhibit->deleteLater();
                m_inhibit=nullptr;
            }
            setPhoneNearby(reachable);
        });
    return m_phoneNearby;
}
// --- Dictation (pw-record -> whisper-cli -> wtype/clipboard) --
void SystemController::setDictation(const QString& state,
                                    const QString& status){
    m_dictState=state; m_dictStatus=status;
    emit changed();
}
static QString dictationModel(){
    // GLASS_DICTATION_MODEL is a test-harness override only
    // (security batch566): honoured solely under
    // GLASS_SHELL_TEST_HARNESS=1, so leaked session env can
    // never shadow the real model, feed whisper-cli an
    // arbitrary file, or steer voice-control transcripts.
    // A model must be a regular file either way -- a planted
    // FIFO/device symlink would wedge Transcribing forever
    // (no shell transcription watchdog) instead of refusing.
    if(qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")
            ==QStringLiteral("1")){
        const QString env=
            qEnvironmentVariable("GLASS_DICTATION_MODEL");
        if(!env.isEmpty() && QFileInfo(env).isFile()) return env;
    }
    const QStringList dirs={
        QDir::homePath()+QStringLiteral("/.local/share/whisper"),
        QStringLiteral("/usr/share/whisper.cpp"),
        QStringLiteral("/usr/share/whisper")};
    for(const QString& d:dirs){
        const QStringList models=QDir(d).entryList(
            {QStringLiteral("ggml-*.bin")},QDir::Files,QDir::Name);
        for(const QString& name:models){
            const QString path=d+QLatin1Char('/')+name;
            if(QFileInfo(path).isFile()) return path;
        }
    }
    return QString();
}
bool SystemController::dictationToggle(){
    return startRecording(false);
}
bool SystemController::voiceControlToggle(){
    return startRecording(true);
}
// One recorder for dictation and voice control: the gate and
// the missing-piece wording name the feature that asked, the
// transcript handling in finishDictation branches on m_voiceMode.
void SystemController::cancelDictationForLock(){
    if(m_dictState!=QLatin1String("recording")
       && m_dictState!=QLatin1String("transcribing"))
        return;
    // Detach first: the finished lambdas key on m_dictProc, so
    // the killed recorder/whisper can never transcribe, type,
    // copy or run a voice command after the lock.
    QProcess* proc=m_dictProc;
    m_dictProc=nullptr;
    m_voiceMode=false;
    m_dictStopRequested=false;
    if(proc){ proc->kill(); proc->deleteLater(); }
    if(!m_dictWav.isEmpty()) QFile::remove(m_dictWav);
    setDictation(QStringLiteral("unavailable"),
        QStringLiteral("Dictation cancelled: screen locked"));
}
bool SystemController::startRecording(bool voice){
    if(m_locked){
        cancelDictationForLock();
        setDictation(QStringLiteral("unavailable"),
            voice ? QStringLiteral("Voice control is unavailable "
                                   "while the screen is locked")
                  : QStringLiteral("Dictation is unavailable "
                                   "while the screen is locked"));
        return false;
    }
    if(m_dictState==QLatin1String("recording")){
        // User stop: terminate() may end pw-record by signal;
        // that is the requested stop, not a recorder failure.
        m_dictStopRequested=true;
        if(m_dictProc) m_dictProc->terminate(); // finishDictation
        return true;
    }
    if(m_dictState==QLatin1String("transcribing")) return false;
    if(voice){
        // Security batch995: Privacy > Accessibility (control)
        // master OFF = Voice Control never opens the mic,
        // whatever the Accessibility row says.
        if(!controlprivacy::accessibilityControlMasterOn()){
            setDictation(QStringLiteral("unavailable"),
                QStringLiteral("Voice control is off in "
                               "Settings > Privacy > "
                               "Accessibility (control)"));
            return false;
        }
        const QVariant v=GlassWallpaper::sharedGet(
            QStringLiteral("a11y/accessibility-voice-control"),
            QVariant());
        if(!(v.toBool()
             || v.toString()==QLatin1String("true"))){
            setDictation(QStringLiteral("unavailable"),
                QStringLiteral("Voice control is off in "
                               "Settings > Accessibility"));
            return false;
        }
    } else if(!sharedPrefOn("keyboard-dictation",false)){
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("Dictation is off in Settings > "
                           "Keyboard"));
        return false;
    }
    // Trusted dirs only, re-resolved per call (batch57): a
    // ~/.local/bin pw-record/whisper-cli shadow would capture
    // the mic / receive the speech. Absent = named below.
    const QString recorder=GlassTrusted::trustedExe(
        QStringLiteral("pw-record"));
    const QString whisper=GlassTrusted::trustedExe(
        QStringLiteral("whisper-cli"));
    const QString model=dictationModel();
    if(recorder.isEmpty() || whisper.isEmpty() || model.isEmpty()){
        QStringList missing;
        if(recorder.isEmpty()) missing << QStringLiteral("pw-record");
        if(whisper.isEmpty())
            missing << QStringLiteral("whisper-cli (whisper.cpp)");
        if(model.isEmpty())
            missing << QStringLiteral("a ggml model in "
                "~/.local/share/whisper");
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("%1 needs %2")
                .arg(voice ? QStringLiteral("Voice control")
                           : QStringLiteral("Dictation"),
                     missing.join(QStringLiteral(", "))));
        return false;
    }
    // Security batch661: the wav holds the user's speech in
    // the shared temp dir, so it must start life as a fresh
    // private file. The old fixed name let another local
    // account pre-plant it in sticky /tmp (where a remove
    // cannot clear their plant): a world-readable file to
    // copy the speech from, or a symlink pw-record would
    // truncate-write through onto a victim file -- and a
    // previous session's wav was only ever removed, never
    // made private. QTemporaryFile creates an unpredictable
    // O_EXCL owner-only (0600) regular file; pw-record's
    // truncate-write keeps that inode and mode.
    {
        QTemporaryFile wav(
            QStandardPaths::writableLocation(
                QStandardPaths::TempLocation)
            +QStringLiteral("/glass-dictation-XXXXXX.wav"));
        wav.setAutoRemove(false);
        if(!wav.open()){
            setDictation(QStringLiteral("unavailable"),
                QStringLiteral("Could not create a private "
                               "temporary file for dictation"));
            return false;
        }
        m_dictWav=wav.fileName();
    }
    m_dictStopRequested=false;
    m_dictProc=new QProcess(this);
    QProcess* rec=m_dictProc;
    connect(rec,&QProcess::finished,this,
            [this,rec](int code,QProcess::ExitStatus status){
        if(m_dictProc!=rec) return;
        m_dictCapTimer.stop();
        if(!m_dictStopRequested
                && (status!=QProcess::NormalExit || code!=0)){
            // Recorder died on its own (mic gone, server down):
            // say so and transcribe nothing, stale or partial.
            m_dictProc->deleteLater(); m_dictProc=nullptr;
            QFile::remove(m_dictWav);
            m_voiceMode=false;
            setDictation(QStringLiteral("unavailable"),
                status!=QProcess::NormalExit
                    ? QStringLiteral("Recording failed: pw-record "
                                     "crashed -- nothing was "
                                     "transcribed")
                    : QStringLiteral("Recording failed: pw-record "
                                     "exited with code %1 -- "
                                     "nothing was transcribed")
                          .arg(code));
            return;
        }
        finishDictation();
    });
    m_dictProc->setProcessEnvironment(
        GlassTrusted::trustedToolEnv(recorder));
    m_dictProc->start(recorder,
        {QStringLiteral("--rate"),QStringLiteral("16000"),
         QStringLiteral("--channels"),QStringLiteral("1"),
         m_dictWav});
    if(!m_dictProc->waitForStarted(2000)){
        m_dictProc->deleteLater(); m_dictProc=nullptr;
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("Could not start pw-record"));
        return false;
    }
    m_voiceMode=voice;
    m_dictCapTimer.start(); // 60 s cap (batch596)
    setDictation(QStringLiteral("recording"),
        voice ? QStringLiteral("Listening for a command… "
                               "click Listen again to stop")
              : QStringLiteral("Listening… click the mic to stop"));
    return true;
}
void SystemController::finishDictation(){
    if(m_dictProc){ m_dictProc->deleteLater(); m_dictProc=nullptr; }
    // Re-resolved trusted, never the PATH shadow (batch57).
    const QString whisper=GlassTrusted::trustedExe(
        QStringLiteral("whisper-cli"));
    const QString model=dictationModel();
    if(whisper.isEmpty() || model.isEmpty()
            || !QFile::exists(m_dictWav)){
        QFile::remove(m_dictWav);
        m_voiceMode=false;
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("Dictation recording was lost"));
        return;
    }
    // Settings > Keyboard > Dictation language (shared store).
    const QString label=GlassWallpaper::sharedGet(
        QStringLiteral("customize/keyboard-language"),
        QStringLiteral("English (India)")).toString();
    const QString lang=label.contains(QStringLiteral("हिन्दी"))
            ? QStringLiteral("hi")
        : label.contains(QStringLiteral("मराठी"))
            ? QStringLiteral("mr") : QStringLiteral("en");
    setDictation(QStringLiteral("transcribing"),
                 QStringLiteral("Transcribing…"));
    m_dictProc=new QProcess(this);
    QProcess* wh=m_dictProc;
    // A whisper-cli that vanishes / becomes unexecutable
    // between trusted resolution and start emits FailedToStart
    // and no finished(): never sit in Transcribing forever.
    connect(wh,&QProcess::errorOccurred,this,
        [this,wh](QProcess::ProcessError err){
            if(err!=QProcess::FailedToStart || m_dictProc!=wh)
                return;
            m_dictTranscribeTimer.stop();
            m_dictProc->deleteLater(); m_dictProc=nullptr;
            QFile::remove(m_dictWav);
            m_voiceMode=false;
            setDictation(QStringLiteral("unavailable"),
                QStringLiteral("Could not start whisper-cli -- "
                               "nothing was typed"));
        });
    connect(wh,&QProcess::finished,this,
        [this,wh](int code,QProcess::ExitStatus status){
            // Watchdog-killed (batch596): stale, the timeout
            // status already stands; never overwrite it.
            if(m_dictProc!=wh) return;
            m_dictTranscribeTimer.stop();
            QString text=QString::fromUtf8(
                wh->readAllStandardOutput()).trimmed();
            wh->deleteLater(); m_dictProc=nullptr;
            QFile::remove(m_dictWav);
            if(m_locked){
                // Belt (batch1015): locked during transcription
                // by a path that missed the cancel -- drop the
                // transcript untyped, uncopied, unrun.
                m_voiceMode=false;
                setDictation(QStringLiteral("unavailable"),
                    QStringLiteral("Dictation cancelled: "
                                   "screen locked"));
                return;
            }
            if(status!=QProcess::NormalExit || code!=0){
                // Failed transcription is not empty speech:
                // name it, drop any partial stdout untyped.
                m_voiceMode=false;
                setDictation(QStringLiteral("unavailable"),
                    status!=QProcess::NormalExit
                        ? QStringLiteral("Transcription failed: "
                                         "whisper-cli crashed -- "
                                         "nothing was typed")
                        : QStringLiteral("Transcription failed: "
                                         "whisper-cli exited "
                                         "with code %1 -- "
                                         "nothing was typed")
                              .arg(code));
                return;
            }
            if(text.isEmpty()){
                m_voiceMode=false;
                setDictation(QStringLiteral("idle"),
                    QStringLiteral("Nothing was transcribed"));
                return;
            }
            if(m_voiceMode){
                m_voiceMode=false;
                runVoiceCommand(text);
                return;
            }
            // wtype injects keystrokes: trusted only, and run()
            // re-resolves + scrubs its env (batch57). Absent
            // trusted wtype = clipboard fallback below.
            if(!GlassTrusted::trustedExe(
                    QStringLiteral("wtype")).isEmpty()
                    && run(QStringLiteral("wtype"),
                           GlassDictation::wtypeArguments(text),
                           nullptr,4000)){
                setDictation(QStringLiteral("idle"),
                    QStringLiteral("Typed: %1").arg(text));
            } else if(copyText(text)){
                setDictation(QStringLiteral("idle"),
                    QStringLiteral("Copied (no wtype): %1")
                        .arg(text));
            } else {
                setDictation(QStringLiteral("idle"),
                    QStringLiteral("Transcribed: %1").arg(text));
            }
        });
    m_dictProc->setProcessEnvironment(
        GlassTrusted::trustedToolEnv(whisper));
    m_dictProc->start(whisper,
        {QStringLiteral("-m"),model,
         QStringLiteral("-f"),m_dictWav,
         QStringLiteral("-l"),lang,
         QStringLiteral("-nt"),QStringLiteral("-np")});
    m_dictTranscribeTimer.start(); // 5 min watchdog (batch596)
}
// --- Voice control (Accessibility row + Shortcut check) ---
// The transcript is a command, never typed text: a fixed,
// named set the Settings row lists. Anything else is reported
// as not understood, with the words heard, and nothing runs.
QString SystemController::voiceCommandFor(
        const QString& transcript) const{
    QString t=transcript.toLower().trimmed();
    t.remove(QRegularExpression(QStringLiteral("[.!?,]+$")));
    if(t.startsWith(QStringLiteral("please "))) t=t.mid(7);
    if(t.endsWith(QStringLiteral(" please"))) t.chop(7);
    static const QMap<QString,QString> exact={
        {QStringLiteral("lock"),QStringLiteral("lock")},
        {QStringLiteral("lock the screen"),QStringLiteral("lock")},
        {QStringLiteral("lock screen"),QStringLiteral("lock")},
        {QStringLiteral("show desktop"),
         QStringLiteral("show-desktop")},
        {QStringLiteral("show the desktop"),
         QStringLiteral("show-desktop")},
        {QStringLiteral("next space"),QStringLiteral("next-space")},
        {QStringLiteral("next desktop"),
         QStringLiteral("next-space")},
        {QStringLiteral("previous space"),
         QStringLiteral("previous-space")},
        {QStringLiteral("previous desktop"),
         QStringLiteral("previous-space")},
        {QStringLiteral("mute"),QStringLiteral("mute")},
        {QStringLiteral("unmute"),QStringLiteral("unmute")},
        {QStringLiteral("volume up"),QStringLiteral("volume-up")},
        {QStringLiteral("turn the volume up"),
         QStringLiteral("volume-up")},
        {QStringLiteral("volume down"),
         QStringLiteral("volume-down")},
        {QStringLiteral("turn the volume down"),
         QStringLiteral("volume-down")},
        {QStringLiteral("brightness up"),
         QStringLiteral("brightness-up")},
        {QStringLiteral("brightness down"),
         QStringLiteral("brightness-down")},
        {QStringLiteral("wi-fi on"),QStringLiteral("wifi-on")},
        {QStringLiteral("wifi on"),QStringLiteral("wifi-on")},
        {QStringLiteral("turn wi-fi on"),QStringLiteral("wifi-on")},
        {QStringLiteral("wi-fi off"),QStringLiteral("wifi-off")},
        {QStringLiteral("wifi off"),QStringLiteral("wifi-off")},
        {QStringLiteral("turn wi-fi off"),
         QStringLiteral("wifi-off")},
        {QStringLiteral("bluetooth on"),
         QStringLiteral("bluetooth-on")},
        {QStringLiteral("bluetooth off"),
         QStringLiteral("bluetooth-off")},
    };
    if(exact.contains(t)) return exact.value(t);
    // "open <app>": only the Vision apps that ship in the ISO,
    // by their plain names -- no arbitrary program is launched
    // from a transcript.
    if(t.startsWith(QStringLiteral("open "))){
        static const QMap<QString,QString> apps={
            {QStringLiteral("settings"),
             QStringLiteral("glass-settings")},
            {QStringLiteral("files"),QStringLiteral("glass-files")},
            {QStringLiteral("terminal"),
             QStringLiteral("glass-terminal")},
            {QStringLiteral("calendar"),
             QStringLiteral("glass-calendar")},
            {QStringLiteral("music"),QStringLiteral("glass-music")},
            {QStringLiteral("photos"),QStringLiteral("glass-photos")},
            {QStringLiteral("notes"),QStringLiteral("glass-notes")},
            {QStringLiteral("reminders"),
             QStringLiteral("glass-reminders")},
            {QStringLiteral("contacts"),
             QStringLiteral("glass-contacts")},
            {QStringLiteral("mail"),QStringLiteral("glass-mail")},
            {QStringLiteral("messages"),
             QStringLiteral("glass-messages")},
            {QStringLiteral("store"),QStringLiteral("glass-store")},
            {QStringLiteral("weather"),
             QStringLiteral("glass-weather")},
            {QStringLiteral("clock"),QStringLiteral("glass-clock")},
            {QStringLiteral("calculator"),
             QStringLiteral("glass-calculator")},
            {QStringLiteral("passwords"),
             QStringLiteral("glass-passwords")},
        };
        const QString name=t.mid(5).trimmed();
        if(apps.contains(name))
            return QStringLiteral("open:")+apps.value(name);
    }
    return QString();
}
bool SystemController::runVoiceCommand(const QString& transcript){
    // Security batch995: re-check at execution, so a transcript
    // recorded before the master went OFF (or a direct call)
    // still cannot lock/toggle/launch anything.
    if(!controlprivacy::accessibilityControlMasterOn()){
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("Voice control is off in "
                           "Settings > Privacy > "
                           "Accessibility (control)"));
        return false;
    }
    const QVariant v=GlassWallpaper::sharedGet(
        QStringLiteral("a11y/accessibility-voice-control"),
        QVariant());
    if(!(v.toBool() || v.toString()==QLatin1String("true"))){
        setDictation(QStringLiteral("unavailable"),
            QStringLiteral("Voice control is off in "
                           "Settings > Accessibility"));
        return false;
    }
    const QString cmd=voiceCommandFor(transcript);
    if(cmd.isEmpty()){
        setDictation(QStringLiteral("idle"),
            QStringLiteral("Voice: didn't understand “%1”")
                .arg(transcript.trimmed()));
        return false;
    }
    bool ok=false;
    if(cmd==QLatin1String("lock")) ok=lockSession();
    else if(cmd==QLatin1String("show-desktop")) ok=showDesktop();
    else if(cmd==QLatin1String("next-space")) ok=switchDesktop(1);
    else if(cmd==QLatin1String("previous-space"))
        ok=switchDesktop(-1);
    else if(cmd==QLatin1String("mute")) ok=setMuted(true);
    else if(cmd==QLatin1String("unmute")) ok=setMuted(false);
    else if(cmd==QLatin1String("volume-up"))
        ok=m_vol>=0 && setVolume(qMin(100,m_vol+10));
    else if(cmd==QLatin1String("volume-down"))
        ok=m_vol>=0 && setVolume(qMax(0,m_vol-10));
    else if(cmd==QLatin1String("brightness-up"))
        ok=m_bright>=0 && setBrightness(qMin(100,m_bright+10));
    else if(cmd==QLatin1String("brightness-down"))
        ok=m_bright>=0 && setBrightness(qMax(5,m_bright-10));
    else if(cmd==QLatin1String("wifi-on")) ok=setWifi(true);
    else if(cmd==QLatin1String("wifi-off")) ok=setWifi(false);
    else if(cmd==QLatin1String("bluetooth-on"))
        ok=setBluetooth(true);
    else if(cmd==QLatin1String("bluetooth-off"))
        ok=setBluetooth(false);
    else if(cmd.startsWith(QStringLiteral("open:")))
        // Trusted-only (batch60): cmd names a hardcoded
        // first-party glass-* app; a PATH shadow must never
        // run as it. Absent = honest "could not run" below.
        ok=GlassTrusted::startDetachedTrusted(cmd.mid(5),{});
    setDictation(QStringLiteral("idle"),
        ok ? QStringLiteral("Voice: %1").arg(cmd)
           : QStringLiteral("Voice: %1 could not run").arg(cmd));
    return ok;
}
// --- fn / Control keys (Keyboard + Accessibility rows) ---
// Only fn and Control press events are ever looked at; the
// evdev drain below discards every other code unread and
// nothing is stored or logged. Without input-group read
// access no device opens and the rows simply never fire --
// the Settings details say exactly that.
QString SystemController::runFnAction(){
    const QVariant a11y=GlassWallpaper::sharedGet(
        QStringLiteral("a11y/a11y-keyboard-press-the-fn-key-"
                       "to-show-accessibility-controls"),
        QVariant());
    if(a11y.toBool() || a11y.toString()==QLatin1String("true")){
        emit accessibilityRequested();
        return QStringLiteral("accessibility");
    }
    const QString choice=GlassWallpaper::sharedGet(
        QStringLiteral("customize/keyboard-press-fn-key-to"),
        QStringLiteral("Show Emoji & Symbols")).toString();
    if(choice==QLatin1String("Show Emoji & Symbols")){
        emit emojiRequested();
        return QStringLiteral("emoji");
    }
    if(choice==QLatin1String("Change input source")){
        QDBusInterface layouts(QStringLiteral("org.kde.keyboard"),
            QStringLiteral("/Layouts"),
            QStringLiteral("org.kde.KeyboardLayouts"),
            QDBusConnection::sessionBus());
        if(layouts.isValid())
            layouts.asyncCall(
                QStringLiteral("switchToNextLayout"));
        return QStringLiteral("input-source");
    }
    if(choice==QLatin1String("Start dictation")){
        dictationToggle();
        return QStringLiteral("dictation");
    }
    return QStringLiteral("none"); // Do Nothing
}
QString SystemController::noteModifierKey(const QString& key,
                                          qint64 atMs){
    // Batch1015: evdev presses arrive while locked (the lock
    // grab does not stop this watcher); every fn/Control action
    // is a desktop action, so all are inert pre-auth and no
    // half of a double-press carries across the unlock.
    if(m_locked){
        m_lastFnMs = -1; m_lastCtrlMs = -1;
        return QStringLiteral("none");
    }
    const QString shortcut=GlassWallpaper::sharedGet(
        QStringLiteral("customize/keyboard-shortcut"),
        QStringLiteral("Press fn Twice")).toString();
    if(key==QLatin1String("control")){
        const bool dbl=shortcut
                ==QLatin1String("Press Control Twice")
            && m_lastCtrlMs>=0 && atMs-m_lastCtrlMs<=450;
        m_lastCtrlMs=dbl ? -1 : atMs;
        if(dbl){ dictationToggle();
                 return QStringLiteral("dictation"); }
        return QStringLiteral("none");
    }
    if(key!=QLatin1String("fn")) return QStringLiteral("none");
    if(shortcut==QLatin1String("Press fn Twice")){
        if(m_lastFnMs>=0 && atMs-m_lastFnMs<=450){
            m_lastFnMs=-1;
            m_fnSingleTimer.stop(); // not a single press after all
            dictationToggle();
            return QStringLiteral("dictation");
        }
        m_lastFnMs=atMs;
        // Await a possible second press before the single-fn
        // action runs (350ms, the usual double-press window).
        m_fnSingleTimer.start(350);
        return QStringLiteral("pending-double");
    }
    m_lastFnMs=atMs;
    return runFnAction();
}
void SystemController::closeModifierKeys(){
    // batch990: no pending single-fn action or held-Option
    // state may outlive the watch (master/pref turned off).
    m_fnSingleTimer.stop();
    m_optionHeld=false;
#ifdef __linux__
    for(QSocketNotifier* notifier:m_keyNotifiers){
        notifier->setEnabled(false);
        notifier->deleteLater();
    }
    m_keyNotifiers.clear();
    for(int fd:m_keyFds) ::close(fd);
    m_keyFds.clear();
#endif
}
void SystemController::watchModifierKey(int fd){
#ifdef __linux__
    m_keyFds.push_back(fd);
    auto* notifier=new QSocketNotifier(
        fd,QSocketNotifier::Read,this);
    m_keyNotifiers.push_back(notifier);
    connect(notifier,&QSocketNotifier::activated,this,
            [this]{ drainModifierKeys(); });
#else
    Q_UNUSED(fd);
#endif
}
void SystemController::drainModifierKeys(){
#ifdef __linux__
    if(!m_keyWatchActive) return;
    for(int i=m_keyFds.size()-1;i>=0;--i){
        struct input_event ev;
        ssize_t n;
        bool dead=false;
        while((n=::read(m_keyFds[i],&ev,sizeof(ev)))
              ==(ssize_t)sizeof(ev)){
            // fn/Control presses and Option press/release
            // only. Every other event is discarded here,
            // unread beyond its code.
            if(ev.type!=EV_KEY) continue;
            if(ev.code==KEY_LEFTALT
               || ev.code==KEY_RIGHTALT){
                if(ev.value==1) noteOptionKey(true);
                else if(ev.value==0) noteOptionKey(false);
                continue;
            }
            if(ev.value!=1) continue;
            const qint64 atMs=(qint64)ev.time.tv_sec*1000
                +ev.time.tv_usec/1000;
            if(ev.code==KEY_FN)
                noteModifierKey(QStringLiteral("fn"),atMs);
            else if(ev.code==KEY_LEFTCTRL
                    || ev.code==KEY_RIGHTCTRL)
                noteModifierKey(QStringLiteral("control"),atMs);
        }
        if(n==0 || (n<0 && errno!=EAGAIN && errno!=EWOULDBLOCK)) dead=true; // EOF=dead, batch32
        if(dead){
            if(i<m_keyNotifiers.size()){
                m_keyNotifiers[i]->setEnabled(false);
                m_keyNotifiers[i]->deleteLater();
                m_keyNotifiers.removeAt(i);
            }
            ::close(m_keyFds[i]);
            m_keyFds.removeAt(i);
        }
    }
    // Last keyboard gone (unplug): discovery timer was stopped
    // while fds were open, so without this fn/Control stayed
    // dead for the rest of the session after a replug.
    if(m_keyFds.isEmpty() && m_keyWatchActive
       && !m_keyTimer.isActive())
        m_keyTimer.start(10000);
#endif
}
void SystemController::pollModifierKeys(){
#ifdef __linux__
    // Pref/discovery check only; key events arrive through
    // QSocketNotifier. The shared store is parsed only when
    // its stamp changes (the old code parsed it every second
    // and drained evdev every 50 ms -- 20 idle wakeups/s in
    // the default configuration).
    const QString stamp=fileStamp(
        GlassWallpaper::sharedConfigPath());
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(stamp!=m_keyPrefStamp){
        m_keyPrefStamp=stamp;
        // Stamp-cached raw reads: the raw sharedGet form
        // re-parsed the whole INI three times per store change
        // (any Settings slider), bypassing sharedPrefRaw.
        const QVariant fnRaw=sharedPrefRaw(QStringLiteral(
            "customize/keyboard-press-fn-key-to"));
        const QString fnChoice=fnRaw.isValid()
            ? fnRaw.toString()
            : QStringLiteral("Show Emoji & Symbols");
        const QVariant shortcutRaw=sharedPrefRaw(QStringLiteral(
            "customize/keyboard-shortcut"));
        const QString shortcut=shortcutRaw.isValid()
            ? shortcutRaw.toString()
            : QStringLiteral("Press fn Twice");
        const QVariant a11y=sharedPrefRaw(QStringLiteral(
            "a11y/a11y-keyboard-press-the-fn-key-"
            "to-show-accessibility-controls"));
        // Security batch990: Privacy > Input Monitoring master
        // OFF = the watcher never opens a keyboard, whatever
        // the fn/dictation/tiling rows say; turning it off
        // live closes the fds below via closeModifierKeys().
        m_keyWatchActive=
            inputprivacy::inputMonitoringMasterOn()
            && (fnChoice!=QLatin1String("Do Nothing")
            || shortcut!=QLatin1String("Off")
            || a11y.toBool()
            || a11y.toString()==QLatin1String("true")
            || sharedPrefOn(
                   "desktop-dock-hold-option-while-"
                   "dragging-to-tile",false));
        if(!m_keyWatchActive){
            closeModifierKeys();
            m_keyTimer.stop();
            return;
        }
    }
    if(!m_keyWatchActive || !m_keyFds.isEmpty()){
        m_keyTimer.stop(); // watcher + notifiers cover it now
        return;
    }
    if(!m_keyTimer.isActive()) m_keyTimer.start(10000);
    // No readable keyboard yet: retry discovery at most every
    // 10 s instead of listing/opening /dev/input every second.
    if(now-m_keyDiscoveryAtMs<10000) return;
    m_keyDiscoveryAtMs=now;
    for(const QString& e:QDir(QStringLiteral("/dev/input"))
            .entryList({QStringLiteral("event*")},
                       QDir::AllEntries|QDir::System
                       |QDir::NoDotAndDotDot)){
        const int fd=::open(
            (QStringLiteral("/dev/input/")+e)
                .toUtf8().constData(),
            O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(fd<0) continue;
        unsigned char keyBits[(KEY_MAX+7)/8]={};
        const bool keys=
            ::ioctl(fd,EVIOCGBIT(EV_KEY,sizeof(keyBits)),
                    keyBits)>=0
            && (((keyBits[KEY_FN/8]>>(KEY_FN%8))&1)
                || ((keyBits[KEY_LEFTCTRL/8]
                     >>(KEY_LEFTCTRL%8))&1)
                || ((keyBits[KEY_LEFTALT/8]
                     >>(KEY_LEFTALT%8))&1));
        if(keys) watchModifierKey(fd);
        else ::close(fd);
    }
    drainModifierKeys(); // clear anything queued before the watch
    if(!m_keyFds.isEmpty()) m_keyTimer.stop();
#endif
}
// --- Hot Corners > Require modifier key ---
// KWin fires electric borders with no modifier and offers no
// modifier option, so while the row is on the borders are
// parked in the shared store (kwinrc set to None, KWin asked
// to reconfigure) and Wallpaper.qml fires the saved action
// only with Option held over the desktop corner. Turning the
// row off restores the parked borders verbatim.
bool SystemController::applyHotCornerModifier(){
    static const char* corners[4]={"TopLeft","TopRight",
                                   "BottomLeft","BottomRight"};
    const QString kwin=a11yConfigRoot()
        +QStringLiteral("/kwinrc");
    const bool require=sharedPrefOn(
        "hot-corners-require-modifier-key",false);
    bool ok=true, dirty=false;
    // One-time removal of the top-left hot corner (Pratik,
    // Dec 19 2026 VM verdict: pointing at the top-left opened
    // the grey KWin Overview). KWin defaults TopLeft to
    // Overview and existing ~/.config/kwinrc may carry it, so
    // clear it once -- including any parked saved value, or
    // turning Require-modifier off would restore it -- then
    // never touch the corner again: a corner the user later
    // sets deliberately in Settings > Hot Corners stands.
    // Mission Control keeps Meta+W via our own effect.
    const QString removedKey=QStringLiteral(
        "customize/hot-corner-topleft-removed");
    if(!GlassWallpaper::sharedGet(removedKey,QVariant())
            .toBool()){
        const QString current=iniGet(
            kwin,QStringLiteral("ElectricBorders"),
            QStringLiteral("TopLeft"));
        if(current!=QLatin1String("None")){
            ok=iniSet(kwin,QStringLiteral("ElectricBorders"),
                      QStringLiteral("TopLeft"),
                      QStringLiteral("None")) && ok;
            dirty=true;
        }
        GlassWallpaper::sharedSet(
            QStringLiteral("customize/hot-corners-saved-TopLeft"),
            QString());
        if(ok) GlassWallpaper::sharedSet(removedKey,true);
    }
    for(const char* c:corners){
        const QString corner=QLatin1String(c);
        const QString savedKey=QStringLiteral(
            "customize/hot-corners-saved-")+corner;
        const QString current=iniGet(
            kwin,QStringLiteral("ElectricBorders"),corner);
        if(require){
            if(!current.isEmpty()
               && current!=QLatin1String("None")){
                // Legacy stock value parks as Mission Control:
                // restoring "Overview" would resurrect the
                // grey stock effect (Dec 23 2026).
                GlassWallpaper::sharedSet(savedKey,
                    current==QLatin1String("Overview")
                        ? QStringLiteral("MissionControl")
                        : current);
                ok=iniSet(kwin,
                          QStringLiteral("ElectricBorders"),
                          corner,QStringLiteral("None")) && ok;
                dirty=true;
            }
        } else {
            const QString saved=GlassWallpaper::sharedGet(
                savedKey,QVariant()).toString();
            if(!saved.isEmpty()){
                // Mission Control has no KWin electric-border
                // action (the enum is stock-only): the border
                // stays None and the glass-mission-control-
                // edges script registers the corner instead.
                const bool mission=
                    saved==QLatin1String("MissionControl")
                    || saved==QLatin1String("Overview");
                ok=iniSet(kwin,
                          QStringLiteral("ElectricBorders"),
                          corner,
                          mission ? QStringLiteral("None")
                                  : saved) && ok;
                ok=iniSet(kwin,QStringLiteral(
                              "Script-glass-mission-control-edges"),
                          corner,
                          mission ? QStringLiteral("MissionControl")
                                  : QStringLiteral("None")) && ok;
                GlassWallpaper::sharedSet(savedKey,QString());
                dirty=true;
            }
        }
    }
    if(dirty) kwinReconfigure();
    return ok;
}
// --- Hold Option while dragging to tile ---
// KWin edge tiling has no modifier option, so while the row
// is on the user's ElectricBorderTiling choice is parked in
// the shared store and kwinrc follows Option held/released
// (evdev watcher above; needs input-group read access like
// the fn rows). Turning the row off restores the parked
// choice verbatim.
bool SystemController::applyHoldOptionTiling(){
    const QString kwin=a11yConfigRoot()
        +QStringLiteral("/kwinrc");
    const QString savedKey=QStringLiteral(
        "customize/tiling-saved-electric-border");
    const bool hold=sharedPrefOn(
        "desktop-dock-hold-option-while-dragging-to-tile",
        false);
    const QString current=iniGet(
        kwin,QStringLiteral("Windows"),
        QStringLiteral("ElectricBorderTiling"));
    bool ok=true;
    // batch877 F1: mirror the row + live Option state into the
    // glass-tile-manager script's kwinrc group -- the script
    // owns drag-to-edge tiling, so it must see the gate.
    // ElectricBorderTiling stays parked OFF while the row is
    // on (previously flipped on while Option was held, racing
    // the script's own preview/commit on release).
    ok=iniSet(kwin,QStringLiteral("Script-glass-tile-manager"),
              QStringLiteral("holdOption"),
              hold ? QStringLiteral("true")
                   : QStringLiteral("false")) && ok;
    ok=iniSet(kwin,QStringLiteral("Script-glass-tile-manager"),
              QStringLiteral("optionHeld"),
              (hold && m_optionHeld) ? QStringLiteral("true")
                                     : QStringLiteral("false")) && ok;
    if(hold){
        QString saved=GlassWallpaper::sharedGet(
            savedKey,QVariant()).toString();
        if(saved.isEmpty()){
            saved=current.isEmpty()
                ? QStringLiteral("true") : current;
            GlassWallpaper::sharedSet(savedKey,saved);
        }
        if(current!=QStringLiteral("false")){
            ok=iniSet(kwin,QStringLiteral("Windows"),
                      QStringLiteral("ElectricBorderTiling"),
                      QStringLiteral("false"));
        }
        kwinReconfigure();
    }else{
        m_optionHeld=false;
        const QString saved=GlassWallpaper::sharedGet(
            savedKey,QVariant()).toString();
        if(!saved.isEmpty()){
            if(current!=saved){
                ok=iniSet(kwin,QStringLiteral("Windows"),
                          QStringLiteral(
                              "ElectricBorderTiling"),saved);
                if(ok) kwinReconfigure();
            }
            GlassWallpaper::sharedSet(savedKey,QString());
        }
        // batch877 F1: script must re-read holdOption=false.
        kwinReconfigure();
    }
    return ok;
}
QString SystemController::noteOptionKey(bool held){
    if(!sharedPrefOn(
            "desktop-dock-hold-option-while-dragging-to-tile",
            false))
        return QStringLiteral("none");
    if(m_optionHeld==held)
        return held ? QStringLiteral("tiling-on")
                    : QStringLiteral("tiling-off");
    m_optionHeld=held;
    applyHoldOptionTiling();
    return held ? QStringLiteral("tiling-on")
                : QStringLiteral("tiling-off");
}
// --- Mission Control (replaces stock KWin Overview) ---
// Invocation contract with effects/glass-mission-control:
//   plugin Id        "glass-mission-control"
//   shortcut name    "Mission Control" (component kwin,
//                    default Meta+W; Ctrl+Up welcome too)
//   toggle           Effects.toggleEffect must activate /
//                    deactivate when no shortcut is registered
// Bare D-Bus messages with a hard timeout throughout: the old
// QDBusInterface path introspected synchronously and blocked
// the UI thread for as long as a hung KWin took to answer --
// a frozen desktop reads as a crash. 1.5 s worst case, then
// an honest false; the stock Overview is never a fallback.
static QDBusMessage missionDbusCall(const QString& service,
                                    const QString& path,
                                    const QString& iface,
                                    const QString& method,
                                    const QVariantList& args){
    QDBusMessage msg=QDBusMessage::createMethodCall(
        service,path,iface,method);
    if(!args.isEmpty()) msg.setArguments(args);
    return QDBusConnection::sessionBus().call(
        msg,QDBus::Block,1500);
}
bool SystemController::missionControl(){
    if(!QDBusConnection::sessionBus().isConnected())
        return false;
    // Coalesce double-fires (hot corner + edge script, key
    // auto-repeat): a second toggle inside 300 ms would open
    // and instantly close Mission Control.
    const qint64 now=QDateTime::currentMSecsSinceEpoch();
    if(now-m_lastMissionControlMs<300) return true;
    // Respect an explicit user disable of the plugin itself
    // (glass-mission-controlEnabled=false): loadEffect
    // would otherwise force-load a plugin the user turned off.
    const QString kwin=a11yConfigRoot()
        +QStringLiteral("/kwinrc");
    if(iniGet(kwin,QStringLiteral("Plugins"),
              QStringLiteral("glass-mission-controlEnabled"))
            ==QLatin1String("false"))
        return false;
    // Sync the blurred backdrop picture first (effect config
    // contract): the resolved desktop wallpaper -- custom
    // picture or the light/dark built-in -- as an absolute
    // path in kwinrc [Effect-glass-mission-control]
    // WallpaperPath. Only on change, then reconfigureEffect
    // so the running effect re-reads it before it shows.
    {
        const bool light=!GlassWallpaper::sharedGet(
            QStringLiteral("appearance/dark"),true).toBool();
        const QString path=QUrl(GlassWallpaper::resolveSource(
            false,light,QString())).toLocalFile();
        // Appearance rides the same sync (batch817): Dark/Light,
        // Clear/Tinted glassAlpha and the a11y flags from the
        // shared store, so the effect material matches the shell
        // (Clear truly clear, Light in Light, RT/IC/RM honoured)
        // instead of always painting a dark dashboard.
        const auto sharedBool=[](const QString& key,bool fallback){
            const QVariant v=GlassWallpaper::sharedGet(key,fallback);
            if(v.typeId()==QMetaType::Bool) return v.toBool();
            const QString s=v.toString().trimmed().toLower();
            if(s==QLatin1String("true")||s==QLatin1String("1"))
                return true;
            if(s==QLatin1String("false")||s==QLatin1String("0"))
                return false;
            return fallback;
        };
        double glassAlpha=GlassWallpaper::sharedGet(
            QStringLiteral("appearance/glassAlpha"),0.2).toDouble();
        if(!std::isfinite(glassAlpha)) glassAlpha=0.2;
        glassAlpha=qBound(0.0,glassAlpha,1.0);
        const QMap<QString,QString> want{
            {QStringLiteral("WallpaperPath"),path},
            {QStringLiteral("DarkAppearance"),
             light?QStringLiteral("false"):QStringLiteral("true")},
            {QStringLiteral("GlassAlpha"),
             QString::number(glassAlpha,'f',3)},
            {QStringLiteral("ReduceTransparency"),
             sharedBool(QStringLiteral("a11y/reduceTransparency"),
                        false)?QStringLiteral("true")
                             :QStringLiteral("false")},
            {QStringLiteral("IncreaseContrast"),
             sharedBool(QStringLiteral("a11y/a11y-display-increase-contrast"),
                        false)?QStringLiteral("true")
                             :QStringLiteral("false")},
            {QStringLiteral("ReduceMotion"),
             sharedBool(QStringLiteral("a11y/reduceMotion"),
                        false)?QStringLiteral("true")
                             :QStringLiteral("false")}};
        bool changed=false;
        for(auto it=want.cbegin();it!=want.cend();++it){
            if(it.key()==QLatin1String("WallpaperPath")
               && path.isEmpty())
                continue;
            if(iniGet(kwin,QStringLiteral(
                          "Effect-glass-mission-control"),
                      it.key())!=it.value()
               && iniSet(kwin,QStringLiteral(
                             "Effect-glass-mission-control"),
                         it.key(),it.value()))
                changed=true;
        }
        if(changed){
            missionDbusCall(
                QStringLiteral("org.kde.KWin"),
                QStringLiteral("/Effects"),
                QStringLiteral("org.kde.kwin.Effects"),
                QStringLiteral("reconfigureEffect"),
                {QStringLiteral("glass-mission-control")});
        }
    }
    const QString effect=QStringLiteral("glass-mission-control");
    QDBusMessage reply=missionDbusCall(
        QStringLiteral("org.kde.KWin"),
        QStringLiteral("/Effects"),
        QStringLiteral("org.kde.kwin.Effects"),
        QStringLiteral("isEffectLoaded"),{effect});
    const bool loaded=
        reply.type()!=QDBusMessage::ErrorMessage
        && !reply.arguments().isEmpty()
        && reply.arguments().first().toBool();
    if(!loaded && GlassCompat::coreUpdatePending()){
        // Loading the effect now would read post-update
        // code into the pre-update KWin (compatguard.h).
        qWarning() << "glass-shell: mission control load"
                      " deferred until restart (core update)";
        return false;
    }
    if(!loaded){
        reply=missionDbusCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Effects"),
            QStringLiteral("org.kde.kwin.Effects"),
            QStringLiteral("loadEffect"),{effect});
        if(reply.type()==QDBusMessage::ErrorMessage
           || reply.arguments().isEmpty()
           || !reply.arguments().first().toBool())
            return false; // effect missing/unsupported: honest
    }
    // Prefer the effect's own shortcut when registered (works
    // for declarative SceneEffect + ShortcutHandler and for
    // C++ effects alike); verify registration first, because
    // invokeShortcut on an unknown name is not a reliable
    // error. toggleEffect is the fallback for toggle-only
    // effects. Exactly one of the two fires.
    reply=missionDbusCall(
        QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QStringLiteral("shortcutNames"),{});
    const bool shortcutKnown=
        reply.type()!=QDBusMessage::ErrorMessage
        && !reply.arguments().isEmpty()
        && reply.arguments().first().toStringList().contains(
               QStringLiteral("Mission Control"));
    if(shortcutKnown){
        reply=missionDbusCall(
            QStringLiteral("org.kde.kglobalaccel"),
            QStringLiteral("/component/kwin"),
            QStringLiteral("org.kde.kglobalaccel.Component"),
            QStringLiteral("invokeShortcut"),
            {QStringLiteral("Mission Control")});
    }else{
        reply=missionDbusCall(
            QStringLiteral("org.kde.KWin"),
            QStringLiteral("/Effects"),
            QStringLiteral("org.kde.kwin.Effects"),
            QStringLiteral("toggleEffect"),{effect});
    }
    const bool ok=
        reply.type()!=QDBusMessage::ErrorMessage;
    if(ok) m_lastMissionControlMs=now;
    return ok;
}
bool SystemController::overview(){
    return missionControl();
}
bool SystemController::applyMissionControlDefaults(){
    const QString migratedKey=QStringLiteral(
        "customize/mission-control-migrated");
    if(GlassWallpaper::sharedGet(migratedKey,QVariant())
            .toBool())
        return true;
    const QString kwin=a11yConfigRoot()
        +QStringLiteral("/kwinrc");
    bool ok=true, dirty=false;
    auto setKey=[&](const QString& group,const QString& key,
                    const QString& value){
        if(iniGet(kwin,group,key)==value) return;
        ok=iniSet(kwin,group,key,value) && ok;
        dirty=true;
    };
    // Stock Overview off even when an old Settings gesture
    // toggle wrote overviewEnabled=true into the user file
    // (that overrides the /etc/xdg default). Our effect and
    // the corner-edge script on only when unset, so a choice
    // the user already made after updating stands.
    setKey(QStringLiteral("Plugins"),
           QStringLiteral("overviewEnabled"),
           QStringLiteral("false"));
    if(iniGet(kwin,QStringLiteral("Plugins"),
              QStringLiteral("glass-mission-controlEnabled"))
            .isEmpty())
        setKey(QStringLiteral("Plugins"),
               QStringLiteral("glass-mission-controlEnabled"),
               QStringLiteral("true"));
    if(iniGet(kwin,QStringLiteral("Plugins"),
              QStringLiteral(
                  "glass-mission-control-edgesEnabled"))
            .isEmpty())
        setKey(QStringLiteral("Plugins"),
               QStringLiteral(
                   "glass-mission-control-edgesEnabled"),
               QStringLiteral("true"));
    // Corners/touch edges still pointing at stock Overview
    // become Mission Control: border None (stock enum has no
    // custom action), action parked for modifier mode, and
    // the edge script told to register the corner.
    static const char* corners[4]={"TopLeft","TopRight",
                                   "BottomLeft","BottomRight"};
    for(const char* c:corners){
        const QString corner=QLatin1String(c);
        if(iniGet(kwin,QStringLiteral("ElectricBorders"),
                  corner)==QLatin1String("Overview")){
            setKey(QStringLiteral("ElectricBorders"),corner,
                   QStringLiteral("None"));
            setKey(QStringLiteral(
                       "Script-glass-mission-control-edges"),
                   corner,QStringLiteral("MissionControl"));
            GlassWallpaper::sharedSet(
                QStringLiteral("customize/hot-corners-saved-")
                    +corner,
                QStringLiteral("MissionControl"));
        }
        if(iniGet(kwin,QStringLiteral("TouchEdges"),corner)
                ==QLatin1String("Overview"))
            setKey(QStringLiteral("TouchEdges"),corner,
                   QStringLiteral("None"));
    }
    // KWin uses side names for touch swipes in addition to the
    // corner keys handled above. Preserve other assigned actions.
    for (const char* side : {"Top", "Right", "Bottom", "Left"}) {
        const QString key = QLatin1String(side);
        if (iniGet(kwin, QStringLiteral("TouchEdges"), key)
                == QLatin1String("Overview"))
            setKey(QStringLiteral("TouchEdges"), key, QStringLiteral("None"));
    }
    if(dirty) kwinReconfigure();
    if(ok) GlassWallpaper::sharedSet(migratedKey,true);
    return ok;
}
bool SystemController::tileFocusedWindow(const QString& zone){
    static const QHash<QString,QString> shortcuts={
        {QStringLiteral("left"),
         QStringLiteral("Window Quick Tile Left")},
        {QStringLiteral("right"),
         QStringLiteral("Window Quick Tile Right")},
        {QStringLiteral("top"),
         QStringLiteral("Window Quick Tile Top")},
        {QStringLiteral("bottom"),
         QStringLiteral("Window Quick Tile Bottom")},
        {QStringLiteral("top-left"),
         QStringLiteral("Window Quick Tile Top Left")},
        {QStringLiteral("top-right"),
         QStringLiteral("Window Quick Tile Top Right")},
        {QStringLiteral("bottom-left"),
         QStringLiteral("Window Quick Tile Bottom Left")},
        {QStringLiteral("bottom-right"),
         QStringLiteral("Window Quick Tile Bottom Right")},
        {QStringLiteral("maximize"),
         QStringLiteral("Window Maximize")},
        {QStringLiteral("centre"),
         QStringLiteral("Window Center")},
        {QStringLiteral("center"),
         QStringLiteral("Window Center")}};
    const QString name=shortcuts.value(zone.trimmed().toLower());
    if(name.isEmpty()
       || !QDBusConnection::sessionBus().isConnected())
        return false;
    const QDBusMessage reply=missionDbusCall(
        QStringLiteral("org.kde.kglobalaccel"),
        QStringLiteral("/component/kwin"),
        QStringLiteral("org.kde.kglobalaccel.Component"),
        QStringLiteral("invokeShortcut"),{name});
    return reply.type()!=QDBusMessage::ErrorMessage;
}
