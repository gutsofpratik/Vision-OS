#pragma once
#include <QByteArray>
#include <QString>
#include <QStringDecoder>
#include <QVector>
// Basic VT100/xterm screen grid: the transcript model the Terminal
// lacked. Cells carry SGR attributes; CSI cursor/erase/insert/
// delete/scroll-region, alternate screen (1049/47), save/restore
// cursor, wrap-pending and OSC title/cwd/bell events are handled.
// OSC 133 shell-integration marks (A prompt start, C command start,
// D command finished + exit code) are recorded per prompt so the UI
// can jump between prompts and show the last exit status; marks are
// main-screen only and their line numbers are in plainText()
// coordinates (scrollback + screen), kept correct as lines scroll
// into scrollback and as the scrollback cap trims old lines.
// Wide characters (East Asian Wide/Fullwidth, emoji presentation)
// occupy two cells: a lead cell plus an empty spacer cell, so
// cursor columns, wrapping and alignment match what applications
// (which use wcwidth) expect. Combining marks, variation
// selectors, emoji skin tones, ZWJ sequences, regional-
// indicator flag pairs, tag-sequence flags (subdivision flags),
// keycap sequences (widened to two cells) and Indic conjuncts
// (consonant + virama/linker + consonant, chained) join the
// previous cell instead of taking their own; a ZWNJ after the
// linker breaks the conjunct, as it should. Ambiguous-width
// characters are one cell (non-CJK
// locale, as in macOS Terminal's default). Mouse reporting
// (DECSET 1000/1002/1003 tracking; SGR 1006, urxvt 1015 and X10
// encodings, last encoding requested wins as in xterm),
// bracketed paste (2004) and focus reporting (1004) are tracked
// here and encoded by encodeMouse()/encodePaste() so the backend
// and harness share one implementation. Character sets are real:
// G0–G3 designation (ESC ( / ) / * / +), SI/SO and ESC n/o locking
// shifts into GL, ESC ~/}/| locking shifts into GR (LS1R/LS2R/
// LS3R: U+00A0–U+00FF map through the invoked set; no GR set is
// invoked until asked, so UTF-8 Latin-1 text is never remapped
// by a mere G1 designation), SS2/SS3 single shifts, DEC special
// graphics
// (line drawing, the set ncurses apps draw borders with) and the
// UK set (# → £); other national/ROM sets designate as ASCII.
// Save/restore cursor (ESC 7/8, CSI s/u) carries the charset
// state, RIS (ESC c) resets it, and ESC # 8 (DECALN) fills the
// screen with E. DCS/APC/SOS/PM strings are consumed whole (a
// sixel or kitty-graphics payload never spews into the grid);
// sixel and kitty placements are decoded and
// rendered into their cell area as half-block cells (▀/▄ with
// fg/bg colours sampled from the raster — the rich-text
// renderer has no image items, so resolution is one pixel per
// cell horizontally and two vertically, stated honestly).
// Kitty payloads: raw RGB/RGBA (f=24/32), PNG (f=100, decoded
// with QImage from QtGui, already linked by the app) and
// zlib-compressed data (o=z, via zlib) all render; anything
// undecodable keeps the labelled placeholder and an error
// reply so applications fall back. Transmitted images with an
// id (or image number) are stored, placements are recorded
// with the cells they wrote, and a=d deletes placements (all
// visible / by image id or number / by placement id / at the
// cursor or a cell / crossing a column or row / by z-index),
// clearing exactly the half-block cells still showing the
// image; the uppercase forms also free image data no
// placement still shows. A placement may carry a source
// rectangle (x/y/w/h in image pixels, a=T and a=p alike):
// only that rectangle is sampled into the cell area, the
// default cell size derives from the rectangle, w/h clamp
// to the image edge, and a rectangle starting outside the
// image is EINVAL with nothing drawn (the transmitted image
// itself is still stored whole). Placement records survive
// a resize: a column reflow remaps main-screen records onto
// their re-wrapped cells (verified against the snapshot —
// a placement the reflow wraps or tears loses its record,
// its cells stay as text), rows-only and alternate-screen
// truncation clip records to the surviving rectangle.
// Relative placements (P/Q parent, H/V signed cell offsets
// from the parent's top-left) are real: the cursor never
// moves for one, chains are allowed to depth 32 (ETOODEEP
// past it), a missing parent is ENOPARENT, a cycle ECYCLE,
// and U=1 with a parent is EINVAL. Virtual placements
// (U=1, Unicode placeholders) are real too: a=T/a=p with
// U=1 records the image's cell grid (c/r, source rectangle)
// without drawing or moving the cursor, and each printed
// U+10EEEE placeholder cell renders its tile as half-blocks
// at richText() time — the foreground colour carries the
// image id (indexed 38;5;n is id n, truecolour 38;2;r;g;b
// is r<<16|g<<8|b, default is 0), the underline colour
// (SGR 58) the placement id (absent/0 = the image's first
// virtual placement), and up to three combining diacritics
// from kitty's 297-entry row/column table carry the tile
// row, column and the image id's most significant byte;
// omitted row/column/MSB are inferred from the placeholder
// cell to the left, as kitty does. Placeholder cells are
// ordinary text cells, so they scroll, reflow, erase and
// copy with the text around them (plainText keeps them as
// received); deleting the virtual placement (a=d by id /
// all / z-index) blanks their rendering without touching
// the text, and a placeholder with no live virtual
// placement renders blank, never as a glyph.
// A relative placement's lifetime is tied to its parent:
// deleting/erasing/tearing/replacing-away the parent deletes
// the whole descendant chain and frees a descendant image
// left with no placements; re-placing (moving) the parent,
// a scroll-region shift or a resize re-syncs descendants to
// parent origin + H/V by shifting their snapshot cells.
// Parts outside the grid are clipped on write; the record
// keeps the true origin so children still chain correctly.
// A column resize
// reflows the main screen + scrollback: soft-wrapped lines are
// rejoined and re-wrapped at the new width, hard lines stay
// separate, excess lines move into scrollback instead of being
// truncated, and prompt marks + cursor track their text. The
// alternate screen is truncated/padded (full-screen apps redraw
// on SIGWINCH); a rows-only resize truncates/pads as before.
// Scrollback (main screen only)
// is capped; the alternate screen never enters it. Marks stay
// glued to their text when a scroll region shifts lines (IL/DL,
// SU/SD, line feed or reverse index at a region edge): a mark
// whose prompt line is shifted out of the region is dropped, a
// command line shifted out becomes unknown (-1), and shifts on
// the alternate screen never move main-screen marks. A shrinking
// resize truncates the main screen's bottom rows (the saved
// screen while the alternate is up) and drops/unknowns marks
// on those rows the same way; scrollback marks never move.
class VtGrid {
public:
    struct Cell {
        QString ch = QStringLiteral(" ");
        int width = 1; // 2 = wide lead, 0 = its spacer (ch empty)
        bool wrapPad = false; // blank left by a wide/VS16 wrap
        int fg = -1, bg = -1; // -1 default, else 0xRRGGBB
        // Indexed-colour provenance: kitty placeholder cells
        // encode the image id in the foreground colour and
        // the placement id in the underline colour, where an
        // indexed colour means the index itself, not its RGB
        // value, so the index must survive alongside the RGB.
        int fgIndex = -1; // 0-255 when fg came from an index
        int underlineColor = -1; // SGR 58, -1 default
        int underlineIndex = -1; // as fgIndex, for SGR 58;5;n
        bool bold = false, italic = false, underline = false;
        bool reverse = false, dim = false, strike = false;
    };
    struct Events { // drained by the backend after each feed()
        QStringList titles, cwds;
        int bells = 0;
        bool marksChanged = false; // OSC 133 mark added/updated/cleared
        bool modesChanged = false; // mouse/paste/focus DECSET changed
        // Replies for the PTY (kitty-graphics query answers),
        // drained and written by the backend after each feed().
        QByteArrayList responses;
    };
    // One shell prompt (OSC 133). line/commandLine index into
    // plainText() lines; commandLine is -1 until C arrives,
    // exitCode is -1 until D reports one (D may omit it).
    struct PromptMark {
        int line = 0;
        int commandLine = -1;
        int exitCode = -1;
        bool finished = false;
    };
    VtGrid(int cols = 80, int rows = 24);
    // Copyable for QHash storage; the UTF-8 decoder state is not
    // carried (copies happen before feeding, at session insert).
    VtGrid(const VtGrid& o);
    VtGrid& operator=(const VtGrid& o);
    void resize(int cols, int rows);
    // Cell size in pixels, for sizing sixel/kitty placeholders.
    // The backend sets the real font metrics; 8x16 until then.
    void setCellPixelSize(int w, int h) {
        if (w > 0) m_cellPxW = w;
        if (h > 0) m_cellPxH = h;
    }
    void feed(const QByteArray& bytes);
    void clear(); // screen + scrollback, cursor home
    int cols() const { return m_cols; }
    int rows() const { return m_rows; }
    int cursorRow() const { return m_cy; }
    int cursorCol() const { return m_cx; }
    bool cursorVisible() const { return m_cursorVisible; }
    bool alternate() const { return m_alt; }
    // DECSET input modes the application asked for. mouseMode is
    // 0 (off), 1000 (press/release), 1002 (+ drag motion while a
    // button is held) or 1003 (any motion); the highest requested
    // tracking mode wins, as in xterm.
    int mouseMode() const { return m_mouseMode; }
    // Active mouse encoding: SGR (1006) and urxvt (1015) are
    // mutually exclusive — enabling one replaces the other,
    // resetting the active one falls back to X10 (never to the
    // encoding it replaced, matching xterm).
    bool sgrMouse() const { return m_mouseEncoding == MouseEncoding::Sgr; }
    bool urxvtMouse() const {
        return m_mouseEncoding == MouseEncoding::Urxvt;
    }
    bool bracketedPaste() const { return m_bracketedPaste; }
    bool focusReporting() const { return m_focusReporting; }
    // Encode one mouse event for the PTY, or empty when the
    // application has not asked for this class of event (motion
    // under 1000, hover motion under 1002, anything while off).
    // button: 0 left, 1 middle, 2 right, 64/65 wheel up/down,
    // 66/67 wheel left/right; col/row are 1-based cells;
    // modifiers: 4 shift, 8 alt, 16 control (xterm bit values).
    QByteArray encodeMouse(int button, bool pressed, bool motion,
                           int col, int row, int modifiers) const;
    // Paste payload: bracketed (ESC[200~ … ESC[201~) only when
    // the application enabled 2004; embedded bracket markers are
    // stripped so pasted text cannot break out of the bracket,
    // all other C0/C1 controls and DEL (ESC included) are
    // stripped keeping tab/newline, and CR/CRLF normalise to LF.
    QByteArray encodePaste(const QString& text) const;
    int scrollbackLines() const { return int(m_scrollback.size()); }
    Events takeEvents();
    // Prompt marks oldest-first, in current plainText() line
    // coordinates; marks trimmed out of scrollback are dropped.
    QVector<PromptMark> promptMarks() const;
    // Scrollback + screen as plain text (find/export/transcript).
    QString plainText() const;
    // Same, as Qt rich text with SGR spans. defaultFg/Bg are CSS
    // colours used to resolve reverse video against the profile.
    QString richText(const QString& defaultFg,
                     const QString& defaultBg) const;
private:
    // One physical row. wrapped = this row soft-wraps onto the
    // next (no hard newline between), which is what resize
    // reflow rejoins; every other row ends a logical line.
    struct Line {
        QVector<Cell> cells;
        bool wrapped = false;
        Cell& operator[](int i) { return cells[i]; }
        const Cell& operator[](int i) const { return cells[i]; }
        int size() const { return int(cells.size()); }
        void resize(int n) { cells.resize(n); }
        auto begin() { return cells.begin(); }
        auto end() { return cells.end(); }
        auto begin() const { return cells.begin(); }
        auto end() const { return cells.end(); }
    };
    Line blankLine() const;
    void putChar(const QString& ch);
    // Blank the other half of a wide pair touching (x, y), so an
    // overwrite/erase never leaves half a glyph behind.
    void blankPartner(int x, int y);
    void eraseRange(int y, int from, int to);
    static void repairLine(Line& line); // orphan lead/spacer -> blank
    void invalidateLast() {
        m_lastValid = false; m_joinNext = false; m_linkerJoin = false;
        m_prependJoin = false;
    }
    void lineFeed();
    void scrollUp(int n, int top, int bottom);
    void scrollDown(int n, int top, int bottom);
    // Remap mark coordinates for a region shift of n lines over
    // screen rows [top, bottom], before the shift mutates the
    // screen/scrollback counters. Raises marksChanged only when
    // a mark actually moves, is dropped, or loses its command
    // line, so plain full-screen scrolling stays silent.
    void adjustMarksForScrollUp(int n, int top, int bottom);
    void adjustMarksForScrollDown(int n, int top, int bottom);
    void eraseInLine(int mode);
    void eraseInDisplay(int mode);
    void applySgr(const QVector<int>& params);
    void csiDispatch(const QByteArray& params, char finalByte);
    void oscDispatch(const QString& body);
    // Character sets: which set is designated into each of
    // G0–G3, which of them GL and GR currently invoke, and a
    // pending SS2/SS3 single shift for the next printed char.
    enum class Charset { Ascii, DecSpecial, Uk };
    struct CharsetState {
        Charset g[4] = {Charset::Ascii, Charset::Ascii,
                        Charset::Ascii, Charset::Ascii};
        int gl = 0;          // G-set invoked into GL (SI/SO/LS2/LS3)
        int gr = -1;         // G-set invoked into GR (LS1R/2R/3R);
                             // -1 = none, Latin-1 passes through
        int singleShift = -1; // 2 or 3: next char only, then GL
    };
    // Map one printable char through the invoked set: ASCII via
    // GL (single shift wins, consumed by the caller), U+00A0–
    // U+00FF via GR when a set is invoked there.
    QChar mapCharset(QChar c) const;
    void saveCursor();
    void restoreCursor();
    void shellMark(const QString& payload); // OSC 133 A/B/C/D
    // Column resize: reflow scrollback + main screen (the saved
    // screen while the alternate is up) to the new width.
    void reflow(int newCols, int newRows);
    // DCS/APC string finished: sixel / kitty-graphics handling.
    void stringDispatch();
    // Reserve a cols x rows cell area at the cursor for a
    // graphics placement and move the cursor below it (kitty
    // C=1 keeps the cursor at the placement origin). With a
    // raster (w*h pixels, -1 = transparent, else 0xRRGGBB) the
    // area is filled with half-block cells sampled from it;
    // without one it carries the label as a placeholder.
    // Returns the cell rectangle actually written (a
    // placeholder label may extend past cols), so kitty
    // placements can be recorded for a=d deletes. y is the
    // top screen row AFTER the cursor-below move — that move
    // scrolls when the image bottom is the region's last row,
    // shifting the image up one (y can be -1 on the alternate
    // screen, its top row discarded). everLine and the cell
    // snapshot are captured before that scroll, in the
    // coordinates the cells were written in.
    struct GraphicsRect {
        int x = 0, y = 0, cols = 0, rows = 0;
        qint64 everLine = 0; // main screen: top row, ever coords
        QVector<Cell> cells; // snapshot, row-major cols*rows
        bool valid = false;
    };
    GraphicsRect placeGraphics(int cols, int rows,
                               const QString& label,
                               const QVector<int>& raster = {},
                               int rasterW = 0, int rasterH = 0,
                               bool moveCursor = true);
    // Kitty graphics state. A transmitted image with an id
    // (i=) or image number (I=, assigned a free id) is stored
    // so a=p can place it again after a lowercase delete; a
    // placement records where its half-block cells landed,
    // with a snapshot of those cells, so a=d blanks exactly
    // the cells still showing the image (text typed over it
    // afterwards is never erased by a delete). Main-screen
    // placements use "ever" line coordinates (like marks), so
    // they follow their cells into scrollback; alternate-
    // screen placements use plain screen rows. A resize
    // remaps/clips records onto their surviving cells (see
    // adjustKittyForResize + the reflow remap); only a
    // placement the reflow wraps/tears, or one on the
    // discarded alternate screen, loses its record.
    struct KittyImage {
        int id = 0, number = 0; // number = I=, 0 = none
        int w = 0, h = 0;
        QVector<int> px; // empty = placeholder-only image
        QString label;
    };
    struct KittyPlacement {
        int imageId = 0, placementId = 0, z = 0;
        // Virtual placement (U=1): no cells of its own —
        // cols/rows are the placeholder grid, src* the source
        // rectangle in the stored image (srcW/srcH 0 = whole
        // image), and printed U+10EEEE cells render tiles
        // from it. x/everLine/altRow/cells stay unused.
        bool virt = false;
        int srcX = 0, srcY = 0, srcW = 0, srcH = 0;
        // Relative placement: parent identity + signed cell
        // offsets from its top-left; parentImageId 0 = absolute.
        int parentImageId = 0, parentPlacementId = 0;
        int relH = 0, relV = 0;
        int x = 0, cols = 0, rows = 0;
        qint64 everLine = 0; // main screen: top row, ever coords
        int altRow = 0;      // alternate screen: top row
        bool alt = false;
        QVector<Cell> cells; // snapshot, row-major cols*rows
    };
    // Top screen row of a placement on the current screen, or
    // -1 when it is on the other screen or in scrollback. The
    // placement may still extend past the visible rows.
    int kittyPlacementScreenRow(const KittyPlacement& p) const;
    bool kittyPlacementVisible(const KittyPlacement& p) const;
    // Blank the placement's cells that still match its
    // snapshot (screen or scrollback), nothing else.
    void clearKittyPlacementCells(const KittyPlacement& p);
    // Relative placement at an absolute origin (x may be
    // off-grid; line is everLine on main, altRow on alt):
    // writes the clipped intersection, never moves the
    // cursor, snapshot covers the full requested rectangle.
    GraphicsRect placeGraphicsAt(int x, qint64 line, bool alt,
                                 int cols, int rows,
                                 const QString& label,
                                 const QVector<int>& raster,
                                 int rasterW, int rasterH);
    // Index of p's parent (newest placement with that
    // image+placement id on the same screen), or -1.
    int kittyParentIndex(const KittyPlacement& p) const;
    // Delete relative placements whose parent is gone
    // (cascading), clearing their cells and freeing a
    // descendant image left with no placements.
    void pruneKittyOrphans(QVector<int>* removedImages = nullptr);
    // Re-sync relative placements to parent origin + H/V
    // (parent moved by re-placement/scroll/resize), shifting
    // snapshot cells; depth order so chains settle in one pass.
    void syncKittyRelatives();
    // Grid line for an everLine (main) / altRow (alternate),
    // nullptr when outside the grid.
    Line* kittyLineFor(bool alt, qint64 line);
    // Write a placement's snapshot at its recorded origin,
    // clipped to the grid (blank cells reserve their area).
    void writeKittySnapshot(const KittyPlacement& p);
    // Keep placement records glued to their cells across a
    // region shift; called at the end of scrollUp/scrollDown.
    void adjustKittyForScroll(int n, int top, int bottom,
                              bool up);
    // Resize, truncation side: clip alternate-screen records
    // (while it is up) and, on a rows-only resize, main-screen
    // records to the surviving rectangle. When mainReflows
    // (column change) main records pass through untouched for
    // reflow() to remap; alternate records while the main
    // screen is up refer to a discarded screen and drop.
    void adjustKittyForResize(int newCols, int newRows,
                              bool mainReflows);
    void setAlternate(bool on);
    // Marks are stored in "ever" line coordinates (every line that
    // ever entered scrollback counts); subtracting the trimmed
    // count yields the current plainText() index.
    struct StoredMark {
        qint64 line = 0, commandLine = -1;
        int exitCode = -1;
        bool finished = false;
    };
    qint64 cursorEverLine() const { return m_scrolledTotal + m_cy; }
    int m_cols, m_rows;
    QVector<Line> m_screen, m_savedScreen, m_scrollback;
    int m_cx = 0, m_cy = 0, m_savedCx = 0, m_savedCy = 0;
    int m_scrollTop = 0, m_scrollBottom = 0;
    bool m_alt = false, m_wrapPending = false, m_wrapMode = true;
    bool m_cursorVisible = true;
    int m_mouseMode = 0;
    enum class MouseEncoding { X10, Sgr, Urxvt };
    MouseEncoding m_mouseEncoding = MouseEncoding::X10;
    bool m_bracketedPaste = false;
    bool m_focusReporting = false;
    Cell m_pen;
    Cell m_savedPen;
    CharsetState m_charsets, m_savedCharsets;
    int m_charsetTarget = 0; // G-set being designated, -1 = ESC #
    QStringDecoder m_decoder{QStringDecoder::Utf8};
    enum class State {
        Ground, Esc, Csi, Osc, OscEsc, Charset,
        Str, StrEsc // DCS/APC/SOS/PM string, consumed whole
    } m_state = State::Ground;
    QByteArray m_csi;
    QString m_osc; // decoded text: titles/cwds may be non-Latin-1
    QByteArray m_str; // DCS/APC payload (capped, see feed())
    QByteArray m_kittyControl; // first chunk of a chunked image
    QByteArray m_kittyData; // base64 payload across chunks
    QVector<KittyImage> m_kittyImages; // stored, insertion order
    QVector<KittyPlacement> m_kittyPlacements;
    int m_kittyNextId = 1; // for I= image numbers with no i=
    char m_strKind = 0; // 'P' DCS, '_' APC, 'X' SOS, '^' PM
    Events m_events;
    // Last cell written by putChar: combining marks / ZWJ / skin
    // tones / flag pairs attach there. Invalidated by cursor
    // motion and erases (SGR and OSC do not break attachment).
    int m_lastX = 0, m_lastY = 0;
    bool m_lastValid = false, m_joinNext = false; // after ZWJ
    bool m_linkerJoin = false; // after an Indic virama/linker
    bool m_prependJoin = false; // after a prepend/format char
    QVector<StoredMark> m_marks;
    int m_cellPxW = 8, m_cellPxH = 16;
    qint64 m_scrolledTotal = 0; // lines ever pushed to scrollback
    qint64 m_trimmedTotal = 0;  // of those, lines since discarded
};
