#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>

// Personal + Input rows that SettingsBackend does not cover yet,
// kept in their own file pair so the shared backend stays untouched
// while other pane work lands in it. Every row here is a real store
// another program reads, confirmed by re-reading after the write:
//
//   Desktop & Dock / Hot Corners -> kwinrc ([Plugins] minimise
//     effect, [Windows] titlebar double-click + electric-border
//     tiling, [ElectricBorders] corners); KWin is asked to
//     reconfigure over D-Bus, otherwise it applies at next sign-in.
//   Menu Bar recent count        -> kdeglobals [RecentDocuments]
//     MaxEntries (the KDE recent-documents store).
//   Overview shortcut            -> kglobalshortcutsrc [kwin]
//     Overview binding, read-only.
//   Language & Region            -> plasma-localerc [Formats]
//     (LANG / LC_MEASUREMENT / LC_NUMERIC) + kdeglobals [Locale]
//     WeekStartDay; applies to new sessions.
//   Dictionary                   -> hunspell/mythes files under
//     /usr/share, read-only presence check.
//   Modifier keys / input source -> kcminputrc [Keyboard] xkb
//     Options swaps, LayoutList, SwitchingPolicy; KWin reconfigures.
//   Trackpad / mouse             -> kcminputrc [Libinput] device
//     sections (ClickMethod*, LeftHanded, MiddleButtonEmulation),
//     the same store the existing tap/natural/speed rows use.
//   Default printer management   -> ~/.cups/lpoptions user default
//     (lpstat -d / lpoptions -d confirm it).
//   Reset all defaults           -> [Default Applications] removed
//     from mimeapps.list; system defaults apply again.
//
// No fake state: a write that does not re-read as written, a device
// that is not present, or a tool that fails sets `error` verbatim
// and the row keeps showing the confirmed value.
class PersonalInputBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PersonalInput)
    QML_SINGLETON
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    // Desktop & Dock / Menu Bar / Overview (kwinrc, kdeglobals,
    // kglobalshortcutsrc). Values are the pane's picker labels.
    Q_PROPERTY(QString minimiseEffect READ minimiseEffect NOTIFY changed)
    Q_PROPERTY(QString titlebarDoubleClick READ titlebarDoubleClick
               NOTIFY changed)
    Q_PROPERTY(bool tiling READ tiling NOTIFY changed)
    Q_PROPERTY(QString recentMax READ recentMax NOTIFY changed)
    Q_PROPERTY(QString overviewShortcut READ overviewShortcut
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerTopLeft READ hotCornerTopLeft
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerTopRight READ hotCornerTopRight
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerBottomLeft READ hotCornerBottomLeft
               NOTIFY changed)
    Q_PROPERTY(QString hotCornerBottomRight READ hotCornerBottomRight
               NOTIFY changed)
    // Language & Region (plasma-localerc / kdeglobals [Locale]).
    Q_PROPERTY(QString localeRegion READ localeRegion NOTIFY changed)
    Q_PROPERTY(QString localeTemperature READ localeTemperature
               NOTIFY changed)
    Q_PROPERTY(QString localeMeasurement READ localeMeasurement
               NOTIFY changed)
    Q_PROPERTY(QString localeFirstDay READ localeFirstDay NOTIFY changed)
    Q_PROPERTY(QString localeNumberFormat READ localeNumberFormat
               NOTIFY changed)
    // Dictionary presence (hunspell / mythes on disk).
    Q_PROPERTY(QString dictEnglish READ dictEnglish NOTIFY changed)
    Q_PROPERTY(QString dictHindi READ dictHindi NOTIFY changed)
    Q_PROPERTY(QString dictMarathi READ dictMarathi NOTIFY changed)
    Q_PROPERTY(QString thesaurus READ thesaurus NOTIFY changed)
    // Keyboard (kcminputrc [Keyboard]).
    Q_PROPERTY(QString modifierControl READ modifierControl
               NOTIFY changed)
    Q_PROPERTY(QString modifierOption READ modifierOption NOTIFY changed)
    Q_PROPERTY(QString modifierCommand READ modifierCommand
               NOTIFY changed)
    Q_PROPERTY(bool autoSwitchLayout READ autoSwitchLayout
               NOTIFY changed)
    Q_PROPERTY(QString inputLayouts READ inputLayouts NOTIFY changed)
    // Trackpad / mouse (kcminputrc [Libinput] device sections).
    Q_PROPERTY(QString trackpadSecondary READ trackpadSecondary
               NOTIFY changed)
    Q_PROPERTY(QString mouseSide READ mouseSide NOTIFY changed)
    Q_PROPERTY(bool middleEmulation READ middleEmulation NOTIFY changed)
    // Printers (~/.cups/lpoptions user default).
    Q_PROPERTY(bool manageDefaultPrinter READ manageDefaultPrinter
               NOTIFY changed)
public:
    explicit PersonalInputBackend(QObject* parent = nullptr);

    QString error() const { return m_error; }
    QString status() const { return m_status; }
    QString minimiseEffect() const { return m_minimiseEffect; }
    QString titlebarDoubleClick() const { return m_titlebarDoubleClick; }
    bool tiling() const { return m_tiling; }
    QString recentMax() const { return m_recentMax; }
    QString overviewShortcut() const { return m_overviewShortcut; }
    QString hotCornerTopLeft() const { return m_hotCorners[0]; }
    QString hotCornerTopRight() const { return m_hotCorners[1]; }
    QString hotCornerBottomLeft() const { return m_hotCorners[2]; }
    QString hotCornerBottomRight() const { return m_hotCorners[3]; }
    QString localeRegion() const { return m_localeRegion; }
    QString localeTemperature() const { return m_localeTemperature; }
    QString localeMeasurement() const { return m_localeMeasurement; }
    QString localeFirstDay() const { return m_localeFirstDay; }
    QString localeNumberFormat() const { return m_localeNumberFormat; }
    QString dictEnglish() const { return m_dictEnglish; }
    QString dictHindi() const { return m_dictHindi; }
    QString dictMarathi() const { return m_dictMarathi; }
    QString thesaurus() const { return m_thesaurus; }
    QString modifierControl() const { return m_modifierControl; }
    QString modifierOption() const { return m_modifierOption; }
    QString modifierCommand() const { return m_modifierCommand; }
    bool autoSwitchLayout() const { return m_autoSwitchLayout; }
    QString inputLayouts() const { return m_inputLayouts; }
    QString trackpadSecondary() const { return m_trackpadSecondary; }
    QString mouseSide() const { return m_mouseSide; }
    bool middleEmulation() const { return m_middleEmulation; }
    bool manageDefaultPrinter() const { return m_manageDefaultPrinter; }

    // Re-read every store above. Cheap file reads; called when a
    // pane that shows these rows becomes visible.
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setMinimiseEffect(const QString& label);
    Q_INVOKABLE void setTitlebarDoubleClick(const QString& label);
    Q_INVOKABLE void setTiling(bool on);
    Q_INVOKABLE void setRecentMax(const QString& label);
    // corner: "topLeft" | "topRight" | "bottomLeft" | "bottomRight"
    Q_INVOKABLE void setHotCorner(const QString& corner,
                                  const QString& label);
    Q_INVOKABLE void setLocaleRegion(const QString& label);
    Q_INVOKABLE void setLocaleTemperature(const QString& label);
    Q_INVOKABLE void setLocaleMeasurement(const QString& label);
    Q_INVOKABLE void setLocaleFirstDay(const QString& label);
    Q_INVOKABLE void setLocaleNumberFormat(const QString& label);
    // which: "control" | "option" | "command"; label is the picker
    // text ("Control", "Command (swap)", ...). Swaps are xkb
    // Options; choosing one removes conflicting swaps.
    Q_INVOKABLE void setModifier(const QString& which,
                                 const QString& label);
    Q_INVOKABLE void setAutoSwitchLayout(bool on);
    // Append a layout (picker label) to LayoutList if absent.
    Q_INVOKABLE void addInputLayout(const QString& label);
    Q_INVOKABLE void setTrackpadSecondary(const QString& label);
    Q_INVOKABLE void setMouseSide(const QString& label);
    Q_INVOKABLE void setMiddleEmulation(bool on);
    Q_INVOKABLE void setManageDefaultPrinter(bool on);
    // Remove [Default Applications] from mimeapps.list.
    Q_INVOKABLE void resetDefaultApps();
signals:
    void changed();
private:
    void fail(const QString& message);
    void readAll();
    QString m_error, m_status;
    QString m_minimiseEffect, m_titlebarDoubleClick, m_recentMax;
    QString m_overviewShortcut;
    QString m_hotCorners[4];
    QString m_localeRegion, m_localeTemperature, m_localeMeasurement;
    QString m_localeFirstDay, m_localeNumberFormat;
    QString m_dictEnglish, m_dictHindi, m_dictMarathi, m_thesaurus;
    QString m_modifierControl, m_modifierOption, m_modifierCommand;
    QString m_inputLayouts, m_trackpadSecondary, m_mouseSide;
    bool m_tiling = true, m_autoSwitchLayout = false;
    bool m_middleEmulation = false, m_manageDefaultPrinter = true;
};
