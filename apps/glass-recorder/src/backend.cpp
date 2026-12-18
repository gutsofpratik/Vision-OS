#include "backend.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

RecorderBackend::RecorderBackend(QObject* parent) : QObject(parent) {
    m_tool = QStandardPaths::findExecutable(QStringLiteral("pw-record"));
    if (m_tool.isEmpty())
        m_tool = QStandardPaths::findExecutable(QStringLiteral("arecord"));
    refresh();
}
QString RecorderBackend::folder() const {
    return QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
        + QStringLiteral("/Recordings");
}
void RecorderBackend::refresh() {
    m_recordings.clear();
    QDir dir(folder());
    for (const QFileInfo& fi : dir.entryInfoList(
             {QStringLiteral("*.wav")}, QDir::Files, QDir::Time)) {
        m_recordings << QVariantMap{
            {QStringLiteral("name"), fi.fileName()},
            {QStringLiteral("path"), fi.absoluteFilePath()},
            {QStringLiteral("sizeKb"), int(fi.size() / 1024)},
            {QStringLiteral("modified"),
             fi.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm"))}};
    }
    emit changed();
}
void RecorderBackend::startRecording() {
    if (m_recording) return;
    if (m_tool.isEmpty()) {
        m_error = QStringLiteral("No recorder found: neither pw-record (PipeWire) "
                                 "nor arecord (ALSA) is installed, so nothing can record.");
        emit changed(); return;
    }
    QDir().mkpath(folder());
    m_currentPath = folder() + QStringLiteral("/Memo ")
        + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH.mm.ss"))
        + QStringLiteral(".wav");
    m_proc = new QProcess(this);
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        m_error = QStringLiteral("Recorder failed to start: ") + m_proc->errorString();
        m_recording = false; emit changed();
    });
    connect(m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus status) {
        bool wasRecording = m_recording;
        m_recording = false;
        if (wasRecording && status == QProcess::CrashExit)
            m_error = QStringLiteral("Recorder stopped unexpectedly. Partial file kept in ")
                + folder();
        else if (wasRecording && code != 0
                 && QFileInfo(m_currentPath).size() <= 44)
            m_error = QStringLiteral("Recording produced no audio (exit ")
                + QString::number(code)
                + QStringLiteral("). Check that a microphone is connected and not muted.");
        refresh();
    });
    QStringList args;
    if (m_tool.endsWith(QStringLiteral("arecord")))
        args = {QStringLiteral("-f"), QStringLiteral("cd"), m_currentPath};
    else
        args = {m_currentPath};
    m_error.clear();
    m_proc->start(m_tool, args);
    m_recording = true;
    emit changed();
}
void RecorderBackend::stopRecording() {
    if (!m_recording || !m_proc) return;
    m_recording = false; // finished() will refresh the list
    m_proc->terminate();
    emit changed();
}
void RecorderBackend::removeRecording(const QString& path) {
    QString clean = QDir::cleanPath(path);
    if (!clean.startsWith(QDir::cleanPath(folder()) + QLatin1Char('/'))) return;
    if (!QFile::remove(clean))
        m_error = QStringLiteral("Could not delete ") + QFileInfo(clean).fileName();
    refresh();
}
