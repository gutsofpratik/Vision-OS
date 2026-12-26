// Security batch1050: shell Search/AutoFill must honour the
// Settings Privacy Contacts/Calendars master switches. Batch935
// gated the Contacts app and batch940 the Calendar app, but the
// shell read contacts.json/events.json directly, so Spotlight
// and contact AutoFill still exposed name/email/phone/org and
// event title/location with the masters OFF.
#include "systemcontroller.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QSettings>
#include <QStandardPaths>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(data);
    f.close();
}
static void sharedSet(const QString& key, const QVariant& v) {
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-ui"));
    if (v.isValid()) s.setValue(key, v);
    else s.remove(key);
    s.sync();
}
static const char* kContactsKey =
    "customize/privacy-cap-allow-apps-to-request-app-contacts";
static const char* kCalendarsKey =
    "customize/privacy-cap-allow-apps-to-request-app-calendars";

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    const QString data = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    writeFile(data + "/GlassOS/glass-contacts/contacts.json",
        "[{\"name\":\"Ada Lovelace\",\"email\":\"ada@example.com\","
        "\"phone\":\"555-0100\",\"org\":\"Analytical Engines\"}]");
    writeFile(data + "/GlassOS/glass-calendar/events.json",
        "[{\"title\":\"Dinner with Mum\",\"date\":\"2026-12-20\","
        "\"time\":\"19:00\",\"location\":\"Home\","
        "\"notes\":\"bring flowers\"}]");
    SystemController sys;

    // Masters unset (default on): Search sources work as before.
    sharedSet(QLatin1String(kContactsKey), QVariant());
    sharedSet(QLatin1String(kCalendarsKey), QVariant());
    expect(sys.contactResults("ada", 3).size() == 1,
           "contacts shown when master unset");
    expect(sys.calendarEvents("di", 3).size() == 1,
           "events shown when master unset");

    // Contacts master OFF: no contact rows (Spotlight + AutoFill
    // share contactResults), calendar unaffected.
    sharedSet(QLatin1String(kContactsKey), false);
    expect(sys.contactResults("ada", 3).isEmpty(),
           "contacts hidden when Contacts master OFF");
    expect(sys.calendarEvents("di", 3).size() == 1,
           "events unaffected by Contacts master OFF");

    // Calendars master OFF: no event rows, contacts unaffected
    // once their master is back on.
    sharedSet(QLatin1String(kContactsKey), true);
    sharedSet(QLatin1String(kCalendarsKey), false);
    expect(sys.calendarEvents("di", 3).isEmpty(),
           "events hidden when Calendars master OFF");
    expect(sys.contactResults("ada", 3).size() == 1,
           "contacts back when Contacts master ON");

    // Both back on: full results again (cache must not stick).
    sharedSet(QLatin1String(kCalendarsKey), true);
    expect(sys.calendarEvents("di", 3).size() == 1,
           "events back when Calendars master ON");
    expect(sys.contactResults("ada", 3).size() == 1,
           "contacts still shown when both masters ON");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
