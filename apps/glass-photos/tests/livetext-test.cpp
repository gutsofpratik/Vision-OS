// Live Text harness: pure helpers (pref parsing, --list-langs,
// language choice) plus the real PhotosBackend pipeline driven
// against a fake `tesseract` on PATH under the explicit
// GLASS_PHOTOS_TEST_HARNESS=1 opt-in (batch46: tesseract is
// trusted-dirs only otherwise; deterministic, the sandbox may
// not have the real one) and, when a real tesseract exists,
// a real OCR pass over a generated text image. Also covers the
// shared-pref gate (off = error, no OCR), the missing-tesseract
// message, cancel, and the timeout. Config is isolated via
// XDG_CONFIG_HOME set by run-livetext-test.sh.
#include "backend.h"
#include "livetext.h"
#include "livetexttimeout.h"
#include <QClipboard>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond, name)                                              \
    do {                                                               \
        ++checks;                                                      \
        if (!(cond)) {                                                 \
            ++failures;                                                \
            std::printf("FAIL %s (line %d)\n", name, __LINE__);        \
        }                                                              \
    } while (0)

static bool waitForState(PhotosBackend& b, const QString& state,
                         int timeoutMs = 8000) {
    QElapsedTimer t;
    t.start();
    while (b.liveTextState() != state && t.elapsed() < timeoutMs) {
        QEventLoop loop;
        QTimer::singleShot(20, &loop, &QEventLoop::quit);
        loop.exec();
    }
    return b.liveTextState() == state;
}
static void setSharedPref(const QVariant& v) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    if (v.isValid()) s.setValue(GlassLiveText::sharedKey(), v);
    else s.remove(GlassLiveText::sharedKey());
    s.sync();
}
static bool writeScript(const QString& path, const QString& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(body.toUtf8());
    f.close();
    return f.setPermissions(QFileDevice::ReadOwner
                            | QFileDevice::WriteOwner
                            | QFileDevice::ExeOwner);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-photos-test"));

    // --- pure helpers -------------------------------------------------
    CHECK(GlassLiveText::enabledFromValue(QVariant(), true),
          "pref unset defaults on");
    CHECK(!GlassLiveText::enabledFromValue(QVariant(false), true),
          "pref false off");
    CHECK(!GlassLiveText::enabledFromValue(
              QVariant(QStringLiteral("false")), true),
          "pref string false off");
    CHECK(GlassLiveText::enabledFromValue(
              QVariant(QStringLiteral("true")), false),
          "pref string true on");
    CHECK(GlassLiveText::enabledFromValue(
              QVariant(QStringLiteral("junk")), true),
          "pref junk keeps fallback");
    const QStringList langs = GlassLiveText::parseListLangs(
        QStringLiteral("List of available languages in "
                       "\"/usr/share/tessdata/\" (4):\neng\nhin\nmar\nosd\n"));
    CHECK(langs == QStringList({QStringLiteral("eng"),
                                QStringLiteral("hin"),
                                QStringLiteral("mar"),
                                QStringLiteral("osd")}),
          "list-langs parse");
    CHECK(GlassLiveText::chooseLanguages(langs, QStringLiteral("en_IN"))
              == QStringList({QStringLiteral("eng"),
                              QStringLiteral("hin"),
                              QStringLiteral("mar")}),
          "en locale: eng+hin+mar, no osd");
    CHECK(GlassLiveText::chooseLanguages(langs, QStringLiteral("hi_IN"))
                  .first()
              == QStringLiteral("hin"),
          "hi locale: hin first");
    CHECK(GlassLiveText::chooseLanguages(
              QStringList{QStringLiteral("osd")},
              QStringLiteral("en_IN"))
              .isEmpty(),
          "osd only: nothing usable");
    CHECK(GlassLiveText::localeTesseractCode(QStringLiteral("mr_IN"))
              == QStringLiteral("mar"),
          "mr locale code");
    CHECK(GlassLiveText::notInstalledMessage().contains(
              QStringLiteral("tesseract-data-hin")),
          "not-installed names install fix");

    // --- fixture image (real text, for the real-tesseract pass) ------
    const QString work =
        QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + QStringLiteral("/glass-photos-livetext-test");
    QDir().mkpath(work + QStringLiteral("/bin"));
    const QString imagePath = work + QStringLiteral("/hello.png");
    {
        QImage img(900, 260, QImage::Format_RGB32);
        img.fill(Qt::white);
        QPainter p(&img);
        p.setPen(Qt::black);
        QFont font(QStringLiteral("DejaVu Sans"), 64);
        font.setBold(true);
        p.setFont(font);
        p.drawText(img.rect(), Qt::AlignCenter,
                   QStringLiteral("Hello Live Text"));
        p.end();
        CHECK(img.save(imagePath, "PNG"), "fixture image written");
    }

    // --- fake tesseract: deterministic pipeline -----------------------
    const QString fakeBin = work + QStringLiteral("/bin");
    CHECK(writeScript(fakeBin + QStringLiteral("/tesseract"),
                      QStringLiteral(
                          "#!/bin/sh\n"
                          "if [ \"$1\" = \"--list-langs\" ]; then\n"
                          "  printf 'List of available languages in "
                          "\"/fake/\" (3):\\neng\\nhin\\nosd\\n'\n"
                          "  exit 0\n"
                          "fi\n"
                          "if [ -n \"$FAKE_TESSERACT_SLEEP\" ]; then\n"
                          "  sleep \"$FAKE_TESSERACT_SLEEP\"\n"
                          "fi\n"
                          "echo \"Hello Live Text\"\n"
                          "echo \"args: $*\"\n")),
          "fake tesseract written");
    const QByteArray realPath = qgetenv("PATH");
    qputenv("GLASS_PHOTOS_TEST_HARNESS", "1");
    qputenv("PATH", (fakeBin + QStringLiteral(":")
                     + QString::fromLocal8Bit(realPath))
                        .toLocal8Bit());
    setSharedPref(QVariant());
    PhotosBackend backend;
    CHECK(backend.liveTextEnabled(), "backend pref defaults on");
    backend.recogniseLiveText(imagePath);
    CHECK(waitForState(backend, QStringLiteral("done")),
          "fake OCR completes");
    CHECK(backend.liveTextText().contains(
              QStringLiteral("Hello Live Text")),
          "fake OCR text surfaced");
    CHECK(backend.liveTextText().contains(QStringLiteral("-l eng+hin")),
          "OCR ran with installed eng+hin only");
    CHECK(backend.liveTextDetail().contains(QStringLiteral("eng+hin")),
          "detail names languages used");
    CHECK(backend.liveTextPath() == imagePath, "result tied to photo");
    CHECK(backend.copyText(backend.liveTextText())
              && QGuiApplication::clipboard()->text()
                     == backend.liveTextText(),
          "copyText lands on clipboard");

    // --- gate: pref off hides/blocks, drops result --------------------
    setSharedPref(QVariant(false));
    backend.refreshLiveTextEnabled();
    CHECK(!backend.liveTextEnabled(), "pref off read live");
    CHECK(backend.liveTextText().isEmpty()
              && backend.liveTextState() == QStringLiteral("idle"),
          "pref off drops recognised text");
    backend.recogniseLiveText(imagePath);
    CHECK(backend.liveTextState() == QStringLiteral("error")
              && backend.liveTextError().contains(
                     QStringLiteral("Live Text is off")),
          "pref off blocks recognition");
    setSharedPref(QVariant(true));
    backend.refreshLiveTextEnabled();
    CHECK(backend.liveTextEnabled(), "pref back on");

    // --- cancel + timeout ---------------------------------------------
    qputenv("FAKE_TESSERACT_SLEEP", "5");
    backend.recogniseLiveText(imagePath);
    CHECK(waitForState(backend, QStringLiteral("running"), 2000)
              && backend.liveTextBusy(),
          "slow OCR running");
    QElapsedTimer cancelTimer;
    cancelTimer.start();
    backend.cancelLiveText();
    CHECK(backend.liveTextState() == QStringLiteral("idle")
              && cancelTimer.elapsed() < 2000,
          "cancel returns to idle at once");
    qputenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", "700");
    backend.recogniseLiveText(imagePath);
    CHECK(waitForState(backend, QStringLiteral("error")),
          "slow OCR times out");
    CHECK(backend.liveTextError().contains(QStringLiteral("timed out")),
          "timeout error verbatim");
    qunsetenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS");
    qunsetenv("FAKE_TESSERACT_SLEEP");

    // --- timeout override gate (security batch531) ------------------
    // Production (no harness opt-in) ignores the override both
    // ways: INT_MAX must not disable the watchdog, 1 ms must not
    // break OCR. Under the harness it is honoured (700 above);
    // junk/non-positive keeps the fallback either way.
    qunsetenv("GLASS_PHOTOS_TEST_HARNESS");
    qputenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", "2147483647");
    CHECK(GlassLiveTextTimeout::timeoutMs(60000) == 60000,
          "no-harness INT_MAX override ignored");
    qputenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", "1");
    CHECK(GlassLiveTextTimeout::timeoutMs(10000) == 10000,
          "no-harness 1ms override ignored");
    qputenv("GLASS_PHOTOS_TEST_HARNESS", "1");
    qputenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", "700");
    CHECK(GlassLiveTextTimeout::timeoutMs(60000) == 700,
          "harness override honoured");
    qputenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", "junk");
    CHECK(GlassLiveTextTimeout::timeoutMs(60000) == 60000,
          "harness junk override keeps fallback");
    qputenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS", "0");
    CHECK(GlassLiveTextTimeout::timeoutMs(10000) == 10000,
          "harness zero override keeps fallback");
    qunsetenv("GLASS_PHOTOS_LIVETEXT_TIMEOUT_MS");
    CHECK(GlassLiveTextTimeout::timeoutMs(60000) == 60000,
          "unset override keeps fallback");

    // --- missing tesseract: honest install-fix state ------------------
    // No harness opt-in and an empty PATH: only a trusted-dirs
    // tesseract could run now (batch46), so the missing state is
    // assertable only when the machine has none there.
    qunsetenv("GLASS_PHOTOS_TEST_HARNESS");
    qputenv("PATH", (work + QStringLiteral("/empty")).toLocal8Bit());
    QDir().mkpath(work + QStringLiteral("/empty"));
    bool trustedTesseract = false;
    for (const char* d : {"/usr/local/sbin", "/usr/local/bin",
                          "/usr/sbin", "/usr/bin", "/sbin", "/bin"})
        trustedTesseract = trustedTesseract
            || QFileInfo(QLatin1String(d)
                         + QStringLiteral("/tesseract"))
                   .isExecutable();
    if (trustedTesseract) {
        std::printf("NOTE trusted tesseract present; missing-"
                    "tesseract pass skipped\n");
    } else {
        backend.recogniseLiveText(imagePath);
        CHECK(backend.liveTextState() == QStringLiteral("error")
                  && backend.liveTextError().contains(
                         QStringLiteral("tesseract is not installed"))
                  && backend.liveTextError().contains(
                         QStringLiteral("tesseract-data-eng")),
              "missing tesseract named with fix");
    }

    // --- real tesseract, when the machine has one ---------------------
    qputenv("PATH", realPath);
    const QString realExe =
        QStandardPaths::findExecutable(QStringLiteral("tesseract"));
    if (realExe.isEmpty()) {
        std::printf("NOTE real tesseract absent on this machine; "
                    "real-OCR pass skipped (fake pipeline covered)\n");
    } else {
        backend.recogniseLiveText(imagePath);
        const bool done = waitForState(backend, QStringLiteral("done"),
                                       30000);
        CHECK(done, "real OCR completes");
        if (done)
            CHECK(backend.liveTextText().contains(
                      QStringLiteral("Hello"), Qt::CaseInsensitive),
                  "real OCR reads generated text");
        else
            std::printf("real OCR error: %s\n",
                        qPrintable(backend.liveTextError()));
    }

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
