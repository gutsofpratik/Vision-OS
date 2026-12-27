#include "vtgrid.h"
#include <QHash>
#include <QImage>
#include <QUrl>
#include <zlib.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unistd.h>

static const int kAnsi[16] = {
    0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd,
    0x00cdcd, 0xe5e5e5, 0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00,
    0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff};
static int color256(int n) {
    if (n < 16) return kAnsi[n];
    if (n >= 232) { int v = 8 + (n - 232) * 10; return (v << 16) | (v << 8) | v; }
    n -= 16;
    auto c = [](int v) { return v == 0 ? 0 : 55 + v * 40; };
    return (c(n / 36) << 16) | (c((n / 6) % 6) << 8) | c(n % 6);
}

// Cell width of one code point: 0 = joins the previous cell
// (combining/spacing marks, variation selectors, ZWJ/ZWNJ, emoji
// skin tones, Hangul medial vowels/final jamo, tag characters),
// 2 = East Asian Wide/Fullwidth and default-emoji-presentation
// symbols, else 1. Ambiguous-width ranges stay 1 (non-CJK
// locale). Grapheme clustering beyond the width table lives in
// putChar: Indic conjuncts (linker below), ZWJ sequences, flag
// and keycap sequences form one cell.
static int charWidth(uint cp) {
    if (cp == 0x200c || cp == 0x200d) return 0; // ZWNJ / ZWJ
    if (cp == 0x2060) return 0; // word joiner
    // Format controls (LRM/RLM, bidi embeddings/isolates, Arabic
    // letter mark, BOM/ZWNBSP, invisible operators, interlinear
    // annotation anchors) render nothing and take no cell;
    // U+00AD soft hyphen is the one Cf that keeps its cell.
    if (cp != 0x00ad
        && QChar::category(cp) == QChar::Other_Format)
        return 0;
    if (cp >= 0xfe00 && cp <= 0xfe0f) return 0; // variation selectors
    if (cp >= 0xe0100 && cp <= 0xe01ef) return 0;
    // Tag characters: subdivision flags (England/Scotland/Wales)
    // are a black flag plus tag letters and a cancel tag.
    if (cp == 0xe0001 || (cp >= 0xe0020 && cp <= 0xe007f)) return 0;
    if (cp >= 0x1f3fb && cp <= 0x1f3ff) return 0; // skin tones
    if (cp >= 0x1160 && cp <= 0x11ff) return 0; // Hangul jamo vowels/finals
    const QChar::Category cat = QChar::category(cp);
    if (cat == QChar::Mark_NonSpacing || cat == QChar::Mark_Enclosing
        || cat == QChar::Mark_SpacingCombining)
        return 0;
    static const struct { uint lo, hi; } kWide[] = {
        {0x1100, 0x115f}, {0x231a, 0x231b}, {0x2329, 0x232a},
        {0x23e9, 0x23ec}, {0x23f0, 0x23f0}, {0x23f3, 0x23f3},
        {0x25fd, 0x25fe}, {0x2614, 0x2615}, {0x2648, 0x2653},
        {0x267f, 0x267f}, {0x2693, 0x2693}, {0x26a1, 0x26a1},
        {0x26aa, 0x26ab}, {0x26bd, 0x26be}, {0x26c4, 0x26c5},
        {0x26ce, 0x26ce}, {0x26d4, 0x26d4}, {0x26ea, 0x26ea},
        {0x26f2, 0x26f3}, {0x26f5, 0x26f5}, {0x26fa, 0x26fa},
        {0x26fd, 0x26fd}, {0x2705, 0x2705}, {0x270a, 0x270b},
        {0x2728, 0x2728}, {0x274c, 0x274c}, {0x274e, 0x274e},
        {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797},
        {0x27b0, 0x27b0}, {0x27bf, 0x27bf}, {0x2b1b, 0x2b1c},
        {0x2b50, 0x2b50}, {0x2b55, 0x2b55}, {0x2e80, 0x303e},
        {0x3041, 0x33ff}, {0x3400, 0x4dbf}, {0x4e00, 0x9fff},
        {0xa000, 0xa4cf}, {0xac00, 0xd7a3}, {0xf900, 0xfaff},
        {0xfe10, 0xfe19}, {0xfe30, 0xfe6b}, {0xff00, 0xff60},
        {0xffe0, 0xffe6}, {0x16fe0, 0x16fe4}, {0x17000, 0x187f7},
        {0x18800, 0x18cd5}, {0x1b000, 0x1b152}, {0x1b164, 0x1b167},
        {0x1b170, 0x1b2fb}, {0x1f004, 0x1f004}, {0x1f0cf, 0x1f0cf},
        {0x1f18e, 0x1f18e}, {0x1f191, 0x1f19a},
        {0x1f1e6, 0x1f1ff}, {0x1f200, 0x1f320},
        {0x1f32d, 0x1f335}, {0x1f337, 0x1f37c}, {0x1f37e, 0x1f393},
        {0x1f3a0, 0x1f3fa}, {0x1f400, 0x1f64f}, {0x1f680, 0x1f6ff},
        {0x1f900, 0x1f9ff}, {0x1fa70, 0x1faff},
        {0x20000, 0x2fffd}, {0x30000, 0x3fffd},
    };
    for (const auto& r : kWide)
        if (cp >= r.lo && cp <= r.hi) return 2;
    // Nerd Font icon sets live in the private-use areas and are
    // drawn double-width; prompts that use them (starship,
    // powerlevel10k) budget two cells. Powerline separators
    // (U+E0A0-E0D7) are designed single-width and stay one cell,
    // as does private-use outside the known icon ranges
    // (wcwidth agreement for everything else).
    static const struct { uint lo, hi; } kNerd[] = {
        {0xe000, 0xe00a},   // Pomicons
        {0xe200, 0xe2a9},   // Font Awesome Extension
        {0xe300, 0xe3e3},   // Weather
        {0xe5fa, 0xe6b7},   // Seti-UI + Custom
        {0xe700, 0xe7c5},   // Devicons
        {0xea60, 0xebeb},   // Codicons
        {0xf000, 0xf2e0},   // Font Awesome
        {0xf300, 0xf375},   // Font Logos
        {0xf400, 0xf4a9},   // Octicons
        {0xf0001, 0xf1af0}, // Material Design
    };
    for (const auto& r : kNerd)
        if (cp >= r.lo && cp <= r.hi) return 2;
    return 1;
}
// Grapheme-cluster prepend characters (UAX #29 GB9b): no break
// after them, so the following character joins their cell
// (Arabic format signs, Brahmi/Sharada signs, musical format
// controls). The prepend itself starts a fresh cell.
static bool isPrepend(uint cp) {
    if (cp >= 0x0600 && cp <= 0x0605) return true;
    if (cp == 0x06dd || cp == 0x070f || cp == 0x08e2
        || cp == 0x0d4e) return true;
    if (cp >= 0x0890 && cp <= 0x0891) return true;
    if (cp == 0x110bd || cp == 0x110cd) return true;
    if (cp == 0x111c2 || cp == 0x111c3 || cp == 0x111c9)
        return true;
    if (cp >= 0x111d0 && cp <= 0x111d5) return true;
    if (cp >= 0x10a06 && cp <= 0x10a0f) return true;
    if (cp == 0x10a38 || (cp >= 0x10a3b && cp <= 0x10a3f))
        return true;
    if (cp >= 0x1bca0 && cp <= 0x1bca3) return true;
    if (cp >= 0x1d173 && cp <= 0x1d182) return true;
    if (cp >= 0x1d185 && cp <= 0x1d18b) return true;
    if (cp >= 0x1d1aa && cp <= 0x1d1ad) return true;
    return false;
}
static uint codePointOf(const QString& ch) {
    if (ch.size() >= 2 && ch[0].isHighSurrogate()
        && ch[1].isLowSurrogate())
        return QChar::surrogateToUcs4(ch[0], ch[1]);
    return ch.isEmpty() ? 0 : ch[0].unicode();
}
static bool isRegionalIndicator(uint cp) {
    return cp >= 0x1f1e6 && cp <= 0x1f1ff;
}
// Indic virama/linker characters: a consonant after one of these
// forms a conjunct cluster with the consonant before it (क्ष,
// ক্ষ, ക്ഷ) and belongs in the same cell, chained for longer
// clusters (consonant + linker + consonant + linker + …). The
// linker itself is a non-spacing mark, so it already joins; this
// list is what pulls the following consonant in too. A ZWNJ
// after the linker cancels the join (explicit halant form).
static bool isLinker(uint cp) {
    switch (cp) {
    case 0x094d: // Devanagari virama
    case 0x09cd: // Bengali
    case 0x0a4d: // Gurmukhi
    case 0x0acd: // Gujarati
    case 0x0b4d: // Oriya
    case 0x0bcd: // Tamil pulli
    case 0x0c4d: // Telugu
    case 0x0ccd: // Kannada
    case 0x0d4d: // Malayalam chillu/virama
    case 0x0dca: // Sinhala al-lakuna
    case 0x1039: // Myanmar stacker
    case 0x17d2: // Khmer coeng
    case 0x1b45: // Balinese adeg adeg
    case 0xa98b: // Javanese pangkon
    case 0x0e3a: // Thai phinthu
        return true;
    default:
        return false;
    }
}
static bool isLetter(uint cp) {
    const QChar::Category cat = QChar::category(cp);
    return cat == QChar::Letter_Uppercase
        || cat == QChar::Letter_Lowercase
        || cat == QChar::Letter_Titlecase
        || cat == QChar::Letter_Modifier
        || cat == QChar::Letter_Other;
}

// Kitty Unicode placeholders: U+10EEEE plus up to three
// combining diacritics from kitty's row/column table (297
// entries, index = the value encoded: tile row, tile column,
// image-id most-significant byte). The table is part of the
// protocol — applications encode with exactly these code
// points, in this order — so it is reproduced verbatim.
static constexpr uint kPlaceholderCp = 0x10eeee;
static const uint kDiacritics[] = {
    0x0305, 0x030d, 0x030e, 0x0310, 0x0312, 0x033d, 0x033e, 0x033f, // 0
    0x0346, 0x034a, 0x034b, 0x034c, 0x0350, 0x0351, 0x0352, 0x0357, // 8
    0x035b, 0x0363, 0x0364, 0x0365, 0x0366, 0x0367, 0x0368, 0x0369, // 16
    0x036a, 0x036b, 0x036c, 0x036d, 0x036e, 0x036f, 0x0483, 0x0484, // 24
    0x0485, 0x0486, 0x0487, 0x0592, 0x0593, 0x0594, 0x0595, 0x0597, // 32
    0x0598, 0x0599, 0x059c, 0x059d, 0x059e, 0x059f, 0x05a0, 0x05a1, // 40
    0x05a8, 0x05a9, 0x05ab, 0x05ac, 0x05af, 0x05c4, 0x0610, 0x0611, // 48
    0x0612, 0x0613, 0x0614, 0x0615, 0x0616, 0x0617, 0x0657, 0x0658, // 56
    0x0659, 0x065a, 0x065b, 0x065d, 0x065e, 0x06d6, 0x06d7, 0x06d8, // 64
    0x06d9, 0x06da, 0x06db, 0x06dc, 0x06df, 0x06e0, 0x06e1, 0x06e2, // 72
    0x06e4, 0x06e7, 0x06e8, 0x06eb, 0x06ec, 0x0730, 0x0732, 0x0733, // 80
    0x0735, 0x0736, 0x073a, 0x073d, 0x073f, 0x0740, 0x0741, 0x0743, // 88
    0x0745, 0x0747, 0x0749, 0x074a, 0x07eb, 0x07ec, 0x07ed, 0x07ee, // 96
    0x07ef, 0x07f0, 0x07f1, 0x07f3, 0x0816, 0x0817, 0x0818, 0x0819, // 104
    0x081b, 0x081c, 0x081d, 0x081e, 0x081f, 0x0820, 0x0821, 0x0822, // 112
    0x0823, 0x0825, 0x0826, 0x0827, 0x0829, 0x082a, 0x082b, 0x082c, // 120
    0x082d, 0x0951, 0x0953, 0x0954, 0x0f82, 0x0f83, 0x0f86, 0x0f87, // 128
    0x135d, 0x135e, 0x135f, 0x17dd, 0x193a, 0x1a17, 0x1a75, 0x1a76, // 136
    0x1a77, 0x1a78, 0x1a79, 0x1a7a, 0x1a7b, 0x1a7c, 0x1b6b, 0x1b6d, // 144
    0x1b6e, 0x1b6f, 0x1b70, 0x1b71, 0x1b72, 0x1b73, 0x1cd0, 0x1cd1, // 152
    0x1cd2, 0x1cda, 0x1cdb, 0x1ce0, 0x1dc0, 0x1dc1, 0x1dc3, 0x1dc4, // 160
    0x1dc5, 0x1dc6, 0x1dc7, 0x1dc8, 0x1dc9, 0x1dcb, 0x1dcc, 0x1dd1, // 168
    0x1dd2, 0x1dd3, 0x1dd4, 0x1dd5, 0x1dd6, 0x1dd7, 0x1dd8, 0x1dd9, // 176
    0x1dda, 0x1ddb, 0x1ddc, 0x1ddd, 0x1dde, 0x1ddf, 0x1de0, 0x1de1, // 184
    0x1de2, 0x1de3, 0x1de4, 0x1de5, 0x1de6, 0x1dfe, 0x20d0, 0x20d1, // 192
    0x20d4, 0x20d5, 0x20d6, 0x20d7, 0x20db, 0x20dc, 0x20e1, 0x20e7, // 200
    0x20e9, 0x20f0, 0x2cef, 0x2cf0, 0x2cf1, 0x2de0, 0x2de1, 0x2de2, // 208
    0x2de3, 0x2de4, 0x2de5, 0x2de6, 0x2de7, 0x2de8, 0x2de9, 0x2dea, // 216
    0x2deb, 0x2dec, 0x2ded, 0x2dee, 0x2def, 0x2df0, 0x2df1, 0x2df2, // 224
    0x2df3, 0x2df4, 0x2df5, 0x2df6, 0x2df7, 0x2df8, 0x2df9, 0x2dfa, // 232
    0x2dfb, 0x2dfc, 0x2dfd, 0x2dfe, 0x2dff, 0xa66f, 0xa67c, 0xa67d, // 240
    0xa6f0, 0xa6f1, 0xa8e0, 0xa8e1, 0xa8e2, 0xa8e3, 0xa8e4, 0xa8e5, // 248
    0xa8e6, 0xa8e7, 0xa8e8, 0xa8e9, 0xa8ea, 0xa8eb, 0xa8ec, 0xa8ed, // 256
    0xa8ee, 0xa8ef, 0xa8f0, 0xa8f1, 0xaab0, 0xaab2, 0xaab3, 0xaab7, // 264
    0xaab8, 0xaabe, 0xaabf, 0xaac1, 0xfe20, 0xfe21, 0xfe22, 0xfe23, // 272
    0xfe24, 0xfe25, 0xfe26, 0x10a0f, 0x10a38, 0x1d185, 0x1d186,
    0x1d187, // 280
    0x1d188, 0x1d189, 0x1d1aa, 0x1d1ab, 0x1d1ac, 0x1d1ad, 0x1d242,
    0x1d243, // 288
    0x1d244, // 296
};
static_assert(sizeof(kDiacritics) / sizeof(kDiacritics[0]) == 297,
              "kitty diacritic table has 297 entries");
// Value a diacritic encodes, -1 when cp is not in the table.
// The table is in code-point order, so binary search works.
static int diacriticValue(uint cp) {
    const uint* begin = kDiacritics;
    const uint* end = begin + 297;
    const uint* it = std::lower_bound(begin, end, cp);
    return it != end && *it == cp ? int(it - begin) : -1;
}
static bool isPlaceholder(const QString& ch) {
    return codePointOf(ch) == kPlaceholderCp;
}

VtGrid::VtGrid(int cols, int rows)
    : m_cols(qBound(20, cols, 500)), m_rows(qBound(5, rows, 200)) {
    m_screen.fill(blankLine(), m_rows);
    m_scrollBottom = m_rows - 1;
}
VtGrid::VtGrid(const VtGrid& o) { *this = o; }
VtGrid& VtGrid::operator=(const VtGrid& o) {
    if (this == &o) return *this;
    m_cols = o.m_cols; m_rows = o.m_rows;
    m_screen = o.m_screen; m_savedScreen = o.m_savedScreen;
    m_scrollback = o.m_scrollback;
    m_cx = o.m_cx; m_cy = o.m_cy;
    m_savedCx = o.m_savedCx; m_savedCy = o.m_savedCy;
    m_scrollTop = o.m_scrollTop; m_scrollBottom = o.m_scrollBottom;
    m_alt = o.m_alt; m_wrapPending = o.m_wrapPending;
    m_wrapMode = o.m_wrapMode; m_cursorVisible = o.m_cursorVisible;
    m_mouseMode = o.m_mouseMode; m_mouseEncoding = o.m_mouseEncoding;
    m_bracketedPaste = o.m_bracketedPaste;
    m_focusReporting = o.m_focusReporting;
    m_pen = o.m_pen; m_savedPen = o.m_savedPen;
    m_charsets = o.m_charsets; m_savedCharsets = o.m_savedCharsets;
    m_charsetTarget = o.m_charsetTarget;
    m_state = o.m_state; m_csi = o.m_csi; m_osc = o.m_osc;
    m_events = o.m_events; m_marks = o.m_marks;
    m_lastX = o.m_lastX; m_lastY = o.m_lastY;
    m_lastValid = o.m_lastValid; m_joinNext = o.m_joinNext;
    m_linkerJoin = o.m_linkerJoin;
    m_prependJoin = o.m_prependJoin;
    m_str = o.m_str; m_strKind = o.m_strKind;
    m_kittyData = o.m_kittyData;
    m_kittyControl = o.m_kittyControl;
    m_kittyImages = o.m_kittyImages;
    m_kittyPlacements = o.m_kittyPlacements;
    m_kittyNextId = o.m_kittyNextId;
    m_cellPxW = o.m_cellPxW; m_cellPxH = o.m_cellPxH;
    m_scrolledTotal = o.m_scrolledTotal;
    m_trimmedTotal = o.m_trimmedTotal;
    m_decoder = QStringDecoder(QStringDecoder::Utf8);
    return *this;
}
VtGrid::Line VtGrid::blankLine() const {
    Line line;
    line.cells.resize(m_cols);
    for (Cell& c : line) { c.bg = m_pen.bg; }
    return line;
}
void VtGrid::clear() {
    m_scrollback.clear();
    m_screen.fill(blankLine(), m_rows);
    // The cleared surface's kitty placements are gone with
    // their cells (stored images survive for re-placement);
    // placements on the saved main screen while the alternate
    // is up are untouched, as their cells are.
    m_kittyPlacements.erase(
        std::remove_if(m_kittyPlacements.begin(),
                       m_kittyPlacements.end(),
                       [&](const KittyPlacement& p) {
                           // Scrollback is cleared either
                           // way; the saved main screen is
                           // not, while the alternate is up.
                           // Virtual placements own no cells
                           // and survive like stored images.
                           return !p.virt && (p.alt == m_alt
                               || (!p.alt && p.everLine
                                       < m_scrolledTotal));
                       }),
        m_kittyPlacements.end());
    pruneKittyOrphans(); // relative children die with parents
    m_cx = m_cy = 0; m_wrapPending = false;
    invalidateLast();
    // plainText() restarts at the screen: every scrolled line is
    // now "trimmed" and no mark survives.
    m_trimmedTotal = m_scrolledTotal;
    if (!m_marks.isEmpty()) {
        m_marks.clear();
        m_events.marksChanged = true;
    }
}
QVector<VtGrid::PromptMark> VtGrid::promptMarks() const {
    QVector<PromptMark> out;
    for (const StoredMark& s : m_marks) {
        const qint64 line = s.line - m_trimmedTotal;
        if (line < 0) continue; // trimmed out of scrollback
        PromptMark m;
        m.line = int(line);
        m.commandLine = s.commandLine < 0
            ? -1 : int(qMax<qint64>(0, s.commandLine - m_trimmedTotal));
        m.exitCode = s.exitCode;
        m.finished = s.finished;
        out.append(m);
    }
    return out;
}
// DEC special graphics (ESC ( 0): the line-drawing set ncurses
// and friends draw borders with. Indexed by char - 0x5f for
// 0x5f–0x7e; below that the set is plain ASCII.
QChar VtGrid::mapCharset(QChar c) const {
    // GR range (U+00A0–U+00FF): the invoked G-set's glyph at
    // c - 0x80, but only where that set actually defines one —
    // ASCII in GR and unclaimed positions keep the Latin-1
    // character itself, so accented UTF-8 text survives.
    Charset set;
    if (c.unicode() >= 0xa0 && c.unicode() <= 0xff) {
        if (m_charsets.gr < 0) return c;
        set = m_charsets.g[m_charsets.gr];
        const QChar base(c.unicode() - 0x80);
        if (set == Charset::Uk)
            return base == QLatin1Char('#') ? QChar(0x00a3) : c;
        if (set != Charset::DecSpecial) return c;
        if (base.unicode() < 0x5f || base.unicode() > 0x7e)
            return c;
        c = base; // DEC table below, indexed by the GL position
    } else {
        const int which = m_charsets.singleShift >= 0
            ? m_charsets.singleShift : m_charsets.gl;
        set = m_charsets.g[which];
    }
    if (set == Charset::Uk)
        return c == QLatin1Char('#') ? QChar(0x00a3) : c; // £
    if (set != Charset::DecSpecial) return c;
    static const char16_t kDec[] = {
        0x00a0, // _ blank
        0x25c6, // ` diamond
        0x2592, // a checkerboard
        0x2409, // b HT symbol
        0x240c, // c FF symbol
        0x240d, // d CR symbol
        0x240a, // e LF symbol
        0x00b0, // f degree
        0x00b1, // g plus/minus
        0x2424, // h NL symbol
        0x240b, // i VT symbol
        0x2518, // j lower-right corner
        0x2510, // k upper-right corner
        0x250c, // l upper-left corner
        0x2514, // m lower-left corner
        0x253c, // n crossing lines
        0x23ba, // o scan line 1
        0x23bb, // p scan line 3
        0x2500, // q horizontal line
        0x23bc, // r scan line 7
        0x23bd, // s scan line 9
        0x251c, // t left tee
        0x2524, // u right tee
        0x2534, // v bottom tee
        0x252c, // w top tee
        0x2502, // x vertical line
        0x2264, // y less/equal
        0x2265, // z greater/equal
        0x03c0, // { pi
        0x2260, // | not equal
        0x00a3, // } pound
        0x00b7, // ~ centred dot
    };
    const ushort u = c.unicode();
    if (u < 0x5f || u > 0x7e) return c;
    return QChar(kDec[u - 0x5f]);
}
void VtGrid::saveCursor() {
    m_savedCx = m_cx; m_savedCy = m_cy; m_savedPen = m_pen;
    m_savedCharsets = m_charsets;
}
void VtGrid::restoreCursor() {
    m_cx = m_savedCx; m_cy = m_savedCy; m_pen = m_savedPen;
    m_charsets = m_savedCharsets;
    invalidateLast();
}
void VtGrid::resize(int cols, int rows) {
    cols = qBound(20, cols, 500); rows = qBound(5, rows, 200);
    if (cols == m_cols && rows == m_rows) return;
    invalidateLast();
    // Placement records follow their cells: truncation clips
    // them here, the column reflow remaps main-screen records
    // onto their re-wrapped cells (reflow()).
    adjustKittyForResize(cols, rows, cols != m_cols);
    if (cols != m_cols) {
        // Column change: reflow the main screen + scrollback.
        // The alternate screen (full-screen app, redraws on
        // SIGWINCH) is truncated/padded in place.
        if (m_alt) {
            QVector<Line> alt = m_screen;
            alt.resize(rows);
            for (Line& line : alt) {
                line.resize(cols); repairLine(line);
            }
            reflow(cols, rows); // saved main screen + scrollback
            m_screen = alt;
            m_cx = qMin(m_cx, cols - 1);
            m_cy = qMin(m_cy, rows - 1);
        } else {
            reflow(cols, rows);
        }
        m_cols = cols; m_rows = rows;
        m_scrollTop = 0; m_scrollBottom = rows - 1;
        m_wrapPending = false;
        pruneKittyOrphans(); // parent lost in reflow: chain dies
        syncKittyRelatives();
        return;
    }
    // Rows only: truncate/pad. Shrinking truncates the main
    // screen's bottom lines (the saved screen while the
    // alternate is up): a prompt mark on a truncated line is
    // gone with its text, and a command line truncated away
    // becomes unknown while its prompt survives — same rule as
    // a scroll-region shift. Scrollback marks never move.
    auto fit = [&](QVector<Line>& g) {
        g.resize(rows);
        for (Line& line : g) { line.resize(cols); repairLine(line); }
        if (!g.isEmpty()) g.last().wrapped = false;
    };
    if (rows < m_rows && !m_marks.isEmpty()) {
        const qint64 firstGone = m_scrolledTotal + rows;
        QVector<StoredMark> kept;
        kept.reserve(m_marks.size());
        bool changed = false;
        for (StoredMark m : m_marks) {
            if (m.line >= firstGone) { changed = true; continue; }
            if (m.commandLine >= firstGone) {
                m.commandLine = -1; changed = true;
            }
            kept.append(m);
        }
        if (changed) {
            m_marks = kept;
            m_events.marksChanged = true;
        }
    }
    fit(m_screen);
    if (!m_savedScreen.isEmpty()) fit(m_savedScreen);
    m_cols = cols; m_rows = rows;
    m_cx = qMin(m_cx, cols - 1); m_cy = qMin(m_cy, rows - 1);
    m_scrollTop = 0; m_scrollBottom = rows - 1;
    m_wrapPending = false;
    pruneKittyOrphans();
    syncKittyRelatives();
}
// Reflow scrollback + the main screen to newCols x newRows.
// Soft-wrapped physical rows are rejoined into logical lines
// (trailing default blanks and wide-wrap pads dropped) and
// re-wrapped; hard lines stay separate. The last newRows
// physical lines are the screen, the rest scrollback (capped,
// oldest trimmed exactly as scrolling trims). Prompt marks and
// the cursor are remapped by the text they sit on; a mark whose
// line is trimmed away drops, a trimmed command line becomes
// unknown. When the alternate screen is up the saved main
// screen reflows and the saved cursor tracks it.
void VtGrid::reflow(int newCols, int newRows) {
    const QVector<Line>& main = m_alt ? m_savedScreen : m_screen;
    const int curX = m_alt ? m_savedCx : m_cx;
    const int curY = m_alt ? m_savedCy : m_cy;
    // All physical lines in plainText order, with the cursor's
    // index among them.
    QVector<Line> phys = m_scrollback;
    const int screenBase = int(phys.size());
    for (const Line& l : main) phys.append(l);
    const int cursorPhys = screenBase + qBound(0, curY, m_rows - 1);
    auto isBlank = [](const Cell& c) {
        return c.width == 1 && c.ch == QStringLiteral(" ")
            && c.fg < 0 && c.bg < 0 && !c.bold && !c.italic
            && !c.underline && !c.reverse && !c.dim && !c.strike;
    };
    // Content cells of one physical row: spacers ride with their
    // lead (rebuilt on rewrap), wrap pads are not content, and
    // trailing default blanks are padding, not text. A row that
    // soft-wraps keeps everything up to its last real cell.
    auto contentOf = [&](const Line& line, int keepWidth) {
        QVector<Cell> cells;
        int width = 0;
        for (const Cell& c : line) {
            if (c.width == 0 || c.wrapPad) continue;
            cells.append(c);
            width += qMax(1, c.width);
        }
        // Trailing blanks are padding only past keepWidth: in a
        // soft-wrapped segment they are real spaces mid-line,
        // and blanks up to the cursor were typed/shown there.
        while (!cells.isEmpty() && isBlank(cells.last())
               && width > keepWidth) {
            width -= qMax(1, cells.last().width);
            cells.removeLast();
        }
        return cells;
    };
    auto widthOf = [](const QVector<Cell>& cells) {
        int w = 0;
        for (const Cell& c : cells) w += qMax(1, c.width);
        return w;
    };
    // Group into logical lines, remembering for every old
    // physical row where its first content cell lands (logical
    // line index + cell offset), for mark/cursor remapping.
    struct Logical { QVector<Cell> cells; };
    QVector<Logical> logical;
    QVector<int> rowLogical(phys.size(), -1);
    QVector<int> rowOffset(phys.size(), 0);
    for (int i = 0; i < phys.size(); ++i) {
        const bool continues = i > 0 && phys[i - 1].wrapped
            && !logical.isEmpty();
        if (!continues) logical.append(Logical());
        rowLogical[i] = int(logical.size()) - 1;
        rowOffset[i] = widthOf(logical.last().cells);
        const int keepWidth = phys[i].wrapped
            ? phys[i].size()
            : (i == cursorPhys ? curX : 0);
        logical.last().cells += contentOf(phys[i], keepWidth);
    }
    // Trailing empty logical lines below the cursor are screen
    // padding, not content; the cursor's own line always stays.
    const int cursorLogical = phys.isEmpty()
        ? 0 : rowLogical[qMin(cursorPhys, int(phys.size()) - 1)];
    while (logical.size() > cursorLogical + 1
           && logical.last().cells.isEmpty())
        logical.removeLast();
    if (logical.isEmpty()) logical.append(Logical());
    // Re-wrap each logical line at the new width.
    QVector<Line> out;
    QVector<int> logicalStart; // first physical row per logical
    for (const Logical& lg : logical) {
        logicalStart.append(int(out.size()));
        Line line;
        line.cells.resize(newCols);
        int x = 0;
        auto flush = [&](bool wrapped) {
            line.wrapped = wrapped;
            out.append(line);
            line = Line();
            line.cells.resize(newCols);
            x = 0;
        };
        for (const Cell& c : lg.cells) {
            const int w = qMax(1, c.width);
            if (x + w > newCols) {
                if (x < newCols) { // wide glyph: pad the gap
                    Cell pad; pad.bg = c.bg; pad.wrapPad = true;
                    line[x] = pad;
                }
                flush(true);
            }
            line[x] = c;
            if (w == 2) {
                Cell spacer = c;
                spacer.ch.clear(); spacer.width = 0;
                spacer.wrapPad = false;
                line[x + 1] = spacer;
            }
            x += w;
            if (x >= newCols) flush(true);
        }
        // The final segment stays even when empty (a blank
        // logical line is one blank row), unless the content
        // exactly filled the previous segment.
        if (x > 0 || lg.cells.isEmpty()) flush(false);
        else if (!out.isEmpty()) out.last().wrapped = false;
    }
    // Old physical row -> new physical row (where its first
    // content cell landed; an empty row maps to its logical
    // line's last segment).
    auto mapRow = [&](int oldRow) {
        if (oldRow < 0 || oldRow >= phys.size()) return -1;
        const int li = rowLogical[oldRow];
        if (li < 0 || li >= logical.size()) return -1;
        const int start = logicalStart[li];
        const int segs = (li + 1 < logical.size()
                              ? logicalStart[li + 1]
                              : int(out.size())) - start;
        const int off = rowOffset[oldRow];
        return start + qBound(0, off / newCols, qMax(0, segs - 1));
    };
    // Cursor: cell offset within its logical line, preserved.
    int cursorOut = 0, cursorCol = 0;
    if (!phys.isEmpty()) {
        const int li = cursorLogical;
        int off = rowOffset[qMin(cursorPhys, int(phys.size()) - 1)]
            + qBound(0, curX, m_cols - 1)
            + (!m_alt && m_wrapPending ? 1 : 0);
        const int len = widthOf(logical[li].cells);
        if (off > len && li == int(logical.size()) - 1)
            off = len; // cursor past the text: sit at its end
        cursorOut = logicalStart[li] + off / newCols;
        cursorCol = off % newCols;
        if (cursorOut >= out.size()) {
            cursorOut = int(out.size()) - 1;
            cursorCol = newCols - 1;
        }
    }
    // Split into scrollback + screen, trimming the oldest
    // scrollback past the cap (ever-coordinates shift with it).
    const int screenCount = qMin(newRows, int(out.size()));
    int scrollCount = int(out.size()) - screenCount;
    qint64 trimmed = m_trimmedTotal;
    // Kitty placements: remap each main-screen record onto
    // its re-wrapped cells. A placement row's cells sit at a
    // known offset in its logical line, so the new origin is
    // exact — but only keep the record when every row lands
    // consecutively at the same column, fits the new width,
    // and the re-wrapped cells still match the snapshot
    // (a placement the reflow wraps across rows, tears, or
    // whose cells were overwritten/trimmed loses its record;
    // its cells stay as ordinary text). Rows trimmed off the
    // top clip, as in adjustKittyForScroll.
    if (!m_kittyPlacements.isEmpty()) {
        const qint64 droppedRows =
            scrollCount > 2000 ? scrollCount - 2000 : 0;
        QVector<KittyPlacement> kept;
        kept.reserve(m_kittyPlacements.size());
        for (KittyPlacement p : m_kittyPlacements) {
            // Virtual placements own no cells; placeholder
            // text reflows like any other text.
            if (p.virt || p.alt) { kept.append(p); continue; }
            bool ok = p.cols > 0 && p.rows > 0
                && int(p.cells.size()) == p.cols * p.rows;
            int newX = -1, newRow = -1;
            for (int r = 0; ok && r < p.rows; ++r) {
                const int oldPhys =
                    int(p.everLine - m_trimmedTotal) + r;
                if (oldPhys < 0 || oldPhys >= phys.size()) {
                    ok = false; break;
                }
                const int li = rowLogical[oldPhys];
                if (li < 0 || li >= logical.size()) {
                    ok = false; break;
                }
                const int off = rowOffset[oldPhys] + p.x;
                const int row = logicalStart[li] + off / newCols;
                const int x = off % newCols;
                if (r == 0) { newRow = row; newX = x; }
                else if (row != newRow + r || x != newX)
                    ok = false;
                if (x + p.cols > newCols) ok = false;
            }
            int clipTopRows = 0;
            if (ok && newRow < droppedRows)
                clipTopRows = int(droppedRows - newRow);
            if (ok && clipTopRows >= p.rows) ok = false;
            for (int r = clipTopRows; ok && r < p.rows; ++r)
                for (int c = 0; c < p.cols; ++c) {
                    const Cell& cell = out[newRow + r][newX + c];
                    const Cell& snap = p.cells[r * p.cols + c];
                    if (cell.ch != snap.ch || cell.fg != snap.fg
                            || cell.bg != snap.bg
                            || cell.width != snap.width)
                        ok = false;
                }
            if (!ok) continue;
            if (clipTopRows > 0) {
                p.cells.erase(p.cells.begin(),
                              p.cells.begin()
                                  + clipTopRows * p.cols);
                p.rows -= clipTopRows;
                newRow += clipTopRows;
            }
            p.x = newX;
            p.everLine = m_trimmedTotal + newRow;
            kept.append(p);
        }
        m_kittyPlacements = kept;
    }
    if (scrollCount > 2000) {
        trimmed += scrollCount - 2000;
        out.erase(out.begin(), out.begin() + (scrollCount - 2000));
        cursorOut -= scrollCount - 2000;
        scrollCount = 2000;
    }
    QVector<Line> newScroll(out.begin(), out.begin() + scrollCount);
    QVector<Line> newScreen(out.begin() + scrollCount, out.end());
    while (newScreen.size() < newRows) {
        Line blank;
        blank.cells.resize(newCols);
        newScreen.append(blank);
    }
    // Marks: ever line -> old physical row -> new row -> ever.
    // Old ever coordinates: scrollback rows are
    // [trimmed, scrolledTotal), screen row y is scrolledTotal+y;
    // phys index = ever - trimmedTotal. New ever = trimmed +
    // new physical index (scrollback first, then screen).
    if (!m_marks.isEmpty()) {
        // Rows [0, dropped) of the re-wrapped output were
        // trimmed; a surviving row r sits at plainText index
        // r - dropped, i.e. ever coordinate trimmed + r - dropped
        // = m_trimmedTotal + r.
        const qint64 dropped = trimmed - m_trimmedTotal;
        QVector<StoredMark> kept;
        bool changed = false;
        for (StoredMark m : m_marks) {
            const int newRow = mapRow(int(m.line - m_trimmedTotal));
            if (newRow < 0 || newRow < dropped) {
                changed = true;
                continue; // trimmed away with its text
            }
            const qint64 newLine = m_trimmedTotal + newRow;
            if (newLine != m.line) changed = true;
            m.line = newLine;
            if (m.commandLine >= 0) {
                const int cmdRow = mapRow(
                    int(m.commandLine - m_trimmedTotal));
                if (cmdRow < 0 || cmdRow < dropped) {
                    m.commandLine = -1;
                    changed = true;
                } else {
                    const qint64 newCmd = m_trimmedTotal + cmdRow;
                    if (newCmd != m.commandLine) changed = true;
                    m.commandLine = newCmd;
                }
            }
            kept.append(m);
        }
        m_marks = kept;
        if (changed) m_events.marksChanged = true;
    }
    if (cursorOut >= scrollCount
        && cursorOut - scrollCount < newScreen.size()
        && cursorCol > 0
        && newScreen[cursorOut - scrollCount][cursorCol].width == 0)
        cursorCol--; // never sit on a wide glyph's spacer
    m_scrollback = newScroll;
    m_trimmedTotal = trimmed;
    m_scrolledTotal = trimmed + scrollCount;
    if (m_alt) {
        m_savedScreen = newScreen;
        m_savedCx = cursorCol;
        m_savedCy = qBound(0, cursorOut - scrollCount, newRows - 1);
    } else {
        m_screen = newScreen;
        m_cx = cursorCol;
        m_cy = qBound(0, cursorOut - scrollCount, newRows - 1);
    }
}
VtGrid::Events VtGrid::takeEvents() {
    Events e = m_events; m_events = Events(); return e;
}
// Mark coordinates are "ever" lines: scrollback lines are
// [0, m_scrolledTotal), screen row y is m_scrolledTotal + y.
// Each stored coordinate (prompt line, command line) tracks one
// line of text through a region shift, independently:
//  - scrollback lines never move in ever coordinates;
//  - a line shifted out of the region is gone (alive=false);
//  - with top == 0 a scroll-up sends the region's top lines into
//    scrollback and grows m_scrolledTotal by n, so region lines
//    keep their ever coordinate (their screen row drops by n as
//    the base grows by n) while lines below the region keep
//    their row and so gain n in plainText()/ever coordinates.
// Alternate-screen shifts touch only the alternate screen; the
// main-screen marks (and the saved main screen) stay put.
void VtGrid::adjustMarksForScrollUp(int n, int top, int bottom) {
    if (m_alt || n <= 0 || m_marks.isEmpty()) return;
    const qint64 base = m_scrolledTotal;
    bool changed = false;
    QVector<StoredMark> kept;
    kept.reserve(m_marks.size());
    for (StoredMark m : m_marks) {
        auto map = [&](qint64 v, bool& alive) {
            alive = true;
            if (v < base) return v; // already in scrollback
            const qint64 y = v - base; // screen row
            if (top == 0) {
                if (y > bottom) { changed = true; return v + n; }
                return v; // into scrollback, or row drops as base grows
            }
            if (y < top || y > bottom) return v;
            if (y < top + n) { alive = false; return v; }
            changed = true;
            return v - n;
        };
        bool alive = true;
        m.line = map(m.line, alive);
        if (!alive) { changed = true; continue; } // prompt text gone
        if (m.commandLine >= 0) {
            bool commandAlive = true;
            const qint64 command = map(m.commandLine, commandAlive);
            if (commandAlive) m.commandLine = command;
            else { m.commandLine = -1; changed = true; }
        }
        kept.append(m);
    }
    if (changed) {
        m_marks = kept;
        m_events.marksChanged = true;
    }
}
void VtGrid::adjustMarksForScrollDown(int n, int top, int bottom) {
    if (m_alt || n <= 0 || m_marks.isEmpty()) return;
    const qint64 base = m_scrolledTotal;
    bool changed = false;
    QVector<StoredMark> kept;
    kept.reserve(m_marks.size());
    for (StoredMark m : m_marks) {
        auto map = [&](qint64 v, bool& alive) {
            alive = true;
            if (v < base) return v; // already in scrollback
            const qint64 y = v - base; // screen row
            if (y < top || y > bottom) return v;
            if (y > bottom - n) { alive = false; return v; }
            changed = true;
            return v + n;
        };
        bool alive = true;
        m.line = map(m.line, alive);
        if (!alive) { changed = true; continue; } // prompt text gone
        if (m.commandLine >= 0) {
            bool commandAlive = true;
            const qint64 command = map(m.commandLine, commandAlive);
            if (commandAlive) m.commandLine = command;
            else { m.commandLine = -1; changed = true; }
        }
        kept.append(m);
    }
    if (changed) {
        m_marks = kept;
        m_events.marksChanged = true;
    }
}
// Keep kitty placement records glued to their half-block
// cells across a scroll-region shift. A top-anchored main-
// screen scroll-up moves cells into scrollback, which the
// ever-line coordinates already track (only scrollback
// trimming clips/drops records); every other shift moves
// screen rows directly. A placement torn by a region edge
// (part inside, part outside) loses its record — its cells
// stay as text, and the snapshot guard in
// clearKittyPlacementCells means no later delete can blank
// the wrong cells.
void VtGrid::adjustKittyForScroll(int n, int top, int bottom,
                                  bool up) {
    if (m_kittyPlacements.isEmpty()) return;
    QVector<KittyPlacement> kept;
    kept.reserve(m_kittyPlacements.size());
    auto clipTop = [](KittyPlacement& p, int k) {
        p.cells.erase(p.cells.begin(),
                      p.cells.begin() + k * p.cols);
        p.rows -= k;
    };
    for (KittyPlacement p : m_kittyPlacements) {
        // Virtual: placeholder cells scroll as text; the
        // record itself never shifts or tears.
        if (p.virt || p.alt != m_alt) { kept.append(p); continue; }
        if (!m_alt && top == 0 && up) {
            if (p.everLine + p.rows <= m_trimmedTotal)
                continue; // trimmed out of scrollback
            if (p.everLine < m_trimmedTotal) {
                const int k = int(m_trimmedTotal - p.everLine);
                clipTop(p, k);
                p.everLine += k;
            } else if (p.everLine
                       > m_scrolledTotal - n + bottom) {
                // Below a top-anchored partial region: the
                // cells did not move, but scrollback grew
                // above them, so their ever line grows by n
                // (same rule as prompt marks). Without this
                // the record drifted one row per scroll and
                // a delete cleared the wrong row.
                p.everLine += n;
            }
            kept.append(p);
            continue;
        }
        qint64 row = p.alt ? p.altRow
                           : p.everLine - m_scrolledTotal;
        if (row + p.rows - 1 < top || row > bottom) {
            kept.append(p); // wholly outside the region
            continue;
        }
        if (row < top || row + p.rows - 1 > bottom)
            continue; // torn by the region edge: drop record
        row += up ? -n : n;
        if (row < top) {
            clipTop(p, int(top - row));
            row = top;
            if (p.rows <= 0) continue;
        }
        if (row + p.rows - 1 > bottom) {
            p.rows = int(bottom - row + 1);
            if (p.rows <= 0) continue;
            p.cells.resize(p.cols * p.rows);
        }
        if (p.alt) p.altRow = int(row);
        else p.everLine = row + m_scrolledTotal;
        kept.append(p);
    }
    m_kittyPlacements = kept;
    // A torn/dropped parent deletes its relative chain; a
    // shifted parent drags descendants outside the region.
    pruneKittyOrphans();
    syncKittyRelatives();
}
// Resize truncation: alternate-screen cells truncate/pad in
// place, and a rows-only resize truncates the main screen's
// bottom rows (scrollback rows never move). Clip each record
// to the rectangle that survives, rebuilding its snapshot at
// the new stride; a record wholly past the new edge drops.
// Column-change main-screen records are reflow()'s to remap.
void VtGrid::adjustKittyForResize(int newCols, int newRows,
                                  bool mainReflows) {
    if (m_kittyPlacements.isEmpty()) return;
    QVector<KittyPlacement> kept;
    kept.reserve(m_kittyPlacements.size());
    auto clip = [](KittyPlacement& p, int cols, int rows) {
        if (cols == p.cols && rows == p.rows) return;
        QVector<Cell> cells;
        cells.reserve(cols * rows);
        for (int r = 0; r < rows; ++r)
            for (int c = 0; c < cols; ++c)
                cells.append(p.cells[r * p.cols + c]);
        p.cells = cells;
        p.cols = cols;
        p.rows = rows;
    };
    for (KittyPlacement p : m_kittyPlacements) {
        if (p.virt) { kept.append(p); continue; }
        if (p.alt) {
            // The alternate screen only exists while it is
            // up; its records while main is up point at a
            // discarded screen.
            if (!m_alt) continue;
            if (p.altRow >= newRows || p.x >= newCols) continue;
            clip(p, qMin(p.cols, newCols - p.x),
                 qMin(p.rows, newRows - p.altRow));
            kept.append(p);
        } else if (mainReflows) {
            kept.append(p); // reflow() remaps or drops it
        } else {
            // Rows only: screen rows at/past newRows truncate;
            // scrollback (ever < scrolledTotal) is untouched.
            const qint64 limit = m_scrolledTotal + newRows;
            if (p.everLine >= limit) continue;
            clip(p, p.cols,
                 int(qMin<qint64>(p.rows, limit - p.everLine)));
            kept.append(p);
        }
    }
    m_kittyPlacements = kept;
    pruneKittyOrphans();
}
void VtGrid::scrollUp(int n, int top, int bottom) {
    n = qMin(n, bottom - top + 1);
    adjustMarksForScrollUp(n, top, bottom);
    if (m_lastValid && m_lastY >= top && m_lastY <= bottom) {
        m_lastY -= n;
        if (m_lastY < top) invalidateLast();
    }
    if (!m_alt && top == 0) { // main screen: lines enter scrollback
        for (int i = 0; i < n; ++i) m_scrollback.append(m_screen[top + i]);
        m_scrolledTotal += n;
        const qint64 trimmedBefore = m_trimmedTotal;
        while (m_scrollback.size() > 2000) {
            m_scrollback.removeFirst();
            m_trimmedTotal++;
        }
        // Trimming shifts every surviving mark's plainText() index
        // (and drops the trimmed ones): tell the backend to
        // re-emit them, even when no mark itself was trimmed.
        if (m_trimmedTotal > trimmedBefore && !m_marks.isEmpty())
            m_events.marksChanged = true;
    }
    for (int y = top; y <= bottom - n; ++y) m_screen[y] = m_screen[y + n];
    for (int y = bottom - n + 1; y <= bottom; ++y)
        m_screen[y] = blankLine();
    // A partial region discards its top lines: the row above no
    // longer soft-wraps into what followed it. (Top-anchored
    // main-screen scrolls keep the chain via scrollback.)
    if (top > 0) m_screen[top - 1].wrapped = false;
    adjustKittyForScroll(n, top, bottom, true);
}
void VtGrid::scrollDown(int n, int top, int bottom) {
    n = qMin(n, bottom - top + 1);
    adjustMarksForScrollDown(n, top, bottom);
    if (m_lastValid && m_lastY >= top && m_lastY <= bottom) {
        m_lastY += n;
        if (m_lastY > bottom) invalidateLast();
    }
    for (int y = bottom; y >= top + n; --y) m_screen[y] = m_screen[y - n];
    for (int y = top; y < top + n; ++y) m_screen[y] = blankLine();
    // Lines pushed out of the bottom and the blank rows inserted
    // at the top disconnect the wrapped chains at both edges.
    m_screen[bottom].wrapped = false;
    if (top > 0) m_screen[top - 1].wrapped = false;
    adjustKittyForScroll(n, top, bottom, false);
}
void VtGrid::lineFeed() {
    m_wrapPending = false;
    if (m_cy == m_scrollBottom) scrollUp(1, m_scrollTop, m_scrollBottom);
    else if (m_cy < m_rows - 1) m_cy++;
}
void VtGrid::blankPartner(int x, int y) {
    Line& line = m_screen[y];
    auto blank = [](Cell& c) {
        const int bg = c.bg; c = Cell(); c.bg = bg;
    };
    if (line[x].width == 2 && x + 1 < m_cols
        && line[x + 1].width == 0)
        blank(line[x + 1]);
    else if (line[x].width == 0 && x > 0 && line[x - 1].width == 2)
        blank(line[x - 1]);
}
void VtGrid::repairLine(Line& line) {
    for (int x = 0; x < line.size(); ++x) {
        const bool orphanLead = line[x].width == 2
            && (x + 1 >= line.size() || line[x + 1].width != 0);
        const bool orphanSpacer = line[x].width == 0
            && (x == 0 || line[x - 1].width != 2);
        if (orphanLead || orphanSpacer) {
            const int bg = line[x].bg;
            line[x] = Cell(); line[x].bg = bg;
        }
    }
}
void VtGrid::eraseRange(int y, int from, int to) {
    Line& line = m_screen[y];
    for (int x = from; x <= to; ++x) {
        Cell c; c.bg = m_pen.bg; line[x] = c;
    }
    // Erasing one half of a wide pair blanks the other half too.
    if (from > 0 && line[from - 1].width == 2) {
        Cell c; c.bg = m_pen.bg; line[from - 1] = c;
    }
    if (to + 1 < m_cols && line[to + 1].width == 0) {
        Cell c; c.bg = m_pen.bg; line[to + 1] = c;
    }
}
void VtGrid::putChar(const QString& chIn) {
    QString ch = chIn;
    const uint cp = codePointOf(ch);
    int w = charWidth(cp);
    // ZWJ sequence: the character after a ZWJ joins the same cell
    // (family/profession emoji render as one glyph, two cells).
    // A space is not part of the sequence and keeps its own cell.
    if (m_joinNext && m_lastValid && ch != QStringLiteral(" ")) {
        m_screen[m_lastY][m_lastX].ch += ch;
        m_joinNext = false;
        return;
    }
    m_joinNext = false;
    // Indic conjunct: a letter after a virama/linker joins the
    // cluster cell instead of advancing (क्ष is one cell). A
    // non-letter (space, digit, punctuation) ends the cluster
    // and takes its own cell as usual.
    if (m_linkerJoin && m_lastValid && isLetter(cp)) {
        m_screen[m_lastY][m_lastX].ch += ch;
        m_linkerJoin = false;
        return;
    }
    m_linkerJoin = false;
    // Prepend/format cluster: the character after a prepend
    // joins its cell (GB9b); a space keeps its own cell, as
    // after a ZWJ.
    if (m_prependJoin && m_lastValid
        && ch != QStringLiteral(" ")) {
        m_screen[m_lastY][m_lastX].ch += ch;
        m_prependJoin = false;
        if (cp == 0x200d) m_joinNext = true;
        return;
    }
    m_prependJoin = false;
    // Kitty placeholder diacritics join the placeholder cell.
    // Most are combining marks (width 0, handled below), but
    // a few table entries are prepend-class in this grid
    // (U+10A38, U+1D185…) and would otherwise start a cell
    // of their own and break the row/column encoding.
    if (m_lastValid && diacriticValue(cp) >= 0
        && isPlaceholder(m_screen[m_lastY][m_lastX].ch)) {
        m_screen[m_lastY][m_lastX].ch += ch;
        return;
    }
    const bool prepend = isPrepend(cp);
    if (prepend) w = 1; // starts a cell even when Cf
    if (w == 0) {
        if (m_lastValid) {
            Cell& last = m_screen[m_lastY][m_lastX];
            last.ch += ch;
            if (cp == 0x200d) m_joinNext = true;
            else if (cp == 0x2060 || cp == 0xfeff)
                m_prependJoin = true; // no break on either side
            else if (isLinker(cp)) m_linkerJoin = true;
            else if (cp == 0x200c) m_linkerJoin = false; // ZWNJ
            // VS16 asks for emoji presentation: a one-cell symbol
            // (❤ ⚠ ☀ …) widens to two when the next cell is free.
            // A keycap sequence (digit/#/*, optional VS16, then
            // U+20E3) is an emoji too and widens the same way;
            // VS16 alone does not widen the digit.
            const uint base = codePointOf(last.ch);
            const bool keycap = cp == 0x20e3
                && ((base >= '0' && base <= '9') || base == '#'
                    || base == '*');
            const bool wantsWide =
                (cp == 0xfe0f
                 && (base >= 0x2000 || base == 0x00a9
                     || base == 0x00ae))
                || keycap;
            if (wantsWide && last.width == 1
                && m_lastX + 1 < m_cols && !m_wrapPending
                && m_screen[m_lastY][m_lastX + 1].ch
                       == QStringLiteral(" ")
                && m_screen[m_lastY][m_lastX + 1].width == 1) {
                Cell spacer = last; spacer.ch.clear(); spacer.width = 0;
                m_screen[m_lastY][m_lastX + 1] = spacer;
                last.width = 2;
                m_cx = m_lastX + 2;
                if (m_cx >= m_cols) {
                    m_cx = m_cols - 1;
                    if (m_wrapMode) m_wrapPending = true;
                }
            } else if (wantsWide && last.width == 1
                       && m_lastX == m_cols - 1 && m_wrapPending
                       && m_wrapMode
                       && (m_lastY < m_rows - 1
                           || m_lastY == m_scrollBottom)) {
                // No free cell to the right: the symbol sits in
                // the last column, so wrap the whole cluster to
                // the next line (as a wide glyph would) instead
                // of leaving it one cell. An occupied next cell
                // mid-line still stays one cell — widening would
                // clobber text that is already there.
                Cell cluster = last;
                cluster.width = 2;
                Cell pad; pad.bg = last.bg; pad.wrapPad = true;
                m_screen[m_lastY][m_lastX] = pad;
                m_screen[m_lastY].wrapped = true;
                m_cy = m_lastY; m_cx = 0; m_wrapPending = false;
                lineFeed(); // scrolls when at the region bottom
                blankPartner(0, m_cy);
                blankPartner(1, m_cy);
                m_screen[m_cy][0] = cluster;
                Cell spacer = cluster;
                spacer.ch.clear(); spacer.width = 0;
                m_screen[m_cy][1] = spacer;
                m_lastX = 0; m_lastY = m_cy;
                m_cx = 2;
            }
            return;
        }
        if (cp >= 0x1f3fb && cp <= 0x1f3ff) w = 2; // lone skin tone
        else if (QChar::category(cp) == QChar::Mark_NonSpacing
                 || QChar::category(cp) == QChar::Mark_Enclosing
                 || QChar::category(cp)
                        == QChar::Mark_SpacingCombining)
            ch = QStringLiteral(" ") + ch, w = 1; // mark on a space
        else return; // lone ZWJ/VS: nothing to attach to, dropped
    }
    // Flag pair: the second regional indicator joins the first.
    if (isRegionalIndicator(cp) && m_lastValid) {
        Cell& last = m_screen[m_lastY][m_lastX];
        if (isRegionalIndicator(codePointOf(last.ch))
            && last.ch.size() == 2) { // exactly one RI so far
            last.ch += ch;
            return;
        }
    }
    if (m_wrapPending) {
        m_screen[m_cy].wrapped = true; // soft wrap, for reflow
        m_cx = 0;
        lineFeed();
    }
    if (w == 2 && m_cx == m_cols - 1) {
        // No room for both halves: blank the last cell and wrap,
        // as xterm does, instead of splitting the glyph.
        blankPartner(m_cx, m_cy);
        Cell c; c.bg = m_pen.bg; c.wrapPad = true;
        m_screen[m_cy][m_cx] = c;
        m_screen[m_cy].wrapped = true;
        m_cx = 0;
        lineFeed();
    }
    blankPartner(m_cx, m_cy);
    if (w == 2) blankPartner(m_cx + 1, m_cy);
    Cell cell = m_pen; cell.ch = ch; cell.width = w;
    m_screen[m_cy][m_cx] = cell;
    if (w == 2) {
        Cell spacer = cell; spacer.ch.clear(); spacer.width = 0;
        m_screen[m_cy][m_cx + 1] = spacer;
    }
    m_lastX = m_cx; m_lastY = m_cy; m_lastValid = true;
    m_joinNext = false; m_linkerJoin = false;
    m_prependJoin = prepend;
    m_cx += w;
    if (m_cx >= m_cols) {
        m_cx = m_cols - 1;
        if (m_wrapMode) m_wrapPending = true;
    }
}
void VtGrid::eraseInLine(int mode) {
    const int from = mode == 0 ? m_cx : 0;
    const int to = mode == 1 ? m_cx : m_cols - 1;
    eraseRange(m_cy, from, to);
    if (mode != 1) m_screen[m_cy].wrapped = false;
}
void VtGrid::eraseInDisplay(int mode) {
    if (mode == 3) { // clear scrollback; screen (and its marks) stay
        m_scrollback.clear();
        m_trimmedTotal = m_scrolledTotal;
        const int before = int(m_marks.size());
        m_marks.erase(std::remove_if(m_marks.begin(), m_marks.end(),
                                     [&](const StoredMark& s) {
                                         return s.line < m_scrolledTotal;
                                     }),
                      m_marks.end());
        if (int(m_marks.size()) != before) m_events.marksChanged = true;
    }
    if (mode == 0) {
        eraseInLine(0);
        for (int y = m_cy + 1; y < m_rows; ++y) m_screen[y] = blankLine();
    } else if (mode == 1) {
        eraseInLine(1);
        for (int y = 0; y < m_cy; ++y) m_screen[y] = blankLine();
    } else {
        for (int y = 0; y < m_rows; ++y) m_screen[y] = blankLine();
    }
    // Kitty placements whose cells were just erased lose
    // their records (ED3: the scrollback ones; ED0/1/2: the
    // ones intersecting the erased screen rows). Stored
    // images survive; scrollback placements survive ED2.
    const int lo = mode == 0 ? m_cy : 0;
    const int hi = mode == 1 ? m_cy : m_rows - 1;
    m_kittyPlacements.erase(
        std::remove_if(m_kittyPlacements.begin(),
                       m_kittyPlacements.end(),
                       [&](const KittyPlacement& p) {
                           // Virtual records own no cells;
                           // erasing placeholder text does
                           // not delete the placement.
                           if (p.virt) return false;
                           if (mode == 3) // + screen, as above
                               return kittyPlacementVisible(p)
                                   || (!p.alt && p.everLine
                                           < m_scrolledTotal);
                           if (p.alt != m_alt) return false;
                           const qint64 row = p.alt
                               ? p.altRow
                               : p.everLine - m_scrolledTotal;
                           return row <= hi
                               && row + p.rows - 1 >= lo;
                       }),
        m_kittyPlacements.end());
    pruneKittyOrphans();
}
void VtGrid::applySgr(const QVector<int>& p) {
    if (p.isEmpty()) { m_pen = Cell(); return; }
    for (int i = 0; i < p.size(); ++i) {
        const int v = p[i];
        if (v == 0) m_pen = Cell();
        else if (v == 1) m_pen.bold = true;
        else if (v == 2) m_pen.dim = true;
        else if (v == 3) m_pen.italic = true;
        else if (v == 4) m_pen.underline = true;
        else if (v == 7) m_pen.reverse = true;
        else if (v == 9) m_pen.strike = true;
        else if (v == 22) { m_pen.bold = false; m_pen.dim = false; }
        else if (v == 23) m_pen.italic = false;
        else if (v == 24) m_pen.underline = false;
        else if (v == 27) m_pen.reverse = false;
        else if (v == 29) m_pen.strike = false;
        else if (v >= 30 && v <= 37) {
            m_pen.fg = kAnsi[v - 30]; m_pen.fgIndex = v - 30;
        }
        else if (v == 39) { m_pen.fg = -1; m_pen.fgIndex = -1; }
        else if (v >= 40 && v <= 47) m_pen.bg = kAnsi[v - 40];
        else if (v == 49) m_pen.bg = -1;
        else if (v >= 90 && v <= 97) {
            m_pen.fg = kAnsi[v - 90 + 8];
            m_pen.fgIndex = v - 90 + 8;
        }
        else if (v >= 100 && v <= 107) m_pen.bg = kAnsi[v - 100 + 8];
        else if (v == 59) { // default underline colour
            m_pen.underlineColor = -1; m_pen.underlineIndex = -1;
        }
        else if ((v == 38 || v == 48 || v == 58)
                 && i + 1 < p.size()) {
            // 38 fg, 48 bg, 58 underline colour. Indexed
            // provenance is kept for fg/underline: kitty
            // placeholders encode ids there (index = id).
            int& target = v == 38 ? m_pen.fg
                        : v == 48 ? m_pen.bg
                                  : m_pen.underlineColor;
            int* index = v == 38 ? &m_pen.fgIndex
                       : v == 58 ? &m_pen.underlineIndex
                                 : nullptr;
            if (p[i + 1] == 5 && i + 2 < p.size()) {
                const int n = qBound(0, p[i + 2], 255);
                target = color256(n);
                if (index) *index = n;
                i += 2;
            } else if (p[i + 1] == 2 && i + 4 < p.size()) {
                target = (qBound(0, p[i + 2], 255) << 16)
                       | (qBound(0, p[i + 3], 255) << 8)
                       | qBound(0, p[i + 4], 255);
                if (index) *index = -1;
                i += 4;
            }
        }
    }
}
void VtGrid::setAlternate(bool on) {
    if (on == m_alt) return;
    if (on) {
        m_savedScreen = m_screen;
        m_savedCx = m_cx; m_savedCy = m_cy;
        m_screen.fill(blankLine(), m_rows);
        m_alt = true;
    } else {
        m_screen = m_savedScreen.isEmpty()
            ? QVector<Line>(m_rows, blankLine()) : m_savedScreen;
        m_savedScreen.clear();
        m_cx = m_savedCx; m_cy = m_savedCy;
        m_alt = false;
    }
    m_scrollTop = 0; m_scrollBottom = m_rows - 1;
    m_wrapPending = false;
    invalidateLast();
}
void VtGrid::csiDispatch(const QByteArray& raw, char finalByte) {
    const bool priv = raw.startsWith('?');
    QVector<int> p;
    for (const QByteArray& part :
         raw.mid(priv ? 1 : 0).split(';')) {
        // Backend batch1058: SGR colon subparams (ITU T.416,
        // e.g. 38:5:196, 38:2::r:g:b, 4:3) used to fail
        // toInt() as a whole token and land as 0 -- an SGR
        // reset that also wiped attributes set earlier in the
        // same sequence. Flatten the colour/underline forms
        // applySgr already knows; any other subparam form
        // keeps only its head value, never a reset.
        if (finalByte == 'm' && !priv && part.contains(':')) {
            const QList<QByteArray> sub = part.split(':');
            const int head = sub[0].isEmpty() ? 0 : sub[0].toInt();
            if ((head == 38 || head == 48 || head == 58)
                && sub.size() >= 3 && sub[1] == "5") {
                p.append(head); p.append(5);
                p.append(sub[2].toInt());
            } else if ((head == 38 || head == 48 || head == 58)
                       && sub.size() >= 5 && sub[1] == "2") {
                // 38:2:r:g:b, or with a colour-space id
                // (usually empty): 38:2::r:g:b / 38:2:cs:r:g:b.
                const int at = sub.size() >= 6 ? 3 : 2;
                p.append(head); p.append(2);
                p.append(sub[at].toInt());
                p.append(sub[at + 1].toInt());
                p.append(sub[at + 2].toInt());
            } else if (head == 4) {
                // 4:0 no underline, 4:1..5 styles; the pen
                // only carries underline on/off.
                p.append(sub.size() >= 2 && sub[1] == "0" ? 24 : 4);
            } else if (head != 38 && head != 48 && head != 58) {
                p.append(head);
            } // malformed colour form: drop, never reset
            continue;
        }
        p.append(part.isEmpty() ? 0 : part.toInt());
    }
    auto arg = [&](int i, int dflt) {
        return i < p.size() && p[i] > 0 ? p[i] : dflt;
    };
    m_wrapPending = false;
    if (finalByte != 'm') invalidateLast(); // SGR keeps attachment
    switch (finalByte) {
    case 'A': m_cy = qMax(0, m_cy - arg(0, 1)); break;
    case 'B': case 'e': m_cy = qMin(m_rows - 1, m_cy + arg(0, 1)); break;
    case 'C': case 'a': m_cx = qMin(m_cols - 1, m_cx + arg(0, 1)); break;
    case 'D': m_cx = qMax(0, m_cx - arg(0, 1)); break;
    case 'E': m_cy = qMin(m_rows - 1, m_cy + arg(0, 1)); m_cx = 0; break;
    case 'F': m_cy = qMax(0, m_cy - arg(0, 1)); m_cx = 0; break;
    case 'G': case '`': m_cx = qBound(0, arg(0, 1) - 1, m_cols - 1); break;
    case 'H': case 'f':
        m_cy = qBound(0, arg(0, 1) - 1, m_rows - 1);
        m_cx = qBound(0, arg(1, 1) - 1, m_cols - 1); break;
    case 'd': m_cy = qBound(0, arg(0, 1) - 1, m_rows - 1); break;
    case 'J': eraseInDisplay(p.isEmpty() ? 0 : p[0]); break;
    case 'K': eraseInLine(p.isEmpty() ? 0 : p[0]); break;
    case 'X':
        eraseRange(m_cy, m_cx,
                   qMin(m_cols, m_cx + arg(0, 1)) - 1);
        break;
    case 'P': { // delete chars, shift left
        Line& line = m_screen[m_cy];
        const int n = qMin(arg(0, 1), m_cols - m_cx);
        for (int x = m_cx; x < m_cols - n; ++x) line[x] = line[x + n];
        for (int x = m_cols - n; x < m_cols; ++x) {
            Cell c; c.bg = m_pen.bg; line[x] = c;
        }
        repairLine(line); } break; // a split wide pair blanks
    case '@': { // insert blank chars, shift right
        Line& line = m_screen[m_cy];
        const int n = qMin(arg(0, 1), m_cols - m_cx);
        for (int x = m_cols - 1; x >= m_cx + n; --x) line[x] = line[x - n];
        for (int x = m_cx; x < m_cx + n; ++x) {
            Cell c; c.bg = m_pen.bg; line[x] = c;
        }
        repairLine(line); } break;
    case 'L': if (m_cy >= m_scrollTop && m_cy <= m_scrollBottom) {
                  scrollDown(arg(0, 1), m_cy, m_scrollBottom);
              } break;
    case 'M': if (m_cy >= m_scrollTop && m_cy <= m_scrollBottom) {
                  scrollUp(arg(0, 1), m_cy, m_scrollBottom);
              } break;
    case 'S': scrollUp(arg(0, 1), m_scrollTop, m_scrollBottom); break;
    case 'T': scrollDown(arg(0, 1), m_scrollTop, m_scrollBottom); break;
    case 'm': applySgr(p); break;
    case 'c': // DA1/DA2: VT220 + colour + sixel (4, half-block render)
        if (!raw.startsWith('='))
            m_events.responses.append(
                raw.startsWith('>')
                    ? QByteArray("\x1b[>0;0;0c")
                    : QByteArray("\x1b[?62;4;22c"));
        break;
    case 'n': // DSR: cursor position report
        if (!priv && arg(0, 0) == 6)
            m_events.responses.append(
                QByteArray("\x1b[") + QByteArray::number(m_cy + 1)
                + ';' + QByteArray::number(m_cx + 1) + 'R');
        break;
    case 't': // window reports graphics apps size images with
        if (priv) break;
        if (arg(0, 0) == 18)
            m_events.responses.append(
                QByteArray("\x1b[8;") + QByteArray::number(m_rows)
                + ';' + QByteArray::number(m_cols) + 't');
        else if (arg(0, 0) == 14)
            m_events.responses.append(
                QByteArray("\x1b[4;")
                + QByteArray::number(m_rows * m_cellPxH) + ';'
                + QByteArray::number(m_cols * m_cellPxW) + 't');
        else if (arg(0, 0) == 16)
            m_events.responses.append(
                QByteArray("\x1b[6;")
                + QByteArray::number(m_cellPxH) + ';'
                + QByteArray::number(m_cellPxW) + 't');
        break;
    case 'r':
        m_scrollTop = qBound(0, arg(0, 1) - 1, m_rows - 1);
        m_scrollBottom = qBound(m_scrollTop, arg(1, m_rows) - 1, m_rows - 1);
        m_cx = m_cy = 0; break;
    case 's': saveCursor(); break;
    case 'u': restoreCursor(); break;
    case 'h': case 'l': {
        const bool on = finalByte == 'h';
        for (int v : p) {
            if (!priv) continue;
            if (v == 25) m_cursorVisible = on;
            else if (v == 7) m_wrapMode = on;
            else if (v == 1049 || v == 47 || v == 1047) setAlternate(on);
            else if (v == 1000 || v == 1002 || v == 1003) {
                // Highest tracking mode wins; turning one off only
                // drops to off when it was the active mode (apps
                // commonly reset 1002+1006 together on exit).
                const int next = on ? qMax(m_mouseMode, v)
                                    : (m_mouseMode == v ? 0 : m_mouseMode);
                if (next != m_mouseMode) {
                    m_mouseMode = next; m_events.modesChanged = true;
                }
            } else if (v == 1006 || v == 1015) {
                // One encoding at a time: enabling SGR (1006) or
                // urxvt (1015) replaces the other; resetting the
                // active encoding falls back to X10, resetting an
                // inactive one changes nothing (xterm grammar).
                const MouseEncoding want =
                    v == 1006 ? MouseEncoding::Sgr : MouseEncoding::Urxvt;
                const MouseEncoding next =
                    on ? want
                       : (m_mouseEncoding == want
                              ? MouseEncoding::X10 : m_mouseEncoding);
                if (m_mouseEncoding != next) {
                    m_mouseEncoding = next;
                    m_events.modesChanged = true;
                }
            } else if (v == 2004) {
                if (m_bracketedPaste != on) {
                    m_bracketedPaste = on; m_events.modesChanged = true;
                }
            } else if (v == 1004) {
                if (m_focusReporting != on) {
                    m_focusReporting = on; m_events.modesChanged = true;
                }
            }
        } } break;
    default: break; // modes/reports we do not implement: consumed
    }
}
QByteArray VtGrid::encodeMouse(int button, bool pressed, bool motion,
                               int col, int row, int modifiers) const {
    if (m_mouseMode == 0) return QByteArray();
    const bool wheel = button >= 64;
    if (motion && !wheel) {
        if (m_mouseMode == 1000) return QByteArray();
        // 1002 reports motion only while a button is held; the
        // caller passes pressed=true for drag, false for hover.
        if (m_mouseMode == 1002 && !pressed) return QByteArray();
    }
    col = qBound(1, col, m_cols);
    row = qBound(1, row, m_rows);
    int b = button + (modifiers & 0x1c) + (motion ? 32 : 0);
    if (m_mouseEncoding == MouseEncoding::Sgr) {
        return QByteArray("\x1b[<") + QByteArray::number(b) + ';'
            + QByteArray::number(col) + ';' + QByteArray::number(row)
            + (pressed || wheel || motion ? 'M' : 'm');
    }
    // X10 and urxvt share the button arithmetic: release is
    // button 3 (which button let go is not reported), modifiers
    // still ride along.
    if (!pressed && !wheel && !motion) b = 3 + (modifiers & 0x1c);
    if (m_mouseEncoding == MouseEncoding::Urxvt) {
        // urxvt (1015): CSI Cb ; Cx ; Cy M in decimal, Cb offset
        // by 32 like X10 but with no 223 coordinate ceiling —
        // the whole point of the mode on wide panes.
        return QByteArray("\x1b[") + QByteArray::number(32 + b) + ';'
            + QByteArray::number(col) + ';' + QByteArray::number(row)
            + 'M';
    }
    // X10/normal encoding: single bytes offset by 32, coordinates
    // saturate at 223 (255 - 32).
    QByteArray out("\x1b[M");
    out.append(char(32 + qMin(b, 223)));
    out.append(char(32 + qMin(col, 223)));
    out.append(char(32 + qMin(row, 223)));
    return out;
}
QByteArray VtGrid::encodePaste(const QString& text) const {
    QString clean = text;
    // Bracket markers first, as whole sequences, so pasted text
    // cannot break out of (or fake) the bracketed-paste frame.
    clean.remove(QStringLiteral("\x1b[201~"));
    clean.remove(QStringLiteral("\x1b[200~"));
    // Clipboard text is untrusted input to the PTY: strip every
    // C0/C1 control and DEL (ESC included, so no escape sequence
    // in the clipboard can reach the shell/app), keeping only
    // tab and newline. CR and CRLF normalise to LF — a CR-only
    // paste is multi-line and the QML warning treats it so.
    QString out;
    out.reserve(clean.size());
    for (int i = 0; i < clean.size(); ++i) {
        const QChar c = clean.at(i);
        if (c == QLatin1Char('\r')) {
            out.append(QLatin1Char('\n'));
            if (i + 1 < clean.size()
                && clean.at(i + 1) == QLatin1Char('\n'))
                ++i; // CRLF is one line break, not two
            continue;
        }
        if (c == QLatin1Char('\t') || c == QLatin1Char('\n')) {
            out.append(c);
            continue;
        }
        const ushort u = c.unicode();
        if (u < 0x20 || u == 0x7f || (u >= 0x80 && u <= 0x9f))
            continue;
        out.append(c);
    }
    if (!m_bracketedPaste) return out.toUtf8();
    return QByteArray("\x1b[200~") + out.toUtf8()
        + QByteArray("\x1b[201~");
}
void VtGrid::oscDispatch(const QString& osc) {
    const int semi = osc.indexOf(QLatin1Char(';'));
    if (semi <= 0) return;
    const QString code = osc.left(semi), payload = osc.mid(semi + 1);
    if ((code == QStringLiteral("0") || code == QStringLiteral("2"))
        && !payload.trimmed().isEmpty())
        m_events.titles.append(payload.trimmed());
    else if (code == QStringLiteral("7")) {
        // Security batch646: OSC 7 is printed by whatever runs in
        // the pane -- an ssh session or a hostile file cat'ed to
        // the terminal can emit it too. The reported cwd steers
        // where the next tab/split spawns its local shell, so
        // only a local report counts: file scheme, absolute path,
        // and an empty/localhost/this-host authority. A foreign
        // host's path must never become the local cwd (the shell
        // integration reports file://$HOSTNAME$PWD).
        const QUrl url(payload);
        const QString host = url.host();
        bool local = host.isEmpty()
            || host.compare(QStringLiteral("localhost"),
                            Qt::CaseInsensitive) == 0;
        if (!local) {
            char name[256] = {};
            if (::gethostname(name, sizeof(name) - 1) == 0
                && name[0]) {
                const QString self = QString::fromLocal8Bit(name);
                // Exact name, or its short form when this host
                // is FQDN-named -- never host==<self>.evil.example,
                // whose first label a remote peer can copy from a
                // prompt.
                local = host.compare(self, Qt::CaseInsensitive) == 0
                    || host.compare(
                           self.section(QLatin1Char('.'), 0, 0),
                           Qt::CaseInsensitive) == 0;
            }
        }
        const QString path = url.toLocalFile();
        if (url.scheme() == QStringLiteral("file") && local
            && path.startsWith(QLatin1Char('/')))
            m_events.cwds.append(path);
    }
    else if (code == QStringLiteral("133"))
        shellMark(payload);
}
// OSC 133 shell integration (FinalTerm/iTerm2/kitty/VTE dialect):
// A = prompt starts here, B = prompt ends / input starts,
// C = command output starts, D[;exit] = command finished.
// Extra ;-fields (kitty aid=, cl=, …) are ignored.
void VtGrid::shellMark(const QString& payload) {
    if (m_alt) return; // full-screen apps own the screen, not prompts
    const QStringList fields = payload.split(QLatin1Char(';'));
    if (fields.isEmpty() || fields[0].isEmpty()) return;
    const QChar kind = fields[0][0];
    const qint64 here = cursorEverLine();
    if (kind == QLatin1Char('A')) {
        // A redrawn prompt re-emits A on the same line: replace the
        // unfinished mark there instead of stacking duplicates.
        if (!m_marks.isEmpty() && !m_marks.last().finished
            && m_marks.last().line == here)
            m_marks.removeLast();
        StoredMark m; m.line = here;
        m_marks.append(m);
        while (m_marks.size() > 500) m_marks.removeFirst();
        m_events.marksChanged = true;
    } else if (kind == QLatin1Char('C')) {
        if (m_marks.isEmpty() || m_marks.last().finished) {
            StoredMark m; m.line = here; // C without A (partial setup)
            m_marks.append(m);
            while (m_marks.size() > 500) m_marks.removeFirst();
        }
        m_marks.last().commandLine = here;
        m_events.marksChanged = true;
    } else if (kind == QLatin1Char('D')) {
        if (m_marks.isEmpty()) return;
        StoredMark& m = m_marks.last();
        bool ok = false;
        const int code = fields.size() > 1 ? fields[1].toInt(&ok) : -1;
        m.exitCode = ok ? code : -1; // D may omit the status
        m.finished = true;
        m_events.marksChanged = true;
    }
    // B (input start) needs no record: the prompt line is the mark.
}
// ---- Graphics raster decode (sixel / kitty) --------------------
// The rich-text renderer has no image items, so a decoded
// raster is sampled into half-block cells: one pixel per cell
// horizontally, two vertically (▀ fg=top bg=bottom, ▄ for a
// bottom-only pixel). That is a real rendering at cell
// resolution, not a placeholder; fine detail is lost, layout
// and colour are not.
namespace {
struct Raster {
    int w = 0, h = 0;
    QVector<int> px; // -1 transparent, else 0xRRGGBB
    bool valid() const {
        return w > 0 && h > 0 && px.size() == w * h;
    }
};
int sixelDefaultColour(int n) {
    static const int k16[16] = {
        0x000000, 0x3333cc, 0xcc3333, 0x33cc33,
        0xcc33cc, 0x33cccc, 0xcccc33, 0x777777,
        0x424242, 0x5454ff, 0xff5454, 0x54ff54,
        0xff54ff, 0x54ffff, 0xffff54, 0xffffff};
    if (n < 16) return k16[n];
    if (n < 232) { // 6x6x6 cube
        const int v = n - 16;
        auto step = [](int i) { return i == 0 ? 0 : 55 + i * 40; };
        return (step(v / 36) << 16) | (step(v / 6 % 6) << 8)
               | step(v % 6);
    }
    const int grey = 8 + (n - 232) * 10;
    return (grey << 16) | (grey << 8) | grey;
}
int hlsColour(int hDeg, int lPct, int sPct) {
    const double h = ((hDeg % 360) + 360) % 360 / 60.0;
    const double l = qBound(0, lPct, 100) / 100.0;
    const double sat = qBound(0, sPct, 100) / 100.0;
    const double c = (1 - qAbs(2 * l - 1)) * sat;
    const double x = c * (1 - qAbs(std::fmod(h, 2.0) - 1));
    double r = 0, g = 0, b = 0;
    if (h < 1) { r = c; g = x; }
    else if (h < 2) { r = x; g = c; }
    else if (h < 3) { g = c; b = x; }
    else if (h < 4) { g = x; b = c; }
    else if (h < 5) { r = x; b = c; }
    else { r = c; b = x; }
    const double m = l - c / 2;
    auto ch = [m](double v) {
        return qBound(0, int(std::lround((v + m) * 255)), 255);
    };
    return (ch(r) << 16) | (ch(g) << 8) | ch(b);
}
// Decode sixel data (after the DCS ... q). transparentBg is
// DCS parameter 2 == 1. Returns an invalid raster on overflow
// caps; the caller then keeps the labelled placeholder.
Raster decodeSixel(const QByteArray& data, bool transparentBg) {
    Raster out;
    QHash<int, int> palette;
    auto colour = [&](int n) {
        const auto it = palette.constFind(n);
        return it != palette.constEnd()
            ? it.value() : sixelDefaultColour(n & 0xFF);
    };
    int current = 0;
    int x = 0, y = 0; // y = top of the current 6px band
    auto ensure = [&](int px, int py) {
        if (px < out.w && py < out.h) return true;
        const int nw = qMax(out.w, px + 1);
        const int nh = qMax(out.h, py + 1);
        if (nw > 8192 || nh > 8192
                || qint64(nw) * nh > 16 * 1024 * 1024)
            return false;
        QVector<int> next(nw * nh, -1);
        for (int row = 0; row < out.h; ++row)
            for (int col = 0; col < out.w; ++col)
                next[row * nw + col] = out.px[row * out.w + col];
        out.w = nw; out.h = nh; out.px = next;
        return true;
    };
    auto params = [&](int& i) {
        QList<int> vals;
        int v = 0; bool any = false;
        while (i + 1 < data.size()
               && ((data[i + 1] >= '0' && data[i + 1] <= '9')
                   || data[i + 1] == ';')) {
            ++i;
            if (data[i] == ';') {
                vals << (any ? v : 0); v = 0; any = false;
            } else {
                v = v * 10 + (data[i] - '0'); any = true;
                if (v > 100000) v = 100000;
            }
        }
        vals << (any ? v : 0);
        return vals;
    };
    int repeat = 1;
    for (int i = 0; i < data.size(); ++i) {
        const char c = data[i];
        if (c == '"') { params(i); continue; } // raster attrs
        if (c == '#') {
            const QList<int> vals = params(i);
            if (vals.size() >= 5 && vals[1] == 2) {
                auto pct = [](int v) {
                    return qBound(0, v, 100) * 255 / 100;
                };
                palette[vals[0]] = (pct(vals[2]) << 16)
                    | (pct(vals[3]) << 8) | pct(vals[4]);
            } else if (vals.size() >= 5 && vals[1] == 1) {
                palette[vals[0]] =
                    hlsColour(vals[2], vals[3], vals[4]);
            }
            current = vals.isEmpty() ? 0 : vals[0];
            continue;
        }
        if (c == '!') {
            const QList<int> vals = params(i);
            repeat = vals.isEmpty() ? 1
                                    : qBound(1, vals[0], 8192);
            continue;
        }
        if (c == '$') { x = 0; continue; }
        if (c == '-') { x = 0; y += 6; continue; }
        if (c < '?' || c > '~') continue;
        const int bits = c - '?';
        for (int r = 0; r < repeat; ++r, ++x) {
            if (!bits) continue;
            if (!ensure(x, y + 5)) return Raster();
            for (int bit = 0; bit < 6; ++bit)
                if (bits & (1 << bit))
                    out.px[(y + bit) * out.w + x] =
                        colour(current);
        }
        repeat = 1;
    }
    if (!out.valid()) return out;
    if (!transparentBg) {
        const int bg = colour(0);
        for (int& px : out.px) if (px < 0) px = bg;
    }
    return out;
}
// zlib-inflate a kitty o=z payload, capped at maxOut bytes.
// Empty return = not valid zlib data or over the cap (a real
// payload is never empty). zlib is a qt6-base dependency on
// Arch and already linked by QtGui; the package declares it.
QByteArray inflateZlib(const QByteArray& data, qint64 maxOut) {
    QByteArray out;
    z_stream zs{};
    zs.next_in = reinterpret_cast<Bytef*>(
        const_cast<char*>(data.constData()));
    zs.avail_in = uInt(data.size());
    if (inflateInit(&zs) != Z_OK) return {};
    char buf[65536];
    int rc = Z_OK;
    while (rc == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(buf);
        zs.avail_out = sizeof(buf);
        rc = inflate(&zs, Z_NO_FLUSH);
        const qint64 got = qint64(sizeof(buf)) - zs.avail_out;
        if (out.size() + got > maxOut) {
            inflateEnd(&zs);
            return {};
        }
        out.append(buf, int(got));
    }
    inflateEnd(&zs);
    return rc == Z_STREAM_END ? out : QByteArray();
}
// Decode a kitty f=100 PNG payload with QImage (QtGui is
// already linked by the app; its PNG handler is built in, no
// imageformat plugin needed). Same caps and alpha rule as
// raw RGBA: alpha < 128 is transparent.
Raster decodePng(const QByteArray& data) {
    // Cheap structural check first: a payload without the
    // PNG signature or IEND trailer is truncated/garbage,
    // and libpng would only log noise about it.
    static const char kSig[8] = {'\x89', 'P', 'N', 'G',
                                 '\r', '\n', '\x1a', '\n'};
    if (data.size() < 24
            || std::memcmp(data.constData(), kSig, 8) != 0
            || !data.contains("IEND"))
        return {};
    // IHDR width/height (big-endian at offset 16): reject
    // oversized images before QImage allocates for them.
    auto be32 = [&](int off) {
        const auto* b = reinterpret_cast<const unsigned char*>(
            data.constData() + off);
        return (qint64(b[0]) << 24) | (b[1] << 16)
            | (b[2] << 8) | b[3];
    };
    const qint64 iw = be32(16), ih = be32(20);
    if (iw <= 0 || ih <= 0 || iw > 8192 || ih > 8192
            || iw * ih > 16 * 1024 * 1024)
        return {};
    const QImage img = QImage::fromData(data, "PNG");
    if (img.isNull() || img.width() > 8192 || img.height() > 8192
            || qint64(img.width()) * img.height()
                   > 16 * 1024 * 1024)
        return {};
    const QImage argb =
        img.convertToFormat(QImage::Format_ARGB32);
    Raster out;
    out.w = argb.width(); out.h = argb.height();
    out.px.resize(out.w * out.h);
    for (int y = 0; y < out.h; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(
            argb.constScanLine(y));
        for (int x = 0; x < out.w; ++x) {
            const QRgb px = row[x];
            out.px[y * out.w + x] = qAlpha(px) < 128
                ? -1
                : (qRed(px) << 16) | (qGreen(px) << 8)
                      | qBlue(px);
        }
    }
    return out;
}
} // namespace
// Graphics placement: reserves its real cell area (never
// spewing payload text or collapsing the layout the
// application budgeted for). A decoded raster fills the area
// with half-block cells sampled nearest-neighbour; without
// one (undecodable kitty payload, oversized sixel) the area
// carries the label as an honest placeholder. Returns the
// rectangle written so kitty placements can be recorded.
VtGrid::GraphicsRect VtGrid::placeGraphics(
        int cols, int rows, const QString& label,
        const QVector<int>& raster, int rasterW, int rasterH,
        bool moveCursor) {
    const bool haveRaster = rasterW > 0 && rasterH > 0
        && raster.size() == rasterW * rasterH;
    cols = qBound(1, cols, m_cols);
    rows = qBound(1, rows, m_rows);
    if (m_cx + cols > m_cols && m_cx > 0) {
        m_screen[m_cy].wrapped = false;
        m_cx = 0;
        lineFeed();
    }
    const int startX = m_cx;
    // Scroll so the whole area fits, then write it. A scroll
    // region smaller than the image cannot make room: reserve
    // what fits above the cursor instead of writing off-grid.
    for (int i = 1; i < rows; ++i) lineFeed();
    const int top = qMax(0, m_cy - rows + 1);
    rows = m_cy - top + 1;
    for (int r = 0; r < rows; ++r) {
        Line& line = m_screen[top + r];
        line.wrapped = false;
        for (int x = startX; x < startX + cols && x < m_cols; ++x) {
            blankPartner(x, top + r);
            Cell c;
            if (haveRaster) {
                const int cx = x - startX;
                auto sample = [&](int half) {
                    const int sx = qBound(0,
                        (2 * cx + 1) * rasterW / (2 * cols),
                        rasterW - 1);
                    const int sy = qBound(0,
                        (2 * (2 * r + half) + 1) * rasterH
                            / (4 * rows),
                        rasterH - 1);
                    return raster[sy * rasterW + sx];
                };
                const int topPx = sample(0);
                const int botPx = sample(1);
                if (topPx >= 0 && botPx >= 0) {
                    c.ch = QStringLiteral("\u2580");
                    c.fg = topPx; c.bg = botPx;
                } else if (topPx >= 0) {
                    c.ch = QStringLiteral("\u2580");
                    c.fg = topPx;
                } else if (botPx >= 0) {
                    c.ch = QStringLiteral("\u2584");
                    c.fg = botPx;
                }
            } else {
                c.dim = true;
                if (r == 0 && x - startX < label.size())
                    c.ch = label.mid(x - startX, 1);
            }
            line[x] = c;
        }
    }
    // The label (with pixel size) is usually wider than a small
    // image: extend it over blank cells to the right rather
    // than truncating the dimensions away. Occupied cells stop
    // the extension — never clobber real text for a label.
    int writtenCols = qMin(cols, m_cols - startX);
    if (!haveRaster && label.size() > cols) {
        Line& line = m_screen[top];
        for (int x = startX + cols;
             x < m_cols && x - startX < label.size(); ++x) {
            if (line[x].ch != QStringLiteral(" ")
                || line[x].width != 1)
                break;
            Cell c;
            c.dim = true;
            c.ch = label.mid(x - startX, 1);
            line[x] = c;
            writtenCols = x - startX + 1;
        }
    }
    invalidateLast();
    m_wrapPending = false;
    // Snapshot + ever-line before the cursor move: moving
    // below an image whose bottom is the scroll region's
    // last row scrolls the image up one, and a record taken
    // afterwards would point one row too low.
    GraphicsRect rect;
    rect.x = startX;
    rect.y = top;
    rect.cols = writtenCols;
    rect.rows = rows;
    rect.everLine = m_scrolledTotal + top;
    rect.valid = true;
    rect.cells.reserve(writtenCols * rows);
    for (int r = 0; r < rows; ++r)
        for (int x = 0; x < writtenCols; ++x)
            rect.cells.append(m_screen[top + r][startX + x]);
    if (moveCursor) {
        m_cx = 0;
        const bool willScroll = m_cy == m_scrollBottom;
        const int regionTop = m_scrollTop;
        lineFeed(); // cursor below the image, left margin
        if (willScroll && rect.y >= regionTop) rect.y--;
    } else { // kitty C=1: cursor stays at the origin
        m_cx = startX;
        m_cy = top;
    }
    return rect;
}

int VtGrid::kittyPlacementScreenRow(
        const KittyPlacement& p) const {
    if (p.virt || p.alt != m_alt) return -1;
    if (p.alt) return p.altRow;
    return int(p.everLine - m_scrolledTotal);
}
bool VtGrid::kittyPlacementVisible(
        const KittyPlacement& p) const {
    const int row = kittyPlacementScreenRow(p);
    return p.alt == m_alt && row < m_rows && row + p.rows > 0;
}
// Blank exactly the cells still showing this placement: a
// cell whose character/colours no longer match the snapshot
// was overwritten since, and a delete must not erase the
// text that replaced the image.
void VtGrid::clearKittyPlacementCells(
        const KittyPlacement& p) {
    if (p.virt) return; // placeholder text is not ours to blank
    for (int r = 0; r < p.rows; ++r) {
        Line* line = nullptr;
        if (p.alt) {
            QVector<Line>& grid = m_alt ? m_screen
                                        : m_savedScreen;
            const int row = p.altRow + r;
            if (row >= 0 && row < grid.size()) line = &grid[row];
        } else {
            const qint64 ever = p.everLine + r;
            if (ever < m_trimmedTotal) continue;
            const qint64 idx = ever - m_trimmedTotal;
            if (idx < m_scrollback.size()) {
                line = &m_scrollback[int(idx)];
            } else {
                QVector<Line>& grid = m_alt ? m_savedScreen
                                            : m_screen;
                const qint64 row = idx - m_scrollback.size();
                if (row >= 0 && row < grid.size())
                    line = &grid[int(row)];
            }
        }
        if (!line) continue;
        for (int x = 0; x < p.cols; ++x) {
            const int cx = p.x + x;
            if (cx < 0 || cx >= line->size()) continue;
            if (r * p.cols + x >= p.cells.size()) continue;
            const Cell& snap = p.cells[r * p.cols + x];
            Cell& cell = (*line)[cx];
            if (cell.ch == snap.ch && cell.fg == snap.fg
                    && cell.bg == snap.bg
                    && cell.width == snap.width)
                cell = Cell();
        }
    }
}
int VtGrid::kittyParentIndex(const KittyPlacement& p) const {
    if (p.parentImageId <= 0) return -1;
    int found = -1;
    for (int i = 0; i < m_kittyPlacements.size(); ++i) {
        const KittyPlacement& q = m_kittyPlacements[i];
        if (!q.virt && q.imageId == p.parentImageId
                && q.placementId == p.parentPlacementId
                && q.alt == p.alt)
            found = i; // newest matching placement wins
    }
    return found;
}
void VtGrid::pruneKittyOrphans(QVector<int>* removedImages) {
    QVector<int> orphanImages;
    bool changed = true;
    while (changed) {
        changed = false;
        QVector<KittyPlacement> kept;
        for (int i = 0; i < m_kittyPlacements.size(); ++i) {
            const KittyPlacement& p = m_kittyPlacements[i];
            bool orphan = false;
            if (p.parentImageId > 0) {
                orphan = true;
                for (int j = 0; j < m_kittyPlacements.size(); ++j) {
                    if (j == i) continue;
                    const KittyPlacement& q = m_kittyPlacements[j];
                    if (q.imageId == p.parentImageId
                            && q.placementId == p.parentPlacementId
                            && q.alt == p.alt) {
                        orphan = false;
                        break;
                    }
                }
            }
            if (orphan) {
                clearKittyPlacementCells(p);
                if (!orphanImages.contains(p.imageId))
                    orphanImages.append(p.imageId);
                if (removedImages
                        && !removedImages->contains(p.imageId))
                    removedImages->append(p.imageId);
                changed = true;
            } else {
                kept.append(p);
            }
        }
        m_kittyPlacements = kept;
    }
    // Spec: a relative placement deleted with its parent
    // takes its image with it when nothing else shows it.
    if (!orphanImages.isEmpty()) {
        QVector<KittyImage> images;
        for (const KittyImage& img : m_kittyImages) {
            bool stillPlaced = false;
            for (const KittyPlacement& p : m_kittyPlacements)
                if (p.imageId == img.id) stillPlaced = true;
            if (!(orphanImages.contains(img.id) && !stillPlaced))
                images.append(img);
        }
        m_kittyImages = images;
    }
}
void VtGrid::syncKittyRelatives() {
    // Depth order: parents settle before their children.
    for (int pass = 0; pass < 40; ++pass) {
        bool moved = false;
        for (int i = 0; i < m_kittyPlacements.size(); ++i) {
            KittyPlacement& p = m_kittyPlacements[i];
            if (p.parentImageId <= 0) continue;
            const int pi = kittyParentIndex(p);
            if (pi < 0 || pi == i) continue;
            const KittyPlacement& parent = m_kittyPlacements[pi];
            const int wantX = parent.x + p.relH;
            const qint64 wantLine = (p.alt ? parent.altRow
                                           : parent.everLine)
                + p.relV;
            const qint64 haveLine = p.alt ? p.altRow : p.everLine;
            if (wantX == p.x && wantLine == haveLine) continue;
            clearKittyPlacementCells(p);
            p.x = wantX;
            if (p.alt) p.altRow = int(wantLine);
            else p.everLine = wantLine;
            writeKittySnapshot(p);
            moved = true;
        }
        if (!moved) break;
    }
}
VtGrid::Line* VtGrid::kittyLineFor(bool alt, qint64 line) {
    if (alt) {
        QVector<Line>& grid = m_alt ? m_screen : m_savedScreen;
        return line >= 0 && line < grid.size() ? &grid[int(line)]
                                               : nullptr;
    }
    if (line < m_trimmedTotal) return nullptr;
    const qint64 idx = line - m_trimmedTotal;
    if (idx < m_scrollback.size()) return &m_scrollback[int(idx)];
    QVector<Line>& grid = m_alt ? m_savedScreen : m_screen;
    const qint64 row = idx - m_scrollback.size();
    return row >= 0 && row < grid.size() ? &grid[int(row)] : nullptr;
}
void VtGrid::writeKittySnapshot(const KittyPlacement& p) {
    for (int r = 0; r < p.rows; ++r) {
        Line* line = kittyLineFor(p.alt,
            (p.alt ? p.altRow : p.everLine) + r);
        if (!line) continue;
        line->wrapped = false;
        for (int c = 0; c < p.cols; ++c) {
            const int cx = p.x + c;
            if (cx < 0 || cx >= line->size()) continue;
            if (r * p.cols + c >= p.cells.size()) continue;
            // Blank the other half of a wide pair we overwrite.
            if ((*line)[cx].width == 0 && cx > 0)
                (*line)[cx - 1] = Cell();
            if ((*line)[cx].width == 2 && cx + 1 < line->size())
                (*line)[cx + 1] = Cell();
            (*line)[cx] = p.cells[r * p.cols + c];
        }
    }
}
VtGrid::GraphicsRect VtGrid::placeGraphicsAt(
        int x, qint64 line, bool alt, int cols, int rows,
        const QString& label, const QVector<int>& raster,
        int rasterW, int rasterH) {
    const bool haveRaster = rasterW > 0 && rasterH > 0
        && raster.size() == rasterW * rasterH;
    cols = qBound(1, cols, m_cols * 2);
    rows = qBound(1, rows, m_rows * 2);
    KittyPlacement p;
    p.x = x; p.cols = cols; p.rows = rows; p.alt = alt;
    p.altRow = int(line); p.everLine = line;
    p.cells.resize(cols * rows);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            Cell cell;
            if (haveRaster) {
                auto sample = [&](int half) {
                    const int sx = qBound(0,
                        (2 * c + 1) * rasterW / (2 * cols),
                        rasterW - 1);
                    const int sy = qBound(0,
                        (2 * (2 * r + half) + 1) * rasterH
                            / (4 * rows),
                        rasterH - 1);
                    return raster[sy * rasterW + sx];
                };
                const int topPx = sample(0), botPx = sample(1);
                if (topPx >= 0 && botPx >= 0) {
                    cell.ch = QStringLiteral("\u2580");
                    cell.fg = topPx; cell.bg = botPx;
                } else if (topPx >= 0) {
                    cell.ch = QStringLiteral("\u2580");
                    cell.fg = topPx;
                } else if (botPx >= 0) {
                    cell.ch = QStringLiteral("\u2584");
                    cell.fg = botPx;
                }
            } else {
                cell.dim = true;
                if (r == 0 && c < label.size())
                    cell.ch = label.mid(c, 1);
            }
            p.cells[r * cols + c] = cell;
        }
    writeKittySnapshot(p);
    invalidateLast();
    m_wrapPending = false;
    GraphicsRect rect;
    rect.x = x; rect.cols = cols; rect.rows = rows;
    rect.y = alt ? int(line) : int(line - m_scrolledTotal);
    rect.everLine = line;
    rect.cells = p.cells;
    rect.valid = true;
    return rect;
}
void VtGrid::stringDispatch() {
    const QByteArray payload = m_str;
    m_str.clear();
    if (m_strKind == '_') { // APC: kitty graphics protocol
        if (!payload.startsWith('G')) return;
        const int semi = payload.indexOf(';');
        const QByteArray control = semi < 0 ? payload.mid(1)
                                            : payload.mid(1, semi - 1);
        QHash<QByteArray, QByteArray> kv;
        for (const QByteArray& part : control.split(',')) {
            const int eq = part.indexOf('=');
            if (eq > 0) kv[part.left(eq)] = part.mid(eq + 1);
        }
        const QByteArray data = semi < 0 ? QByteArray()
                                         : payload.mid(semi + 1);
        if (kv.value("m") == "1") {
            // Chunked transfer: keep the first chunk's control
            // (dimensions/id live there) and accumulate the
            // base64 payload for the final chunk.
            if (m_kittyControl.isEmpty()) m_kittyControl = control;
            if (m_kittyData.size() < 8 * 1024 * 1024)
                m_kittyData += data;
            return;
        }
        if (!m_kittyControl.isEmpty()) {
            // Final chunk: first-chunk keys fill the gaps, so
            // the id/dimensions are seen even when the final
            // chunk carries only m=0.
            for (const QByteArray& part
                 : m_kittyControl.split(',')) {
                const int eq = part.indexOf('=');
                if (eq > 0 && !kv.contains(part.left(eq)))
                    kv[part.left(eq)] = part.mid(eq + 1);
            }
            m_kittyControl.clear();
        }
        const QByteArray action = kv.value("a", "T");
        int id = kv.value("i").toInt();
        const int number = kv.value("I").toInt(); // image number
        const int placementId = kv.value("p").toInt();
        const int quiet = kv.value("q").toInt();
        const int fmt = kv.value("f", "32").toInt();
        const bool compressed = kv.value("o") == "z";
        auto reply = [&](const QByteArray& msg) {
            if ((id > 0 || number > 0) && quiet < 2) {
                QByteArray head = "\x1b_G";
                if (id > 0)
                    head += "i=" + QByteArray::number(id);
                if (number > 0)
                    head += (id > 0 ? ",I=" : "I=")
                        + QByteArray::number(number);
                m_events.responses.append(head + ';' + msg
                                          + "\x1b\\");
            }
        };
        auto replyOk = [&]() { // q=1 suppresses OK, q=2 all
            if (quiet < 1) reply("OK");
        };
        const bool formatOk = (fmt == 24 || fmt == 32
                               || fmt == 100)
            && (!kv.contains("o") || compressed);
        if (kv.contains("t") && kv.value("t") != "d"
                && action != "d") {
            // File/temp/shared-memory media: the payload is a
            // path or handle, not image data — never read it.
            reply("ENOTSUPPORTED:only direct kitty graphics "
                  "transmission here");
            return;
        }
        if (action == "q") { // query: say what really renders
            if (formatOk) replyOk();
            else reply("ENOTSUPPORTED:kitty graphics here are "
                       "raw RGB/RGBA or PNG, optionally "
                       "zlib-compressed");
            return;
        }
        if (action == "d") {
            // Delete placements. Lowercase removes placements
            // only (image data stays for a=p); uppercase also
            // frees image data no placement still shows.
            const QByteArray spec = kv.value("d", "a");
            const char mode = spec.isEmpty() ? 'a' : spec[0];
            const bool freeData = mode >= 'A' && mode <= 'Z';
            const char lower = freeData ? char(mode - 'A' + 'a')
                                        : mode;
            const int dx = kv.value("x").toInt();
            const int dy = kv.value("y").toInt();
            const int dz = kv.value("z").toInt();
            // d=i/I targets i=; d=n/N the newest image with
            // number I=.
            int targetId = id;
            if (lower == 'n' || (lower == 'i' && targetId <= 0
                                 && number > 0)) {
                targetId = 0;
                for (const KittyImage& img : m_kittyImages)
                    if (img.number == number && number > 0)
                        targetId = img.id; // newest wins
                if (targetId > 0) id = targetId;
            }
            auto cellHit = [&](const KittyPlacement& p,
                               int cx, int cy) {
                const int row = kittyPlacementScreenRow(p);
                return kittyPlacementVisible(p)
                    && cx >= p.x && cx < p.x + p.cols
                    && cy >= row && cy < row + p.rows;
            };
            auto matches = [&](const KittyPlacement& p) {
                switch (lower) {
                // Virtual placements have no rectangle, so
                // cell-addressed modes (c/p/q/x/y) never match
                // them; all/id/number/range/z-index do.
                case 'a':
                    return p.virt || kittyPlacementVisible(p);
                case 'i': case 'n':
                    return targetId > 0
                        && p.imageId == targetId
                        && (placementId <= 0
                            || p.placementId == placementId);
                case 'c': return cellHit(p, m_cx, m_cy);
                case 'p': // cell x=,y= (1-based)
                    return dx > 0 && dy > 0
                        && cellHit(p, dx - 1, dy - 1);
                case 'q': // cell x=,y= at z-index z=
                    return dx > 0 && dy > 0 && p.z == dz
                        && cellHit(p, dx - 1, dy - 1);
                case 'x': // crossing column x=, scrollback too
                    return !p.virt && dx > 0 && dx > p.x
                        && dx <= p.x + p.cols;
                case 'y': { // crossing visible row y=
                    const int row = kittyPlacementScreenRow(p);
                    return dy > 0
                        && kittyPlacementVisible(p)
                        && dy > row && dy <= row + p.rows;
                }
                case 'z':
                    return (p.virt || kittyPlacementVisible(p))
                        && p.z == dz;
                case 'r': // image ids x=..y=
                    return dx > 0 && dy >= dx
                        && p.imageId >= dx && p.imageId <= dy
                        && (placementId <= 0
                            || p.placementId == placementId);
                default: return false;
                }
            };
            if (lower == 'f') { // animation frames: none held
                reply("ENOTSUPPORTED:no kitty animation here");
                return;
            }
            if (QByteArray("aincpqxyzr").indexOf(lower) < 0) {
                reply("EINVAL:unknown kitty delete mode");
                return;
            }
            QVector<int> removedImages;
            QVector<KittyPlacement> kept;
            for (const KittyPlacement& p : m_kittyPlacements) {
                if (matches(p)) {
                    clearKittyPlacementCells(p);
                    if (!removedImages.contains(p.imageId))
                        removedImages.append(p.imageId);
                } else {
                    kept.append(p);
                }
            }
            m_kittyPlacements = kept;
            // Relative descendants die with a deleted parent
            // (and free their image if nothing else shows it,
            // even for a lowercase delete, per the protocol).
            pruneKittyOrphans(&removedImages);
            if (freeData) {
                auto stillPlaced = [&](int imageId) {
                    for (const KittyPlacement& p
                         : m_kittyPlacements)
                        if (p.imageId == imageId) return true;
                    return false;
                };
                QVector<KittyImage> images;
                for (const KittyImage& img : m_kittyImages) {
                    // d=A frees everything unplaced; d=I/N/R
                    // frees its target(s) even if unplaced;
                    // other uppercase modes free only images
                    // whose placements this delete removed.
                    const bool targeted =
                        lower == 'a'
                        || ((lower == 'i' || lower == 'n')
                            && img.id == targetId)
                        || (lower == 'r' && dx > 0
                            && img.id >= dx && img.id <= dy)
                        || removedImages.contains(img.id);
                    if (!(targeted && !stillPlaced(img.id)))
                        images.append(img);
                }
                m_kittyImages = images;
            }
            replyOk();
            return;
        }
        if (action != "T" && action != "t" && action != "p") {
            // Animation (f/a/c) and anything unknown.
            reply("ENOTSUPPORTED:kitty animation is not "
                  "supported here");
            return;
        }
        Raster raster;
        QString label;
        int pxW = kv.value("s").toInt();
        int pxH = kv.value("v").toInt();
        QByteArray error; // empty = decoded fine
        if (action == "p") {
            // Place a stored image (by id, or newest by
            // number). Nothing stored = honest ENOENT, no
            // placeholder invented at the cursor.
            const KittyImage* found = nullptr;
            for (const KittyImage& img : m_kittyImages)
                if ((id > 0 && img.id == id)
                        || (id <= 0 && number > 0
                            && img.number == number))
                    found = &img; // newest by number wins
            if (!found) {
                reply("ENOENT:no such kitty image");
                return;
            }
            id = found->id;
            pxW = found->w; pxH = found->h;
            label = found->label;
            if (!found->px.isEmpty()) {
                raster.w = found->w; raster.h = found->h;
                raster.px = found->px;
            } else {
                error = "ENOTSUPPORTED:stored kitty image "
                        "is a placeholder here";
            }
        } else {
            // Transmit (a=t stores only, a=T also places):
            // raw RGB/RGBA, PNG, either zlib-compressed.
            const QByteArray b64 = m_kittyData + data;
            m_kittyData.clear();
            QByteArray bytes = QByteArray::fromBase64(b64);
            if (!formatOk) {
                error = "ENOTSUPPORTED:kitty graphics here "
                        "are raw RGB/RGBA or PNG, optionally "
                        "zlib-compressed";
            } else if (compressed) {
                const qint64 cap = fmt == 100
                    ? 32 * 1024 * 1024
                    : qint64(16) * 1024 * 1024 * 4;
                bytes = inflateZlib(bytes, cap);
                if (bytes.isEmpty())
                    error = "EINVAL:bad zlib kitty payload";
            }
            if (error.isEmpty() && fmt == 100) {
                raster = decodePng(bytes);
                if (raster.valid()) {
                    pxW = raster.w; pxH = raster.h;
                } else {
                    error = "EINVAL:bad PNG kitty payload";
                }
            } else if (error.isEmpty()) {
                const int bpp = fmt == 24 ? 3 : 4;
                if (pxW > 0 && pxH > 0 && pxW <= 8192
                        && pxH <= 8192
                        && qint64(pxW) * pxH
                               <= 16 * 1024 * 1024
                        && bytes.size()
                               >= qint64(pxW) * pxH * bpp) {
                    raster.w = pxW; raster.h = pxH;
                    raster.px.resize(pxW * pxH);
                    for (int i = 0; i < pxW * pxH; ++i) {
                        const auto* px =
                            reinterpret_cast<
                                const unsigned char*>(
                                bytes.constData()
                                + qint64(i) * bpp);
                        raster.px[i] =
                            bpp == 4 && px[3] < 128
                            ? -1
                            : (px[0] << 16) | (px[1] << 8)
                                  | px[2];
                    }
                } else {
                    error = "EINVAL:kitty payload does not "
                            "match its dimensions";
                }
            }
            label = pxW > 0 && pxH > 0
                ? QStringLiteral("[image %1x%2]")
                      .arg(pxW).arg(pxH)
                : QStringLiteral("[image]");
            if (id > 0 || number > 0) {
                // Store for a=p / delete-by-id. A number with
                // no id is assigned a free id, reported in
                // the reply. Retransmitting an id replaces
                // the image and its placements. Even an
                // undecodable payload is stored as a
                // placeholder image, so its placement can
                // still be deleted by id.
                if (id <= 0) {
                    auto taken = [&](int cand) {
                        for (const KittyImage& img
                             : m_kittyImages)
                            if (img.id == cand) return true;
                        return false;
                    };
                    while (taken(m_kittyNextId))
                        m_kittyNextId++;
                    id = m_kittyNextId++;
                }
                QVector<KittyPlacement> kept;
                for (const KittyPlacement& p
                     : m_kittyPlacements) {
                    if (p.imageId == id)
                        clearKittyPlacementCells(p);
                    else
                        kept.append(p);
                }
                m_kittyPlacements = kept;
                m_kittyImages.erase(
                    std::remove_if(
                        m_kittyImages.begin(),
                        m_kittyImages.end(),
                        [&](const KittyImage& img) {
                            return img.id == id;
                        }),
                    m_kittyImages.end());
                KittyImage img;
                img.id = id; img.number = number;
                img.w = pxW; img.h = pxH;
                img.px = raster.px; img.label = label;
                m_kittyImages.append(img);
                // Bound the store: 128 images / 32M pixels,
                // oldest evicted first (placements cleared).
                auto storedPx = [&]() {
                    qint64 total = 0;
                    for (const KittyImage& i : m_kittyImages)
                        total += i.px.size();
                    return total;
                };
                while (m_kittyImages.size() > 1
                       && (m_kittyImages.size() > 128
                           || storedPx()
                                  > 32 * 1024 * 1024)) {
                    const int evict = m_kittyImages[0].id;
                    if (evict == id) break;
                    QVector<KittyPlacement> rest;
                    for (const KittyPlacement& p
                         : m_kittyPlacements) {
                        if (p.imageId == evict)
                            clearKittyPlacementCells(p);
                        else
                            rest.append(p);
                    }
                    m_kittyPlacements = rest;
                    m_kittyImages.removeFirst();
                }
            }
            pruneKittyOrphans(); // replaced/evicted parents
            if (action == "t") { // transmit only: no placement
                if (error.isEmpty()) replyOk();
                else reply(error);
                return;
            }
        }
        // Source rectangle (x/y/w/h, image pixels): only that
        // rectangle is sampled into the cell area, for a=T
        // and a=p alike; the stored image stays whole. w/h
        // of 0 mean "to the edge" and clamp there; a corner
        // outside the image (or a negative value) is EINVAL
        // and nothing is drawn. A virtual placement records
        // the rectangle against the stored (whole) image.
        int placeSrcX = 0, placeSrcY = 0;
        int placeSrcW = 0, placeSrcH = 0;
        {
            const int srcX = kv.value("x").toInt();
            const int srcY = kv.value("y").toInt();
            const int srcW = kv.value("w").toInt();
            const int srcH = kv.value("h").toInt();
            if (srcX != 0 || srcY != 0 || srcW != 0 || srcH != 0) {
                const int imgW = raster.valid() ? raster.w : pxW;
                const int imgH = raster.valid() ? raster.h : pxH;
                if (srcX < 0 || srcY < 0 || srcW < 0 || srcH < 0
                        || imgW <= 0 || imgH <= 0
                        || srcX >= imgW || srcY >= imgH) {
                    reply("EINVAL:kitty source rectangle "
                          "outside the image");
                    return;
                }
                const int cropW = srcW > 0
                    ? qMin(srcW, imgW - srcX) : imgW - srcX;
                const int cropH = srcH > 0
                    ? qMin(srcH, imgH - srcY) : imgH - srcY;
                placeSrcX = srcX; placeSrcY = srcY;
                placeSrcW = cropW; placeSrcH = cropH;
                if (raster.valid()) {
                    QVector<int> cropped;
                    cropped.reserve(cropW * cropH);
                    for (int y = 0; y < cropH; ++y)
                        for (int x = 0; x < cropW; ++x)
                            cropped.append(raster.px[
                                (srcY + y) * raster.w
                                + srcX + x]);
                    raster.px = cropped;
                    raster.w = cropW;
                    raster.h = cropH;
                }
                // Default cell size and the placeholder label
                // describe the rectangle, not the whole image.
                pxW = cropW;
                pxH = cropH;
                label = QStringLiteral("[image %1x%2]")
                            .arg(cropW).arg(cropH);
            }
        }
        int cols = kv.value("c").toInt();
        int rows = kv.value("r").toInt();
        if (cols <= 0 && pxW > 0)
            cols = (pxW + m_cellPxW - 1) / m_cellPxW;
        if (rows <= 0 && pxH > 0)
            rows = (pxH + m_cellPxH - 1) / m_cellPxH;
        if (cols <= 0) cols = qMin(m_cols, 20);
        if (rows <= 0) rows = 1;
        // Relative placement (P/Q/H/V) and virtual (U=1).
        // Validated before anything is drawn or replaced, so
        // a rejected relative placement leaves the previous
        // placement of this id untouched.
        const int parentId = kv.value("P").toInt();
        const int parentPlacementId = kv.value("Q").toInt();
        const int relH = kv.value("H").toInt();
        const int relV = kv.value("V").toInt();
        if (kv.value("U") == "1") {
            // Virtual placement: record the placeholder grid
            // (c/r cells over the source rectangle) and draw
            // nothing — printed U+10EEEE cells render the
            // tiles. The cursor never moves. An image id is
            // required: placeholder cells name the image by
            // id in their foreground colour, so an anonymous
            // virtual placement could never be referenced.
            if (parentId > 0) {
                reply("EINVAL:virtual placement cannot be "
                      "relative");
                return;
            }
            if (id <= 0) {
                reply("EINVAL:virtual placement needs an "
                      "image id (i=)");
                return;
            }
            if (placementId > 0) {
                QVector<KittyPlacement> kept;
                for (const KittyPlacement& p
                     : m_kittyPlacements) {
                    if (p.imageId == id
                            && p.placementId == placementId)
                        clearKittyPlacementCells(p);
                    else
                        kept.append(p);
                }
                m_kittyPlacements = kept;
                pruneKittyOrphans();
            }
            KittyPlacement p;
            p.virt = true;
            p.imageId = id;
            p.placementId = placementId;
            p.z = kv.value("z").toInt();
            // Diacritics address at most 297 rows/columns.
            p.cols = qBound(1, cols, 297);
            p.rows = qBound(1, rows, 297);
            p.alt = m_alt;
            p.srcX = placeSrcX; p.srcY = placeSrcY;
            p.srcW = placeSrcW; p.srcH = placeSrcH;
            m_kittyPlacements.append(p);
            while (m_kittyPlacements.size() > 512)
                m_kittyPlacements.removeFirst();
            if (error.isEmpty()) replyOk();
            else reply(error);
            return;
        }
        int relX = 0;
        qint64 relLine = 0;
        if (parentId > 0) {
            const KittyPlacement* parent = nullptr;
            for (const KittyPlacement& q : m_kittyPlacements)
                if (!q.virt && q.imageId == parentId
                        && q.placementId == parentPlacementId
                        && q.alt == m_alt)
                    parent = &q; // newest matching wins
            if (!parent) {
                reply("ENOPARENT:no such kitty parent placement");
                return;
            }
            // Walk the chain: cycle if it reaches the placement
            // being created/replaced, depth cap 32 (spec: >= 8).
            int depth = 1;
            const KittyPlacement* cur = parent;
            QVector<const KittyPlacement*> seen;
            while (cur) {
                if (cur->imageId == id
                        && cur->placementId == placementId) {
                    reply("ECYCLE:kitty relative placement "
                          "would create a cycle");
                    return;
                }
                if (seen.contains(cur)) break; // pre-existing loop
                seen.append(cur);
                if (cur->parentImageId <= 0) break;
                depth++;
                const int pi = kittyParentIndex(*cur);
                cur = pi >= 0 ? &m_kittyPlacements[pi] : nullptr;
            }
            if (depth > 32) {
                reply("ETOODEEP:kitty relative placement chain "
                      "too deep");
                return;
            }
            relX = parent->x + relH;
            relLine = (m_alt ? parent->altRow : parent->everLine)
                + relV;
        }
        // A placement id replaces the previous placement of
        // the same image with that id, atomically.
        if (placementId > 0) {
            QVector<KittyPlacement> kept;
            for (const KittyPlacement& p : m_kittyPlacements) {
                if (p.imageId == id
                        && p.placementId == placementId)
                    clearKittyPlacementCells(p);
                else
                    kept.append(p);
            }
            m_kittyPlacements = kept;
        }
        // Relative: positioned from the parent, cursor never
        // moves (whatever C says), clipped to the grid.
        const GraphicsRect rect = parentId > 0
            ? placeGraphicsAt(relX, relLine, m_alt, cols, rows,
                              label, raster.px, raster.w,
                              raster.h)
            : placeGraphics(cols, rows, label, raster.px,
                            raster.w, raster.h,
                            kv.value("C") != "1");
        if (rect.valid) {
            KittyPlacement p;
            p.imageId = id;
            p.placementId = placementId;
            p.z = kv.value("z").toInt();
            p.x = rect.x; p.cols = rect.cols; p.rows = rect.rows;
            p.alt = m_alt;
            p.altRow = rect.y;
            p.everLine = rect.everLine;
            p.cells = rect.cells;
            if (parentId > 0) {
                p.parentImageId = parentId;
                p.parentPlacementId = parentPlacementId;
                p.relH = relH;
                p.relV = relV;
                // True origin, even when clipped off-grid.
                p.x = relX;
                if (m_alt) p.altRow = int(relLine);
                else p.everLine = relLine;
            }
            m_kittyPlacements.append(p);
            // Bound records; oldest dropped (cells stay).
            while (m_kittyPlacements.size() > 512)
                m_kittyPlacements.removeFirst();
            pruneKittyOrphans();
            // Re-placing a parent moves its relative chain.
            syncKittyRelatives();
        }
        if (error.isEmpty()) replyOk();
        else reply(error);
        return;
    }
    if (m_strKind != 'P') return; // SOS/PM: consumed, no meaning
    // DCS: sixel is DCS Ps;Ps;Ps q <data>. Anything else
    // (XTGETTCAP, DECRQSS, ...) is consumed silently.
    int q = -1;
    for (int i = 0; i < qMin(payload.size(), 24); ++i) {
        const char c = payload[i];
        if (c == 'q') { q = i; break; }
        if (!((c >= '0' && c <= '9') || c == ';')) break;
    }
    if (q < 0) return;
    const QByteArray data = payload.mid(q + 1);
    // DCS Ps;Ps;Ps q: parameter 2 == 1 means transparent
    // background (unset pixels stay unset).
    const QList<QByteArray> dcsParams =
        payload.left(q).split(';');
    const bool transparentBg = dcsParams.size() >= 2
        && dcsParams[1].toInt() == 1;
    int pxW = 0, pxH = 0;
    // Raster attributes "Pan;Pad;Ph;Pv give the pixel size.
    const int quote = data.indexOf('"');
    if (quote >= 0) {
        const QList<QByteArray> parts =
            data.mid(quote + 1, 32).split(';');
        auto leadingInt = [](const QByteArray& part) {
            int n = 0;
            for (char c : part) {
                if (c < '0' || c > '9') break;
                n = n * 10 + (c - '0');
            }
            return n;
        };
        if (parts.size() >= 4) {
            pxW = leadingInt(parts[2]);
            pxH = leadingInt(parts[3]);
        }
    }
    if (pxW <= 0 || pxH <= 0) {
        // Estimate from the data: sixel chars advance one
        // pixel column, !nn repeats, $ returns, - starts a new
        // six-pixel band.
        int x = 0, maxX = 0, bands = 1;
        for (int i = 0; i < data.size(); ++i) {
            const char c = data[i];
            if (c >= '?' && c <= '~') {
                x++;
                maxX = qMax(maxX, x);
            } else if (c == '!') {
                int n = 0;
                while (i + 1 < data.size()
                       && data[i + 1] >= '0' && data[i + 1] <= '9')
                    n = n * 10 + (data[++i] - '0');
                x += qMax(0, n - 1); // the char itself follows
            } else if (c == '$') {
                x = 0;
            } else if (c == '-') {
                x = 0;
                bands++;
            } else if (c == '#') {
                while (i + 1 < data.size()
                       && ((data[i + 1] >= '0' && data[i + 1] <= '9')
                           || data[i + 1] == ';'))
                    i++;
            } else if (c == '"') {
                while (i + 1 < data.size()
                       && ((data[i + 1] >= '0' && data[i + 1] <= '9')
                           || data[i + 1] == ';'))
                    i++;
            }
        }
        if (pxW <= 0) pxW = maxX;
        if (pxH <= 0) pxH = bands * 6;
    }
    if (pxW <= 0) pxW = m_cellPxW;
    if (pxH <= 0) pxH = m_cellPxH;
    const Raster raster = decodeSixel(data, transparentBg);
    if (raster.valid())
        placeGraphics((pxW + m_cellPxW - 1) / m_cellPxW,
                      (pxH + m_cellPxH - 1) / m_cellPxH,
                      QStringLiteral("[sixel %1x%2]")
                          .arg(pxW).arg(pxH),
                      raster.px, raster.w, raster.h);
    else
        placeGraphics((pxW + m_cellPxW - 1) / m_cellPxW,
                      (pxH + m_cellPxH - 1) / m_cellPxH,
                      QStringLiteral("[sixel %1x%2]")
                          .arg(pxW).arg(pxH));
}
void VtGrid::feed(const QByteArray& bytes) {
    const QString text = m_decoder.decode(bytes);
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        switch (m_state) {
        case State::Ground:
            if (c == QLatin1Char('\x1b')) m_state = State::Esc;
            else if (c == QLatin1Char('\n') || c == QLatin1Char('\v')
                     || c == QLatin1Char('\f')) {
                m_screen[m_cy].wrapped = false; // hard line end
                lineFeed(); invalidateLast(); }
            else if (c == QLatin1Char('\r')) {
                m_cx = 0; m_wrapPending = false; invalidateLast(); }
            else if (c == QLatin1Char('\b')) {
                m_cx = qMax(0, m_cx - 1); m_wrapPending = false;
                invalidateLast(); }
            else if (c == QLatin1Char('\t')) {
                m_cx = qMin(m_cols - 1, (m_cx / 8 + 1) * 8);
                m_wrapPending = false; invalidateLast(); }
            else if (c == QLatin1Char('\a')) m_events.bells++;
            else if (c.unicode() == 0x0f) m_charsets.gl = 0; // SI: G0
            else if (c.unicode() == 0x0e) m_charsets.gl = 1; // SO: G1
            else if (c.unicode() >= 0x20 && c.unicode() != 0x7f) {
                // Keep surrogate pairs in one cell. A pending
                // single shift applies to this character (ASCII
                // through the shifted set) and is then consumed,
                // whatever the character turns out to be.
                if (c.isHighSurrogate() && i + 1 < text.size()
                    && text[i + 1].isLowSurrogate())
                    putChar(text.mid(i++, 2));
                else if (c.unicode() < 0x7f
                         || (c.unicode() >= 0xa0
                             && c.unicode() <= 0xff))
                    putChar(QString(mapCharset(c)));
                else putChar(QString(c));
                m_charsets.singleShift = -1;
            }
            break;
        case State::Esc:
            m_state = State::Ground;
            if (c == QLatin1Char('[')) { m_csi.clear(); m_state = State::Csi; }
            else if (c == QLatin1Char(']')) { m_osc.clear(); m_state = State::Osc; }
            else if (c == QLatin1Char('P') || c == QLatin1Char('_')
                     || c == QLatin1Char('X')
                     || c == QLatin1Char('^')) {
                // DCS/APC/SOS/PM: consume the whole string to ST.
                // Before this, a sixel/kitty payload fell through
                // to Ground and spewed into the grid as text.
                m_str.clear();
                m_strKind = char(c.unicode());
                m_state = State::Str;
            }
            else if (c == QLatin1Char('7')) saveCursor();
            else if (c == QLatin1Char('8')) restoreCursor();
            else if (c == QLatin1Char('n')) m_charsets.gl = 2; // LS2
            else if (c == QLatin1Char('o')) m_charsets.gl = 3; // LS3
            else if (c == QLatin1Char('~')) m_charsets.gr = 1; // LS1R
            else if (c == QLatin1Char('}')) m_charsets.gr = 2; // LS2R
            else if (c == QLatin1Char('|')) m_charsets.gr = 3; // LS3R
            else if (c == QLatin1Char('N')) m_charsets.singleShift = 2;
            else if (c == QLatin1Char('O')) m_charsets.singleShift = 3;
            else if (c == QLatin1Char('c')) { // RIS
                clear(); m_pen = Cell();
                m_charsets = CharsetState();
                m_savedCharsets = CharsetState(); }
            else if (c == QLatin1Char('D')) {
                m_screen[m_cy].wrapped = false;
                lineFeed(); invalidateLast(); }
            else if (c == QLatin1Char('E')) {
                m_screen[m_cy].wrapped = false;
                m_cx = 0; lineFeed(); invalidateLast(); }
            else if (c == QLatin1Char('M')) { // reverse index
                if (m_cy == m_scrollTop)
                    scrollDown(1, m_scrollTop, m_scrollBottom);
                else m_cy = qMax(0, m_cy - 1);
                invalidateLast(); }
            else if (c == QLatin1Char('(') || c == QLatin1Char(')')
                     || c == QLatin1Char('*') || c == QLatin1Char('+')
                     || c == QLatin1Char('#')) {
                m_charsetTarget = c == QLatin1Char('(') ? 0
                    : c == QLatin1Char(')') ? 1
                    : c == QLatin1Char('*') ? 2
                    : c == QLatin1Char('+') ? 3 : -1;
                m_state = State::Charset;
            }
            break;
        case State::Charset:
            // Intermediate bytes (0x20–0x2f, e.g. ESC ( % G) are
            // part of the designator; the final byte decides.
            if (c.unicode() >= 0x20 && c.unicode() <= 0x2f) break;
            m_state = State::Ground;
            if (m_charsetTarget < 0) { // ESC # …
                if (c == QLatin1Char('8')) { // DECALN
                    for (Line& line : m_screen) {
                        line.wrapped = false;
                        for (Cell& cell : line) {
                            cell = m_pen;
                            cell.ch = QStringLiteral("E");
                            cell.width = 1;
                        }
                    }
                    m_cx = m_cy = 0; m_wrapPending = false;
                    invalidateLast();
                    m_kittyPlacements.erase(
                        std::remove_if(
                            m_kittyPlacements.begin(),
                            m_kittyPlacements.end(),
                            [&](const KittyPlacement& p) {
                                return kittyPlacementVisible(p);
                            }),
                        m_kittyPlacements.end());
                    pruneKittyOrphans();
                }
            } else {
                // '0' DEC special graphics, 'A' UK, 'B' ASCII.
                // Other national/ROM sets designate as ASCII —
                // named in the README, never half-mapped.
                m_charsets.g[m_charsetTarget] =
                    c == QLatin1Char('0') ? Charset::DecSpecial
                    : c == QLatin1Char('A') ? Charset::Uk
                                            : Charset::Ascii;
            }
            break;
        case State::Csi:
            if (c.unicode() >= 0x40 && c.unicode() <= 0x7e) {
                csiDispatch(m_csi, char(c.unicode()));
                m_state = State::Ground;
            } else m_csi.append(char(c.unicode()));
            break;
        case State::Osc:
            if (c == QLatin1Char('\a')) {
                oscDispatch(m_osc); m_state = State::Ground;
            } else if (c == QLatin1Char('\x1b')) m_state = State::OscEsc;
            else m_osc.append(c);
            break;
        case State::OscEsc:
            if (c == QLatin1Char('\\')) oscDispatch(m_osc);
            m_state = State::Ground;
            break;
        case State::Str:
            if (c == QLatin1Char('\x1b')) m_state = State::StrEsc;
            else if (c.unicode() == 0x18 || c.unicode() == 0x1a)
                m_state = State::Ground; // CAN/SUB abort the string
            else if (m_str.size() < 4 * 1024 * 1024)
                m_str.append(c.unicode() < 0x80
                                 ? char(c.unicode()) : '?');
            // Past the cap the payload is discarded but the
            // string is still consumed to its terminator.
            break;
        case State::StrEsc:
            if (c == QLatin1Char('\\')) {
                stringDispatch();
                m_state = State::Ground;
            } else {
                // Not ST: the string is aborted and this is a
                // fresh escape sequence; reprocess its byte.
                m_state = State::Esc;
                i--;
            }
            break;
        }
    }
}
template <typename LineT>
static QString linePlain(const LineT& line) {
    QString out;
    for (const VtGrid::Cell& c : line) out += c.ch;
    while (out.endsWith(QLatin1Char(' '))) out.chop(1);
    return out;
}
QString VtGrid::plainText() const {
    QStringList lines;
    for (const Line& l : m_scrollback) lines.append(linePlain(l));
    int last = m_rows - 1;
    while (last > m_cy && linePlain(m_screen[last]).isEmpty()) last--;
    for (int y = 0; y <= last; ++y) lines.append(linePlain(m_screen[y]));
    return lines.join(QLatin1Char('\n'));
}
QString VtGrid::richText(const QString& defaultFg,
                         const QString& defaultBg) const {
    auto css = [](int rgb) {
        return QStringLiteral("#%1").arg(rgb, 6, 16, QLatin1Char('0'));
    };
    QString out;
    auto emitLine = [&](const Line& line) {
        int end = line.size();
        while (end > 0 && line[end - 1].ch == QStringLiteral(" ")
               && line[end - 1].bg < 0 && !line[end - 1].reverse) end--;
        // Effective cells: a kitty placeholder cell renders
        // its virtual-placement tile as half-blocks (or blank
        // when no live virtual placement backs it); every
        // other cell renders as itself. Inference state for
        // omitted diacritics runs left to right per line.
        QVector<Cell> eff;
        eff.reserve(end);
        bool havePrev = false;
        int prevLow = 0, prevPlacement = 0;
        int prevRow = 0, prevCol = 0, prevMsb = 0;
        for (int x = 0; x < end; ++x) {
            const Cell& c = line[x];
            if (!isPlaceholder(c.ch)) {
                eff.append(c);
                havePrev = false;
                continue;
            }
            const int low = c.fgIndex >= 0 ? c.fgIndex
                          : c.fg >= 0  ? c.fg
                                       : 0;
            const int placementId =
                c.underlineIndex >= 0 ? c.underlineIndex
                : c.underlineColor >= 0 ? c.underlineColor
                                        : 0;
            QVector<int> vals;
            for (int i = 0; i < c.ch.size() && vals.size() < 3;) {
                uint cp;
                if (c.ch[i].isHighSurrogate()
                    && i + 1 < c.ch.size()
                    && c.ch[i + 1].isLowSurrogate()) {
                    cp = QChar::surrogateToUcs4(c.ch[i],
                                                c.ch[i + 1]);
                    i += 2;
                } else {
                    cp = c.ch[i].unicode();
                    i += 1;
                }
                const int v = diacriticValue(cp);
                if (v >= 0) vals.append(v);
            }
            const bool sameRun = havePrev && prevLow == low
                && prevPlacement == placementId;
            const int tileRow = vals.size() >= 1 ? vals[0]
                              : sameRun ? prevRow : 0;
            const int tileCol = vals.size() >= 2 ? vals[1]
                              : sameRun ? prevCol + 1 : 0;
            const int msb = vals.size() >= 3 ? vals[2]
                          : sameRun ? prevMsb : 0;
            havePrev = true;
            prevLow = low; prevPlacement = placementId;
            prevRow = tileRow; prevCol = tileCol; prevMsb = msb;
            const int imageId = (msb << 24) | low;
            const KittyPlacement* virt = nullptr;
            const KittyPlacement* firstVirt = nullptr;
            for (const KittyPlacement& p : m_kittyPlacements) {
                if (!p.virt || p.imageId != imageId) continue;
                if (!firstVirt) firstVirt = &p;
                if (p.placementId == placementId) virt = &p;
            }
            if (!virt && placementId == 0) virt = firstVirt;
            const KittyImage* img = nullptr;
            for (const KittyImage& i : m_kittyImages)
                if (i.id == imageId) img = &i;
            Cell tile;
            tile.bg = c.bg;
            if (virt && img && !img->px.isEmpty()
                && tileRow < virt->rows && tileCol < virt->cols) {
                const int srcW = virt->srcW > 0 ? virt->srcW
                                                : img->w;
                const int srcH = virt->srcH > 0 ? virt->srcH
                                                : img->h;
                auto sample = [&](int half) {
                    const int sx = qBound(0,
                        virt->srcX + (2 * tileCol + 1) * srcW
                                         / (2 * virt->cols),
                        img->w - 1);
                    const int sy = qBound(0,
                        virt->srcY
                            + (2 * (2 * tileRow + half) + 1) * srcH
                                  / (4 * virt->rows),
                        img->h - 1);
                    return img->px[sy * img->w + sx];
                };
                const int topPx = sample(0), botPx = sample(1);
                if (topPx >= 0 && botPx >= 0) {
                    tile.ch = QStringLiteral("\u2580");
                    tile.fg = topPx; tile.bg = botPx;
                } else if (topPx >= 0) {
                    tile.ch = QStringLiteral("\u2580");
                    tile.fg = topPx;
                } else if (botPx >= 0) {
                    tile.ch = QStringLiteral("\u2584");
                    tile.fg = botPx;
                }
            }
            eff.append(tile);
        }
        int x = 0;
        while (x < end) {
            const Cell& c = eff[x];
            int y = x + 1;
            auto same = [&](const Cell& a, const Cell& b) {
                return a.fg == b.fg && a.bg == b.bg && a.bold == b.bold
                    && a.italic == b.italic && a.underline == b.underline
                    && a.underlineColor == b.underlineColor
                    && a.reverse == b.reverse && a.dim == b.dim
                    && a.strike == b.strike;
            };
            while (y < end && same(eff[y], c)) y++;
            QString text;
            for (int i = x; i < y; ++i) text += eff[i].ch;
            QString fg = c.fg >= 0 ? css(c.fg) : defaultFg;
            QString bg = c.bg >= 0 ? css(c.bg) : defaultBg;
            if (c.reverse) std::swap(fg, bg);
            QString style = QStringLiteral("color:%1").arg(fg);
            if (c.bg >= 0 || c.reverse)
                style += QStringLiteral(";background-color:%1").arg(bg);
            if (c.bold) style += QStringLiteral(";font-weight:bold");
            if (c.italic) style += QStringLiteral(";font-style:italic");
            if (c.dim) style += QStringLiteral(";opacity:0.65");
            QString deco;
            if (c.underline) deco += QStringLiteral(" underline");
            if (c.strike) deco += QStringLiteral(" line-through");
            if (!deco.isEmpty())
                style += QStringLiteral(";text-decoration:%1").arg(deco);
            if (c.underline && c.underlineColor >= 0)
                style += QStringLiteral(
                             ";text-decoration-color:%1")
                             .arg(css(c.underlineColor));
            out += QStringLiteral("<span style=\"%1\">%2</span>")
                       .arg(style, text.toHtmlEscaped()
                                        .replace(QLatin1Char(' '),
                                                 QStringLiteral("&nbsp;")));
            x = y;
        }
        out += QStringLiteral("<br/>");
    };
    for (const Line& l : m_scrollback) emitLine(l);
    int last = m_rows - 1;
    while (last > m_cy && linePlain(m_screen[last]).isEmpty()) last--;
    for (int y = 0; y <= last; ++y) emitLine(m_screen[y]);
    return out;
}
