#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

// Per-process GPU from DRM fdinfo (/proc/<pid>/fdinfo/<fd>), the
// kernel's documented usage-stats interface
// (Documentation/gpu/drm-usage-stats.rst) — the same source
// nvtop/intel_gpu_top-style tools read. No eBPF, no root for the
// user's own processes; other users' fdinfo is simply unreadable
// and reported unknown, never estimated.
//
// What the kernel reports, per DRM client (one open device file):
//   drm-driver / drm-pdev / drm-client-id   identity
//   drm-engine-<name>: <n> ns               busy time per engine
//                                           (gfx/render/compute/
//                                           video/copy/...)
//   drm-resident-<region>: <n> KiB          resident GPU memory
//   drm-memory-<region>: <n> KiB            (amdgpu spelling)
// Drivers that do not implement fdinfo stats report none of this;
// such a client parses as isDrm with engineNs/memoryBytes unknown
// (-1), which the UI shows as "—", not zero.
//
// This unit is pure parsing/aggregation so it can be harness-tested
// with fixtures; the /proc walk lives in backend.cpp.
namespace monitorgpu {

struct Client {
    bool isDrm = false;
    QString driver;
    QString pdev;
    QString clientId;
    qint64 engineNs = -1;    // summed over engines, -1 = unreported
    qint64 memoryBytes = -1; // resident preferred, -1 = unreported
};

// Parse one fdinfo file's contents. Non-DRM files (no drm-driver)
// return isDrm=false. Malformed lines are skipped, never guessed.
Client parseFdinfo(const QByteArray& text);

struct Totals {
    int clients = 0;         // distinct DRM clients counted
    qint64 engineNs = -1;    // -1 when no client reported engines
    qint64 memoryBytes = -1; // -1 when no client reported memory
};

// Sum a process's clients. The same client reached through several
// fds (dup, inherited) carries the same drm-client-id on the same
// device and must count once; clients without an id cannot be
// deduplicated and each count. Non-DRM entries are ignored.
Totals aggregate(const QList<Client>& clients);

// Busy percentage from two engine-time samples. Summed across
// engines, so parallel engines can legitimately exceed 100 (the
// same way % CPU exceeds 100 across cores). Returns -1 when the
// rate is unknowable: first sample, counter went backwards
// (client/process restarted), or no elapsed time.
double percent(qint64 prevEngineNs, qint64 curEngineNs,
               double elapsedSec);

} // namespace monitorgpu
