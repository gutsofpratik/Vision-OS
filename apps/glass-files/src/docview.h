#pragma once
#include <QList>
#include <QString>
#include <QStringList>

// System document viewer engine (Dec 26 2026, Pratik: documents,
// presentations and PDFs must open built-in, with no extra app to
// install and no viewer entry in Launcher/app lists).
//
// Honest scope per format -- never a fake render:
//  * PDF: real page rendering via Poppler tools (pdftoppm /
//    pdfinfo / pdftotext, declared dependency of glass-files);
//    pages render on demand to a temp PNG, text is extractable.
//  * DOCX/ODT, PPTX/ODP, XLSX/ODS, EPUB: structured reading
//    view extracted from the zip+XML payload (headings,
//    paragraphs, slides in order, sheet grids with cached cell
//    values, table rows). Layout/fonts/animations are NOT
//    reproduced; the viewer labels this "Reading view".
//  * TXT/MD/CSV/JSON/RTF: text (RTF control words stripped).
//  * Images: handed to the QML Image loader by the viewer.
//  * Archives (zip/tar family): entry listing only; Files still
//    browses inside them and Archive still owns extraction.
//  * Legacy binary Office (.doc/.xls/.ppt): refused with an
//    exact reason, never guessed at.
//
// Malformed input is an error Document (ok=false), never a
// crash: every parser is capped (file, entry, XML, text, rows,
// entries) and zip payloads go through ArchiveBrowse, which
// already refuses unsafe/encrypted/link entries.
namespace DocView {

struct Section {
    QString heading;   // slide/sheet/chapter/heading, may be empty
    QStringList lines; // paragraphs / bullets / table rows (tab-joined)
};

struct Document {
    bool ok = false;
    QString kind;  // pdf|word|slides|sheet|book|text|image|archive
    QString title; // document title or file name
    QString note;  // honest-scope line shown under the title
    QString error; // exact reason when !ok
    QList<Section> sections;
    int pageCount = 0; // pdf only
    bool truncated = false;
};

// True for suffixes the system viewer claims (see the
// org.glassos.Preview.desktop MimeType list; keep in step).
bool isDocumentPath(const QString& path);

// Load and parse. PDF returns metadata + first-pages text only;
// page images come from renderPdfPage() on demand.
Document load(const QString& path);

// Render one PDF page (1-based) to outPng at dpi. Trusted-tool
// resolution only (no PATH shadow), argument list, timeout.
bool renderPdfPage(const QString& path, int page, int dpi,
                   const QString& outPng, QString* error);

// Flattened plain text for Quick Look / copy, capped.
QString plainText(const Document& doc, int maxChars = 20000);

} // namespace DocView
