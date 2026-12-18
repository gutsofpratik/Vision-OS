#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QSettings>
// Tiny QSettings bridge for QML (widget layout etc.). Qt.labs.settings is
// not present in every Qt install we compile against, so persistence goes
// through C++ QSettings like the rest of the shell. Org/app names are set
// in main.cpp, so values land in ~/.config/GlassOS/glass-shell.conf.
class ShellPrefs : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShellPrefs)
    QML_SINGLETON
public:
    explicit ShellPrefs(QObject* parent = nullptr) : QObject(parent) {}
    Q_INVOKABLE QString getString(const QString& key, const QString& fallback) const {
        return QSettings().value(key, fallback).toString();
    }
    Q_INVOKABLE void setString(const QString& key, const QString& value) {
        QSettings settings;
        settings.setValue(key, value);
        settings.sync();
    }
};
