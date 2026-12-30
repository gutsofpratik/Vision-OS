#pragma once
#include "personalinputbackend.h"
#include <QEventLoop>
#include <QTimer>

// The QML backend refreshes on a worker. A setter can invalidate its
// snapshot so process queued signals before inspecting the new state.
inline bool awaitRefresh(PersonalInputBackend& backend) {
    QEventLoop loop;
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&backend, &PersonalInputBackend::changed, &loop, &QEventLoop::quit);
    deadline.start(15000);
    backend.refresh();
    loop.exec();
    return deadline.isActive();
}
