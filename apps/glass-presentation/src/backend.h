#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QVariantList>
#include <QVariant>
#include <QVariantMap>

// Deck persistence as JSON: {"slides":[{"title":"…","body":"…"}]}.
// No PPTX/ODP import or export yet; the UI says so.
class PresentationBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Presentation)
    QML_SINGLETON
public:
    explicit PresentationBackend(QObject* parent = nullptr);
    Q_INVOKABLE QVariant saveDeck(const QString& path, const QVariantList& slides) const;
    Q_INVOKABLE QVariant loadDeck(const QString& path) const;
};
