#pragma once
#include <QString>
#include <QVariantList>

// Sample Process (macOS Activity Monitor grammar) over what Linux
// honestly exposes per thread: /proc/<pid>/task/<tid>/{comm,stat,
// wchan,syscall}. There is no user-space stack trace here — kernel
// stacks need root/perf and symbolised user stacks need ptrace
// unwinding — so the sample says exactly that instead of inventing
// frames. Pure parsers live here; the backend does the /proc walk.
namespace ProcSample {

// /proc/<tid>/stat: comm may contain spaces/parens, so fields are
// read after the last ')'. Returns false on malformed input
// (oversize, no ") " delimiter, unknown/multi-char state,
// non-numeric/negative/overflowing ticks or processor) and
// leaves the outputs untouched then.
bool parseStat(const QByteArray& raw, QString* state,
               qint64* cpuTicks, int* processor);

// /proc/<tid>/wchan: "0" / "-" / empty mean "not waiting in the
// kernel" (or not permitted) and read as "—".
QString wchanLabel(const QString& raw);

// /proc/<tid>/syscall: "running", "<nr> <args…>", or "-1 …" when
// the kernel will not say (permission / not in a syscall).
QString syscallLabel(const QString& raw);

// "3 Running · 12 Sleeping · 1 Disk sleep" from thread rows'
// state codes; empty list reads "No threads".
QString stateSummary(const QVariantList& threads);

} // namespace ProcSample
