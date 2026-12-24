// Prefs stored-value load harness (backend batch458): the
// glass-ui.conf values GlassPreferences loads at construction
// must obey the same rules its setters enforce. A drifted or
// hand-edited conf loaded raw: glassAlpha=999/nan/inf reached
// Theme's Qt.rgba() alpha, an invalid/huge accent reached QML
// colour bindings, and QVariant::toBool() invented a11y
// settings (reduceMotion=banana loaded as true). Each phase
// runs in a fresh process with its own temp XDG_CONFIG_HOME
// so QSettings reads the planted conf from disk.
#include "glasspreferences.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

struct Phase {
    const char* name;
    QByteArray conf; // empty = no conf file at all
    bool dark; const char* accent; double alpha;
    bool rt; bool rm; bool ic;
};
static QByteArray confOf(const char* appearance, const char* a11y = "") {
    return QByteArray("[appearance]\n") + appearance
        + "\n[a11y]\n" + a11y + "\n";
}
static QVector<Phase> phases() {
    QVector<Phase> p;
    p << Phase{"legit", confOf("dark=false\naccent=#ff6482\n"
               "glassAlpha=0.78\nglassAlphaVersion=2",
               "reduceTransparency=true\nreduceMotion=false\n"
               "a11y-display-increase-contrast=true"),
               false, "#ff6482", 0.78, true, false, true};
    p << Phase{"defaults", {}, true, "#0a84ff", 0.2,
               false, false, false};
    p << Phase{"migration-055", confOf("glassAlpha=0.55"),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"kept-055", confOf("glassAlpha=0.55\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 0.55, false, false, false};
    p << Phase{"alpha-999", confOf("glassAlpha=999\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 1.0, false, false, false};
    p << Phase{"alpha-negative", confOf("glassAlpha=-5\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 0.0, false, false, false};
    p << Phase{"alpha-nan", confOf("glassAlpha=nan\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"alpha-inf", confOf("glassAlpha=inf\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"alpha-junk", confOf("glassAlpha=0.5junk\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"accent-invalid", confOf("accent=not-a-colour\n"
               "glassAlphaVersion=2"),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"accent-huge",
               confOf(QByteArray("accent=")
                   + QByteArray(100000, 'x')
                   + "\nglassAlphaVersion=2"),
               true, "#0a84ff", 0.2, false, false, false};
    // U+202E RIGHT-TO-LEFT OVERRIDE inside the accent string.
    p << Phase{"accent-bidi",
               confOf(QByteArray("accent=#ff\xe2\x80\xae6482\n"
                   "glassAlphaVersion=2")),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"accent-named", confOf("accent=red\n"
               "glassAlphaVersion=2"),
               true, "red", 0.2, false, false, false};
    p << Phase{"bool-drift", confOf("dark=banana\n"
               "glassAlphaVersion=2",
               "reduceTransparency=2\nreduceMotion=banana\n"
               "a11y-display-increase-contrast=banana"),
               true, "#0a84ff", 0.2, false, false, false};
    p << Phase{"bool-forms", confOf("dark=0\n"
               "glassAlphaVersion=2",
               "reduceTransparency=1\nreduceMotion=\"false\"\n"
               "a11y-display-increase-contrast=\"1\""),
               false, "#0a84ff", 0.2, true, false, true};
    p << Phase{"bool-upper", confOf("dark=FALSE\n"
               "glassAlphaVersion=2",
               "reduceMotion=TRUE"),
               false, "#0a84ff", 0.2, false, true, false};
    return p;
}

static int checks = 0, failures = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

static int runPhase(const QString& name) {
    for (const Phase& ph : phases()) {
        if (name != QLatin1String(ph.name)) continue;
        GlassPreferences prefs;
        char buf[160];
        std::snprintf(buf, sizeof buf, "%s dark", ph.name);
        check(prefs.dark() == ph.dark, buf);
        std::snprintf(buf, sizeof buf, "%s accent", ph.name);
        check(prefs.accent() == QLatin1String(ph.accent), buf);
        std::snprintf(buf, sizeof buf, "%s alpha", ph.name);
        check(std::isfinite(prefs.glassAlpha())
              && qAbs(prefs.glassAlpha() - ph.alpha) < 1e-9, buf);
        std::snprintf(buf, sizeof buf, "%s reduceTransparency",
                      ph.name);
        check(prefs.reduceTransparency() == ph.rt, buf);
        std::snprintf(buf, sizeof buf, "%s reduceMotion", ph.name);
        check(prefs.reduceMotion() == ph.rm, buf);
        std::snprintf(buf, sizeof buf, "%s increaseContrast",
                      ph.name);
        check(prefs.increaseContrast() == ph.ic, buf);
        std::printf("%s: %d checks, %d failures\n", ph.name,
                    checks, failures);
        return failures ? 1 : 0;
    }
    if (name == QStringLiteral("setters")) {
        GlassPreferences prefs; // defaults phase conf planted
        prefs.setGlassAlpha(0.5);
        check(qAbs(prefs.glassAlpha() - 0.5) < 1e-9,
              "setters alpha 0.5");
        prefs.setGlassAlpha(std::nan(""));
        check(qAbs(prefs.glassAlpha() - 0.5) < 1e-9,
              "setters alpha nan ignored");
        prefs.setGlassAlpha(HUGE_VAL);
        check(qAbs(prefs.glassAlpha() - 0.5) < 1e-9,
              "setters alpha inf ignored");
        prefs.setGlassAlpha(2.0);
        check(qAbs(prefs.glassAlpha() - 1.0) < 1e-9,
              "setters alpha clamps");
        prefs.setAccent(QStringLiteral("not-a-colour"));
        check(prefs.accent() == QStringLiteral("#0a84ff"),
              "setters accent invalid defaults");
        prefs.setAccent(QString(100000, QLatin1Char('x')));
        check(prefs.accent() == QStringLiteral("#0a84ff"),
              "setters accent huge defaults");
        prefs.setAccent(QStringLiteral("#30d158"));
        check(prefs.accent() == QStringLiteral("#30d158"),
              "setters accent legit kept");
        std::printf("setters: %d checks, %d failures\n",
                    checks, failures);
        return failures ? 1 : 0;
    }
    std::printf("unknown phase %s\n", qPrintable(name));
    return 2;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if (args.size() > 2 && args.at(1) == QStringLiteral("--phase"))
        return runPhase(args.at(2));
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    int failed = 0;
    QStringList names;
    for (const Phase& ph : phases()) names << QLatin1String(ph.name);
    names << QStringLiteral("setters");
    for (const QString& name : names) {
        const QString home = tmp.path() + QLatin1Char('/') + name;
        QDir().mkpath(home + QStringLiteral("/config/GlassOS"));
        for (const Phase& ph : phases()) {
            if (name != QLatin1String(ph.name) || ph.conf.isEmpty())
                continue;
            QFile f(home + QStringLiteral(
                "/config/GlassOS/glass-ui.conf"));
            if (f.open(QIODevice::WriteOnly)) f.write(ph.conf);
        }
        QProcess proc;
        QProcessEnvironment env =
            QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("HOME"), home);
        env.insert(QStringLiteral("XDG_CONFIG_HOME"),
                   home + QStringLiteral("/config"));
        proc.setProcessEnvironment(env);
        proc.setProcessChannelMode(QProcess::ForwardedChannels);
        proc.start(args.at(0),
                   {QStringLiteral("--phase"), name});
        if (!proc.waitForFinished(30000)
            || proc.exitStatus() != QProcess::NormalExit
            || proc.exitCode() != 0) {
            std::printf("FAIL: phase %s exit %d\n",
                        qPrintable(name), proc.exitCode());
            ++failed;
        }
    }
    std::printf("prefs-load: %s (%d failed phases)\n",
                failed ? "FAIL" : "ALL PASS", failed);
    return failed ? 1 : 0;
}
