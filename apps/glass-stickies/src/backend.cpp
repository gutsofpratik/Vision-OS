#include "backend.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include "../../../common/glassprivatestore.h"
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    // Security batch1145: stickies.json is a local file that can
    // be hand-edited, corrupted, or planted. Opening any path
    // and readAll()ing it blocks forever on a FIFO and streams
    // unbounded from a device. Regular file only, bounded read
    // (Maps pins batch351 shape).
    constexpr qint64 kMaxStoreBytes = 4 * 1024 * 1024;
    const QString path = dataFile(name);
    if (!QFileInfo(path).isFile()) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.read(kMaxStoreBytes + 1);
    if (raw.size() > kMaxStoreBytes) return {};
    QJsonParseError e; auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) return {};
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Security batch1145: stickies.json is private note text. A
    // bare QFile WriteOnly|Truncate landed default-umask 0644
    // (other local accounts could read the notes wherever the
    // home directory is traversable; Passwords/Notes/Messages/
    // Contacts/Calendar/Mail/Browser/Reminders save 0600),
    // Truncate followed a planted symlink at the store path and
    // overwrote its target outside AppData, destroyed the
    // previous store before the write, and the write result was
    // ignored (fake ok). Drop the link first so the save lands
    // as a regular file here, write via QSaveFile checked, and
    // set 0600 on the open temp so the renamed store is
    // owner-only from birth (a pre-existing loose store
    // tightens on this save).
    const QString path = dataFile(name);
    if (!GlassPrivateStore::prepareSave(path)) return false;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray bytes =
        QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
} // namespace

namespace {
const QStringList& palette() {
    static const QStringList p = {QStringLiteral("#ffd60a"), QStringLiteral("#64d2ff"),
        QStringLiteral("#ff9f0a"), QStringLiteral("#30d158"),
        QStringLiteral("#ff6482"), QStringLiteral("#bf5af2")};
    return p;
}
} // namespace
StickiesBackend::StickiesBackend(QObject* parent) : QObject(parent) {
    m_stickies = loadList(QStringLiteral("stickies.json"));
    // Backend batch673 (testing564 F11): text edits debounce
    // instead of rewriting stickies.json on every keystroke.
    m_persistTimer.setSingleShot(true);
    m_persistTimer.setInterval(300);
    connect(&m_persistTimer, &QTimer::timeout, this,
            [this] { persist(); });
}
StickiesBackend::~StickiesBackend() {
    // Quitting inside the debounce window must not lose the
    // last keystrokes.
    if (m_dirty) persist();
}
void StickiesBackend::persist() {
    m_persistTimer.stop();
    m_dirty = false;
    m_error = saveList(QStringLiteral("stickies.json"), m_stickies) ? QString()
        : QStringLiteral("Could not write stickies.json in the app data folder.");
    emit changed();
}
void StickiesBackend::schedulePersist() {
    m_dirty = true;
    m_persistTimer.start(); // restart: 300 ms after last keystroke
}
QString StickiesBackend::createSticky() {
    QString id = newId();
    m_stickies.prepend(QVariantMap{{QStringLiteral("id"), id},
        {QStringLiteral("text"), QString()},
        {QStringLiteral("colour"), palette()[m_stickies.size() % palette().size()]}});
    persist(); return id;
}
void StickiesBackend::updateText(const QString& id, const QString& text) {
    for (QVariant& v : m_stickies) { QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            if (m.value(QStringLiteral("text")).toString() == text) return;
            m[QStringLiteral("text")] = text; v = m;
            emit changed(); // card text follows typing at once
            schedulePersist();
            return; } }
    // Unknown id: nothing changed, so never rewrite the store
    // (batch673) -- a stale in-memory list must not clobber an
    // external change to stickies.json.
}
void StickiesBackend::cycleColour(const QString& id) {
    for (QVariant& v : m_stickies) { QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            int i = int(palette().indexOf(m.value(QStringLiteral("colour")).toString()));
            m[QStringLiteral("colour")] = palette()[(i + 1) % palette().size()];
            v = m; persist(); return; } }
    // Unknown id: leave the store untouched (batch673).
}
void StickiesBackend::removeSticky(const QString& id) {
    for (int i = 0; i < m_stickies.size(); ++i)
        if (m_stickies[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_stickies.removeAt(i); persist(); return; }
    // Unknown id: leave the store untouched (batch673).
}
