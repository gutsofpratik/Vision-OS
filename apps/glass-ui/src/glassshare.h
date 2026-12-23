#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Adaptive share sheet engine (Pratik, Dec 23 2026): the share
// button lists the apps that are actually installed and can
// receive this payload -- WhatsApp/Mail/browsers/Files/mime
// handlers discovered fresh from XDG desktop entries on every
// open (MimeType incl. x-scheme-handler/*, Categories). Nothing
// is seeded: install an app and it appears next open, remove it
// and it is gone (never a faded placeholder row). Launching
// expands the entry's Exec field codes per the Desktop Entry
// spec, with a payload shaped for the target kind (mailto:
// compose for Mail, wa.me/tg:// share links for messengers that
// declare those schemes, the file itself for mime handlers).
class GlassShare : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShareTargets)
    QML_SINGLETON
public:
    explicit GlassShare(QObject* parent = nullptr) : QObject(parent) {}

    // kind: "files" | "url" | "text". Returns rows for
    // GlassSharePopover: {id,label,icon,iconUrl,kind,detail}
    // where id is the desktop id, kind is
    // messaging|mail|browser|files|app. Empty list = honest
    // empty state (caller shows it, no invented targets).
    Q_INVOKABLE QVariantList targetsFor(const QString& kind,
                                        const QStringList& paths,
                                        const QString& text,
                                        const QString& url,
                                        const QString& sourceAppId) const;
    // Launch `appId` with the payload. Re-scans first: an app
    // removed since the sheet opened reports honestly instead
    // of launching a stale command. {ok, message}
    // Utility-row clipboard (Copy Link / Copy Path).
    Q_INVOKABLE bool copyText(const QString& text) const;
    Q_INVOKABLE QVariantMap shareTo(const QString& appId,
                                    const QString& kind,
                                    const QStringList& paths,
                                    const QString& text,
                                    const QString& url,
                                    const QString& title) const;
};
