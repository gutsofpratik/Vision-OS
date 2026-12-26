#pragma once
#include <QByteArray>
#include <QString>
#include <QList>

// Parser for /proc/<pid>/status (activity lane Dec 26).
//
// Root cause of the empty process table on Pratik's VM: the Uid
// line is TAB-separated ("Uid:\t1000\t1000\t1000\t1000"), and the
// old inline parse split the value on ' ' only, so the first token
// was "1000\t1000\t1000\t1000", toInt() failed, and EVERY process
// got uid 0. The default "My Processes" filter (uid === ownUid,
// 1000 on the VM) then matched nothing and the table rendered
// headers over zero rows. On a root host uid 0 coincides with the
// failure value, which is why host-side checks never saw it.
//
// simplified() collapses every whitespace run (tabs included) to a
// single space before splitting, so all fields parse the same way.
namespace procstatus {

struct Status {
    QString name;
    qint64 rssKb = 0;
    qint64 swapKb = 0;
    qint64 ctxtSwitches = -1; // voluntary + nonvoluntary, -1 unknown
    int uid = -1;
    bool hasUid = false;
};

inline Status parse(const QByteArray& raw) {
    Status out;
    for (const QByteArray& line : raw.split('\n')) {
        if (line.startsWith("Name:")) {
            // comm may contain spaces; keep everything after "Name:".
            out.name = QString::fromUtf8(line.mid(5).trimmed());
        } else if (line.startsWith("VmRSS:")) {
            out.rssKb = line.mid(6).simplified().split(' ')
                            .value(0).toLongLong();
        } else if (line.startsWith("VmSwap:")) {
            // Pages held in swap: the honest Linux figure for the
            // mac Compressed Mem slot (per-process zswap residency
            // is not exposed).
            out.swapKb = line.mid(7).simplified().split(' ')
                             .value(0).toLongLong();
        } else if (line.startsWith("Uid:")) {
            bool ok = false;
            const int uid = line.mid(4).simplified().split(' ')
                                .value(0).toInt(&ok);
            if (ok && uid >= 0) { out.uid = uid; out.hasUid = true; }
        } else if (line.startsWith("voluntary_ctxt_switches:")
                   || line.startsWith("nonvoluntary_ctxt_switches:")) {
            // Context switches feed the Wake Ups /s column (mac
            // Idle Wake Ups slot, labelled for what Linux counts).
            const int colon = line.indexOf(':');
            bool ok = false;
            const qint64 n = line.mid(colon + 1).trimmed()
                                 .toLongLong(&ok);
            if (ok && n >= 0)
                out.ctxtSwitches = qMax<qint64>(0, out.ctxtSwitches) + n;
        }
    }
    return out;
}

} // namespace procstatus
