#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Bundled offline English / Hindi / Marathi word-and-phrase dictionary.
// This is dictionary lookup with longest-phrase matching, NOT sentence
// machine translation: word order and grammar are not transformed, and
// the UI says so plainly. Unknown words are marked [?word], never
// guessed. Romanisation is stored per entry (not generated), so it is
// only shown where the dictionary actually knows it. History and
// favourites persist in QSettings (local only, no network anywhere).
class TranslateBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Translator) // not "Translate": QtQuick already has a Translate transform type
    QML_SINGLETON
    Q_PROPERTY(int entryCount READ entryCount CONSTANT)
    Q_PROPERTY(int phraseCount READ phraseCount CONSTANT)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList history READ history NOTIFY changed)
    Q_PROPERTY(QVariantList favourites READ favourites NOTIFY changed)
public:
    explicit TranslateBackend(QObject* parent = nullptr);
    int entryCount() const;
    int phraseCount() const;
    QString error() const { return m_error; }
    QVariantList history() const { return m_history; }
    QVariantList favourites() const { return m_favourites; }
    // Languages: "en", "hi", "mr". Returns {result, roman, known,
    // total, derived, words:[{source,target,roman,known,derived}],
    // unknown:[...]}. English contractions expand first (don't ->
    // do not); derived forms (books, reading) match via a root
    // word the dictionary contains and are flagged derived, with
    // the root's gloss — no inflection is invented. Hindi/Marathi
    // input may also be typed in romanised form (namaste, dhanyavaad)
    // when translating from hi/mr.
    Q_INVOKABLE QVariant translateEx(const QString& text, const QString& from,
                                     const QString& to) const;
    // Compat: toHindi=true English->Hindi, false Hindi->English.
    Q_INVOKABLE QVariant translate(const QString& text, bool toHindi) const;
    // Autocomplete: dictionary entries starting with prefix, in `lang`.
    // Returns [{word, gloss, roman}] (max 8).
    Q_INVOKABLE QVariant suggest(const QString& prefix, const QString& lang) const;
    Q_INVOKABLE QStringList phrasebook() const;
    Q_INVOKABLE void recordHistory(const QString& source, const QString& target,
                                   const QString& from, const QString& to);
    Q_INVOKABLE void clearHistory();
    Q_INVOKABLE void removeHistory(int index);
    Q_INVOKABLE bool toggleFavourite(const QString& source, const QString& target,
                                     const QString& from, const QString& to);
    Q_INVOKABLE void removeFavourite(int index);
    Q_INVOKABLE bool copyText(const QString& text);
    Q_INVOKABLE QString clipboardText() const;
    // Dev-only: true when GLASS_DEMO_SEED is set, so screenshot QA
    // seeds a representative example instead of an empty window.
    Q_INVOKABLE bool screenshotDemo() const { return !qgetenv("GLASS_DEMO_SEED").isEmpty(); }
    Q_INVOKABLE bool screenshotMode() const { return !qgetenv("GLASS_SCREENSHOT").isEmpty(); }
signals: void changed();
private:
    void save() const;
    QString m_error;
    QVariantList m_history;     // {source,target,from,to}, newest first
    QVariantList m_favourites;  // same shape
};
