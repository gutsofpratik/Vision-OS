// Security batch965: Settings Privacy > Clipboard master OFF
// must stop the shell archiving every copy into the persistent
// Search clipboard history. Clipboard has no portal table in
// kPrivacyCaps, so Settings enforces the master switch against
// nothing -- saved choice only -- and the shell's noteClipboard
// never read customize/privacy-cap-allow-apps-to-request-app-
// clipboard: with the master OFF (and both Search history rows
// on, their default) every plain copy was still archived
// verbatim (trimmed, 500 chars, last 20) into QSettings
// search/clipboardHistory on disk and rendered in Search, and
// clipboardHistory() still handed the archive out. Distinct
// from batch616 (concealed-marker copies), 716/801 (unmarked
// secret copies) and 806 (Translate clipboard watch): this is
// the user's explicit Clipboard denial being ignored by the
// passive archiver itself. Real SystemController, offscreen
// clipboard, throwaway HOME (runner script).
#include "systemcontroller.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QSettings>
#include <QThread>
#include <cstdio>

static int failures = 0, checks = 0;
static void expect(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

static const char* kMasterKey =
    "customize/privacy-cap-allow-apps-to-request-app-clipboard";
static const char* kLegacyKey =
    "glass-settings-team1/privacy-cap-allow-apps-to-request-app-clipboard";

static void setSharedMaster(bool on) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.setValue(QLatin1String(kMasterKey), on);
    s.sync();
    QThread::msleep(10); // shared-store stamp is mtime-based
    QCoreApplication::processEvents();
}
static void clearSharedMaster() {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.remove(QLatin1String(kMasterKey));
    s.sync();
    QThread::msleep(10);
    QCoreApplication::processEvents();
}
static void setLegacyMaster(bool on) {
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    s.setValue(QLatin1String(kLegacyKey), on);
    s.sync();
    QCoreApplication::processEvents();
}
static void clearLegacyMaster() {
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    s.remove(QLatin1String(kLegacyKey));
    s.sync();
    QCoreApplication::processEvents();
}

static void setClip(const QString& text) {
    auto* md = new QMimeData;
    md->setText(text);
    QGuiApplication::clipboard()->setMimeData(md);
    QCoreApplication::processEvents();
}

static QString persistedRaw() {
    QSettings settings;
    settings.sync();
    return settings.value(QStringLiteral("search/clipboardHistory"))
        .toString();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    clearSharedMaster();
    clearLegacyMaster();
    SystemController ctl;
    ctl.clearClipboardHistory();

    // Master unset (default on): plain copy still archives.
    setClip(QStringLiteral("weekly shopping list"));
    expect(ctl.clipboardHistory().contains(
               QStringLiteral("weekly shopping list")),
           "master default on: plain copy archived");

    // Master OFF in the shared store (what Settings writes):
    // nothing new is archived, persisted, or handed out.
    setSharedMaster(false);
    setClip(QStringLiteral("copied while clipboard denied"));
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("copied while clipboard denied")),
           "master off: copy not archived");
    expect(!persistedRaw().contains(
               QStringLiteral("copied while clipboard denied")),
           "master off: copy absent from persisted history");
    expect(ctl.clipboardHistory().isEmpty(),
           "master off: existing archive not handed out");

    // Master back ON: archive visible again, copies archive.
    setSharedMaster(true);
    expect(ctl.clipboardHistory().contains(
               QStringLiteral("weekly shopping list")),
           "master back on: earlier archive visible again");
    setClip(QStringLiteral("after re-enable, still works"));
    expect(!ctl.clipboardHistory().isEmpty()
               && ctl.clipboardHistory().first()
                   == QStringLiteral("after re-enable, still works"),
           "master back on: plain copy archives newest-first");

    // Legacy Settings-local copy (pre-shared-store) OFF, with
    // no shared-store value: same denial, mirroring Settings
    // privacyMasterOn().
    clearSharedMaster();
    setLegacyMaster(false);
    setClip(QStringLiteral("copied while legacy denied"));
    expect(!ctl.clipboardHistory().contains(
               QStringLiteral("copied while legacy denied")),
           "legacy master off: copy not archived");
    expect(!persistedRaw().contains(
               QStringLiteral("copied while legacy denied")),
           "legacy master off: copy absent from persisted history");
    expect(ctl.clipboardHistory().isEmpty(),
           "legacy master off: existing archive not handed out");

    // Legacy cleared: default on again.
    clearLegacyMaster();
    setClip(QStringLiteral("legacy cleared copy"));
    expect(ctl.clipboardHistory().contains(
               QStringLiteral("legacy cleared copy")),
           "legacy cleared: plain copy archived again");

    if (failures)
        std::printf("%d failure(s) of %d\n", failures, checks);
    else
        std::printf("ALL PASS %d/%d\n", checks, checks);
    return failures ? 1 : 0;
}
