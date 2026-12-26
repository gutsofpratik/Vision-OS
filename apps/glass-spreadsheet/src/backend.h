#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QStringList>
#include <QVariantList>
#include <QVariant>
#include <QVariantMap>

// Grid computation + CSV/JSON persistence. Formulas are parsed by hand
// (recursive descent, no eval): =A1+B2*2, =SUM(A1:B3), =AVERAGE(A1:A5),
// MIN/MAX/COUNT, parentheses, unary minus. Errors display as
// #ERR/#REF/#VALUE/#DIV/0/#CIRC.
class SpreadsheetBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Spreadsheet)
    QML_SINGLETON
public:
    explicit SpreadsheetBackend(QObject* parent = nullptr);
    // cells: flat row-major raw strings. Returns flat display strings.
    Q_INVOKABLE QStringList compute(const QVariantList& cells, int cols, int rows) const;
    Q_INVOKABLE QVariant saveFile(const QString& path, const QVariantList& cells,
                                     int cols, int rows) const;
    Q_INVOKABLE QVariant loadFile(const QString& path, int cols, int rows) const;
    Q_INVOKABLE QString canonicalPath(const QString& path) const;
    Q_INVOKABLE bool fileExists(const QString& path) const;
    Q_INVOKABLE void copyText(const QString& text) const;
    Q_INVOKABLE QString clipboardText() const;
};
