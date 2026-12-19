#pragma once
#include <QString>
#include <QVector>
#include <optional>

// Per-tab undo/redo history for the text editor. One shared editor
// surface serves every tab, so the QTextDocument undo stack dies
// on each tab switch (assigning editor.text clears it); this
// snapshot history lives in the backend keyed by tab id and
// survives switches. Snapshots are whole-document text + cursor:
// plain-text documents are small, and a snapshot can never drift
// from the document the way inverse-edit bookkeeping can.
// Typing bursts group into one undo step (900 ms window, like
// macOS TextEdit's coalescing); forced records (Replace All,
// Replace) always start a new step. Capped at 100 steps per tab.
namespace texthistory {

struct Snapshot {
    QString text;
    int cursor = 0;
};

class History {
public:
    static constexpr int kMaxSteps = 100;
    static constexpr qint64 kGroupWindowMs = 900;

    // Record the state BEFORE an edit. Returns true when a new
    // undo step was pushed; false when grouped into the current
    // burst or identical to the top step. Any recorded edit
    // clears the redo stack.
    bool record(const Snapshot& before, qint64 nowMs, bool force) {
        if (!m_undo.isEmpty() && m_undo.last().text == before.text)
            return false;
        if (!force && m_lastRecordMs >= 0
            && nowMs - m_lastRecordMs < kGroupWindowMs) {
            m_lastRecordMs = nowMs; // burst continues
            m_redo.clear();
            return false;
        }
        m_undo.append(before);
        while (m_undo.size() > kMaxSteps) m_undo.removeFirst();
        m_redo.clear();
        m_lastRecordMs = nowMs;
        return true;
    }
    // Next typing starts a fresh step (tab switch, undo, load).
    void breakGroup() { m_lastRecordMs = -1; }
    std::optional<Snapshot> undo(const Snapshot& current) {
        if (m_undo.isEmpty()) return std::nullopt;
        m_redo.append(current);
        Snapshot s = m_undo.takeLast();
        breakGroup();
        return s;
    }
    std::optional<Snapshot> redo(const Snapshot& current) {
        if (m_redo.isEmpty()) return std::nullopt;
        m_undo.append(current);
        Snapshot s = m_redo.takeLast();
        breakGroup();
        return s;
    }
    bool canUndo() const { return !m_undo.isEmpty(); }
    bool canRedo() const { return !m_redo.isEmpty(); }
    int undoDepth() const { return int(m_undo.size()); }
    void clear() {
        m_undo.clear(); m_redo.clear(); breakGroup();
    }

private:
    QVector<Snapshot> m_undo, m_redo;
    qint64 m_lastRecordMs = -1;
};

} // namespace texthistory
