#include "glassleading.h"

#include <QQuickTextDocument>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QtMath>

bool GlassLeading::apply(QObject* document, qreal factor)
{
    return applyMode(document, QTextBlockFormat::ProportionalHeight,
                     factor * 100.0);
}

bool GlassLeading::applyFixed(QObject* document, qreal pixels)
{
    return applyMode(document, QTextBlockFormat::FixedHeight, pixels);
}

bool GlassLeading::applyMode(QObject* document,
                             QTextBlockFormat::LineHeightTypes type,
                             qreal value)
{
    auto* quickDoc = qobject_cast<QQuickTextDocument*>(document);
    QTextDocument* doc = quickDoc ? quickDoc->textDocument() : nullptr;
    if (!doc || value <= 0) {
        qWarning("GlassLeading: not a TextEdit textDocument");
        return false;
    }
    const bool known = m_entries.contains(doc);
    m_entries.insert(doc, Entry{type, value, false});
    if (!known) {
        connect(doc, &QTextDocument::contentsChange, this,
                [this, doc](int position, int charsRemoved,
                            int charsAdded) {
                    // Deletion can merge blocks at `position`;
                    // insertion brings new blocks in the added
                    // range. Either way the touched span is enough.
                    applyRange(doc, position,
                               position + qMax(charsAdded, 1));
                    Q_UNUSED(charsRemoved);
                });
        connect(doc, &QObject::destroyed, this,
                [this, doc] { m_entries.remove(doc); });
    }
    applyRange(doc, 0, doc->characterCount());
    return true;
}

void GlassLeading::applyRange(QTextDocument* doc, int from, int to)
{
    auto entry = m_entries.find(doc);
    if (entry == m_entries.end() || entry->applying)
        return;
    const QTextBlockFormat::LineHeightTypes type = entry->type;
    const qreal value = entry->value;
    QTextBlock block = doc->findBlock(qMax(0, from));
    if (!block.isValid())
        block = doc->firstBlock();
    // Collect first: merging a format can relayout, and walking a
    // block list while mutating it is asking for invalidation.
    QList<QTextBlock> fix;
    for (; block.isValid() && block.position() <= to;
         block = block.next()) {
        const QTextBlockFormat fmt = block.blockFormat();
        if (fmt.lineHeightType() != type
            || !qFuzzyCompare(fmt.lineHeight() + 1.0, value + 1.0))
            fix.append(block);
    }
    if (fix.isEmpty())
        return;
    entry->applying = true;
    const bool wasModified = doc->isModified();
    QTextBlockFormat fmt;
    fmt.setLineHeight(value, type);
    QTextCursor cursor(doc);
    // Join the edit that triggered us (text assignment, paste) so
    // one undo undoes both, instead of a leading-only undo step
    // the watcher would then fight.
    cursor.joinPreviousEditBlock();
    for (const QTextBlock& b : fix) {
        cursor.setPosition(b.position());
        cursor.mergeBlockFormat(fmt);
    }
    cursor.endEditBlock();
    entry = m_entries.find(doc);
    if (entry != m_entries.end())
        entry->applying = false;
    doc->setModified(wasModified);
}
