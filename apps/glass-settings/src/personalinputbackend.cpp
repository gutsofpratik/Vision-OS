#include "personalinputbackend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QVector>

// See personalinputbackend.h for the store each row writes. The ini
// helpers mirror SettingsBackend's (same files, same format) but are
// local to this pair so neither backend depends on the other.

static QString configDir() {
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return cfg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config")
                         : cfg;
}
static QString iniGet(const QString& path, const QString& section,
                      const QString& key, const QString& fallback) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return fallback;
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    bool in = false;
    for (const QString& raw :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            in = line == header;
            continue;
        }
        if (!in) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && line.left(eq).trimmed() == key)
            return line.mid(eq + 1).trimmed();
    }
    return fallback;
}
static bool writeText(const QString& path, const QString& content,
                      QString& error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(content.toUtf8()) < 0 || !f.commit()) {
        error = QObject::tr("Could not write %1: %2")
                    .arg(path, f.errorString());
        return false;
    }
    return true;
}
static bool iniSet(const QString& path, const QString& section,
                   const QString& key, const QString& value,
                   QString& error) {
    QStringList lines;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly))
        lines = QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'));
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    int headerAt = -1, sectionEnd = lines.size(), keyAt = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (headerAt < 0 && line == header) headerAt = i;
            else if (headerAt >= 0) { sectionEnd = i; break; }
            continue;
        }
        if (headerAt >= 0) {
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq > 0 && line.left(eq).trimmed() == key) keyAt = i;
        }
    }
    const QString entry = key + QLatin1Char('=') + value;
    if (keyAt >= 0) lines[keyAt] = entry;
    else if (headerAt >= 0) lines.insert(sectionEnd, entry);
    else {
        if (!lines.isEmpty() && !lines.last().isEmpty())
            lines << QString();
        lines << header << entry;
    }
    QString content = lines.join(QLatin1Char('\n'));
    if (!content.endsWith(QLatin1Char('\n'))) content += QLatin1Char('\n');
    return writeText(path, content, error);
}
static bool asBool(const QString& v, bool fallback) {
    return v.isEmpty() ? fallback
                       : v.toLower() == QStringLiteral("true");
}
// KWin reads kwinrc/kcminputrc on reconfigure; if it is not running
// the stored value applies at next sign-in (rows say so).
static void kwinReconfigure() {
    // Detached and silenced: no session bus / no KWin is a normal
    // state (value applies at next sign-in), not a pane error.
    QProcess p;
    p.setProgram(QStringLiteral("busctl"));
    p.setArguments({QStringLiteral("--user"), QStringLiteral("call"),
                    QStringLiteral("org.kde.KWin"),
                    QStringLiteral("/KWin"),
                    QStringLiteral("org.kde.KWin"),
                    QStringLiteral("reconfigure")});
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    qint64 pid = 0;
    p.startDetached(&pid);
}

struct InputDevice {
    QString name, section;
    bool touchpad = false, mouse = false;
};
static QVector<InputDevice> inputDevices() {
    // Same fixture hook SettingsBackend uses for its device rows.
    QString path = qEnvironmentVariable("GLASS_SETTINGS_PROC_INPUT");
    if (path.isEmpty())
        path = QStringLiteral("/proc/bus/input/devices");
    QFile f(path);
    QVector<InputDevice> out;
    if (!f.open(QIODevice::ReadOnly)) return out;
    InputDevice cur;
    int vendor = 0, product = 0;
    QString handlers;
    auto flush = [&] {
        if (cur.name.isEmpty()) return;
        const QString lower = cur.name.toLower();
        cur.touchpad = lower.contains(QStringLiteral("touchpad"))
            || lower.contains(QStringLiteral("trackpad"))
            || lower.contains(QStringLiteral("glidepoint"))
            || lower.contains(QStringLiteral("touch pad"));
        cur.mouse = !cur.touchpad
            && handlers.contains(QStringLiteral("mouse"))
            && !lower.contains(QStringLiteral("keyboard"));
        if (cur.touchpad || cur.mouse) {
            cur.section = QStringLiteral("Libinput][%1][%2][%3")
                              .arg(vendor).arg(product).arg(cur.name);
            out.append(cur);
        }
        cur = InputDevice(); vendor = product = 0; handlers.clear();
    };
    for (const QString& line :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        if (line.trimmed().isEmpty()) { flush(); continue; }
        if (line.startsWith(QStringLiteral("I:"))) {
            static const QRegularExpression vre(
                QStringLiteral("Vendor=([0-9a-fA-F]+)"));
            static const QRegularExpression pre(
                QStringLiteral("Product=([0-9a-fA-F]+)"));
            vendor = vre.match(line).captured(1).toInt(nullptr, 16);
            product = pre.match(line).captured(1).toInt(nullptr, 16);
        } else if (line.startsWith(QStringLiteral("N: Name="))) {
            cur.name = line.mid(8).trimmed();
            if (cur.name.startsWith(QLatin1Char('"'))
                && cur.name.endsWith(QLatin1Char('"')))
                cur.name = cur.name.mid(1, cur.name.size() - 2);
        } else if (line.startsWith(QStringLiteral("H: Handlers="))) {
            handlers = line.mid(12).trimmed();
        }
    }
    flush();
    return out;
}
static QString kcmPath() {
    return configDir() + QStringLiteral("/kcminputrc");
}
static QString kwinPath() {
    return configDir() + QStringLiteral("/kwinrc");
}
static bool writeDeviceValue(bool touchpad, const QString& key,
                             const QString& value, QString& error) {
    bool any = false;
    for (const InputDevice& d : inputDevices()) {
        if (d.touchpad != touchpad) continue;
        any = true;
        if (!iniSet(kcmPath(), d.section, key, value, error))
            return false;
    }
    if (!any) {
        error = touchpad
            ? QObject::tr("No trackpad was found on this computer, "
                          "so there is nothing to apply this to.")
            : QObject::tr("No mouse was found on this computer, so "
                          "there is nothing to apply this to.");
        return false;
    }
    return true;
}
static QString deviceValue(bool touchpad, const QString& key,
                           const QString& fallback) {
    for (const InputDevice& d : inputDevices()) {
        if (d.touchpad != touchpad) continue;
        const QString v = iniGet(kcmPath(), d.section, key, QString());
        if (!v.isEmpty()) return v;
    }
    return fallback;
}

PersonalInputBackend::PersonalInputBackend(QObject* parent)
    : QObject(parent) {
    readAll();
}
void PersonalInputBackend::fail(const QString& message) {
    m_error = message;
    readAll();
    emit changed();
}
void PersonalInputBackend::refresh() {
    readAll();
    emit changed();
}

static QString cornerLabel(const QString& value) {
    if (value.isEmpty() || value == QStringLiteral("None"))
        return QStringLiteral("—");
    if (value == QStringLiteral("Overview")) return QStringLiteral("Overview");
    if (value == QStringLiteral("KRunner")
        || value == QStringLiteral("ApplicationLauncher"))
        return QStringLiteral("Search");
    if (value == QStringLiteral("ShowDesktop"))
        return QStringLiteral("Desktop");
    if (value == QStringLiteral("LockScreen"))
        return QStringLiteral("Lock Screen");
    return value; // unknown KWin action, shown verbatim
}
static QString cornerValue(const QString& label) {
    if (label == QStringLiteral("Overview")) return QStringLiteral("Overview");
    if (label == QStringLiteral("Search")) return QStringLiteral("KRunner");
    if (label == QStringLiteral("Desktop")) return QStringLiteral("ShowDesktop");
    if (label == QStringLiteral("Lock Screen")) return QStringLiteral("LockScreen");
    return QStringLiteral("None");
}
static QString localeOf(const QString& key) {
    return iniGet(configDir() + QStringLiteral("/plasma-localerc"),
                  QStringLiteral("Formats"), key, QString());
}

void PersonalInputBackend::readAll() {
    const QString kwin = kwinPath();
    const bool lamp = asBool(iniGet(kwin, QStringLiteral("Plugins"),
                                    QStringLiteral("magiclampEnabled"),
                                    QString()), false);
    const bool scale = asBool(iniGet(kwin, QStringLiteral("Plugins"),
                                     QStringLiteral("minimizeanimationEnabled"),
                                     QString()), true);
    m_minimiseEffect = lamp ? tr("Genie")
                            : scale ? tr("Scale") : tr("Scale");
    const QString dbl = iniGet(kwin, QStringLiteral("Windows"),
                               QStringLiteral("TitlebarDoubleClickCommand"),
                               QStringLiteral("Maximize"));
    m_titlebarDoubleClick = dbl == QStringLiteral("Maximize") ? tr("Zoom")
        : dbl == QStringLiteral("Minimize") ? tr("Minimise")
        : dbl == QStringLiteral("None") ? tr("Do Nothing") : dbl;
    m_tiling = asBool(iniGet(kwin, QStringLiteral("Windows"),
                             QStringLiteral("ElectricBorderTiling"),
                             QString()), true);
    m_recentMax = iniGet(configDir() + QStringLiteral("/kdeglobals"),
                         QStringLiteral("RecentDocuments"),
                         QStringLiteral("MaxEntries"),
                         QStringLiteral("10"));
    const QString overview = iniGet(
        configDir() + QStringLiteral("/kglobalshortcutsrc"),
        QStringLiteral("kwin"), QStringLiteral("Overview"), QString());
    const QString binding = overview.section(QLatin1Char(','), 0, 0).trimmed();
    m_overviewShortcut = binding.isEmpty()
        ? tr("Meta+W (KWin default)")
        : binding == QStringLiteral("none") ? tr("Not bound") : binding;
    static const char* corners[4] = {"TopLeft", "TopRight",
                                     "BottomLeft", "BottomRight"};
    for (int i = 0; i < 4; ++i)
        m_hotCorners[i] = cornerLabel(iniGet(
            kwin, QStringLiteral("ElectricBorders"),
            QString::fromLatin1(corners[i]), QString()));

    const QString lang = localeOf(QStringLiteral("LANG"));
    m_localeRegion = lang.startsWith(QStringLiteral("en_IN")) ? tr("India")
        : lang.startsWith(QStringLiteral("en_US")) ? tr("United States")
        : lang.startsWith(QStringLiteral("en_GB")) ? tr("United Kingdom")
        : lang.isEmpty() ? tr("India") : lang;
    QString measure = localeOf(QStringLiteral("LC_MEASUREMENT"));
    if (measure.isEmpty()) measure = lang;
    m_localeTemperature = measure.startsWith(QStringLiteral("en_US"))
        ? QStringLiteral("°F") : QStringLiteral("°C");
    m_localeMeasurement = measure.startsWith(QStringLiteral("en_US"))
        ? tr("US") : measure.startsWith(QStringLiteral("en_GB"))
        ? tr("UK") : tr("Metric");
    QString numeric = localeOf(QStringLiteral("LC_NUMERIC"));
    if (numeric.isEmpty()) numeric = lang;
    m_localeNumberFormat = numeric.startsWith(QStringLiteral("en_US"))
        ? QStringLiteral("100,000") : QStringLiteral("1,00,000");
    const int weekStart = iniGet(configDir() + QStringLiteral("/kdeglobals"),
                                 QStringLiteral("Locale"),
                                 QStringLiteral("WeekStartDay"),
                                 QStringLiteral("1")).toInt();
    m_localeFirstDay = weekStart == 7 ? tr("Sunday")
        : weekStart == 6 ? tr("Saturday") : tr("Monday");

    // Test hook (inert when unset): point dictionary checks at a
    // fixture tree instead of /usr/share.
    QString share = qEnvironmentVariable("GLASS_SETTINGS_SHARE_ROOT");
    if (share.isEmpty()) share = QStringLiteral("/usr/share");
    auto dictState = [&share](const QStringList& names) {
        for (const QString& n : names)
            if (QFile::exists(share + QStringLiteral("/hunspell/") + n))
                return QObject::tr("Installed");
        return QObject::tr("Not installed");
    };
    m_dictEnglish = dictState({QStringLiteral("en_IN.dic"),
                               QStringLiteral("en_US.dic"),
                               QStringLiteral("en_GB.dic")});
    m_dictHindi = dictState({QStringLiteral("hi_IN.dic")});
    m_dictMarathi = dictState({QStringLiteral("mr_IN.dic")});
    m_thesaurus = QDir(share + QStringLiteral("/mythes"))
                      .entryList({QStringLiteral("th_*.dat")},
                                 QDir::Files).isEmpty()
        ? tr("Not installed") : tr("Installed");

    const QStringList options =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("Options"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    const bool altWin = options.contains(QStringLiteral("altwin:swap_alt_win"));
    const bool ctrlAlt = options.contains(QStringLiteral("ctrl:swap_lalt_lctl"));
    const bool ctrlWin = options.contains(QStringLiteral("ctrl:swap_lwin_lctl"));
    m_modifierControl = ctrlWin ? tr("Command (swap)")
        : ctrlAlt ? tr("Option (swap)") : tr("Control");
    m_modifierOption = altWin ? tr("Command (swap)")
        : ctrlAlt ? tr("Control (swap)") : tr("Option");
    m_modifierCommand = altWin ? tr("Option (swap)")
        : ctrlWin ? tr("Control (swap)") : tr("Command");
    m_autoSwitchLayout =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("SwitchingPolicy"),
               QStringLiteral("Global")) != QStringLiteral("Global");
    m_inputLayouts = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                            QStringLiteral("LayoutList"), QString());
    if (m_inputLayouts.isEmpty())
        m_inputLayouts = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                                QStringLiteral("Layout"), QString());
    if (m_inputLayouts.isEmpty()) m_inputLayouts = tr("System default");

    const bool clickfinger = asBool(
        deviceValue(true, QStringLiteral("ClickMethodClickfinger"),
                    QString()), true);
    const bool areas = asBool(
        deviceValue(true, QStringLiteral("ClickMethodAreas"),
                    QString()), false);
    m_trackpadSecondary = areas && !clickfinger
        ? tr("Click in bottom-right corner")
        : clickfinger ? tr("Click or tap with two fingers") : tr("Off");
    m_mouseSide = asBool(deviceValue(false, QStringLiteral("LeftHanded"),
                                     QString()), false)
        ? tr("Click on right side") : tr("Click on left side");
    m_middleEmulation = asBool(
        deviceValue(false, QStringLiteral("MiddleButtonEmulation"),
                    QString()), false);

    // No pinned user default in ~/.cups/lpoptions = CUPS manages it.
    m_manageDefaultPrinter = true;
    QFile lp(QDir::homePath() + QStringLiteral("/.cups/lpoptions"));
    if (lp.open(QIODevice::ReadOnly))
        for (const QString& line :
             QString::fromUtf8(lp.readAll()).split(QLatin1Char('\n')))
            if (line.trimmed().startsWith(QStringLiteral("Default ")))
                m_manageDefaultPrinter = false;
}

// One verified config write: set, re-read through readAll(), and
// fail loudly if the confirmed value is not the chosen label.
void PersonalInputBackend::setMinimiseEffect(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool genie = label == tr("Genie");
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Plugins"),
                QStringLiteral("magiclampEnabled"),
                genie ? QStringLiteral("true") : QStringLiteral("false"),
                error)
        || !iniSet(kwinPath(), QStringLiteral("Plugins"),
                   QStringLiteral("minimizeanimationEnabled"),
                   genie ? QStringLiteral("false") : QStringLiteral("true"),
                   error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_minimiseEffect != label)
        fail(tr("Minimise effect was set to %1, but kwinrc still "
                "reports %2.").arg(label, m_minimiseEffect));
    else emit changed();
}
void PersonalInputBackend::setTitlebarDoubleClick(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("Zoom") ? QStringLiteral("Maximize")
        : label == tr("Minimise") ? QStringLiteral("Minimize")
                                  : QStringLiteral("None");
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Windows"),
                QStringLiteral("TitlebarDoubleClickCommand"), value,
                error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_titlebarDoubleClick != label)
        fail(tr("Title-bar double-click was set to %1, but kwinrc "
                "still reports %2.").arg(label, m_titlebarDoubleClick));
    else emit changed();
}
void PersonalInputBackend::setTiling(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Windows"),
                QStringLiteral("ElectricBorderTiling"),
                on ? QStringLiteral("true") : QStringLiteral("false"),
                error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_tiling != on)
        fail(tr("Edge tiling did not re-read as written in kwinrc."));
    else emit changed();
}
void PersonalInputBackend::setRecentMax(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/kdeglobals"),
                QStringLiteral("RecentDocuments"),
                QStringLiteral("MaxEntries"), label, error)) {
        fail(error); return;
    }
    readAll();
    if (m_recentMax != label)
        fail(tr("Recent count was set to %1, but kdeglobals still "
                "reports %2.").arg(label, m_recentMax));
    else emit changed();
}
void PersonalInputBackend::setHotCorner(const QString& corner,
                                        const QString& label) {
    m_error.clear(); m_status.clear();
    const QString key = corner == QStringLiteral("topLeft")
            ? QStringLiteral("TopLeft")
        : corner == QStringLiteral("topRight")
            ? QStringLiteral("TopRight")
        : corner == QStringLiteral("bottomLeft")
            ? QStringLiteral("BottomLeft")
            : QStringLiteral("BottomRight");
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("ElectricBorders"), key,
                cornerValue(label), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    const QString now = corner == QStringLiteral("topLeft")
            ? m_hotCorners[0]
        : corner == QStringLiteral("topRight") ? m_hotCorners[1]
        : corner == QStringLiteral("bottomLeft") ? m_hotCorners[2]
                                                 : m_hotCorners[3];
    if (now != label)
        fail(tr("Hot corner was set to %1, but kwinrc still "
                "reports %2.").arg(label, now));
    else emit changed();
}

static bool setLocaleKey(const QString& key, const QString& value,
                         QString& error) {
    return iniSet(configDir() + QStringLiteral("/plasma-localerc"),
                  QStringLiteral("Formats"), key, value, error);
}
void PersonalInputBackend::setLocaleRegion(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("United States")
            ? QStringLiteral("en_US.UTF-8")
        : label == tr("United Kingdom") ? QStringLiteral("en_GB.UTF-8")
                                        : QStringLiteral("en_IN.UTF-8");
    QString error;
    if (!setLocaleKey(QStringLiteral("LANG"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeRegion != label)
        fail(tr("Region was set to %1, but plasma-localerc still "
                "reports %2.").arg(label, m_localeRegion));
    else emit changed();
}
void PersonalInputBackend::setLocaleTemperature(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!setLocaleKey(QStringLiteral("LC_MEASUREMENT"),
                      label == QStringLiteral("°F")
                          ? QStringLiteral("en_US.UTF-8")
                          : QStringLiteral("en_IN.UTF-8"), error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeTemperature != label)
        fail(tr("Temperature unit did not re-read as written in "
                "plasma-localerc."));
    else emit changed();
}
void PersonalInputBackend::setLocaleMeasurement(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("US")
            ? QStringLiteral("en_US.UTF-8")
        : label == tr("UK") ? QStringLiteral("en_GB.UTF-8")
                            : QStringLiteral("en_IN.UTF-8");
    QString error;
    if (!setLocaleKey(QStringLiteral("LC_MEASUREMENT"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeMeasurement != label)
        fail(tr("Measurement system did not re-read as written in "
                "plasma-localerc."));
    else emit changed();
}
void PersonalInputBackend::setLocaleNumberFormat(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!setLocaleKey(QStringLiteral("LC_NUMERIC"),
                      label == QStringLiteral("100,000")
                          ? QStringLiteral("en_US.UTF-8")
                          : QStringLiteral("en_IN.UTF-8"), error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeNumberFormat != label)
        fail(tr("Number format did not re-read as written in "
                "plasma-localerc."));
    else emit changed();
}
void PersonalInputBackend::setLocaleFirstDay(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("Sunday") ? QStringLiteral("7")
        : label == tr("Saturday") ? QStringLiteral("6")
                                  : QStringLiteral("1");
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/kdeglobals"),
                QStringLiteral("Locale"),
                QStringLiteral("WeekStartDay"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeFirstDay != label)
        fail(tr("First day of week did not re-read as written in "
                "kdeglobals."));
    else emit changed();
}

void PersonalInputBackend::setModifier(const QString& which,
                                       const QString& label) {
    m_error.clear(); m_status.clear();
    static const QString altWin = QStringLiteral("altwin:swap_alt_win");
    static const QString ctrlAlt = QStringLiteral("ctrl:swap_lalt_lctl");
    static const QString ctrlWin = QStringLiteral("ctrl:swap_lwin_lctl");
    QStringList options =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("Options"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    // Drop every swap involving this key, then add the chosen one;
    // unrelated options (Caps Lock etc.) are preserved.
    if (which == QStringLiteral("control")) {
        options.removeAll(ctrlAlt); options.removeAll(ctrlWin);
        if (label == tr("Command (swap)")) {
            options.removeAll(altWin); options << ctrlWin;
        } else if (label == tr("Option (swap)")) options << ctrlAlt;
    } else if (which == QStringLiteral("option")) {
        options.removeAll(altWin); options.removeAll(ctrlAlt);
        if (label == tr("Command (swap)")) {
            options.removeAll(ctrlWin); options << altWin;
        } else if (label == tr("Control (swap)")) options << ctrlAlt;
    } else {
        options.removeAll(altWin); options.removeAll(ctrlWin);
        if (label == tr("Option (swap)")) {
            options.removeAll(ctrlAlt); options << altWin;
        } else if (label == tr("Control (swap)")) options << ctrlWin;
    }
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("Options"),
                options.join(QLatin1Char(',')), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    const QString now = which == QStringLiteral("control")
            ? m_modifierControl
        : which == QStringLiteral("option") ? m_modifierOption
                                            : m_modifierCommand;
    if (now != label)
        fail(tr("Modifier was set to %1, but kcminputrc still "
                "reports %2.").arg(label, now));
    else emit changed();
}
void PersonalInputBackend::setAutoSwitchLayout(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("SwitchingPolicy"),
                on ? QStringLiteral("Application")
                   : QStringLiteral("Global"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_autoSwitchLayout != on)
        fail(tr("Input-source switching did not re-read as written "
                "in kcminputrc."));
    else emit changed();
}
void PersonalInputBackend::addInputLayout(const QString& label) {
    m_error.clear(); m_status.clear();
    static const QVector<QPair<QString, QString>> layouts = {
        {tr("English (US)"), QStringLiteral("us")},
        {tr("English (UK)"), QStringLiteral("gb")},
        {tr("English (India)"), QStringLiteral("in")},
        {tr("German"), QStringLiteral("de")},
        {tr("French"), QStringLiteral("fr")},
        {tr("Spanish"), QStringLiteral("es")},
        {tr("Italian"), QStringLiteral("it")},
        {tr("Japanese"), QStringLiteral("jp")},
    };
    QString code;
    for (const auto& l : layouts)
        if (l.first == label) code = l.second;
    if (code.isEmpty()) {
        fail(tr("Unknown input source: %1").arg(label));
        return;
    }
    QStringList list =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("LayoutList"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (list.isEmpty()) {
        const QString one = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                                   QStringLiteral("Layout"), QString());
        if (!one.isEmpty()) list << one;
    }
    if (list.contains(code)) {
        m_status = tr("%1 is already an input source.").arg(label);
        readAll(); emit changed(); return;
    }
    list << code;
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("Use"), QStringLiteral("true"), error)
        || !iniSet(kcmPath(), QStringLiteral("Keyboard"),
                   QStringLiteral("LayoutList"),
                   list.join(QLatin1Char(',')), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (!m_inputLayouts.split(QLatin1Char(',')).contains(code))
        fail(tr("%1 was added, but kcminputrc still reports %2.")
                 .arg(label, m_inputLayouts));
    else {
        m_status = tr("%1 added — switch input sources from the "
                      "keyboard.").arg(label);
        emit changed();
    }
}
void PersonalInputBackend::setTrackpadSecondary(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool finger = label == tr("Click or tap with two fingers");
    const bool areas = label == tr("Click in bottom-right corner");
    QString error;
    if (!writeDeviceValue(true, QStringLiteral("ClickMethodClickfinger"),
                          finger ? QStringLiteral("true")
                                 : QStringLiteral("false"), error)
        || !writeDeviceValue(true, QStringLiteral("ClickMethodAreas"),
                             areas ? QStringLiteral("true")
                                   : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_trackpadSecondary != label)
        fail(tr("Secondary click was set to %1, but kcminputrc "
                "still reports %2.").arg(label, m_trackpadSecondary));
    else emit changed();
}
void PersonalInputBackend::setMouseSide(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!writeDeviceValue(false, QStringLiteral("LeftHanded"),
                          label == tr("Click on right side")
                              ? QStringLiteral("true")
                              : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_mouseSide != label)
        fail(tr("Mouse buttons were set to %1, but kcminputrc "
                "still reports %2.").arg(label, m_mouseSide));
    else emit changed();
}
void PersonalInputBackend::setMiddleEmulation(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!writeDeviceValue(false,
                          QStringLiteral("MiddleButtonEmulation"),
                          on ? QStringLiteral("true")
                             : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_middleEmulation != on)
        fail(tr("Middle-button emulation did not re-read as "
                "written in kcminputrc."));
    else emit changed();
}
void PersonalInputBackend::setManageDefaultPrinter(bool on) {
    m_error.clear(); m_status.clear();
    const QString path = QDir::homePath()
        + QStringLiteral("/.cups/lpoptions");
    if (on) {
        // Unpin the user default; CUPS then manages it (system
        // default / last used). Other lpoptions lines stay.
        QStringList kept;
        QFile in(path);
        if (in.open(QIODevice::ReadOnly))
            for (const QString& line :
                 QString::fromUtf8(in.readAll())
                     .split(QLatin1Char('\n')))
                if (!line.trimmed().startsWith(
                        QStringLiteral("Default ")))
                    kept << line;
        QString error;
        if (!writeText(path, kept.join(QLatin1Char('\n')), error)) {
            fail(error); return;
        }
    } else {
        // Pin the current default as the user default, confirmed
        // by lpoptions writing it back to ~/.cups/lpoptions.
        QProcess lpstat;
        lpstat.start(QStringLiteral("lpstat"),
                     {QStringLiteral("-d")});
        if (!lpstat.waitForFinished(5000)
            || lpstat.exitCode() != 0) {
            fail(tr("lpstat could not report a default printer to "
                    "pin: %1")
                     .arg(QString::fromUtf8(
                              lpstat.readAllStandardError()).trimmed()));
            return;
        }
        const QString out =
            QString::fromUtf8(lpstat.readAllStandardOutput());
        const QString printer =
            out.section(QLatin1Char(':'), 1).trimmed()
               .section(QLatin1Char(' '), 0, 0);
        if (printer.isEmpty()
            || out.contains(QStringLiteral("no system default"))) {
            fail(tr("There is no default printer to pin yet — "
                    "choose one above first."));
            return;
        }
        QProcess lpoptions;
        lpoptions.start(QStringLiteral("lpoptions"),
                        {QStringLiteral("-d"), printer});
        if (!lpoptions.waitForFinished(5000)
            || lpoptions.exitCode() != 0) {
            fail(tr("lpoptions could not pin %1: %2")
                     .arg(printer,
                          QString::fromUtf8(
                              lpoptions.readAllStandardError())
                              .trimmed()));
            return;
        }
    }
    readAll();
    if (m_manageDefaultPrinter != on)
        fail(tr("Default-printer management did not re-read as "
                "written in ~/.cups/lpoptions."));
    else emit changed();
}
void PersonalInputBackend::resetDefaultApps() {
    m_error.clear(); m_status.clear();
    const QString path = configDir() + QStringLiteral("/mimeapps.list");
    QStringList kept;
    bool inDefaults = false, removed = false;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly)) {
        for (const QString& line :
             QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QLatin1Char('['))) {
                inDefaults = t == QStringLiteral("[Default Applications]");
                if (inDefaults) { removed = true; continue; }
            } else if (inDefaults) {
                if (!t.isEmpty()) removed = true;
                continue;
            }
            kept << line;
        }
    }
    QString error;
    if (removed && !writeText(path, kept.join(QLatin1Char('\n')), error)) {
        fail(error); return;
    }
    const QString check = iniGet(path,
                                 QStringLiteral("Default Applications"),
                                 QStringLiteral("x-scheme-handler/http"),
                                 QString());
    readAll();
    if (!check.isEmpty())
        fail(tr("Default apps were reset, but mimeapps.list still "
                "pins a web browser."));
    else {
        m_status = removed
            ? tr("Default apps reset — system defaults apply again.")
            : tr("No pinned default apps — system defaults already "
                 "apply.");
        emit changed();
    }
}
