#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
// Hand-written recursive-descent parser (no eval, ever) + unit converter.
// Supports implicit multiplication (2π, 3(1+2)), factorial, percent
// postfix vs modulo, scientific notation, DEG/RAD trig, ans,
// spelled-out numbers ("five km in miles", "twenty-five + three";
// a same-named variable wins), numi-style date arithmetic in strict
// anchored shapes only ("today + 30 days", "today - 2 weeks",
// "30 days from today", "days between 2026-01-01 and 2026-02-01";
// ISO dates, day/week/month/year units), and a
// non-recording preview for live display. Converter factors are exact
// definitions where they exist; temperature is affine; SI data units
// (KB = 1000 B) and binary units (KiB = 1024 B) stay honestly separate.
// Tape + memory + Math Notes + UI prefs persist in QSettings
// (per-user config, local only). Currency conversion uses only
// manual rates the user saved (units per 1 USD, QSettings, with
// the date they were last changed) — rates are never fetched,
// seeded or guessed, and without a saved rate for a currency
// every conversion touching it is an honest error.
class CalcBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Calc)
    QML_SINGLETON
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(double memory READ memory NOTIFY changed)
    Q_PROPERTY(bool hasMemory READ hasMemory NOTIFY changed)
    Q_PROPERTY(QStringList tape READ tape NOTIFY changed)
    Q_PROPERTY(QVariantList tapeEntries READ tapeEntries NOTIFY changed)
    // Math Notes document: persisted on every edit (debounce is the
    // caller's job if it wants one; the write itself is one QSettings
    // value, sync'd on quit by QSettings' own destructor handling).
    Q_PROPERTY(QString notes READ notes WRITE setNotes NOTIFY changed)
public:
    explicit CalcBackend(QObject* parent = nullptr);
    QString error() const { return m_error; }
    double memory() const { return m_memory; }
    bool hasMemory() const { return m_memory != 0.0; }
    QStringList tape() const;
    QVariantList tapeEntries() const { return m_entries; }
    // degrees: trig input / inverse-trig output in degrees when true.
    // record=false is a pure preview: no tape entry, error untouched
    // unless it is the recording call. Unit conversion works here
    // too ("5 km in mi", "72 F in C"): text carries the canonical
    // unit, value/ans stay numeric, unknown or cross-category units
    // and currency without a saved manual rate are honest errors.
    // Date arithmetic too: a date result carries the ISO date in
    // text plus a "date" key, its Julian day number in value, and
    // leaves ans untouched; "days between …" is a plain number.
    Q_INVOKABLE QVariant evaluateEx(const QString& expr, bool degrees, bool record);
    // Math Notes document: one answer string per line ("" = note,
    // "⚠ ..." = honest error). "name = expr" assigns a variable
    // usable on later lines; redefinition wins from that line down.
    // Reserved names (pi/e/tau/phi/ans/functions/in/to/convert)
    // cannot be assigned. A quantity assignment ("trip = 5 km")
    // remembers its unit, so "trip in mi" converts the variable;
    // plain reassignment clears the unit. Date lines answer
    // "= yyyy-MM-dd" (a date assignment stores nothing; a
    // "days between …" assignment stores the day count); a
    // variable named "today" wins over the date keyword. Pure:
    // never touches tape/ans/error.
    Q_INVOKABLE QStringList evaluateNotes(const QString& text, bool degrees);
    // Math Notes graphs: lines "y = <expr in x>" or "f(x) = <expr>"
    // (variables assigned above are constants in the expression;
    // a line whose x was assigned a value earlier stays arithmetic).
    // Returns {series: [{label, expr, points: [{x, y, brk}]}],
    // ymin, ymax, xmin, xmax, total, truncated}. Points are sampled
    // across [xmin, xmax]; brk marks a segment break (undefined or
    // asymptote) so the caller never draws a line through a gap.
    // ymin/ymax are Tukey-fence clipped so tan(x) does not flatten
    // every other curve. Pure: never touches tape/ans/error.
    Q_INVOKABLE QVariant graphNotes(const QString& text, bool degrees,
                                    double xmin, double xmax);
    Q_INVOKABLE double evaluate(const QString& expr); // compat: radians, records
    Q_INVOKABLE QString format(double value) const;   // grouped, trimmed, sci when huge/tiny
    Q_INVOKABLE void memoryClear();
    // Memory ops return false (previous memory kept, error set)
    // for a non-finite input or a result that overflows: memory
    // must never become inf/NaN (batch904).
    Q_INVOKABLE bool memoryStore(double v);
    Q_INVOKABLE bool memoryAdd(double v);
    Q_INVOKABLE bool memorySubtract(double v);
    Q_INVOKABLE void clearTape();
    Q_INVOKABLE void removeTape(int index);
    Q_INVOKABLE QStringList categories() const;
    Q_INVOKABLE QStringList units(const QString& category) const;
    Q_INVOKABLE QString unitName(const QString& category, const QString& unit) const;
    // {ok, value, text, formula, error}; record=false previews without
    // spamming the tape on every unit click.
    Q_INVOKABLE QVariant convertEx(double value, const QString& category,
                                   const QString& from, const QString& to, bool record);
    Q_INVOKABLE QVariant convert(double value, const QString& category,
                                 const QString& from, const QString& to);
    // Manual currency rates (units per 1 USD; USD is the base and
    // needs no rate). currencyRates returns only the saved rates
    // ({INR: 83, ...}); setCurrencyRate validates the code against
    // currencyCodes and the rate as finite and > 0, persists it
    // with today's date, and returns false (saving nothing) for
    // anything else, USD included. clearCurrencyRate removes one
    // rate; clearing the last one turns currency conversion off
    // again. currencyRatesUpdated is the ISO date of the last
    // change, "" when no rates are saved.
    Q_INVOKABLE QStringList currencyCodes() const;
    Q_INVOKABLE QVariantMap currencyRates() const;
    Q_INVOKABLE bool setCurrencyRate(const QString& code, double rate);
    Q_INVOKABLE bool clearCurrencyRate(const QString& code);
    Q_INVOKABLE QString currencyRatesUpdated() const;
    Q_INVOKABLE bool copyText(const QString& text);
    // Next free "Calculator Graph.png" path in Documents ("… 2.png"
    // when taken) for the graph sheet's Save PNG — the caller grabs
    // the sheet card at 2x and writes this exact path. "" when the
    // Documents folder cannot be created.
    Q_INVOKABLE QString graphExportPath() const;
    Q_INVOKABLE QString clipboardText() const;
    // Dev-only: true when GLASS_DEMO_SEED is set, so screenshot QA
    // seeds a representative example instead of an empty window.
    Q_INVOKABLE bool screenshotDemo() const { return !qgetenv("GLASS_DEMO_SEED").isEmpty(); }
    QString notes() const { return m_notes; }
    void setNotes(const QString& text);
    // Small UI-state prefs (mode, degrees, RPN, programmer base/binary):
    // same QSettings store as tape/memory, "ui/" prefixed keys.
    Q_INVOKABLE QVariant prefGet(const QString& key, const QVariant& fallback) const;
    Q_INVOKABLE void prefSet(const QString& key, const QVariant& value);
signals: void changed();
private:
    // Shared Math Notes pass: answers per line plus, when wantGraph,
    // sampled series for graph lines (variables/conversions above a
    // graph line apply to it exactly as they do to answers).
    QVariantMap processNotes(const QString& text, bool degrees,
                             double xmin, double xmax, bool wantGraph);
    bool applyMemory(double next);
    void pushTape(const QString& expr, const QString& result, const QString& kind);
    void save() const;
    QString m_error;
    double m_memory = 0;
    double m_ans = 0;
    bool m_hasAns = false;
    QVariantList m_entries; // {expr, result, kind}, newest first
    QString m_notes;
};
