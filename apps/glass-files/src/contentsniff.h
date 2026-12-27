#pragma once
#include <QByteArray>
#include <QString>

// Content (magic-byte) identification for files whose name says
// nothing useful — extensionless downloads, "photo" with no
// suffix, a ".bin" that is really a PNG. Pure byte logic, no
// I/O: FilesModel reads a bounded head and caches the answer.
//
// Deliberately conservative. Only signatures that cannot occur
// by accident in another format are recognised, and ambiguous
// containers resolve only as far as the bytes honestly allow:
// an Ogg stream claims a Kind only when its beginning-of-stream
// codec headers in the head are all known and agree (a
// multiplexed audio+video or unknown-codec stream reports
// application/ogg with no Kind word), a ZIP reports Archive
// even though office documents and jars are also ZIPs inside
// (the name decides
// those, and a named .docx never reaches the sniffer — see
// FilesModel::kindOf). Plain text is NOT guessed: no signature
// means "unknown", never a heuristic label.
namespace ContentSniff {

struct Sniffed {
    QString mime; // "" when unknown
    QString kind; // FileKind vocabulary; "" = no Kind claim
    bool known() const { return !mime.isEmpty(); }
};

// Identify from the first bytes of the file (512 is plenty;
// shorter heads simply match fewer signatures).
Sniffed sniff(const QByteArray& head);

// True for the Kind words that mean "the name told us nothing":
// "File" (no suffix) and "<EXT> File" (unknown suffix). Only
// those rows are sniffed in listings; a known extension keeps
// its Kind there, exactly as Finder trusts the name in a list.
bool isGenericKind(const QString& kind);

} // namespace ContentSniff
