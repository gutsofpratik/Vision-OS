// Security batch496: GLASS_ALARMD_WAKEALARM was honoured
// verbatim in production -- wakealarmPath() returned the env
// value with no gate and writeWakealarm() opens it
// WriteOnly|Truncate (clear-then-set), so a leaked session
// env pointing at any user-writable file (or a symlink to
// one) made the autostarted daemon truncate that file to a
// bare epoch the next time an alarm armed/cleared an RTC
// wake. The override is a test fake only: honoured solely
// under GLASS_CLOCK_TEST_HARNESS=1 for a canonical regular
// file under a temp dir (batch53 helper pattern); every
// other case falls back to the real RTC node.
#include "alarmstore.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

using namespace GlassAlarm;

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
static const QString kDefault =
    QStringLiteral("/sys/class/rtc/rtc0/wakealarm");

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString fake = tmp.path() + QStringLiteral("/wakealarm");
    QFile f(fake);
    if (!f.open(QIODevice::WriteOnly)) return 2;
    f.write("0");
    f.close();
    const QString canon = QFileInfo(fake).canonicalFilePath();

    qunsetenv("GLASS_CLOCK_TEST_HARNESS");
    qunsetenv("GLASS_ALARMD_WAKEALARM");
    check("unset env -> real RTC node",
          alarmdWakealarmPath() == kDefault);

    // The defect: production (no harness) honoured the path
    // the daemon would then truncate.
    qputenv("GLASS_ALARMD_WAKEALARM", QFile::encodeName(fake));
    check("no harness: env path ignored",
          alarmdWakealarmPath() == kDefault);
    qputenv("GLASS_CLOCK_TEST_HARNESS", "0");
    check("harness!=1: env path ignored",
          alarmdWakealarmPath() == kDefault);

    qputenv("GLASS_CLOCK_TEST_HARNESS", "1");
    check("harness=1 temp regular file honoured (canonical)",
          alarmdWakealarmPath() == canon);

    const QString link = tmp.path() + QStringLiteral("/link");
    QFile::link(QStringLiteral("/etc/hostname"), link);
    qputenv("GLASS_ALARMD_WAKEALARM", QFile::encodeName(link));
    check("harness=1 symlink to non-temp refused",
          alarmdWakealarmPath() == kDefault);

    qputenv("GLASS_ALARMD_WAKEALARM", "/etc/hostname");
    check("harness=1 non-temp path refused",
          alarmdWakealarmPath() == kDefault);

    qputenv("GLASS_ALARMD_WAKEALARM",
            QFile::encodeName(tmp.path() + "/missing"));
    check("harness=1 nonexistent temp path refused",
          alarmdWakealarmPath() == kDefault);

    qputenv("GLASS_ALARMD_WAKEALARM", QFile::encodeName(tmp.path()));
    check("harness=1 directory refused",
          alarmdWakealarmPath() == kDefault);

    qunsetenv("GLASS_ALARMD_WAKEALARM");
    check("harness=1 unset env -> real RTC node",
          alarmdWakealarmPath() == kDefault);

    std::printf(failures ? "%d FAILURES\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
