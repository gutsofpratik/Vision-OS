// Backend harness: security batch716. copyKnownWifiPassword put
// the saved Wi-Fi PSK on the clipboard as plain text with no
// concealed marker, so the shell's clipboard history (default
// on) archived it verbatim into persistent Search history
// (QSettings search/clipboardHistory) -- the exact leak batch616
// fixed on the consumer side for password-manager copies, left
// open by this first-party producer. The copy must carry the
// concealed formats clipboard managers honour
// (application/x-kde-passwordManagerHint,
// org.nspasteboard.ConcealedType, application/x-vision-concealed)
// alongside the plain text a paste target needs.
// Run via tests/run-wifipw-clipboard-test.sh (fake nmcli).
#include "settingsbackend.h"
#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>
#include <QThread>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
template <typename Pred> static bool waitFor(Pred pred) {
    for (int i = 0; i < 200 && !pred(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(50);
    }
    QCoreApplication::processEvents();
    return pred();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-wifipw-clipboard-test");
    SettingsBackend backend;
    QCoreApplication::processEvents();
    QClipboard* clip = QGuiApplication::clipboard();
    check(clip != nullptr, "clipboard available");
    if (!clip) return 1;
    clip->clear();

    backend.copyKnownWifiPassword(
        QStringLiteral("11111111-2222-3333-4444-555555555555"),
        QStringLiteral("TestNet"));
    check(waitFor([&] {
              return !backend.knownWifiPasswordStatus().isEmpty()
                  || !backend.knownWifiError().isEmpty();
          }),
          "copy settled (status='" +
              backend.knownWifiPasswordStatus() + "' error='" +
              backend.knownWifiError() + "')");
    check(backend.knownWifiPasswordStatus().contains(
              QStringLiteral("copied")),
          "honest copied status kept");
    check(clip->text() == QStringLiteral("hunter2-test-psk"),
          "paste target still gets the PSK as plain text");
    const QMimeData* md = clip->mimeData();
    check(md != nullptr, "clipboard mime data present");
    if (md) {
        check(md->hasFormat(QStringLiteral(
                  "application/x-kde-passwordManagerHint")),
              "x-kde-passwordManagerHint marker attached");
        check(md->hasFormat(QStringLiteral(
                  "org.nspasteboard.ConcealedType")),
              "ConcealedType marker attached");
        check(md->hasFormat(QStringLiteral(
                  "application/x-vision-concealed")),
              "x-vision-concealed marker attached");
    }
    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
