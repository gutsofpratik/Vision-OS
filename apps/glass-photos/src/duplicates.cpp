#include "duplicates.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <algorithm>

namespace GlassDuplicates {

QString sha256OfFile(const QString& path, qint64 expectedSize,
                     const std::function<bool()>& cancelled) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return QString();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 read = 0;
    while (!file.atEnd()) {
        if (cancelled && cancelled()) return QString();
        const QByteArray chunk = file.read(64 * 1024);
        if (chunk.isEmpty()) break; // error or EOF; size check decides
        hash.addData(chunk);
        read += chunk.size();
    }
    if (file.error() != QFileDevice::NoError) return QString();
    if (read == 0) return QString(); // empty proves nothing
    if (expectedSize >= 0 && read != expectedSize) return QString();
    return QString::fromLatin1(hash.result().toHex());
}

bool stillIdentical(const QString& a, const QString& b) {
    if (a.isEmpty() || b.isEmpty() || a == b) return false;
    const QFileInfo ia(a), ib(b);
    if (!ia.isFile() || !ib.isFile()) return false;
    if (ia.size() == 0 || ia.size() != ib.size()) return false;
    const QString ha = sha256OfFile(a, ia.size());
    return !ha.isEmpty() && ha == sha256OfFile(b, ib.size());
}

QString suggestedKeeper(const QStringList& paths,
                        const QStringList& favourites) {
    QString best;
    auto depth = [](const QString& p) {
        return p.count(QLatin1Char('/'));
    };
    for (const QString& p : paths) {
        if (p.isEmpty()) continue;
        if (best.isEmpty()) { best = p; continue; }
        const bool pFav = favourites.contains(p);
        const bool bestFav = favourites.contains(best);
        if (pFav != bestFav) {
            if (pFav) best = p;
            continue;
        }
        if (depth(p) != depth(best)) {
            if (depth(p) > depth(best)) best = p;
            continue;
        }
        if (QString::compare(p, best, Qt::CaseInsensitive) < 0)
            best = p;
    }
    return best;
}

ScanResult findExactDuplicates(
    const QStringList& paths,
    const std::function<bool()>& cancelled) {
    ScanResult result;
    // Distinct, non-empty files only: the same photo listed twice
    // (album + library views overlap) is not its own duplicate,
    // and neither is the same file reached through a symlink, a
    // symlinked folder, or a ./ ../ spelling -- grouping those
    // would offer to trash the only real copy. Canonical path is
    // the identity when the file exists; a missing path has none,
    // so it keeps its own spelling (and its unreadable count).
    // Hardlinks keep distinct canonical paths and still group.
    QStringList distinct;
    QStringList seenKeys;
    for (const QString& p : paths) {
        if (p.isEmpty()) continue;
        const QString canonical = QFileInfo(p).canonicalFilePath();
        const QString key = canonical.isEmpty()
            ? QStringLiteral("missing:") + p : canonical;
        if (seenKeys.contains(key)) continue;
        seenKeys.append(key);
        distinct.append(p);
    }
    result.scanned = distinct.size();

    // Pass 1: group by size. Only collisions can be duplicates,
    // so unique-sized photos are never read at all.
    QHash<qint64, QStringList> bySize;
    for (const QString& p : distinct) {
        if (cancelled && cancelled()) {
            result.cancelled = true;
            return result;
        }
        const QFileInfo info(p);
        if (!info.isFile()) { ++result.unreadable; continue; }
        if (info.size() == 0) continue; // never a duplicate
        bySize[info.size()].append(p);
    }

    // Pass 2: hash the collisions, group by (size, hash).
    QHash<QString, Group> byHash;
    for (auto it = bySize.constBegin(); it != bySize.constEnd(); ++it) {
        if (it.value().size() < 2) continue;
        for (const QString& p : it.value()) {
            if (cancelled && cancelled()) {
                result.cancelled = true;
                break;
            }
            ++result.hashed;
            const QString hash = sha256OfFile(p, it.key(), cancelled);
            if (hash.isEmpty()) {
                if (cancelled && cancelled()) {
                    result.cancelled = true;
                    break;
                }
                ++result.unreadable;
                continue;
            }
            Group& group = byHash[hash];
            group.sizeBytes = it.key();
            group.sha256 = hash;
            group.paths.append(p);
        }
        if (result.cancelled) break;
    }

    for (Group& group : byHash) {
        if (group.paths.size() < 2) continue;
        group.paths.sort(Qt::CaseInsensitive);
        result.extraCount += group.paths.size() - 1;
        result.reclaimableBytes += group.reclaimableBytes();
        result.groups.append(group);
    }
    std::sort(result.groups.begin(), result.groups.end(),
              [](const Group& a, const Group& b) {
                  if (a.reclaimableBytes() != b.reclaimableBytes())
                      return a.reclaimableBytes()
                             > b.reclaimableBytes();
                  return QString::compare(a.paths.first(),
                                          b.paths.first(),
                                          Qt::CaseInsensitive) < 0;
              });
    return result;
}

} // namespace GlassDuplicates
