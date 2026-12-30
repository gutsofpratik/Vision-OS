#include "backend.h"
#include "appcount.h"
#include "osrelease.h"
#include <cmath>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QGuiApplication>
#include <QMap>
#include <QRegularExpression>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStringList>
#include <QSysInfo>
#include <QThread>
#include <QTimer>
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
    // Backend batch964: the unit was chosen before rounding, so
    // a size just under a boundary printed in the smaller unit
    // as "1000.0 KB" / "1000.0 MB" / "1000.0 GB" (999,999 B,
    // 999.96 MB, ~1 TB) instead of promoting to "1.0 MB" etc.
    // Promote when the one-decimal rounding reaches 1000.0;
    // EB tops the list so the PB boundary promotes too.
    const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB", "EB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1000.0 && u < 6) { v /= 1000.0; ++u; }
    if (u > 0 && u < 6 && std::round(v * 10.0) >= 10000.0) {
        v /= 1000.0;
        ++u;
    }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ')
        + QString::fromLatin1(units[u]);
}
QString orUnknown(const QString& s) {
    return s.isEmpty() ? QStringLiteral("(unknown)") : s;
}
// batch717 F10: display labels translate, English stays the stable
// key (tree expansion/selection never key off translated text).
QString trLabel(const QString& s) {
    return QCoreApplication::translate("AboutBackend", s.toUtf8().constData());
}
// /etc/os-release KEY=value pairs (quoting rules in osrelease.h;
// backend batch543: single-quoted ID='glassos' used to miss).
QMap<QString, QString> osRelease() {
    return parseOsRelease(readFile(QStringLiteral("/etc/os-release")));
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

AboutBackend::AboutBackend(QObject* parent) : QObject(parent) {
    // Full sysinfo sweep (recursive font count, .desktop
    // counts, USB/net walks) after first paint, not in ctor
    // binding evaluation (perf Dec 23). refresh() emits
    // changed(), so rows populate when it lands.
    QTimer::singleShot(0, this, [this] { if (m_summary.isEmpty()) refresh(); });
}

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
                        {QStringLiteral("key"), label},
                        {QStringLiteral("label"), trLabel(label)},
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
    if (!m_onGlassOS)
        add(QStringLiteral("Base system"),
            osr.value(QStringLiteral("PRETTY_NAME"),
                      QSysInfo::prettyProductName()));
    add(QStringLiteral("Device name"), m_deviceName);
    QString model = readFile(QStringLiteral("/sys/devices/virtual/dmi/id/product_name")).trimmed();
    if (model.isEmpty())
        model = readFirstMatch(
            QStringLiteral("/proc/device-tree/model"),
            QRegularExpression(QStringLiteral("^(.+)$")));
    if (!model.isEmpty() && model != QStringLiteral("To Be Filled By O.E.M."))
        add(QStringLiteral("Device model"), model);
    add(QStringLiteral("Kernel"),
        QSysInfo::kernelType() + QLatin1Char(' ') + QSysInfo::kernelVersion());
    add(QStringLiteral("Uptime"), uptimeText());

    // ---- Processor & graphics ----------------------------------------
    section(QStringLiteral("PROCESSOR & GRAPHICS"));
    QString cpuInfo = readFile(QStringLiteral("/proc/cpuinfo"));
    QString cpu = readFirstMatch(
        QStringLiteral("/proc/cpuinfo"),
        QRegularExpression(QStringLiteral("^model name\\s*:\\s*(.+)$"),
                           QRegularExpression::MultilineOption));
    if (cpu.isEmpty()) // ARM boards often use "Model" / Hardware instead
        cpu = readFirstMatch(
            QStringLiteral("/proc/cpuinfo"),
            QRegularExpression(QStringLiteral("^(?:Model|Hardware)\\s*:\\s*(.+)$"),
                               QRegularExpression::MultilineOption));
    cpu = cpu.simplified();
    m_chip = cpu;
    for (const QString& suffix : {QStringLiteral(" Processor"),
                                  QStringLiteral(" CPU")})
        if (m_chip.endsWith(suffix)) m_chip.chop(suffix.size());
    add(QStringLiteral("Processor"), cpu);
    // Physical cores: unique (physical id, core id) pairs when present.
    QSet<QString> cores;
    QString phys, core;
    for (const QString& line : cpuInfo.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("physical id")))
            phys = line.section(QLatin1Char(':'), 1).trimmed();
        else if (line.startsWith(QStringLiteral("core id"))) {
            core = line.section(QLatin1Char(':'), 1).trimmed();
            cores.insert(phys + QLatin1Char('/') + core);
        }
    }
    int threads = QThread::idealThreadCount();
    add(QStringLiteral("CPU cores"),
        cores.isEmpty()
            ? QStringLiteral("%1 threads").arg(threads)
            : QStringLiteral("%1 cores · %2 threads")
                  .arg(cores.size()).arg(threads));
    QString maxFreq = readFile(QStringLiteral(
        "/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq")).trimmed();
    if (!maxFreq.isEmpty())
        add(QStringLiteral("CPU max frequency"),
            QString::number(maxFreq.toDouble() / 1000000.0, 'f', 2)
                + QStringLiteral(" GHz"));
    add(QStringLiteral("CPU architecture"), QSysInfo::currentCpuArchitecture());
    QStringList gpus = gpuList();
    m_graphics = gpus.isEmpty() ? QStringLiteral("(unknown)") : gpus.first();
    add(QStringLiteral("Graphics"),
        gpus.isEmpty() ? QStringLiteral("Not reported")
                       : gpus.join(QStringLiteral("\n")));

    // ---- Memory & storage ---------------------------------------------
    section(QStringLiteral("MEMORY & STORAGE"));
    auto memKb = [](const QString& key) -> qint64 {
        QString v = readFirstMatch(
            QStringLiteral("/proc/meminfo"),
            QRegularExpression(QStringLiteral("^") + key
                                   + QStringLiteral(":\\s*(\\d+)\\s*kB"),
                               QRegularExpression::MultilineOption));
        return v.isEmpty() ? -1 : v.toLongLong();
    };
    qint64 memTotal = memKb(QStringLiteral("MemTotal"));
    qint64 memAvail = memKb(QStringLiteral("MemAvailable"));
    qint64 swapTotal = memKb(QStringLiteral("SwapTotal"));
    if (memTotal > 0) {
        m_memory = formatBytes(memTotal * 1024) + QStringLiteral(" RAM");
        qint64 used = memAvail >= 0 ? memTotal - memAvail : -1;
        m_memFraction = used >= 0 ? double(used) / double(memTotal) : -1;
        m_memoryDetail = used >= 0
            ? formatBytes(used * 1024) + QStringLiteral(" used of ")
                  + formatBytes(memTotal * 1024) + QStringLiteral(" · ")
                  + formatBytes(memAvail * 1024) + QStringLiteral(" available")
            : formatBytes(memTotal * 1024) + QStringLiteral(" total");
        add(QStringLiteral("Memory (RAM)"), m_memoryDetail);
    } else {
        m_memory = QStringLiteral("(unknown)");
        m_memoryDetail.clear();
        m_memFraction = -1;
        add(QStringLiteral("Memory (RAM)"), QString());
    }
    if (swapTotal > 0)
        add(QStringLiteral("Swap"), formatBytes(swapTotal * 1024));

    QStorageInfo root(QStringLiteral("/"));
    if (root.isValid() && root.bytesTotal() > 0) {
        qint64 used = root.bytesTotal() - root.bytesAvailable();
        m_storageFraction = double(used) / double(root.bytesTotal());
        m_storage = formatBytes(root.bytesTotal()) + QStringLiteral(" storage");
        m_storageDetail = formatBytes(used) + QStringLiteral(" used of ")
            + formatBytes(root.bytesTotal()) + QStringLiteral(" · ")
            + formatBytes(root.bytesAvailable()) + QStringLiteral(" available");
        add(QStringLiteral("Storage"), m_storageDetail);
        QString fs = QString::fromUtf8(root.fileSystemType());
        if (!fs.isEmpty())
            add(QStringLiteral("File system"), fs);
    } else {
        m_storage = QStringLiteral("(unknown)");
        m_storageDetail.clear();
        m_storageFraction = -1;
        add(QStringLiteral("Storage"), QString());
    }
    QStorageInfo home(QDir::homePath());
    if (home.isValid() && home.bytesTotal() > 0
        && home.rootPath() != root.rootPath())
        add(QStringLiteral("Home volume"),
            formatBytes(home.bytesTotal() - home.bytesAvailable())
                + QStringLiteral(" used of ")
                + formatBytes(home.bytesTotal()));

    // ---- Display & power ----------------------------------------------
    section(QStringLiteral("DISPLAY & POWER"));
    const QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.isEmpty()) {
        add(QStringLiteral("Display"), QStringLiteral("No display detected"));
    } else {
        for (int i = 0; i < screens.size(); ++i) {
            QScreen* s = screens.at(i);
            QSize px = s->size() * s->devicePixelRatio();
            QString label = screens.size() > 1
                ? QStringLiteral("Display %1").arg(i + 1)
                : QStringLiteral("Display");
            QString value = QStringLiteral("%1 × %2").arg(px.width()).arg(px.height());
            if (s->refreshRate() > 0)
                value += QStringLiteral(" · %1 Hz")
                             .arg(QString::number(s->refreshRate(), 'f', 0));
            if (!s->name().isEmpty())
                value += QStringLiteral(" · ") + s->name();
            add(label, value);
        }
    }
    add(QStringLiteral("Battery"), batteryText());

    // ---- Software -------------------------------------------------------
    section(QStringLiteral("SOFTWARE"));
    add(QStringLiteral("Qt version"), QString::fromLatin1(qVersion()));
    QString session = qEnvironmentVariable("XDG_SESSION_TYPE");
    add(QStringLiteral("Session"), session.isEmpty()
                                       ? QStringLiteral("(not set)") : session);
    QString user = qEnvironmentVariable("USER");
    if (user.isEmpty()) user = qEnvironmentVariable("LOGNAME");
    if (user.isEmpty()) {
        if (const passwd* pw = getpwuid(getuid()))
            user = QString::fromUtf8(pw->pw_name);
    }
    add(QStringLiteral("Signed-in user"), user);
    add(QStringLiteral("Home folder"), QDir::homePath());
    flushSection();

    // ---- System Information tree ------------------------------------
    // Hardware / Network / Software with expandable children, every
    // value read live from /proc, /sys or the filesystem. No serial
    // numbers, MAC or IP addresses are collected.
    m_tree.clear();
    QMap<QString, QVariantMap> byLabel;
    for (const QVariant& v : m_info) {
        QVariantMap r = v.toMap();
        byLabel.insert(r.value(QStringLiteral("key")).toString(), r);
    }
    // translateLabel=false for device-controlled names (interfaces).
    auto row = [](const QString& label, const QString& value,
                  bool translateLabel = true) {
        return QVariantMap{{QStringLiteral("key"), label},
                           {QStringLiteral("label"),
                            translateLabel ? trLabel(label) : label},
                           {QStringLiteral("value"), orUnknown(value)}};
    };
    auto rows = [&byLabel](const QStringList& labels) {
        QVariantList out;
        for (const QString& l : labels)
            if (byLabel.contains(l)) {
                QVariantMap r = byLabel.value(l);
                out << QVariantMap{{QStringLiteral("key"), l},
                    {QStringLiteral("label"),
                     r.value(QStringLiteral("label")).toString()},
                    {QStringLiteral("value"),
                     r.value(QStringLiteral("value")).toString()}};
            }
        return out;
    };
    auto node = [](const QString& name, const QVariantList& r,
                   const QVariantList& children = QVariantList()) {
        return QVariantMap{{QStringLiteral("key"), name},
                           {QStringLiteral("name"), trLabel(name)},
                           {QStringLiteral("rows"), r},
                           {QStringLiteral("children"), children}};
    };
    // USB / PCI device counts + names from sysfs.
    QStringList usbNames;
    {
        QDir usb(QStringLiteral("/sys/bus/usb/devices"));
        for (const QString& e : usb.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QString product = readFile(usb.filePath(e)
                                       + QStringLiteral("/product")).trimmed();
            if (!product.isEmpty()) usbNames << product;
        }
    }
    int pciCount = QDir(QStringLiteral("/sys/bus/pci/devices"))
                       .entryList(QDir::Dirs | QDir::NoDotAndDotDot).size();
    // Network interfaces: name + link state only (no MAC/IP).
    QVariantList netRows, wifiRows;
    int wifiCount = 0;
    {
        QDir net(QStringLiteral("/sys/class/net"));
        for (const QString& e : net.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QString base = net.filePath(e) + QLatin1Char('/');
            QString state = readFile(base + QStringLiteral("operstate")).trimmed();
            bool wireless = QDir(base + QStringLiteral("wireless")).exists();
            netRows << row(e, (state.isEmpty() ? QStringLiteral("unknown state")
                                               : state)
                                  + (wireless ? QStringLiteral(" · Wi-Fi")
                                              : QString()), false);
            if (wireless) { ++wifiCount;
                wifiRows << row(e, state.isEmpty()
                                       ? QStringLiteral("unknown state") : state,
                                false); }
        }
        if (netRows.isEmpty())
            netRows << row(QStringLiteral("Interfaces"),
                           QStringLiteral("None found"));
        if (wifiRows.isEmpty())
            wifiRows << row(QStringLiteral("Wi-Fi"),
                            QStringLiteral("No wireless interface detected"));
    }
    // Installed applications (.desktop files) + fonts, counted live.
    // Batch698: one count per desktop id, highest-priority dir
    // first, NoDisplay/Hidden helpers excluded (appcount.h) --
    // summing the three dirs double-counted shadowed entries.
    const int appCount = countInstalledApps({
        QDir::homePath() + QStringLiteral("/.local/share/applications"),
        QStringLiteral("/usr/local/share/applications"),
        QStringLiteral("/usr/share/applications")});
    int fontCount = 0;
    {
        QDirIterator it(QStringLiteral("/usr/share/fonts"),
                        {QStringLiteral("*.ttf"), QStringLiteral("*.otf"),
                         QStringLiteral("*.ttc")},
                        QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) { it.next(); ++fontCount; }
    }
    QString biosVendor = readFile(
        QStringLiteral("/sys/devices/virtual/dmi/id/bios_vendor")).trimmed();
    QString biosVersion = readFile(
        QStringLiteral("/sys/devices/virtual/dmi/id/bios_version")).trimmed();
    QVariantList hwOverview = rows({QStringLiteral("Device name"),
                                    QStringLiteral("Device model"),
                                    QStringLiteral("Processor"),
                                    QStringLiteral("CPU cores"),
                                    QStringLiteral("CPU max frequency"),
                                    QStringLiteral("Memory (RAM)"),
                                    QStringLiteral("Graphics"),
                                    QStringLiteral("Storage")});
    if (!biosVendor.isEmpty() || !biosVersion.isEmpty())
        hwOverview << row(QStringLiteral("Firmware (BIOS/UEFI)"),
                          (biosVendor + QLatin1Char(' ') + biosVersion).trimmed());
    // batch717 F4: every collected display, not a hard-coded three.
    QStringList displayLabels{QStringLiteral("Graphics")};
    for (const QString& k : byLabel.keys())
        if (k == QStringLiteral("Display")
            || k.startsWith(QStringLiteral("Display ")))
            displayLabels << k;
    QVariantList displayRows = rows(displayLabels);
    QVariantList usbRows;
    usbRows << row(QStringLiteral("USB devices"),
                   usbNames.isEmpty()
                       ? QStringLiteral("None named")
                       : QString::number(usbNames.size())
                             + QStringLiteral(" named device(s)"));
    for (const QString& n : usbNames.mid(0, 12))
        usbRows << row(QStringLiteral("Device"), n);
    m_tree << node(QStringLiteral("Hardware"), hwOverview, QVariantList{
        node(QStringLiteral("Processor"),
             rows({QStringLiteral("Processor"), QStringLiteral("CPU cores"),
                   QStringLiteral("CPU max frequency"),
                   QStringLiteral("CPU architecture")})),
        node(QStringLiteral("Graphics/Displays"), displayRows),
        node(QStringLiteral("Memory"),
             rows({QStringLiteral("Memory (RAM)"), QStringLiteral("Swap")})),
        node(QStringLiteral("Storage"),
             rows({QStringLiteral("Storage"),
                   QStringLiteral("File system"),
                   QStringLiteral("Home volume")})),
        node(QStringLiteral("Power"),
             rows({QStringLiteral("Battery"), QStringLiteral("Uptime")})),
        node(QStringLiteral("USB"), usbRows),
        node(QStringLiteral("PCI"),
             QVariantList{row(QStringLiteral("PCI devices"),
                              pciCount > 0
                                  ? QString::number(pciCount)
                                        + QStringLiteral(" devices")
                                  : QStringLiteral("None found"))}),
    });
    QVariantList netOverview{
        row(QStringLiteral("Interfaces"),
            QString::number(netRows.size())),
        row(QStringLiteral("Wi-Fi"),
            wifiCount == 0 ? QStringLiteral("None")
                : QString::number(wifiCount))};
    m_tree << node(QStringLiteral("Network"), netOverview, QVariantList{
        node(QStringLiteral("Interfaces"), netRows),
        node(QStringLiteral("Wi-Fi"), wifiRows),
    });
    QVariantList swOverview = rows({QStringLiteral("Vision OS version"),
                                    QStringLiteral("Base system"),
                                    QStringLiteral("Kernel"),
                                    QStringLiteral("Qt version"),
                                    QStringLiteral("Uptime")});
    m_tree << node(QStringLiteral("Software"), swOverview, QVariantList{
        node(QStringLiteral("Applications"),
             QVariantList{row(QStringLiteral("Installed applications"),
                              QString::number(appCount)
                                  + QStringLiteral(" installed"))}),
        node(QStringLiteral("Fonts"),
             QVariantList{row(QStringLiteral("Font files"),
                              QString::number(fontCount)
                                  + QStringLiteral(" font files"))}),
        node(QStringLiteral("Session"),
             rows({QStringLiteral("Signed-in user"),
                   QStringLiteral("Session"),
                   QStringLiteral("Home folder")})),
    });

    // Copyable support report (same facts, plain text, timestamped).
    QStringList lines;
    lines << QStringLiteral("Vision OS — About this device");
    lines << QStringLiteral("Generated: ")
                 + QDateTime::currentDateTime().toString(
                       QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    QString lastSection;
    for (const QVariant& v : m_info) {
        QVariantMap row = v.toMap();
        QString sec = row.value(QStringLiteral("section")).toString();
        if (sec != lastSection) {
            lines << QString() << sec;
            lastSection = sec;
        }
        lines << row.value(QStringLiteral("label")).toString()
                     + QStringLiteral(": ")
                     + row.value(QStringLiteral("value")).toString();
    }
    m_summary = lines.join(QLatin1Char('\n'));
    emit changed();
}

bool AboutBackend::copyText(const QString& text) {
    if (m_summary.isEmpty()) refresh();
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip || text.isEmpty()) return false;
    clip->setText(text);
    return true;
}

bool AboutBackend::copySummary() {
    if (m_summary.isEmpty()) refresh();
    QClipboard* clip = QGuiApplication::clipboard();
    if (!clip) return false;
    clip->setText(m_summary);
    return true;
}

QVariant AboutBackend::saveSummary() {
    if (m_summary.isEmpty()) refresh();
    QString dir = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (dir.isEmpty()) dir = QDir::homePath() + QStringLiteral("/Documents");
    if (!QDir().mkpath(dir))
        return QVariantMap{{QStringLiteral("ok"), false},
                {QStringLiteral("path"), QString()},
                {QStringLiteral("error"),
                 QStringLiteral("Could not create folder %1.").arg(dir)}};
    // NewOnly + suffix walk: an existing report is never overwritten,
    // even if another save lands between the check and the write.
    for (int n = 1; n < 1000; ++n) {
        const QString name = n == 1
            ? QStringLiteral("Vision OS System Report.txt")
            : QStringLiteral("Vision OS System Report %1.txt").arg(n);
        const QString path = QDir(dir).filePath(name);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly
                    | QIODevice::Text)) {
            // Security batch846: a planted DANGLING symlink at
            // the report name is taken too -- NewOnly refuses
            // to write through it, but QFileInfo::exists()
            // follows the link and calls the name free, which
            // failed the whole save instead of advancing.
            if (QFileInfo::exists(path)
                || QFileInfo(path).isSymLink())
                continue; // taken; try next
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("path"), QString()},
                    {QStringLiteral("error"),
                     QStringLiteral("Could not write %1: %2")
                         .arg(path, f.errorString())}};
        }
        const QByteArray bytes =
            (m_summary + QLatin1Char('\n')).toUtf8();
        if (f.write(bytes) != bytes.size() || !f.flush()) {
            const QString why = f.errorString();
            f.close();
            QFile::remove(path); // no partial report left behind
            return QVariantMap{{QStringLiteral("ok"), false},
                    {QStringLiteral("path"), QString()},
                    {QStringLiteral("error"),
                     QStringLiteral("Could not write %1: %2")
                         .arg(path, why)}};
        }
        return QVariantMap{{QStringLiteral("ok"), true},
                {QStringLiteral("path"), path},
                {QStringLiteral("error"), QString()}};
    }
    return QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("path"), QString()},
            {QStringLiteral("error"),
             QStringLiteral("Too many saved reports in %1 — "
                            "move some aside first.").arg(dir)}};
}
