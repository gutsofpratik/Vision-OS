// Harness for the spoken photo description (src/audiodescription.h)
// and the shared a11y pref reader (common/glassa11y.h) behind
// Settings > Accessibility > Audio descriptions / Prefer closed
// captions / Switch control. Pure value checks only; the runner
// points XDG_CONFIG_HOME at a temp dir for the store reads.
#include "audiodescription.h"
#include "glassa11y.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectEq(const QString& got, const QString& want,
                     const char* what) {
    ++checks;
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: got %s want %s\n", what,
                    qPrintable(got), qPrintable(want));
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Embedded description wins verbatim.
    expectEq(GlassAudioDescription::spokenText(QVariantMap{
                 {QStringLiteral("name"), QStringLiteral("IMG_1.jpg")},
                 {QStringLiteral("exif"), QVariantMap{
                      {QStringLiteral("description"),
                       QStringLiteral("  Sunset over the lake  ")}}}}),
             QStringLiteral("Sunset over the lake"),
             "embedded description spoken as written");

    // No description: name stem, EXIF date, size, camera, lens.
    expectEq(GlassAudioDescription::spokenText(QVariantMap{
                 {QStringLiteral("name"), QStringLiteral("IMG_2041.jpg")},
                 {QStringLiteral("captured"),
                  QStringLiteral("2026-12-01 18:24")},
                 {QStringLiteral("capturedSource"),
                  QStringLiteral("exif")},
                 {QStringLiteral("width"), 4032},
                 {QStringLiteral("height"), 3024},
                 {QStringLiteral("megapixels"), QStringLiteral("12.2")},
                 {QStringLiteral("exif"), QVariantMap{
                      {QStringLiteral("camera"),
                       QStringLiteral("Canon EOS R6")},
                      {QStringLiteral("lens"),
                       QStringLiteral("RF 24-105mm")},
                      {QStringLiteral("location"),
                       QStringLiteral("18.52040° N, 73.85670° E")}}}}),
             QStringLiteral("IMG_2041. taken 2026-12-01 18:24. "
                            "4032 by 3024 pixels, 12.2 megapixels. "
                            "camera Canon EOS R6. lens RF 24-105mm"),
             "facts spoken, GPS never spoken");

    // File date is labelled modified, never claimed as capture.
    expect(GlassAudioDescription::spokenText(QVariantMap{
               {QStringLiteral("name"), QStringLiteral("scan.png")},
               {QStringLiteral("captured"),
                QStringLiteral("2026-11-02 09:10")},
               {QStringLiteral("capturedSource"),
                QStringLiteral("file")}})
               .contains(QStringLiteral("modified 2026-11-02")),
           "file date labelled modified");

    // Nothing carried -> nothing said.
    expect(GlassAudioDescription::spokenText(QVariantMap{}).isEmpty(),
           "empty metadata speaks nothing");
    expect(GlassAudioDescription::spokenText(QVariantMap{
               {QStringLiteral("width"), 0},
               {QStringLiteral("height"), 0}})
               .isEmpty(),
           "zero dimensions speak nothing");

    // Shared a11y reader: bool + string forms, fallback, and the
    // Settings-local migration store when shared is absent.
    expect(GlassA11y::boolFromValue(QVariant(true), false),
           "bool true");
    expect(!GlassA11y::boolFromValue(QVariant(QStringLiteral("false")),
                                     true),
           "string false");
    expect(GlassA11y::boolFromValue(QVariant(QStringLiteral("1")), false),
           "string 1");
    expect(GlassA11y::boolFromValue(QVariant(), true),
           "invalid keeps fallback");
    expect(!GlassA11y::boolFromValue(
               QVariant(QStringLiteral("maybe")), false),
           "unrecognised keeps fallback");

    const QString key = GlassA11y::audioDescriptionsKey();
    expect(!GlassA11y::readBool(key, false),
           "unset row reads default off");
    {
        QSettings local(QStringLiteral("GlassOS"),
                        QStringLiteral("glass-settings"));
        local.setValue(QStringLiteral("glass-settings-team1/") + key,
                       true);
        local.sync();
    }
    expect(GlassA11y::readBool(key, false),
           "Settings-local migration value honoured");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(QStringLiteral("a11y/") + key, false);
        shared.sync();
    }
    expect(!GlassA11y::readBool(key, true),
           "shared store wins over local");
    // Backend batch773: an unrecognised shared value is not a
    // choice the user made, so it must not shadow the real
    // Settings-local migration value behind it. Only a
    // recognised shared bool/string wins; junk falls through.
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(QStringLiteral("a11y/") + key,
                        QStringLiteral("maybe"));
        shared.sync();
    }
    expect(GlassA11y::readBool(key, false),
           "junk shared value falls through to local true");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(QStringLiteral("a11y/") + key, 2);
        shared.sync();
        QSettings local(QStringLiteral("GlassOS"),
                        QStringLiteral("glass-settings"));
        local.setValue(QStringLiteral("glass-settings-team1/") + key,
                       QStringLiteral("false"));
        local.sync();
    }
    expect(!GlassA11y::readBool(key, true),
           "numeric junk shared falls through to local false");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(QStringLiteral("a11y/") + key,
                        QStringLiteral("true"));
        shared.sync();
    }
    expect(GlassA11y::readBool(key, false),
           "recognised shared string still wins over local");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
