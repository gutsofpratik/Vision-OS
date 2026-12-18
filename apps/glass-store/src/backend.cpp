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
