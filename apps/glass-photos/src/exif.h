#pragma once
#include <QString>
#include <QVariantMap>
// Minimal, dependency-free EXIF reader for the Photos info inspector.
// Parses the TIFF payload inside JPEG APP1 ("Exif\0\0"), PNG eXIf and
// WebP EXIF chunks (header/chunk walking with seeks — the image data
// itself is never read). Every offset, count and string is bounds-
// checked; a corrupt or truncated block yields whatever fields were
// safely readable, never a crash and never an invented value.
//
// Returned map keys are present only when the file really carries the
// tag, preformatted for display:
//   camera        "Canon EOS R6" (make+model, de-duplicated)
//   lens          lens model (0xA434)
//   software      creating software (0x0131)
//   description   image description (0x010E)
//   captured      "2026-12-18 14:32" (DateTimeOriginal, else DateTime)
//   capturedDateTime  the same instant as QDateTime (for grouping)
//   exposure      "1/250 s" / "2 s"      aperture  "ƒ/2.8"
//   iso           "400"                  focalLength "24 mm"
//   focalLength35 "36 mm" (35 mm equivalent, 0xA405)
//   flash         "Fired" / "Did not fire"
//   orientation   "Rotated 90° CW" etc. (only when not normal)
//   location      "19.07600° N, 72.87770° E" (GPS IFD, when present)
//   latitude/longitude  signed decimal degrees (same GPS fix)
//   altitude      "12 m" (GPS altitude, when present)
// An empty map means: no readable EXIF camera details in this file.
namespace GlassExif {
QVariantMap readExif(const QString& path);
}
