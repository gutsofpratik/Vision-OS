#include "glassleading.h"

#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QtMath>

bool GlassLeading::apply(QObject* document, qreal factor)
{
    auto* quickDoc = qobject_cast<QQuickTextDocument*>(document);
    QTextDocument* doc = quickDoc ? quickDoc->textDocument() : nullptr;
    if (!doc || factor <= 0) {
        qWarning("GlassLeading.apply: not a TextEdit textDocument");
        return false;
    }
    const bool known = m_factors.contains(doc);
    m_factors.insert(doc, factor);
    if (!known) {
        connect(doc, &QTextDocument::contentsChange, this,
                [this, doc](int position, int charsRemoved,
                            int charsAdded) {
                    if (m_applying)
                        return;
                    const qreal f = m_factors.value(doc, 0);
                    if (f <= 0)
                        return;
                    // Deletion can merge blocks at `position`;
                    // insertion brings new blocks in the added
                    // range. Either way the touched span is enough.
                    applyRange(doc, position,
                               position + qMax(charsAdded, 1), f);
                    Q_UNUSED(charsRemoved);
                });
        connect(doc, &QObject::destroyed, this,
                [this, doc] { m_factors.remove(doc); });
    }
    applyRange(doc, 0, doc->characterCount(), factor);
    return true;
}

void GlassLeading::applyRange(QTextDocument* doc, int from, int to,
                              qreal factor)
{
    const qreal percent = factor * 100.0;
    QTextBlock block = doc->findBlock(qMax(0, from));
    if (!block.isValid())
        block = doc->firstBlock();
    // Collect first: merging a format can relayout, and walking a
    // block list while mutating it is asking for invalidation.
    QList<QTextBlock> fix;
    for (; block.isValid() && block.position() <= to;
         block = block.next()) {
        const QTextBlockFormat fmt = block.blockFormat();
        if (fmt.lineHeightType()
                != QTextBlockFormat::ProportionalHeight
            || !qFuzzyCompare(fmt.lineHeight() + 1.0, percent + 1.0))
            fix.append(block);
    }
    if (fix.isEmpty())
        return;
    m_applying = true;
    QTextBlockFormat fmt;
    fmt.setLineHeight(percent, QTextBlockFormat::ProportionalHeight);
    QTextCursor cursor(doc);
    cursor.beginEditBlock();
    for (const QTextBlock& b : fix) {
        cursor.setPosition(b.position());
        cursor.mergeBlockFormat(fmt);
    }
    cursor.endEditBlock();
    m_applying = false;
}
