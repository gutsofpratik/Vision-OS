#include "systemcontroller.h"
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QMetaObject>
#include <QProcess>
#ifdef GLASS_HAVE_PAM
#include <security/pam_appl.h>
#include <cstdlib>
#include <string.h> // strdup for PAM responses
#include <pwd.h>
#include <thread>
#include <unistd.h>
#endif
SystemController::SystemController(QObject* p):QObject(p){refresh();}
bool SystemController::run(const QString& prog,const QStringList& args,QString* out) const {
    QProcess pr; pr.start(prog,args);
    if(!pr.waitForFinished(3000)) return false;
    if(out) *out=QString::fromUtf8(pr.readAllStandardOutput()).trimmed();
    return pr.exitStatus()==QProcess::NormalExit && pr.exitCode()==0;
}
QString SystemController::backlightDir() const {
    const QStringList entries=QDir(QStringLiteral("/sys/class/backlight"))
        .entryList(QDir::Dirs|QDir::NoDotAndDotDot);
    return entries.isEmpty() ? QString() : QStringLiteral("/sys/class/backlight/")+entries.first();
}
void SystemController::refresh(){
    QString o;
    m_wifiAvail=run(QStringLiteral("nmcli"),{QStringLiteral("radio"),QStringLiteral("wifi")},&o);
    if(m_wifiAvail) m_wifi=(o==QLatin1String("enabled")); else m_wifi=false;
    m_btAvail=run(QStringLiteral("bluetoothctl"),{QStringLiteral("show")},&o);
    if(m_btAvail) m_bt=o.contains(QStringLiteral("Powered: yes")); else m_bt=false;
    m_vol=-1; m_muted=false;
    if(run(QStringLiteral("wpctl"),{QStringLiteral("get-volume"),QStringLiteral("@DEFAULT_AUDIO_SINK@")},&o)){
        const QStringList p=o.split(QLatin1Char(' '));
        if(p.size()>=2) m_vol=qBound(0,qRound(p[1].toDouble()*100),100);
        m_muted=o.contains(QStringLiteral("[MUTED]"));
    }
    m_bright=-1;
    const QString bl=backlightDir();
    if(!bl.isEmpty()){
        QFile cur(bl+QStringLiteral("/brightness")), max(bl+QStringLiteral("/max_brightness"));
        if(cur.open(QIODevice::ReadOnly)&&max.open(QIODevice::ReadOnly)){
            const int maxVal=QString::fromUtf8(max.readAll()).trimmed().toInt();
            const int curVal=QString::fromUtf8(cur.readAll()).trimmed().toInt();
            if(maxVal>0) m_bright=qBound(0,qRound(100.0*curVal/maxVal),100);
        }
    }
    m_batt=-1;
    for(const QString& e: QDir(QStringLiteral("/sys/class/power_supply")).entryList(QDir::Dirs|QDir::NoDotAndDotDot)){
        QFile t(QStringLiteral("/sys/class/power_supply/%1/type").arg(e)), c(QStringLiteral("/sys/class/power_supply/%1/capacity").arg(e));
        if(t.open(QIODevice::ReadOnly)&&QString::fromUtf8(t.readAll()).trimmed()==QLatin1String("Battery")
           &&c.open(QIODevice::ReadOnly)){ m_batt=QString::fromUtf8(c.readAll()).trimmed().toInt(); break; }
    }
    emit changed();
}
bool SystemController::setWifi(bool on){ bool ok=run(QStringLiteral("nmcli"),{QStringLiteral("radio"),QStringLiteral("wifi"),on?QStringLiteral("on"):QStringLiteral("off")}); refresh(); return ok; }
bool SystemController::setBluetooth(bool on){ bool ok=run(QStringLiteral("bluetoothctl"),{QStringLiteral("power"),on?QStringLiteral("on"):QStringLiteral("off")}); refresh(); return ok; }
bool SystemController::setVolume(int pct){
    pct=qBound(0,pct,100);
    bool ok=run(QStringLiteral("wpctl"),{QStringLiteral("set-volume"),QStringLiteral("@DEFAULT_AUDIO_SINK@"),QStringLiteral("%1%").arg(pct)});
    refresh(); return ok;
}
bool SystemController::setMuted(bool muted){
    bool ok=run(QStringLiteral("wpctl"),{QStringLiteral("set-mute"),QStringLiteral("@DEFAULT_AUDIO_SINK@"),muted?QStringLiteral("1"):QStringLiteral("0")});
    refresh(); return ok;
}
bool SystemController::setBrightness(int pct){
    pct=qBound(5,pct,100); // floor: never drive the panel fully black from here
    bool ok=run(QStringLiteral("brightnessctl"),{QStringLiteral("-q"),QStringLiteral("set"),QStringLiteral("%1%").arg(pct)});
    if(!ok){
        // Direct sysfs write; succeeds only with write permission (video
        // group / udev rule). Failure is reported, never masked.
        const QString bl=backlightDir();
        if(!bl.isEmpty()){
            QFile max(bl+QStringLiteral("/max_brightness"));
            if(max.open(QIODevice::ReadOnly)){
                const int maxVal=QString::fromUtf8(max.readAll()).trimmed().toInt();
                QFile cur(bl+QStringLiteral("/brightness"));
                if(maxVal>0&&cur.open(QIODevice::WriteOnly|QIODevice::Truncate)){
                    const QByteArray raw=QByteArray::number(qMax(1,pct*maxVal/100));
                    ok=cur.write(raw)==raw.size();
                }
            }
        }
    }
    refresh(); return ok;
}
bool SystemController::copyText(const QString& text){
    QClipboard* clip=QGuiApplication::clipboard();
    if(!clip) return false;
    clip->setText(text);
    return true;
}
bool SystemController::lockSession(){ return run(QStringLiteral("loginctl"),{QStringLiteral("lock-session")}); }
QString SystemController::userName() const {
#ifdef GLASS_HAVE_PAM
    if(const passwd* pw=getpwuid(getuid()); pw&&pw->pw_name)
        return QString::fromUtf8(pw->pw_name);
#endif
    return qEnvironmentVariable("USER");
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
            emit changed();
            emit authFinished(ok,message);
        },Qt::QueuedConnection);
    }).detach();
#else
    Q_UNUSED(password);
#endif
}
