#include "appsmodel.h"
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>
#include <functional>
AppsModel::AppsModel(QObject* p):QAbstractListModel(p){reload();}
QHash<int,QByteArray> AppsModel::roleNames() const {
    return {{NameRole,"name"},{ExecRole,"exec"},{IconRole,"icon"},{CommentRole,"comment"},
            {TerminalRole,"terminal"},{KeywordsRole,"keywords"},{CategoriesRole,"categories"}};
}
QVariant AppsModel::data(const QModelIndex& i,int role) const {
    if(!i.isValid()||i.row()>=m_apps.size()) return {};
    const auto& a=m_apps[i.row()];
    switch(role){case NameRole:return a.name;case ExecRole:return a.exec;case IconRole:return a.icon;
    case CommentRole:return a.comment;case TerminalRole:return a.terminal;
    case KeywordsRole:return a.keywords;case CategoriesRole:return a.categories;default:return {};}
}
static QString listValue(const QVariant& v){
    // .desktop list keys (Keywords/Categories) arrive as QStringList or
    // semicolon-joined string depending on QSettings parsing.
    QString joined=v.canConvert<QStringList>() ? v.toStringList().join(QLatin1Char(' '))
                                                     : v.toString();
    return joined.replace(QLatin1Char(';'),QLatin1Char(' '));
}
QString AppsModel::resolveIcon(const QString& icon){
    if(icon.isEmpty()) return {};
    if(m_iconCache.contains(icon)) return m_iconCache.value(icon);
    QString found;
    if(icon.startsWith(QLatin1Char('/'))){
        if(QFile::exists(icon)) found=icon;
    } else {
        QString base=icon;
        for(const QString& ext:{QStringLiteral(".svg"),QStringLiteral(".png"),QStringLiteral(".xpm")})
            if(base.endsWith(ext)) base.chop(ext.size());
        const QString home=QDir::homePath();
        // MacTahoe (glass-icon-theme, locked Dec 18 2026) first,
        // then hicolor (org.glassos.* aliases also live there).
        const QStringList roots={QStringLiteral("/usr/share/icons/MacTahoe-dark"),
            QStringLiteral("/usr/share/icons/MacTahoe"),
            QStringLiteral("/usr/share/icons/MacTahoe-light"),
            home+QStringLiteral("/.local/share/icons/hicolor"),
            QStringLiteral("/usr/share/icons/hicolor"),
            QStringLiteral("/var/lib/flatpak/exports/share/icons/hicolor"),
            home+QStringLiteral("/.local/share/flatpak/exports/share/icons/hicolor")};
        const QStringList sizes={QStringLiteral("apps/scalable"),QStringLiteral("scalable/apps"),
            QStringLiteral("apps/32"),QStringLiteral("512x512/apps"),
            QStringLiteral("256x256/apps"),QStringLiteral("128x128/apps"),QStringLiteral("96x96/apps"),
            QStringLiteral("64x64/apps"),QStringLiteral("48x48/apps"),QStringLiteral("32x32/apps")};
        for(const QString& root:roots){
            for(const QString& size:sizes){
                for(const QString& ext:{QStringLiteral(".svg"),QStringLiteral(".png")}){
                    const QString candidate=root+QLatin1Char('/')+size+QLatin1Char('/')+base+ext;
                    if(QFile::exists(candidate)){ found=candidate; break; }
                }
                if(!found.isEmpty()) break;
            }
            if(!found.isEmpty()) break;
        }
        if(found.isEmpty()){
            for(const QString& ext:{QStringLiteral(".svg"),QStringLiteral(".png"),QStringLiteral(".xpm")}){
                const QString candidate=QStringLiteral("/usr/share/pixmaps/")+base+ext;
                if(QFile::exists(candidate)){ found=candidate; break; }
            }
        }
    }
    m_iconCache.insert(icon,found);
    return found;
}
void AppsModel::reload(){
    beginResetModel(); m_apps.clear(); m_iconCache.clear(); QSet<QString> seen;
    QStringList dirs=QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation);
    dirs << QStringLiteral("/usr/share/applications") << QStringLiteral("/var/lib/flatpak/exports/share/applications");
    for(const QString& d: dirs){
        for(const QString& f: QDir(d).entryList({QStringLiteral("*.desktop")},QDir::Files)){
            if(seen.contains(f)) continue; seen.insert(f);
            QSettings s(QDir(d).filePath(f),QSettings::IniFormat);
            s.beginGroup(QStringLiteral("Desktop Entry"));
            if(s.value(QStringLiteral("Type")).toString()!=QLatin1String("Application")) continue;
            if(s.value(QStringLiteral("NoDisplay")).toBool()||s.value(QStringLiteral("Hidden")).toBool()) continue;
            AppEntry a; a.name=s.value(QStringLiteral("Name")).toString();
            a.exec=s.value(QStringLiteral("Exec")).toString();
            a.icon=resolveIcon(s.value(QStringLiteral("Icon")).toString());
            a.comment=s.value(QStringLiteral("Comment")).toString();
            a.keywords=(listValue(s.value(QStringLiteral("Keywords")))+QLatin1Char(' ')
                        +s.value(QStringLiteral("GenericName")).toString()).trimmed();
            a.categories=listValue(s.value(QStringLiteral("Categories")));
            a.terminal=s.value(QStringLiteral("Terminal")).toBool();
            if(!a.name.isEmpty()&&!a.exec.isEmpty()) m_apps.push_back(a);
        }
    }
    std::sort(m_apps.begin(),m_apps.end(),[](const AppEntry&x,const AppEntry&y){return x.name.localeAwareCompare(y.name)<0;});
    endResetModel();
    emit countChanged();
}
QVariantList AppsModel::entries() const {
    QVariantList out;
    for(int i=0;i<m_apps.size();++i){
        const auto& a=m_apps[i];
        out.push_back(QVariantMap{{QStringLiteral("index"),i},{QStringLiteral("name"),a.name},
            {QStringLiteral("exec"),a.exec},{QStringLiteral("icon"),a.icon},
            {QStringLiteral("comment"),a.comment},{QStringLiteral("keywords"),a.keywords},
            {QStringLiteral("categories"),a.categories},{QStringLiteral("terminal"),a.terminal}});
    }
    return out;
}
QVariantList AppsModel::searchFiles(const QString& query,int limit) const {
    QVariantList out;
    const QString q=query.trimmed();
    if(q.isEmpty()||limit<=0) return out;
    QStringList roots;
    for(QStandardPaths::StandardLocation loc:{QStandardPaths::DocumentsLocation,
            QStandardPaths::DesktopLocation,QStandardPaths::DownloadLocation,
            QStandardPaths::PicturesLocation,QStandardPaths::MusicLocation,
            QStandardPaths::MoviesLocation,QStandardPaths::HomeLocation}){
        const QString p=QStandardPaths::writableLocation(loc);
        if(!p.isEmpty()&&!roots.contains(p)) roots << p;
    }
    // Bounded walk: depth <= 4, <= 8000 entries scanned, hidden skipped.
    // Filename match only; no content indexing is claimed anywhere.
    int scanned=0;
    const std::function<void(const QString&,int)> walk=[&](const QString& dir,int depth){
        if(depth>4||scanned>8000||out.size()>=limit) return;
        const QFileInfoList items=QDir(dir).entryInfoList(
            QDir::Files|QDir::Dirs|QDir::NoDotAndDotDot|QDir::Readable,QDir::DirsFirst|QDir::Name);
        for(const QFileInfo& item:items){
            if(scanned>8000||out.size()>=limit) return;
            ++scanned;
            if(item.fileName().startsWith(QLatin1Char('.'))) continue;
            if(item.fileName().contains(q,Qt::CaseInsensitive)){
                out.push_back(QVariantMap{{QStringLiteral("name"),item.fileName()},
