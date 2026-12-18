#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
class QSyntaxHighlighter;
// UTF-8 plain-text load/save + basic syntax tint + recents/folder listing.
// loadFile/saveFile return {ok,path,text,error} so each tab owns its state.
// Saves are atomic (QSaveFile) and write failures are reported, not hidden.
// Syntax tint is a real QSyntaxHighlighter on the editor's QTextDocument
// (markdown / code / plain rules by extension) — editing offsets untouched.
class TextBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Doc)
    QML_SINGLETON
    Q_PROPERTY(QString path READ path NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit TextBackend(QObject* parent = nullptr);
    QString path() const { return m_path; }
    QString status() const { return m_status; }
    Q_INVOKABLE QVariant loadFile(const QString& path);
    Q_INVOKABLE QVariant saveFile(const QString& path, const QString& text);
    Q_INVOKABLE QString load(const QString& path);
    Q_INVOKABLE bool save(const QString& path, const QString& text);
    Q_INVOKABLE QString defaultPath() const;
    // Attach/re-tint the highlighter; returns the language label shown in UI.
    Q_INVOKABLE QString attachHighlighter(QObject* quickDocument,
                                          const QString& path, bool dark);
    Q_INVOKABLE QVariantList recents() const;
    Q_INVOKABLE void noteRecent(const QString& path);
    // Text-ish files beside the given document (sidebar "In this folder").
    Q_INVOKABLE QVariantList folderFiles(const QString& docPath) const;
    Q_INVOKABLE QString setting(const QString& key, const QString& fallback) const;
    Q_INVOKABLE void setSetting(const QString& key, const QString& value);
signals: void changed();
private:
    QString expand(const QString& p) const;
    QString m_path, m_status;
    QSyntaxHighlighter* m_highlighter = nullptr;
};
