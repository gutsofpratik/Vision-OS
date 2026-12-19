#pragma once
// Spoken photo description for Settings > Accessibility > Audio
// descriptions, enforced in Photos: opening a photo speaks what
// the file itself carries -- its embedded EXIF description when
// present, otherwise name, capture date, dimensions and camera.
// Nothing is invented: no scene recognition is claimed, and GPS
// coordinates are deliberately never spoken aloud.
#include <QString>
#include <QVariantMap>

namespace GlassAudioDescription {

// Build the sentence from PhotosBackend::metadata()'s map
// ({name, captured, capturedSource, width, height, megapixels,
// exif:{description, camera, lens, ...}}). Empty when the map
// carries nothing worth saying.
inline QString spokenText(const QVariantMap& meta) {
    const QVariantMap exif =
        meta.value(QStringLiteral("exif")).toMap();
    const QString description =
        exif.value(QStringLiteral("description")).toString().trimmed();
    if (!description.isEmpty()) return description;

    QStringList parts;
    const QString name =
        meta.value(QStringLiteral("name")).toString().trimmed();
    if (!name.isEmpty()) {
        // Speak the stem, not "IMG_2041 dot jpeg".
        const int dot = name.lastIndexOf(QLatin1Char('.'));
        parts << (dot > 0 ? name.left(dot) : name);
    }
    const QString captured =
        meta.value(QStringLiteral("captured")).toString().trimmed();
    if (!captured.isEmpty()) {
        const bool fromExif = meta.value(
            QStringLiteral("capturedSource")).toString()
            == QStringLiteral("exif");
        parts << (fromExif ? QStringLiteral("taken ")
                           : QStringLiteral("modified "))
                     + captured;
    }
    const int width = meta.value(QStringLiteral("width")).toInt();
    const int height = meta.value(QStringLiteral("height")).toInt();
    if (width > 0 && height > 0) {
        QString size = QStringLiteral("%1 by %2 pixels")
                           .arg(width).arg(height);
        const QString mp =
            meta.value(QStringLiteral("megapixels")).toString();
        if (!mp.isEmpty())
            size += QStringLiteral(", %1 megapixels").arg(mp);
        parts << size;
    }
    const QString camera =
        exif.value(QStringLiteral("camera")).toString().trimmed();
    if (!camera.isEmpty())
        parts << QStringLiteral("camera ") + camera;
    const QString lens =
        exif.value(QStringLiteral("lens")).toString().trimmed();
    if (!lens.isEmpty()) parts << QStringLiteral("lens ") + lens;
    return parts.join(QStringLiteral(". "));
}

} // namespace GlassAudioDescription
