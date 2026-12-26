#!/bin/sh
# Build + run the DocView (system Preview) harness. Fixtures
# are generated here (minimal real PDF/OOXML/ODF/EPUB
# payloads) so no binary blobs live in the repo.
# Needs Qt6 Core dev files, python3, poppler tools, unzip.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
python3 - "$work" <<'PY'
import sys, zipfile, os
d = sys.argv[1]
def z(name, parts):
    with zipfile.ZipFile(os.path.join(d, name), "w") as f:
        for k, v in parts.items():
            f.writestr(k, v)
# Minimal one-page PDF with real text.
objs = [
 b"<< /Type /Catalog /Pages 2 0 R >>",
 b"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
 b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
 b"/Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>",
]
stream = b"BT /F1 24 Tf 72 720 Td (Hello Preview) Tj ET"
objs.append(b"<< /Length %d >>\nstream\n%s\nendstream" % (len(stream), stream))
objs.append(b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>")
out = bytearray(b"%PDF-1.4\n")
offsets = []
for i, body in enumerate(objs, 1):
    offsets.append(len(out))
    out += b"%d 0 obj\n%s\nendobj\n" % (i, body)
xref = len(out)
out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
for o in offsets:
    out += b"%010d 00000 n \n" % o
out += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xref)
open(os.path.join(d, "sample.pdf"), "wb").write(out)
open(os.path.join(d, "broken.pdf"), "wb").write(b"%PDF-1.4 garbage not a pdf")
W = 'xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"'
z("sample.docx", {"word/document.xml":
  f'<w:document {W}><w:body>'
  '<w:p><w:pPr><w:pStyle w:val="Heading1"/></w:pPr>'
  '<w:r><w:t>Quarterly Report</w:t></w:r></w:p>'
  '<w:p><w:r><w:t>Revenue grew this quarter.</w:t></w:r></w:p>'
  '</w:body></w:document>'})
A = 'xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"'
def slide(title, bullet):
    return (f'<p:sld xmlns:p="urn:p" {A}><p:cSld><p:spTree>'
            f'<a:p><a:r><a:t>{title}</a:t></a:r></a:p>'
            f'<a:p><a:r><a:t>{bullet}</a:t></a:r></a:p>'
            '</p:spTree></p:cSld></p:sld>')
z("sample.pptx", {"ppt/slides/slide1.xml": slide("Vision", "First point"),
                  "ppt/slides/slide2.xml": slide("Roadmap", "Second point")})
z("sample.xlsx", {
  "xl/workbook.xml": '<workbook xmlns:r="urn:r"><sheets>'
    '<sheet name="Sales" sheetId="1" r:id="rId1"/></sheets></workbook>',
  "xl/_rels/workbook.xml.rels":
    '<Relationships><Relationship Id="rId1" '
    'Target="worksheets/sheet1.xml"/></Relationships>',
  "xl/sharedStrings.xml": "<sst><si><t>Apples</t></si></sst>",
  "xl/worksheets/sheet1.xml":
    '<worksheet><sheetData><row r="1">'
    '<c r="A1" t="s"><v>0</v></c><c r="B1"><v>42</v></c>'
    '</row></sheetData></worksheet>'})
z("sample.odt", {"content.xml":
  '<office:document-content xmlns:office="urn:o" xmlns:text="urn:t">'
  '<office:body><office:text>'
  '<text:h>Notes</text:h><text:p>Open document body.</text:p>'
  '</office:text></office:body></office:document-content>'})
z("sample.epub", {"OEBPS/ch1.xhtml":
  '<html><body><h1>Start</h1><p>Chapter one text.</p></body></html>'})
z("broken.docx", {"word/other.xml": "<x/>"})
z("entity.docx", {"word/document.xml":
  '<?xml version="1.0"?><!DOCTYPE x [<!ENTITY a "xxxxxxxxxx">]>'
  f'<w:document {W}><w:body><w:p><w:r><w:t>&a;</w:t></w:r></w:p>'
  '</w:body></w:document>'})
open(os.path.join(d, "legacy.doc"), "wb").write(b"\xd0\xcf\x11\xe0legacy")
open(os.path.join(d, "sample.txt"), "w").write("plain text line\n")
PY
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/docview-test.cpp" "$app/src/docview.cpp" \
    "$app/src/archivebrowse.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/docview-test"
"$work/docview-test" "$work"
