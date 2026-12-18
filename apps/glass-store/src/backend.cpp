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
            m_installed = enrichRows(parseArchInstalled(out)); m_output.clear();
            if (!m_exe.isEmpty()) {
                chainFlatpak({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
                              QStringLiteral("--columns=name,application,version")},
                             QStringLiteral("installed list"));
                emit changed(); return;
            }
            m_status = QStringLiteral("%1 installed Arch package(s).").arg(m_installed.size());
        } else if (m_job == QStringLiteral("installed list")) {
            const QVariantList rows = enrichRows(parseRows(out, 3));
            if (m_appendStage) m_installed += rows; else m_installed = rows;
            m_appendStage = false;
            m_status = QStringLiteral("%1 installed app(s) — Arch + Flatpak.").arg(m_installed.size());
            m_output.clear();
        } else if (m_job.startsWith(QStringLiteral("arch search"))
                   || m_job.startsWith(QStringLiteral("arch category"))
                   || m_job.startsWith(QStringLiteral("aur search"))) {
            m_results = enrichRows(parseArchSearch(out, m_job.startsWith(QStringLiteral("aur"))
                                            ? QStringLiteral("AUR") : QStringLiteral("Arch")));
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
            finishResults();
        } else if (m_job.startsWith(QStringLiteral("search")) || m_job.startsWith(QStringLiteral("category"))) {
            const QVariantList rows = enrichRows(parseRows(out, 6));
            if (m_appendStage) m_results += rows; else m_results = rows;
            m_appendStage = false;
            m_status = m_results.isEmpty()
                ? QStringLiteral("No matches in Arch repositories or your remotes. Try a shorter search.")
                : QStringLiteral("%1 real result(s) — Arch + Flatpak, dry-run before believing any size.").arg(m_results.size());
            m_output.clear();
            finishResults();
        } else if (m_job == QStringLiteral("arch update check")) {
            m_updates = noUpdates ? QVariantList() : enrichRows(parseArchUpdates(out));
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
            const QVariantList rows = enrichRows(parseRows(out, 3));
            if (m_appendStage) m_updates += rows; else m_updates = rows;
            m_appendStage = false;
            m_status = m_updates.isEmpty() ? QStringLiteral("No app updates available.")
                : QStringLiteral("%1 app update(s) available — Arch + Flatpak.").arg(m_updates.size());
            m_output.clear();
        } else if (m_job == QStringLiteral("system update check")) {
            m_systemUpdates = noUpdates ? QVariantList() : enrichRows(parseArchUpdates(out));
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
                    run({QStringLiteral("-Qua")}, QStringLiteral("aur update check"),
                        QStandardPaths::findExecutable(m_aur));
                });
                emit changed(); return;
            }
            finishSystemCheck();
        } else if (m_job == QStringLiteral("aur update check")) {
            if (!noUpdates) {
                QVariantList rows = parseArchUpdates(out);
                for (QVariant& v : rows) {
                    QVariantMap m = v.toMap();
                    m[QStringLiteral("source")] = QStringLiteral("AUR");
                    m[QStringLiteral("remotes")] = QStringLiteral("AUR");
                    v = m;
                }
                rows = enrichRows(rows);
                m_systemUpdates += rows; m_updates += rows;
            }
            m_output.clear();
            finishSystemCheck();
        } else if (m_job == QStringLiteral("snapshot status")) {
            int n = 0;
            for (const QString& line : out.split(QLatin1Char('\n')))
                if (!line.trimmed().isEmpty() && line.trimmed().at(0).isDigit()) ++n;
            m_snapshotStatus = QStringLiteral("snapper root config: %1 snapshot(s) — a fresh one is taken before updating.").arg(n);
            m_output.clear();
            m_status = systemStatusLine();
        } else if (m_job == QStringLiteral("arch repos")) {
            m_archRepos.clear();
            for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                m_archRepos.append(line.trimmed());
            m_output.clear();
            m_status = QStringLiteral("%1 Flatpak source(s), %2 Arch repositor%3.")
                           .arg(m_remotes.size()).arg(m_archRepos.size())
                           .arg(m_archRepos.size() == 1 ? QStringLiteral("y") : QStringLiteral("ies"));
        } else if (m_job == QStringLiteral("sources list")) {
            m_remotes.clear();
            for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList c = line.split(QLatin1Char('\t'));
                if (c.size() >= 2)
                    m_remotes.append(QVariantMap{
                        {QStringLiteral("name"), c[0].trimmed()},
                        {QStringLiteral("url"), c[1].trimmed()}});
            }
            m_status = QStringLiteral("%1 source(s) configured.").arg(m_remotes.size());
            m_output.clear();
            const QString pc = QStandardPaths::findExecutable(QStringLiteral("pacman-conf"));
            if (!pc.isEmpty()) {
                QTimer::singleShot(0, this, [this, pc] {
                    run({QStringLiteral("--repo-list")}, QStringLiteral("arch repos"), pc);
                });
                emit changed(); return;
            }
        } else if (m_job.startsWith(QStringLiteral("system update apply"))) {
            m_status = m_rebootRecommended
                ? QStringLiteral("System update finished. A restart is recommended when convenient (kernel/core libraries changed) — never forced.")
                : QStringLiteral("System update finished. No restart needed.");
            QTimer::singleShot(0, this, [this] { checkSystemUpdates(); });
        } else if (m_job.startsWith(QStringLiteral("dry run"))) {
            m_status = QStringLiteral("%1 finished — nothing was installed.").arg(m_job);
        } else {
            m_status = QStringLiteral("%1 finished.").arg(m_job);
            if (m_job.startsWith(QStringLiteral("add source")) ||
                m_job.startsWith(QStringLiteral("remove source")))
                QTimer::singleShot(0, this, [this] { refreshRemotes(); });
            else if (m_job.contains(QStringLiteral("install of")) ||
                m_job.startsWith(QStringLiteral("uninstall")) ||
                m_job.contains(QStringLiteral("remove of")) ||
                m_job.contains(QStringLiteral("update of")) ||
                m_job.startsWith(QStringLiteral("Flatpak update")))
                QTimer::singleShot(0, this, [this] { refresh(); });
        }
        m_progress = -1;
        emit changed();
        if (m_pendingSystemCheck || m_pendingUpdateCheck) {
            QTimer::singleShot(60, this, [this] {
                if (m_busy) { // a chained stage started; retry shortly
                    if (m_pendingSystemCheck) { m_pendingSystemCheck = false; checkSystemUpdates(); }
                    else if (m_pendingUpdateCheck) { m_pendingUpdateCheck = false; checkUpdates(); }
                    return;
                }
                if (m_pendingSystemCheck) { m_pendingSystemCheck = false; checkSystemUpdates(); }
                else if (m_pendingUpdateCheck) { m_pendingUpdateCheck = false; checkUpdates(); }
            });
        }
    });
    connect(&m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_busy = false; m_progress = -1;
            m_status = QStringLiteral("could not start %1: %2").arg(m_jobExe, m_proc.errorString());
            emit changed();
        }
    });
}

QVariantList StoreBackend::categories() const {
    // Category browsing = a labelled search against the configured
    // remotes (flatpak CLI exposes no AppStream category column),
    // merged with local AppStream metadata and ranked so category
    // matches come first; results are real remote apps, never a
    // seeded catalogue.
    // query = labelled remote search (real results); appstream =
    // freedesktop categories used to rank merged results and shown
    // on rows. Rows without metadata are never hidden, only ranked
    // after category matches — absence is labelled, not filtered.
    struct Cat { const char* name; const char* query; QStringList appstream; };
    const QList<Cat> cats = {
        {"Create", "photo editor", {QStringLiteral("Graphics"), QStringLiteral("AudioVideo")}},
        {"Work", "office", {QStringLiteral("Office")}},
        {"Develop", "code editor", {QStringLiteral("Development")}},
        {"Play", "game", {QStringLiteral("Game")}},
        {"Chat", "messenger", {QStringLiteral("Network")}},
        {"Media", "music player", {QStringLiteral("AudioVideo"), QStringLiteral("Audio"), QStringLiteral("Video")}},
        {"Learn", "dictionary", {QStringLiteral("Education"), QStringLiteral("Science")}},
        {"Utilities", "utility", {QStringLiteral("Utility"), QStringLiteral("System")}}};
    QVariantList out;
    for (const Cat& c : cats)
        out.append(QVariantMap{{QStringLiteral("name"), QString::fromLatin1(c.name)},
                               {QStringLiteral("query"), QString::fromLatin1(c.query)},
                               {QStringLiteral("appstream"), c.appstream}});
    return out;
}

QVariantList StoreBackend::lanes() const {
    auto lane = [](const QString& name, const QString& tool, const QString& exe,
                   const QString& note) {
        const QString found = QStandardPaths::findExecutable(exe);
        return QVariantMap{{QStringLiteral("name"), name},
                           {QStringLiteral("tool"), tool},
                           {QStringLiteral("available"), !found.isEmpty()},
                           {QStringLiteral("note"), found.isEmpty()
                               ? QStringLiteral("not installed in this build — ") + note : note}};
    };
    return {
        lane(QStringLiteral("Linux"), QStringLiteral("Arch (pacman) / Flatpak / AppImage"),
             QStringLiteral("pacman"),
             QStringLiteral("Arch core/extra system packages + per-user Flatpak")),
        lane(QStringLiteral("Windows"), QStringLiteral("Wine / Proton + DXVK"), QStringLiteral("wine"),
             QStringLiteral("per-app prefix; kernel anti-cheat refused")),
        lane(QStringLiteral("Android"), QStringLiteral("Waydroid"), QStringLiteral("waydroid"),
             QStringLiteral("Android in LXC; banking/Play Integrity and some ARM-native apps refused")),
        lane(QStringLiteral("macOS"), QStringLiteral("Darling (experimental)"), QStringLiteral("darling"),
             QStringLiteral("experimental, CLI tools mainly; GUI/Metal not promised"))};
}

void StoreBackend::run(const QStringList& args, const QString& what,
                       const QString& exe, const QStringList& env) {
    const QString program = exe.isEmpty() ? m_exe : exe;
    if (program.isEmpty()) {
        m_status = QStringLiteral("required tool is not installed; %1 unavailable, nothing invented.").arg(what);
        emit changed(); return;
    }
    if (m_busy) { m_status = QStringLiteral("busy: %1 still running").arg(m_job); emit changed(); return; }
    m_job = what; m_jobExe = program; m_busy = true; m_progress = -1;
    m_output.clear(); m_parseOutput.clear();
    m_status = QStringLiteral("running %1…").arg(what);
    QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
    for (const QString& kv : env) {
        const int eq = kv.indexOf(QLatin1Char('='));
        if (eq > 0) e.insert(kv.left(eq), kv.mid(eq + 1));
    }
    m_proc.setProcessEnvironment(e);
    emit changed();
    m_proc.start(program, args);
}
void StoreBackend::cancel() {
    if (!m_busy) return;
    if (m_job.startsWith(QStringLiteral("Arch ")) || m_job.startsWith(QStringLiteral("system update apply"))) {
        m_status = QStringLiteral("not cancelling %1 — interrupting pacman mid-transaction can corrupt the package database.").arg(m_job);
        emit changed(); return;
    }
    m_proc.terminate();
    const QString job = m_job;
    QTimer::singleShot(3000, this, [this, job] {
        if (m_busy && m_job == job) m_proc.kill();
    });
    m_status = QStringLiteral("cancelling %1…").arg(m_job);
    emit changed();
}
void StoreBackend::refresh() {
    m_appendStage = false; m_chainQuery = QStringLiteral("");
    if (!m_pacman.isEmpty()) {
        run({QStringLiteral("-Qe")}, QStringLiteral("arch installed"), m_pacman);
        return;
    }
    run({QStringLiteral("list"), QStringLiteral("--user"), QStringLiteral("--app"),
         QStringLiteral("--columns=name,application,version")}, QStringLiteral("installed list"));
}
void StoreBackend::search(const QString& query) {
    const QString q = query.trimmed();
    if (q.isEmpty()) { m_status = QStringLiteral("type a search first"); emit changed(); return; }
    if (q.startsWith(QLatin1Char('-'))) { m_status = QStringLiteral("search may not start with '-'"); emit changed(); return; }
    QSettings st(QStringLiteral("GlassOS"), QStringLiteral("glass-store"));
    QStringList recent = st.value(QStringLiteral("recentSearches")).toStringList();
    recent.removeAll(q); recent.prepend(q);
    while (recent.size() > 8) recent.removeLast();
    st.setValue(QStringLiteral("recentSearches"), recent);
    m_appendStage = false;
    m_pendingCategoryCats.clear();
    if (q.startsWith(QStringLiteral("aur:"))) {
        const QString term = q.mid(4).trimmed();
        if (m_aur.isEmpty() || term.isEmpty() || term.startsWith(QLatin1Char('-'))) {
            m_status = m_aur.isEmpty()
                ? QStringLiteral("AUR helper (yay/paru) is not installed; AUR search unavailable, nothing invented.")
                : QStringLiteral("type a term after aur:");
            emit changed(); return;
        }
        m_chainQuery = QString();
        run(QStringList{QStringLiteral("-Ss")} + term.split(QLatin1Char(' '), Qt::SkipEmptyParts),
            QStringLiteral("aur search for %1").arg(term),
            QStandardPaths::findExecutable(m_aur));
        return;
    }
    m_chainQuery = q;
    if (!m_pacman.isEmpty()) {
        run(QStringList{QStringLiteral("-Ss")} + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
            QStringLiteral("arch search for %1").arg(q), m_pacman);
        return;
    }
    run(QStringList{QStringLiteral("search"),
         QStringLiteral("--columns=name,application,version,branch,remotes,description")}
            + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
        QStringLiteral("search for %1").arg(q));
}
void StoreBackend::browseCategory(const QString& category) {
    for (const QVariant& v : categories()) {
        const QVariantMap c = v.toMap();
        if (c.value(QStringLiteral("name")).toString() == category) {
            const QString q = c.value(QStringLiteral("query")).toString();
            m_pendingCategoryCats =
                c.value(QStringLiteral("appstream")).toStringList();
            m_appendStage = false; m_chainQuery = q;
            if (!m_pacman.isEmpty()) {
                run(QStringList{QStringLiteral("-Ss")} + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                    QStringLiteral("arch category %1").arg(category), m_pacman);
                return;
            }
            run(QStringList{QStringLiteral("search"),
                 QStringLiteral("--columns=name,application,version,branch,remotes,description")}
                    + q.split(QLatin1Char(' '), Qt::SkipEmptyParts),
                QStringLiteral("category %1").arg(category));
            return;
        }
    }
    m_status = QStringLiteral("unknown category: %1").arg(category); emit changed();
}
static bool checkIds(StoreBackend* self, const QString& remote, const QString& appId, QString& err) {
    Q_UNUSED(self)
    if (!safeId(remote) || !safeId(appId)) {
        err = QStringLiteral("refused: remote/app id contains characters outside [A-Za-z0-9._-]");
        return false;
    }
    return true;
}
void StoreBackend::detail(const QString& remote, const QString& appId) {
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    run({QStringLiteral("remote-info"), QStringLiteral("--user"), remote, appId},
        QStringLiteral("detail for %1").arg(appId));
}
void StoreBackend::dryRun(const QString& remote, const QString& appId) {
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    run({QStringLiteral("install"), QStringLiteral("--user"), QStringLiteral("--dry-run"),
         QStringLiteral("--noninteractive"), remote, appId},
        QStringLiteral("dry run of %1 from %2").arg(appId, remote));
}
void StoreBackend::install(const QString& remote, const QString& appId) {
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    run({QStringLiteral("install"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive"), remote, appId},
        QStringLiteral("install of %1 from %2").arg(appId, remote));
}
QVariant StoreBackend::leftoverScan(const QString& appId) const {
    // What uninstall --delete-data would remove: ~/.var/app/<id> tree.
    if (!safeId(appId))
        return QVariant(QVariantMap{{QStringLiteral("ok"), false},
            {QStringLiteral("text"), QStringLiteral("refused: unsafe app id")}});
    const QString dir = QDir::homePath() + QStringLiteral("/.var/app/") + appId;
    qint64 bytes = 0; int files = 0;
    QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) { it.next(); bytes += it.fileInfo().size(); ++files; }
    return QVariant(QVariantMap{
        {QStringLiteral("ok"), true}, {QStringLiteral("path"), dir},
        {QStringLiteral("files"), files}, {QStringLiteral("size"), humanSize(bytes)},
        {QStringLiteral("text"), files
            ? QStringLiteral("Leftover data: %1 file(s), %2 in %3 — removed on uninstall.")
                  .arg(files).arg(humanSize(bytes), dir)
            : QStringLiteral("No leftover data found in %1.").arg(dir)}});
}
void StoreBackend::uninstall(const QString& appId) {
    if (!safeId(appId)) {
        m_status = QStringLiteral("refused: app id contains characters outside [A-Za-z0-9._-]");
        emit changed(); return;
    }
    run({QStringLiteral("uninstall"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive"), QStringLiteral("--delete-data"), appId},
        QStringLiteral("uninstall of %1 (with leftover data removal)").arg(appId));
}
void StoreBackend::checkUpdates() {
    if (m_busy) { m_pendingUpdateCheck = true; return; }
    // All app updates: Arch (checkupdates = read-only temp sync DB,
    // never a partial -Sy) then Flatpak, merged with source labels.
    m_appendStage = false; m_chainQuery = QStringLiteral("");
    const QString cu = QStandardPaths::findExecutable(QStringLiteral("checkupdates"));
    if (!cu.isEmpty()) {
        run({}, QStringLiteral("arch update check"), cu);
        return;
    }
    if (!m_pacman.isEmpty()) {
        run({QStringLiteral("-Qu")}, QStringLiteral("arch update check"), m_pacman);
        return;
    }
    run({QStringLiteral("remote-ls"), QStringLiteral("--user"), QStringLiteral("--updates"),
         QStringLiteral("--columns=name,application,version")}, QStringLiteral("update check"));
}
void StoreBackend::applyUpdates() {
    run({QStringLiteral("update"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive")}, QStringLiteral("Flatpak update"));
}

QVariant StoreBackend::analyseFile(const QString& rawPath) const {
    QString path = rawPath.trimmed();
    if (path.startsWith(QStringLiteral("~/"))) path = QDir::homePath() + path.mid(1);
    const QFileInfo fi(path);
    const QString name = fi.fileName().toLower();
    const QString ext = fi.suffix().toLower();
    QString lane, verdict, blockers, route, tool;
    int score = 0;
    auto has = [&](const char* w) { return name.contains(QLatin1String(w)); };
    bool routable = true;
    if (name.contains(QStringLiteral(".pkg.tar."))) {
        lane = QStringLiteral("Linux"); score = 90; tool = QStringLiteral("pacman");
        verdict = QStringLiteral("Arch package — install with pacman -U (admin authorisation)");
        route = QStringLiteral("pkexec pacman -U <file>");
        blockers = QStringLiteral("Only install packages you built or trust; dependencies must resolve from your repos.");
    } else if (ext == QLatin1String("flatpakref") || ext == QLatin1String("flatpak")) {
        lane = QStringLiteral("Linux"); score = 95; tool = QStringLiteral("flatpak");
        verdict = QStringLiteral("Install via Flatpak (dry-run first)");
        route = QStringLiteral("flatpak install --user <file>");
        blockers = QStringLiteral("Remote must be configured; permissions shown before install.");
    } else if (ext == QLatin1String("appimage")) {
        lane = QStringLiteral("Linux"); score = 85; tool = QStringLiteral("fusermount3");
        verdict = QStringLiteral("Run as AppImage (per-app permissions)");
        route = QStringLiteral("AppImage launcher (FUSE)");
        blockers = QStringLiteral("Needs FUSE; no auto-update unless the app ships it.");
    } else if (ext == QLatin1String("deb") || ext == QLatin1String("rpm")) {
        lane = QStringLiteral("Linux"); score = 35; tool = QString(); routable = false;
        verdict = QStringLiteral("Verdict only — prefer Flatpak/native");
        route = QStringLiteral("Dependency check before any install");
        blockers = QStringLiteral("Vision is Arch-based; .deb/.rpm dependencies may not resolve. Not auto-installed.");
    } else if (ext == QLatin1String("exe") || ext == QLatin1String("msi")) {
        lane = QStringLiteral("Windows"); tool = QStringLiteral("wine");
        route = QStringLiteral("Wine/Proton per-app prefix + DXVK/VKD3D");
        if (has("valorant") || has("vanguard") || has("easyanticheat") || has("battleye")
            || has("faceit") || has("kernel") && has("driver")) {
            score = 5; verdict = QStringLiteral("Blocked: kernel-level anti-cheat");
            blockers = QStringLiteral("Kernel anti-cheat cannot run under Wine/Proton. No workaround promised.");
        } else if (has("setup") || has("install")) {
            score = 65; verdict = QStringLiteral("Installer via Wine prefix (test first)");
            blockers = QStringLiteral("Drivers, kernel services and some DRM will not work.");
        } else {
            score = 70; verdict = QStringLiteral("Run via Wine/Proton prefix");
            blockers = QStringLiteral("Per-app GPU choice; some Adobe/Office features incomplete.");
        }
    } else if (ext == QLatin1String("apk")) {
        lane = QStringLiteral("Android"); tool = QStringLiteral("waydroid");
        route = QStringLiteral("Waydroid container: waydroid app install <file>");
        if (has("bank") || has("pay") || has("wallet")) {
            score = 15; verdict = QStringLiteral("Likely blocked: Play Integrity / banking checks");
            blockers = QStringLiteral("Banking and Play Integrity apps usually refuse Waydroid.");
        } else {
            score = 70; verdict = QStringLiteral("Install in Waydroid");
            blockers = QStringLiteral("ARM-native games and NVIDIA GPU acceleration not promised; iGPU path preferred.");
        }
    } else if (ext == QLatin1String("app") || ext == QLatin1String("dmg")) {
        lane = QStringLiteral("macOS"); score = 15; tool = QStringLiteral("darling"); routable = false;
        verdict = QStringLiteral("Darling experimental — command-line tools mainly");
        route = QStringLiteral("Darling (experimental lane)");
        blockers = QStringLiteral("Modern GUI/Metal apps, Xcode GUI, Final Cut/Logic not promised.");
    } else {
        lane = QStringLiteral("Unknown"); score = 0; routable = false;
        verdict = QStringLiteral("No lane for this file type");
        route = QStringLiteral("—");
        blockers = QStringLiteral("Supported: Flatpak/AppImage/.deb, .exe/.msi, .apk, .app/.dmg (experimental).");
    }
    const bool toolPresent = tool.isEmpty()
        || !QStandardPaths::findExecutable(tool).isEmpty();
    return QVariant(QVariantMap{
        {QStringLiteral("file"), fi.fileName()}, {QStringLiteral("path"), fi.absoluteFilePath()},
        {QStringLiteral("exists"), fi.exists()},
        {QStringLiteral("size"), fi.exists() ? humanSize(fi.size()) : QStringLiteral("—")},
        {QStringLiteral("lane"), lane}, {QStringLiteral("score"), score},
        {QStringLiteral("verdict"), verdict}, {QStringLiteral("route"), route},
        {QStringLiteral("blockers"), blockers}, {QStringLiteral("tool"), tool},
        {QStringLiteral("toolPresent"), toolPresent},
        {QStringLiteral("canRoute"), routable && score >= 40 && toolPresent && fi.exists()}});
}

void StoreBackend::routeFile(const QString& rawPath) {
    const QVariantMap v = analyseFile(rawPath).toMap();
    const QString path = v.value(QStringLiteral("path")).toString();
    const QString lane = v.value(QStringLiteral("lane")).toString();
    const int score = v.value(QStringLiteral("score")).toInt();
    if (!v.value(QStringLiteral("exists")).toBool()) {
        m_status = QStringLiteral("file not found: %1 — nothing routed.").arg(path);
        emit changed(); return;
    }
    if (score < 40) {
        m_status = QStringLiteral("refused (%1/100): %2").arg(score)
                       .arg(v.value(QStringLiteral("verdict")).toString());
        emit changed(); return;
    }
    const QString tool = v.value(QStringLiteral("tool")).toString();
    if (!tool.isEmpty() && QStandardPaths::findExecutable(tool).isEmpty()) {
        m_status = QStringLiteral("%1 lane tool '%2' is not installed in this build — verdict only, nothing faked.")
                       .arg(lane, tool);
        emit changed(); return;
    }
    const QString ext = QFileInfo(path).suffix().toLower();
    if (QFileInfo(path).fileName().toLower().contains(QStringLiteral(".pkg.tar."))) {
        const QString pk = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
        if (pk.isEmpty()) {
            m_status = QStringLiteral("pkexec is not installed; Arch package installs need admin authorisation, nothing faked.");
            emit changed(); return;
        }
        run({QStandardPaths::findExecutable(QStringLiteral("pacman")),
             QStringLiteral("-U"), QStringLiteral("--noconfirm"), path},
            QStringLiteral("Arch package install of %1").arg(QFileInfo(path).fileName()), pk);
    } else if (lane == QStringLiteral("Linux") && (ext == QLatin1String("flatpakref") || ext == QLatin1String("flatpak"))) {
        run({QStringLiteral("install"), QStringLiteral("--user"),
             QStringLiteral("--noninteractive"), path},
            QStringLiteral("install of %1").arg(QFileInfo(path).fileName()));
    } else if (lane == QStringLiteral("Linux") && ext == QLatin1String("appimage")) {
        QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::ExeOwner);
        const bool ok = QProcess::startDetached(path, {});
        m_status = ok ? QStringLiteral("launched AppImage %1").arg(QFileInfo(path).fileName())
                      : QStringLiteral("could not launch AppImage %1 (FUSE missing?)").arg(path);
        emit changed();
    } else if (lane == QStringLiteral("Windows")) {
        // Per-app prefix under ~/.local/share/glass-compat/wine/<name>.
        const QString prefix = QDir::homePath() + QStringLiteral("/.local/share/glass-compat/wine/")
            + QFileInfo(path).completeBaseName();
        QDir().mkpath(prefix);
        run(ext == QLatin1String("msi")
                ? QStringList{QStringLiteral("msiexec"), QStringLiteral("/i"), path}
                : QStringList{path},
            QStringLiteral("Windows install of %1 (prefix %2)").arg(QFileInfo(path).fileName(), prefix),
            QStandardPaths::findExecutable(QStringLiteral("wine")),
            {QStringLiteral("WINEPREFIX=") + prefix});
    } else if (lane == QStringLiteral("Android")) {
        run({QStringLiteral("app"), QStringLiteral("install"), path},
            QStringLiteral("Android install of %1").arg(QFileInfo(path).fileName()),
            QStandardPaths::findExecutable(QStringLiteral("waydroid")));
    } else {
        m_status = QStringLiteral("no automatic route for %1 (%2/100) — %3")
                       .arg(lane).arg(score).arg(v.value(QStringLiteral("verdict")).toString());
        emit changed();
    }
}

QStringList StoreBackend::recentSearches() const {
    return QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-store"))
        .value(QStringLiteral("recentSearches")).toStringList();
}
void StoreBackend::clearRecentSearches() {
    QSettings(QStringLiteral("GlassOS"), QStringLiteral("glass-store"))
        .remove(QStringLiteral("recentSearches"));
    emit changed();
}
void StoreBackend::refreshRemotes() {
    run({QStringLiteral("remotes"), QStringLiteral("--user"),
         QStringLiteral("--columns=name,url")}, QStringLiteral("sources list"));
}
void StoreBackend::addRemote(const QString& name, const QString& url) {
    const QString n = name.trimmed(), u = url.trimmed();
    const QUrl parsed(u);
    if (!safeId(n) || (parsed.scheme() != QStringLiteral("https")
                       && parsed.host() != QStringLiteral("localhost"))) {
        m_status = QStringLiteral("refused: source name must be [A-Za-z0-9._+@-] and URL https (http only for localhost).");
        emit changed(); return;
    }
    run({QStringLiteral("remote-add"), QStringLiteral("--user"),
         QStringLiteral("--if-not-exists"), n, u},
        QStringLiteral("add source %1").arg(n));
}
void StoreBackend::removeRemote(const QString& name) {
    if (!safeId(name)) {
        m_status = QStringLiteral("refused: unsafe source name"); emit changed(); return;
    }
    run({QStringLiteral("remote-delete"), QStringLiteral("--user"),
         QStringLiteral("--force"), name},
        QStringLiteral("remove source %1").arg(name));
}
void StoreBackend::launchApp(const QString& appId) {
    if (!safeId(appId) || m_exe.isEmpty()) {
        m_status = m_exe.isEmpty()
            ? QStringLiteral("flatpak is not installed; cannot launch.")
            : QStringLiteral("refused: unsafe app id");
        emit changed(); return;
    }
    const bool ok = QProcess::startDetached(m_exe, {QStringLiteral("run"), appId});
    m_status = ok ? QStringLiteral("Launched %1.").arg(appId)
                  : QStringLiteral("Could not launch %1.").arg(appId);
    emit changed();
}
void StoreBackend::updateOne(const QString& appId) {
    if (!safeId(appId)) {
        m_status = QStringLiteral("refused: unsafe app id"); emit changed(); return;
    }
    run({QStringLiteral("update"), QStringLiteral("--user"),
         QStringLiteral("--noninteractive"), appId},
        QStringLiteral("Flatpak update of %1").arg(appId));
}
void StoreBackend::showHistory() {
    run({QStringLiteral("history"), QStringLiteral("--user")},
        QStringLiteral("install history"));
}

// ---- Arch / AUR dispatch (source-labelled) ----
static QString pkexecPath() { return QStandardPaths::findExecutable(QStringLiteral("pkexec")); }
void StoreBackend::detailApp(const QString& source, const QString& remote, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { detail(remote, appId); return; }
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    if (source == QStringLiteral("AUR")) {
        if (m_aur.isEmpty()) { m_status = QStringLiteral("AUR helper not installed."); emit changed(); return; }
        run({QStringLiteral("-Si"), appId}, QStringLiteral("AUR detail for %1").arg(appId),
            QStandardPaths::findExecutable(m_aur));
        return;
    }
    run({QStringLiteral("-Si"), remote + QLatin1Char('/') + appId},
        QStringLiteral("Arch detail for %1/%2").arg(remote, appId), m_pacman);
}
void StoreBackend::dryRunApp(const QString& source, const QString& remote, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { dryRun(remote, appId); return; }
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    if (source == QStringLiteral("AUR")) { detailApp(source, remote, appId); return; }
    // -Sp resolves dependencies and prints name/version/download size
    // without installing anything (verified against real pacman).
    run({QStringLiteral("-Sp"), QStringLiteral("--print-format"),
         QStringLiteral("%n %v %s"), remote + QLatin1Char('/') + appId},
        QStringLiteral("dry run of %1/%2 (dependencies + download size, nothing installed)")
            .arg(remote, appId), m_pacman);
}
void StoreBackend::installApp(const QString& source, const QString& remote, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { install(remote, appId); return; }
    QString err;
    if (!checkIds(this, remote, appId, err)) { m_status = err; emit changed(); return; }
    if (source == QStringLiteral("AUR")) {
        // Backend-pending, labelled: an AUR build runs arbitrary PKGBUILD
        // code, and --noconfirm would skip the review entirely. Refuse
        // until a real PKGBUILD review sheet exists.
        m_status = QStringLiteral("AUR install of %1 is not wired yet: it needs a PKGBUILD review step first (backend-pending). Review it, then install from Terminal with %2 -S %1.")
                       .arg(appId, m_aur.isEmpty() ? QStringLiteral("yay") : m_aur);
        emit changed();
        return;
    }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec is not installed; Arch installs need admin authorisation, nothing faked.");
        emit changed(); return;
    }
    run({m_pacman, QStringLiteral("-S"), QStringLiteral("--needed"), QStringLiteral("--noconfirm"),
         remote + QLatin1Char('/') + appId},
        QStringLiteral("Arch install of %1/%2").arg(remote, appId), pk);
}
void StoreBackend::removeApp(const QString& source, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { uninstall(appId); return; }
    if (!safeId(appId)) { m_status = QStringLiteral("refused: unsafe package name"); emit changed(); return; }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec is not installed; Arch removal needs admin authorisation, nothing faked.");
        emit changed(); return;
    }
    // -R only (not -Rns): never cascade-remove dependencies silently.
    run({m_pacman, QStringLiteral("-R"), QStringLiteral("--noconfirm"), appId},
        QStringLiteral("Arch remove of %1").arg(appId), pk);
}
void StoreBackend::updateApp(const QString& source, const QString& appId) {
    if (source == QStringLiteral("Flatpak")) { updateOne(appId); return; }
    if (!safeId(appId)) { m_status = QStringLiteral("refused: unsafe package name"); emit changed(); return; }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec is not installed; Arch updates need admin authorisation, nothing faked.");
        emit changed(); return;
    }
    // Never `pacman -S <one pkg>` against a newer sync DB: that is a
    // partial upgrade and can break the system. Arch updates apply as
    // one full -Syu in System Update (snapshot first).
    m_status = QStringLiteral("%1 updates with the full system update — open System Update (snapshot first, no forced reboot).").arg(appId);
    emit changed();
}

// ---- System Update (all Arch-related updates; snapshot-first) ----
QString StoreBackend::systemStatusLine() const {
    if (m_systemUpdates.isEmpty())
        return QStringLiteral("System is up to date (Arch repositories checked read-only).");
    return QStringLiteral("%1 system update(s) available — snapshot first, then one full pacman -Syu. No forced reboot.")
        .arg(m_systemUpdates.size());
}
void StoreBackend::noteReboot(const QVariantList& rows) {
    m_rebootRecommended = false;
    for (const QVariant& v : rows) {
        const QString n = v.toMap().value(QStringLiteral("appId")).toString();
        if (n.startsWith(QStringLiteral("linux")) || n == QStringLiteral("systemd")
            || n == QStringLiteral("glibc") || n.startsWith(QStringLiteral("nvidia")))
            m_rebootRecommended = true;
    }
}
void StoreBackend::finishSystemCheck() {
    // Snapshot health is part of the verdict, checked every time.
    const QString snapper = QStandardPaths::findExecutable(QStringLiteral("snapper"));
    if (!snapper.isEmpty()) {
        QTimer::singleShot(0, this, [this, snapper] {
            run({QStringLiteral("-c"), QStringLiteral("root"), QStringLiteral("list")},
                QStringLiteral("snapshot status"), snapper);
        });
        m_status = systemStatusLine();
        emit changed(); return;
    }
    m_snapshotStatus = QStandardPaths::findExecutable(QStringLiteral("timeshift")).isEmpty()
        ? QStringLiteral("No snapshot tool found (snapper/timeshift) — updating has no rollback safety net.")
        : QStringLiteral("timeshift found; snapshot creation is not wired yet — no automatic rollback point.");
    m_status = systemStatusLine();
    emit changed();
}
void StoreBackend::checkSystemUpdates() {
    if (m_busy) { m_pendingSystemCheck = true; return; }
    // Read-only: checkupdates syncs a TEMP database; pacman -Qu reads
    // the existing sync DB. Never a bare -Sy (partial-upgrade risk).
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; system updates unavailable, nothing invented.");
        emit changed(); return;
    }
    const QString cu = QStandardPaths::findExecutable(QStringLiteral("checkupdates"));
    if (!cu.isEmpty()) { run({}, QStringLiteral("system update check"), cu); return; }
    run({QStringLiteral("-Qu")}, QStringLiteral("system update check"), m_pacman);
}
void StoreBackend::applySystemUpdate(bool allowNoSnapshot) {
    if (m_pacman.isEmpty()) {
        m_status = QStringLiteral("pacman is not installed here; nothing to apply.");
        emit changed(); return;
    }
    const QString pk = pkexecPath();
    if (pk.isEmpty()) {
        m_status = QStringLiteral("pkexec is not installed; system updates need admin authorisation, nothing faked.");
        emit changed(); return;
    }
    const QString snapper = QStandardPaths::findExecutable(QStringLiteral("snapper"));
    if (!snapper.isEmpty()) {
        // Fixed script, no user input interpolated: snapshot must
        // succeed before pacman runs; failure stops the update.
        run({QStringLiteral("/bin/sh"), QStringLiteral("-c"),
             QStringLiteral("snapper -c root create --description 'Vision pre-update' && pacman -Syu --noconfirm")},
            QStringLiteral("system update apply (snapshot first)"), pk);
        return;
    }
    if (!allowNoSnapshot) {
        m_status = QStringLiteral("No snapshot tool (snapper) — refusing to update without a rollback point unless you confirm explicitly.");
        emit changed(); return;
    }
    run({m_pacman, QStringLiteral("-Syu"), QStringLiteral("--noconfirm")},
        QStringLiteral("system update apply (no snapshot — confirmed)"), pk);
}

QVariantList StoreBackend::enrichRows(const QVariantList& rows) {
    m_appStream.load(); // lazy, once; refreshAppStream() rescans
    return m_appStream.enrichAll(rows);
}
void StoreBackend::finishResults() {
    if (!m_pendingCategoryCats.isEmpty() && m_results.size() > 1) {
        // Stable partition: AppStream category matches first.
        QVariantList matching, rest;
        for (const QVariant& v : m_results) {
            if (AppStreamIndex::rowInCategories(v.toMap(), m_pendingCategoryCats))
                matching.append(v);
            else
                rest.append(v);
        }
        if (!matching.isEmpty()) m_results = matching + rest;
    }
    m_pendingCategoryCats.clear();
    if (!m_results.isEmpty()) {
        int withMeta = 0;
        for (const QVariant& v : m_results)
            if (v.toMap().value(QStringLiteral("hasAppStream")).toBool())
                ++withMeta;
        m_status += QStringLiteral(" AppStream metadata for %1 of %2.")
                        .arg(withMeta).arg(m_results.size());
    }
}
void StoreBackend::refreshAppStream() {
    m_appStream.load(true);
    m_results = m_appStream.enrichAll(m_results);
    m_installed = m_appStream.enrichAll(m_installed);
    m_updates = m_appStream.enrichAll(m_updates);
    m_systemUpdates = m_appStream.enrichAll(m_systemUpdates);
    m_status = m_appStream.status();
    emit changed();
}
QVariant StoreBackend::metadataFor(const QString& source,
                                   const QString& remote,
                                   const QString& appId) {
    m_appStream.load();
    return QVariant(m_appStream.enrich(QVariantMap{
        {QStringLiteral("name"), appId}, {QStringLiteral("appId"), appId},
        {QStringLiteral("source"), source},
        {QStringLiteral("remotes"), remote},
        {QStringLiteral("description"), QString()}}));
}

bool StoreBackend::snapshotAvailable() const {
    return !QStandardPaths::findExecutable(QStringLiteral("snapper")).isEmpty();
}
