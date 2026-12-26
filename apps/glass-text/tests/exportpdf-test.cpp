// Harness for TextBackend::exportPdf (security batch336):
// the Save-dialog destination must never be written through a
// planted symlink (the link target outside the chosen name is
// not what the user agreed to overwrite), and a markdown
// document must not silently embed local image files into the
// exported PDF (an untrusted .md naming file:///…/private.png
// would leak that image to whoever receives the PDF).
#include "backend.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) failures++;
}
static QVariantMap map(const QVariant& v) { return v.toMap(); }
static QByteArray slurp(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

int main(int argc, char** argv) {
    QTemporaryDir dataDir;
    qputenv("XDG_DATA_HOME", dataDir.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", dataDir.path().toUtf8());
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("GlassOS"));
    QCoreApplication::setApplicationName(QStringLiteral("TextExportPdfTest"));
    TextBackend doc;
    QTemporaryDir work;
    check(work.isValid(), "temp work dir");

    // Plain export still works.
    const QString plain = work.path() + QStringLiteral("/plain.pdf");
    auto r = map(doc.exportPdf(plain, QStringLiteral("hello export\n"),
                               QStringLiteral("Plain"), false));
    check(r.value(QStringLiteral("ok")).toBool()
              && slurp(plain).startsWith("%PDF-"),
          "plain export writes a real PDF");

    // Planted symlink at the chosen destination: the target
    // (outside the name the user picked) must stay byte-exact.
    const QString target = work.path() + QStringLiteral("/important.txt");
    {
        QFile f(target);
        check(f.open(QIODevice::WriteOnly), "target writable");
        f.write("IMPORTANT-ORIGINAL\n");
    }
    const QString link = work.path() + QStringLiteral("/report.pdf");
    check(QFile::link(target, link), "planted symlink created");
    r = map(doc.exportPdf(link, QStringLiteral("exported body\n"),
                          QStringLiteral("Report"), false));
    check(slurp(target) == QByteArray("IMPORTANT-ORIGINAL\n"),
          "symlink target not written through");
    check(r.value(QStringLiteral("ok")).toBool()
              && !QFileInfo(link).isSymLink()
              && slurp(link).startsWith("%PDF-"),
          "chosen name becomes a regular PDF file");

    // Markdown naming a local image must not embed it.
    const QString img = work.path() + QStringLiteral("/private.png");
    {
        // Incompressible noise: if this image is embedded, the
        // PDF grows by roughly its raw size (~786 KB); a mere
        // broken-image placeholder stays a few KB.
        QImage image(512, 512, QImage::Format_RGB32);
        quint32 state = 0x12345678;
        for (int y = 0; y < image.height(); ++y) {
            auto* line = reinterpret_cast<quint32*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                state = state * 1664525u + 1013904223u;
                line[x] = 0xff000000u | (state >> 8);
            }
        }
        check(image.save(img, "PNG"), "private png written");
    }
    const QString mdPdf = work.path() + QStringLiteral("/md.pdf");
    const QString md = QStringLiteral("# Title\n\n![x](file://")
        + img + QStringLiteral(")\n\nbody text\n");
    r = map(doc.exportPdf(mdPdf, md, QStringLiteral("Md"), true));
    const QByteArray pdf = slurp(mdPdf);
    check(r.value(QStringLiteral("ok")).toBool()
              && pdf.startsWith("%PDF-"),
          "markdown export writes a real PDF");
    std::printf("markdown pdf size: %lld\n", (long long)pdf.size());
    check(pdf.size() < 60000,
          "local markdown image not embedded in PDF");

    std::printf("%s %d/%d\n", failures ? "FAILURES" : "ALL PASS",
                checks - failures, checks);
    return failures ? 1 : 0;
}
