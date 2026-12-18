#include "backend.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QSettings>
#include <QUrl>

static bool safeId(const QString& v) {
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+@-]*$"));
    return safe.match(v).hasMatch();
}
static QString humanSize(qint64 n) {
    if (n < 1024) return QStringLiteral("%1 B").arg(n);
    if (n < 1024 * 1024) return QStringLiteral("%1 KB").arg(n / 1024);
    if (n < 1024LL * 1024 * 1024) return QStringLiteral("%1 MB").arg(n / (1024 * 1024));
    return QStringLiteral("%1 GB").arg(QString::number(n / 1073741824.0, 'f', 1));
}
static QVariantList parseRows(const QString& out, int cols) {
    QVariantList rows;
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        QStringList c = line.split(QLatin1Char('\t'));
        while (c.size() < cols) c.append(QString());
        rows.append(QVariantMap{
            {QStringLiteral("name"), c[0].trimmed()},
            {QStringLiteral("appId"), c[1].trimmed()},
            {QStringLiteral("version"), c[2].trimmed()},
            {QStringLiteral("branch"), cols > 3 ? c[3].trimmed() : QString()},
            {QStringLiteral("remotes"), cols > 4 ? c[4].trimmed() : QString()},
            {QStringLiteral("description"), cols > 5 ? c[5].trimmed() : QString()},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), QStringLiteral("Flatpak")},
            {QStringLiteral("score"), -1}});
    }
    return rows;
}

// pacman -Ss output: "extra/firefox 162.0.1-2 [installed]" then an
// indented description line. Real sync-DB data only.
static QVariantList parseArchSearch(const QString& out, const QString& source) {
    QVariantList rows;
    QString repo, name, version; bool installed = false;
    auto flush = [&](const QString& desc) {
        if (name.isEmpty()) return;
        rows.append(QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("appId"), name},
            {QStringLiteral("version"), version},
            {QStringLiteral("branch"), QString()},
            {QStringLiteral("remotes"), repo},
            {QStringLiteral("description"), desc},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), source},
            {QStringLiteral("installed"), installed},
            {QStringLiteral("score"), -1}});
        name.clear();
    };
    for (const QString& line : out.split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t'))) {
            flush(line.trimmed());
        } else if (line.contains(QLatin1Char('/'))) {
            flush(QString());
            const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() >= 2) {
                const int slash = parts[0].indexOf(QLatin1Char('/'));
                repo = parts[0].left(slash); name = parts[0].mid(slash + 1);
                version = parts[1];
                installed = line.contains(QStringLiteral("[installed"));
            }
        }
    }
    flush(QString());
    while (rows.size() > 60) rows.removeLast();
    return rows;
}
// pacman -Qe: "name version" per line (explicitly installed).
static QVariantList parseArchInstalled(const QString& out) {
    QVariantList rows;
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList c = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (c.size() < 2) continue;
        rows.append(QVariantMap{
            {QStringLiteral("name"), c[0]}, {QStringLiteral("appId"), c[0]},
            {QStringLiteral("version"), c[1]}, {QStringLiteral("branch"), QString()},
            {QStringLiteral("remotes"), QStringLiteral("Arch")},
            {QStringLiteral("description"), QString()},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), QStringLiteral("Arch")},
            {QStringLiteral("installed"), true}, {QStringLiteral("score"), -1}});
    }
    return rows;
}
// pacman -Qu / checkupdates: "name oldver -> newver".
static QVariantList parseArchUpdates(const QString& out) {
    QVariantList rows;
    static const QRegularExpression re(QStringLiteral("^(\\S+)\\s+(\\S+)\\s+->\\s+(\\S+)"));
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const auto m = re.match(line.trimmed());
        if (!m.hasMatch()) continue;
        rows.append(QVariantMap{
            {QStringLiteral("name"), m.captured(1)},
            {QStringLiteral("appId"), m.captured(1)},
            {QStringLiteral("version"), m.captured(2) + QStringLiteral(" -> ") + m.captured(3)},
            {QStringLiteral("branch"), QString()},
            {QStringLiteral("remotes"), QStringLiteral("Arch")},
            {QStringLiteral("description"), QString()},
            {QStringLiteral("lane"), QStringLiteral("Linux")},
            {QStringLiteral("source"), QStringLiteral("Arch")},
            {QStringLiteral("score"), -1}});
    }
    return rows;
}

StoreBackend::StoreBackend(QObject* parent) : QObject(parent),
    m_exe(QStandardPaths::findExecutable(QStringLiteral("flatpak"))),
    m_pacman(QStandardPaths::findExecutable(QStringLiteral("pacman"))),
    m_aur(!QStandardPaths::findExecutable(QStringLiteral("yay")).isEmpty()
              ? QStringLiteral("yay")
              : (!QStandardPaths::findExecutable(QStringLiteral("paru")).isEmpty()
                     ? QStringLiteral("paru") : QString())),
    m_status(m_pacman.isEmpty() && m_exe.isEmpty()
        ? QStringLiteral("Neither pacman nor flatpak is installed here; search and installs are unavailable, nothing invented.")
        : QStringLiteral("Real apps from the Arch repositories%1 and your Flatpak remotes — dry-run first, then install for real.")
              .arg(m_aur.isEmpty() ? QString() : QStringLiteral(" (+ AUR via %1, labelled)").arg(m_aur))) {
    m_proc.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_proc, &QProcess::readyRead, this, [this] {
        // Stream progress live: flatpak prints "Installing… 42%" style
        // lines (carriage-return separated); keep the tail verbatim.
        QString chunk = QString::fromUtf8(m_proc.readAll());
        chunk.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        m_output += chunk;
        if (m_output.size() > 20000) m_output = m_output.right(20000);
        if (m_parseOutput.size() < 4000000) m_parseOutput += chunk;
        static const QRegularExpression pct(QStringLiteral("(\\d{1,3})\\s*%"));
        auto it = pct.globalMatch(chunk);
        while (it.hasNext()) m_progress = qBound(0, it.next().captured(1).toInt(), 100);
        emit changed();
    });
    connect(&m_proc, &QProcess::finished, this, [this](int code, QProcess::ExitStatus es) {
        m_busy = false;
        const QString out = m_parseOutput;
        // checkupdates exits 2 when no updates exist — that is success.
        const bool fromCheckupdates = m_jobExe.endsWith(QStringLiteral("checkupdates"));
        const bool noUpdates = ((m_job == QStringLiteral("arch update check")
                                 || m_job == QStringLiteral("system update check"))
                                && (fromCheckupdates ? code == 2 : code == 1))
            || (m_job == QStringLiteral("aur update check") && code == 1)
            || ((m_job.startsWith(QStringLiteral("arch search"))
                 || m_job.startsWith(QStringLiteral("arch category"))
                 || m_job.startsWith(QStringLiteral("aur search"))) && code == 1);
        if ((es != QProcess::NormalExit || code != 0) && !noUpdates) {
            if (m_job == QStringLiteral("aur update check")) {
                m_output.clear(); finishSystemCheck(); emit changed(); return;
            }
            if (m_job == QStringLiteral("snapshot status")) {
                m_snapshotStatus = QStringLiteral("snapper present but listing failed (exit %1) — snapshot safety unproven.").arg(code);
                m_output.clear(); m_status = systemStatusLine();
                m_progress = -1; emit changed(); return;
            }
            if (m_job == QStringLiteral("arch repos")) {
                m_archRepos.clear(); m_output.clear();
                m_status = QStringLiteral("%1 Flatpak source(s); Arch repo list unavailable (pacman-conf exit %2).")
                               .arg(m_remotes.size()).arg(code);
                m_progress = -1; emit changed(); return;
            }
            // An Arch stage failing must not hide Flatpak results.
            if (m_job.startsWith(QStringLiteral("arch ")) && !m_exe.isEmpty()
                && !m_chainQuery.isNull()) {
                const QString q = m_chainQuery; m_chainQuery = QString();
                m_appendStage = true;
                if (m_job.contains(QStringLiteral("search")) || m_job.contains(QStringLiteral("category")))
                    run(QStringList{QStringLiteral("search"),
                         QStringLiteral("--columns=name,application,version,branch,remotes,description")}
                        + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                        QStringLiteral("search for %1").arg(q));
                else if (m_job.contains(QStringLiteral("installed")))
                    run({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
                         QStringLiteral("--columns=name,application,version")},
                        QStringLiteral("installed list"));
                else
                    run({QStringLiteral("remote-ls"), QStringLiteral("--user"), QStringLiteral("--updates"),
                         QStringLiteral("--columns=name,application,version")},
                        QStringLiteral("update check"));
                return;
            }
            m_status = QStringLiteral("%1 failed (exit %2) — exact output below.").arg(m_job).arg(code);
            m_progress = -1; emit changed(); return;
        }
        auto chainFlatpak = [&](const QStringList& args, const QString& what) {
            m_chainQuery = QString(); m_appendStage = true;
            QTimer::singleShot(0, this, [this, args, what] { run(args, what); });
        };
        if (m_job == QStringLiteral("arch installed")) {
            m_installed = parseArchInstalled(out); m_output.clear();
            if (!m_exe.isEmpty()) {
                chainFlatpak({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
                              QStringLiteral("--columns=name,application,version")},
                             QStringLiteral("installed list"));
                emit changed(); return;
            }
            m_status = QStringLiteral("%1 installed Arch package(s).").arg(m_installed.size());
        } else if (m_job == QStringLiteral("installed list")) {
            const QVariantList rows = parseRows(out, 3);
            if (m_appendStage) m_installed += rows; else m_installed = rows;
            m_appendStage = false;
            m_status = QStringLiteral("%1 installed app(s) — Arch + Flatpak.").arg(m_installed.size());
            m_output.clear();
        } else if (m_job.startsWith(QStringLiteral("arch search"))
                   || m_job.startsWith(QStringLiteral("arch category"))
                   || m_job.startsWith(QStringLiteral("aur search"))) {
            m_results = parseArchSearch(out, m_job.startsWith(QStringLiteral("aur"))
                                            ? QStringLiteral("AUR") : QStringLiteral("Arch"));
            m_output.clear();
            if (!m_exe.isEmpty() && !m_job.startsWith(QStringLiteral("aur"))) {
                chainFlatpak(QStringList{QStringLiteral("search"),
                              QStringLiteral("--columns=name,application,version,branch,remotes,description")}
                             + m_chainQuery.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                             QStringLiteral("search for %1").arg(m_chainQuery));
                emit changed(); return;
            }
            m_status = m_results.isEmpty()
                ? QStringLiteral("No matches. Try a shorter search.")
                : QStringLiteral("%1 real result(s) — review before installing.").arg(m_results.size());
        } else if (m_job.startsWith(QStringLiteral("search")) || m_job.startsWith(QStringLiteral("category"))) {
            const QVariantList rows = parseRows(out, 6);
            if (m_appendStage) m_results += rows; else m_results = rows;
            m_appendStage = false;
            m_status = m_results.isEmpty()
                ? QStringLiteral("No matches in Arch repositories or your remotes. Try a shorter search.")
                : QStringLiteral("%1 real result(s) — Arch + Flatpak, dry-run before believing any size.").arg(m_results.size());
            m_output.clear();
        } else if (m_job == QStringLiteral("arch update check")) {
            m_updates = noUpdates ? QVariantList() : parseArchUpdates(out);
            m_systemUpdates = m_updates; noteReboot(m_systemUpdates);
            m_output.clear();
            if (!m_exe.isEmpty()) {
                chainFlatpak({QStringLiteral("remote-ls"), QStringLiteral("--user"), QStringLiteral("--updates"),
                              QStringLiteral("--columns=name,application,version")},
                             QStringLiteral("update check"));
                emit changed(); return;
            }
            m_status = m_updates.isEmpty() ? QStringLiteral("No Arch app updates available.")
                : QStringLiteral("%1 Arch update(s) available.").arg(m_updates.size());
        } else if (m_job == QStringLiteral("update check")) {
            const QVariantList rows = parseRows(out, 3);
            if (m_appendStage) m_updates += rows; else m_updates = rows;
            m_appendStage = false;
            m_status = m_updates.isEmpty() ? QStringLiteral("No app updates available.")
                : QStringLiteral("%1 app update(s) available — Arch + Flatpak.").arg(m_updates.size());
            m_output.clear();
        } else if (m_job == QStringLiteral("system update check")) {
            m_systemUpdates = noUpdates ? QVariantList() : parseArchUpdates(out);
            noteReboot(m_systemUpdates);
            // Keep Store > Updates in sync for the Arch portion.
            QVariantList kept;
            for (const QVariant& v : m_updates)
                if (v.toMap().value(QStringLiteral("source")).toString() != QStringLiteral("Arch"))
                    kept.append(v);
            m_updates = m_systemUpdates + kept;
            m_output.clear();
            if (!m_aur.isEmpty()) {
                QTimer::singleShot(0, this, [this] {
