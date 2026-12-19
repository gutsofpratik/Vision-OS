#pragma once
#include <QString>
#include <QStringList>

// Image OCR ("Translate from image") pure core, QtCore only so
// the harness can test it without an OCR tool or a real image.
// Recognition is delegated to the system tesseract when it is
// installed, with the source pane's language passed through
// (eng / hin / mar language data). Nothing is recognised here
// and no language data is bundled: a missing tool, missing
// language data, or an image with no readable text is reported
// plainly instead of inventing text. This reads still images
// (file picker or drag-and-drop); live camera capture is not
// part of it.
namespace GlassOcr {

// Tesseract language-data code for "en" / "hi" / "mr"; empty
// for anything else, meaning "pass no -l flag, tool default".
QString languageCode(const QString& lang);

// Executable names in preference order.
QStringList toolCandidates();

// Image formats tesseract/leptonica reads, by extension
// (case-insensitive). Anything else is refused up front with a
// clear message rather than a tool error dump.
bool isSupportedImage(const QString& path);

struct Command {
    QString program;
    QStringList arguments;
    bool isValid() const { return !program.isEmpty(); }
};

// Command that recognises `imagePath` in `lang` with `tool`
// (path or bare name; the basename picks the flags) and writes
// the text to stdout. --psm 6 treats the image as a uniform
// block of text, which suits signs, pages and screenshots.
// Invalid when the tool is unknown, the path is empty, or the
// extension is not a supported image format.
Command commandFor(const QString& tool, const QString& imagePath,
                   const QString& lang);

// Recognised text as it should land in the source pane:
// form feeds (tesseract's page end) and carriage returns gone,
// each line trimmed, runs of spaces folded to one, and blank
// lines collapsed to at most one. Wording is never altered —
// misread words stay misread for the dictionary to mark or the
// user to fix, exactly as typed text would be treated.
QString cleanText(const QString& raw);

// The language-data code tesseract said it could not load
// ("Failed loading language 'hin'"), or empty when stderr
// says no such thing. Lets the backend name the real problem
// instead of a bare exit code.
QString missingLanguage(const QString& toolStderr);

} // namespace GlassOcr
