#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
// Configures one lock surface for its output. LockScreen is
// instantiated per QScreen in Main.qml (multi-monitor: every
// output gets its own lock surface, hotplugged outputs included
// via Qt.application.screens), so surfaces are created after
// main.cpp's startup configure() pass -- the Instantiator calls
// configure() from onObjectAdded, before the surface can map
// on the wrong output or as a plain toplevel.
class LockSurfaces : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LockSurfaces)
    QML_SINGLETON
public:
    explicit LockSurfaces(QObject* parent = nullptr)
        : QObject(parent) {}
    Q_INVOKABLE void configure(QObject* window);
};
