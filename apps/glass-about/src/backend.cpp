#include "backend.h"
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QMap>
#include <QRegularExpression>
#include <QScreen>
#include <QSet>
#include <QStorageInfo>
#include <QStringList>
#include <QSysInfo>
#include <QThread>
#include <QVariantMap>
#include <pwd.h>
#include <unistd.h>

namespace {
QString readFile(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return QString();
    return QString::fromUtf8(f.readAll());
}
QString readFirstMatch(const QString& path, const QRegularExpression& re) {
    QRegularExpressionMatch m = re.match(readFile(path));
    return m.hasMatch() ? m.captured(1).trimmed() : QString();
}
QString formatBytes(qint64 bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1000.0 && u < 4) { v /= 1000.0; ++u; }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ')
        + QString::fromLatin1(units[u]);
}
QString orUnknown(const QString& s) {
    return s.isEmpty() ? QStringLiteral("(unknown)") : s;
}
// /etc/os-release KEY="value" pairs.
QMap<QString, QString> osRelease() {
    QMap<QString, QString> out;
    const QString text = readFile(QStringLiteral("/etc/os-release"));
    for (const QString& line : text.split(QLatin1Char('\n'))) {
        int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        QString v = line.mid(eq + 1).trimmed();
        if (v.size() >= 2 && v.startsWith(QLatin1Char('"'))
            && v.endsWith(QLatin1Char('"')))
            v = v.mid(1, v.size() - 2);
        out.insert(line.left(eq).trimmed(), v);
    }
    return out;
}
// GPU(s) from DRM sysfs: vendor/device PCI ids, named where the vendor
// is well known; the raw ids stay visible when the model is unknown
// (no pci.ids database is bundled, so models are never guessed).
QStringList gpuList() {
    static const QMap<QString, QString> vendors = {
        {QStringLiteral("0x10de"), QStringLiteral("NVIDIA")},
        {QStringLiteral("0x8086"), QStringLiteral("Intel")},
        {QStringLiteral("0x1002"), QStringLiteral("AMD")},
        {QStringLiteral("0x1af4"), QStringLiteral("Virtio (virtual GPU)")},
        {QStringLiteral("0x1234"), QStringLiteral("QEMU/Bochs (virtual GPU)")},
        {QStringLiteral("0x15ad"), QStringLiteral("VMware (virtual GPU)")},
        {QStringLiteral("0x1b36"), QStringLiteral("QEMU (virtual GPU)")},
        {QStringLiteral("0x1414"), QStringLiteral("Microsoft Hyper-V (virtual GPU)")},
    };
    QStringList out;
    QDir drm(QStringLiteral("/sys/class/drm"));
    const QStringList cards = drm.entryList(
        {QStringLiteral("card*")}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& card : cards) {
        QString base = drm.filePath(card) + QStringLiteral("/device/");
        QString vendor = readFile(base + QStringLiteral("vendor")).trimmed().toLower();
        QString device = readFile(base + QStringLiteral("device")).trimmed().toLower();
        if (vendor.isEmpty()) continue;
        QString name = vendors.value(vendor);
        QString ids = QStringLiteral("PCI ") + vendor + QLatin1Char(':') + device;
        out << (name.isEmpty() ? ids : name + QStringLiteral(" (") + ids
                                            + QLatin1Char(')'));
    }
    return out;
}
QString uptimeText() {
    QString raw = readFile(QStringLiteral("/proc/uptime")).split(QLatin1Char(' ')).first();
    bool ok = false;
    double secs = raw.toDouble(&ok);
    if (!ok) return QString();
    qint64 s = qint64(secs);
    qint64 d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
    if (d > 0)
        return QStringLiteral("%1 d %2 h %3 min").arg(d).arg(h).arg(m);
    if (h > 0)
        return QStringLiteral("%1 h %2 min").arg(h).arg(m);
    return QStringLiteral("%1 min").arg(m);
}
QString batteryText() {
    QDir ps(QStringLiteral("/sys/class/power_supply"));
    const QStringList entries = ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& e : entries) {
        QString base = ps.filePath(e) + QLatin1Char('/');
        if (readFile(base + QStringLiteral("type")).trimmed()
            != QStringLiteral("Battery"))
            continue;
        QString cap = readFile(base + QStringLiteral("capacity")).trimmed();
        QString status = readFile(base + QStringLiteral("status")).trimmed();
        if (cap.isEmpty()) continue;
        return cap + QStringLiteral("%")
            + (status.isEmpty() ? QString()
                                : QStringLiteral(" (") + status + QLatin1Char(')'));
    }
    return QStringLiteral("No battery detected (desktop or virtual machine)");
}
} // namespace

AboutBackend::AboutBackend(QObject* parent) : QObject(parent) { refresh(); }

void AboutBackend::refresh() {
    m_info.clear();
    m_sections.clear();
    QString currentSection;
    QVariantList currentRows;
    auto flushSection = [this, &currentSection, &currentRows] {
        if (!currentSection.isEmpty() && !currentRows.isEmpty())
            m_sections << QVariantMap{
                {QStringLiteral("title"), currentSection},
                {QStringLiteral("rows"), currentRows}};
        currentRows.clear();
    };
    auto section = [&flushSection, &currentSection](const QString& title) {
        flushSection();
        currentSection = title;
    };
    auto add = [this, &currentSection, &currentRows](
                   const QString& label, const QString& value) {
        QVariantMap row{{QStringLiteral("section"), currentSection},
                        {QStringLiteral("label"), label},
                        {QStringLiteral("value"), orUnknown(value)}};
        m_info << row;
        currentRows << row;
    };

    // ---- Identity ----------------------------------------------------
    QMap<QString, QString> osr = osRelease();
    m_onGlassOS = osr.value(QStringLiteral("ID")) == QStringLiteral("glassos");
    const QString glassVersion = QStringLiteral("0.1.0");
    m_osName = m_onGlassOS ? QStringLiteral("Vision OS by Open Horizon Lab")
                           : osr.value(QStringLiteral("NAME"),
                                       QSysInfo::prettyProductName());
    m_osVersion = m_onGlassOS
        ? QStringLiteral("Version ") + glassVersion
              + (osr.value(QStringLiteral("BUILD_ID")).isEmpty()
                     ? QString()
                     : QStringLiteral(" (") + osr.value(QStringLiteral("BUILD_ID"))
                           + QLatin1Char(')'))
        : QStringLiteral("Vision OS ") + glassVersion
              + QStringLiteral(" development build on ") + m_osName;
    m_deviceName = QSysInfo::machineHostName();

    section(QStringLiteral("OVERVIEW"));
    add(QStringLiteral("Vision OS by Open Horizon Lab"), QStringLiteral("openhorizonlab.org"));
    add(QStringLiteral("Vision OS version"),
        glassVersion + (m_onGlassOS ? QString()
                                    : QStringLiteral(" (development build)")));
    add(QStringLiteral("Operating system"),
        osr.value(QStringLiteral("PRETTY_NAME"), QSysInfo::prettyProductName()));
    add(QStringLiteral("Device name"), m_deviceName);
    QString model = readFile(QStringLiteral("/sys/devices/virtual/dmi/id/product_name")).trimmed();
    if (model.isEmpty())
        model = readFirstMatch(
            QStringLiteral("/proc/device-tree/model"),
