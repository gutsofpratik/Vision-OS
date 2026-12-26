#pragma once
#include <QString>
#include <QStringList>

// Security batch616: is this clipboard payload marked concealed
// by its source? Password managers (KeePassXC, 1Password,
// Bitwarden) attach the x-kde-passwordManagerHint format to a
// copied secret precisely so clipboard managers (Klipper,
// GPaste) do not store it; the macOS pasteboard concealed /
// transient types carry the same "do not persist" meaning, and
// application/x-vision-concealed is the marker first-party
// Glass apps can use. The shell archived clip->text() verbatim
// into the persistent Search clipboard history (QSettings,
// rendered in Search) and would speak a concealed selection
// aloud -- a copied password outlived the copy on disk in
// plaintext. Judged on the format list alone, case-insensibly:
// a false positive only skips archiving/speaking one copy,
// while a miss persists a secret.
inline bool glassClipboardConcealed(const QStringList& formats) {
    for (const QString& format : formats) {
        const QString f = format.trimmed().toLower();
        if (f.contains(QStringLiteral("passwordmanagerhint"))
                || f.endsWith(QStringLiteral("concealedtype"))
                || f.endsWith(QStringLiteral("transienttype"))
                || f == QStringLiteral("application/x-vision-concealed"))
            return true;
    }
    return false;
}
