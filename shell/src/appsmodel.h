#pragma once
#include <QAbstractListModel>
#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QVector>
#include <QVariantList>
struct AppEntry { QString name, exec, icon, comment, keywords, categories; bool terminal=false; };
// Scans XDG .desktop files; real installed apps only, nothing seeded.
// Icon names are resolved to real files (hicolor/pixmaps/Flatpak exports)
// at scan time so QML Image elements get a loadable path or "" (letter tile).
class AppsModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Apps)
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QVariantList dock READ dock NOTIFY countChanged)
public:
    enum Roles { NameRole=Qt::UserRole+1, ExecRole, IconRole, CommentRole, TerminalRole,
                 KeywordsRole, CategoriesRole };
    explicit AppsModel(QObject* parent=nullptr);
    int rowCount(const QModelIndex& = {}) const override { return m_apps.size(); }
    QVariant data(const QModelIndex& i, int role) const override;
    QHash<int,QByteArray> roleNames() const override;
    Q_INVOKABLE void reload();
    Q_INVOKABLE void refreshRunning() { emit countChanged(); }
    QVariantList dock() const;
    // Snapshot for search/launcher JS: [{index,name,exec,icon,comment,keywords,categories,terminal}]
    Q_INVOKABLE QVariantList entries() const;
    // Bounded filename search under the user's document folders (f: grammar).
    // Returns [{name,path,detail,isDir}]; empty query or no matches -> [].
    Q_INVOKABLE QVariantList searchFiles(const QString& query, int limit=8) const;
    Q_INVOKABLE bool openPath(const QString& path) const;
    Q_INVOKABLE bool launch(int row) const;
    Q_INVOKABLE bool launchExec(const QString& exec, bool terminal=false) const;
signals:
    void countChanged();
private:
    QString resolveIcon(const QString& icon);
    QVector<AppEntry> m_apps;
    QHash<QString,QString> m_iconCache;
};
