#include "layout.h"

#define CTRL(c) (PAD_CTRL | (c))
#define S(l, c, k) {l, c, STD_KEY_##k, NULL}
static const PadKey standard[] = {S("MC", CTRL('L'), MC),
                                  S("MR", CTRL('R'), MR),
                                  S("M+", CTRL('P'), MPLUS),
                                  S("M−", CTRL('Q'), MMINUS),
                                  S("MS", CTRL('M'), MS),
                                  S("%", '%', PERCENT),
                                  S("CE", 127, CE),
                                  S("C", 27, C),
                                  S("⌫", 8, BACKSPACE),
                                  S("1/x", 'R', RECIPROCAL),
                                  S("x²", 'Q', SQUARE),
                                  S("√x", '@', SQRT),
                                  S("÷", '/', DIVIDE),
                                  S("7", '7', 7),
                                  S("8", '8', 8),
                                  S("9", '9', 9),
                                  S("×", '*', MULTIPLY),
                                  S("4", '4', 4),
                                  S("5", '5', 5),
                                  S("6", '6', 6),
                                  S("−", '-', SUBTRACT),
                                  S("1", '1', 1),
                                  S("2", '2', 2),
                                  S("3", '3', 3),
                                  S("+", '+', ADD),
                                  S("±", PAD_F9, NEGATE),
                                  S("0", '0', 0),
                                  S(".", '.', POINT),
                                  S("=", '=', EQUALS)};
#define T(l, c, t) {l, c, SCI_TEXT, t}
#define D(n) T(#n, '0' + n, #n)
#define M(l, c) {l, CTRL(c), SCI_MEMORY, NULL}
static const PadKey scientific[] = {M("MC", 'L'),
                                    M("MR", 'R'),
                                    M("M+", 'P'),
                                    M("M−", 'Q'),
                                    M("MS", 'M'),
                                    T("sin", CTRL('S'), "sin("),
                                    T("asin", CTRL('A'), "asin("),
                                    T("%", '%', "/(100)"),
                                    {"CE", 127, SCI_CE, NULL},
                                    {"C", 27, SCI_CLEAR, NULL},
                                    {"⌫", 8, SCI_ERASE, NULL},
                                    T("cos", CTRL('O'), "cos("),
                                    T("acos", CTRL('B'), "acos("),
                                    T("1/x", CTRL('I'), "(1)/("),
                                    T("x²", CTRL('D'), "²"),
                                    T("√x", '@', "sqrt("),
                                    T("÷", '/', "/"),
                                    T("tan", CTRL('T'), "tan("),
                                    T("atan", CTRL('F'), "atan("),
                                    D(7),
                                    D(8),
                                    D(9),
                                    T("×", '*', "*"),
                                    T("log", CTRL('G'), "log("),
                                    T("10ˣ", CTRL('X'), "(10)^("),
                                    D(4),
                                    D(5),
                                    D(6),
                                    T("−", '-', "-"),
                                    T("ln", CTRL('N'), "ln("),
                                    T("eˣ", CTRL('E'), "exp("),
                                    D(1),
                                    D(2),
                                    D(3),
                                    T("+", '+', "+"),
                                    T("π", CTRL('K'), "(pi)"),
                                    T("e", CTRL('U'), "(e)"),
                                    T("±", PAD_F9, "-"),
                                    D(0),
                                    T(".", '.', "."),
                                    {"=", '=', SCI_EQUAL, NULL},
                                    T("(", '(', "("),
                                    T(")", ')', ")"),
                                    T("xʸ", '^', "^"),
                                    T("n!", '!', "!"),
                                    T("|x|", '|', "abs("),
                                    T("mod", CTRL('H'), "%")};
#define P(l, c, k) {l, c, PROG_KEY_##k, NULL}
static const PadKey programmer[] = {
    P("AND", '&', AND),     P("OR", '|', OR),         P("XOR", '^', XOR), P("NOT", '~', NOT),
    P("CE", 127, CE),       P("⌫", 8, BACKSPACE),     P("A", 'A', A),     P("B", 'B', B),
    P("«", '<', SHL),       P("»", '>', SHR_LOGICAL), P("C", 27, CLEAR),  P("÷", '/', DIVIDE),
    P("C", 'C', C),         P("D", 'D', D),           P("7", '7', 7),     P("8", '8', 8),
    P("9", '9', 9),         P("×", '*', MULTIPLY),    P("E", 'E', E),     P("F", 'F', F),
    P("4", '4', 4),         P("5", '5', 5),           P("6", '6', 6),     P("−", '-', SUBTRACT),
    P("NAND", 'N', NAND),   P("NOR", 'O', NOR),       P("1", '1', 1),     P("2", '2', 2),
    P("3", '3', 3),         P("+", '+', ADD),         P("ROL", 'L', ROL), P("ROR", 'R', ROR),
    P("±", PAD_F9, NEGATE), P("0", '0', 0),           P("mod", '%', MOD), P("=", '=', EQUALS)};
#define V(l, c, k) {l, c, CONV_##k, NULL}
static const PadKey converter[] = {
    V("7", '7', 7), V("8", '8', 8),          V("9", '9', 9),         V("⌫", 8, ERASE), V("4", '4', 4),
    V("5", '5', 5), V("6", '6', 6),          V("CE", 127, CE),       V("1", '1', 1),   V("2", '2', 2),
    V("3", '3', 3), V("⇅", CTRL('S'), SWAP), V("±", PAD_F9, NEGATE), V("0", '0', 0),   V(".", '.', POINT)};
static const int small[] = {6, 7, 8, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28};

typedef struct {
    const PadKey *keys;
    int count, columns, width, height, top;
    bool memory;
} Grid;
#define GRID(a) a, sizeof a / sizeof *a
static const Grid grids[PAD_MODES] = {{GRID(standard), 4, 320, 481, 156, true},
                                      {GRID(scientific), 6, 474, 528, 156, true},
                                      {GRID(programmer), 6, 400, 589, 302, false},
                                      {GRID(converter), 4, 360, 499, 306, false},
                                      {NULL, sizeof small / sizeof *small, 4, 248, 305, 104, false}};

int pad_count(PadMode mode) { return (unsigned)mode < PAD_MODES ? grids[mode].count : 0; }

int pad_rows(PadMode mode) {
    if (!pad_count(mode)) return 0;
    const Grid *g = &grids[mode];
    return g->memory + (g->count - 5 * g->memory + g->columns - 1) / g->columns;
}

int pad_columns(PadMode mode, int row) {
    if (row < 0 || row >= pad_rows(mode)) return 0;
    if (grids[mode].memory && !row) return 5;
    if (mode == PAD_CONVERTER && row == 3) return 3;
    return grids[mode].columns;
}

const PadKey *pad_key(PadMode mode, int index) {
    if (index < 0 || index >= pad_count(mode)) return NULL;
    return mode == PAD_SMALL ? &standard[small[index]] : &grids[mode].keys[index];
}

static int64_t scale(int dip, int dpi) { return ((int64_t)dip * dpi + 48) / 96; }

bool pad_box(PadMode mode, int index, int width, int height, int dpi, PadBox *out) {
    if (!out || !pad_key(mode, index) || dpi <= 0) return false;
    const Grid *g = &grids[mode];
    if (width < scale(g->width, dpi) || height < scale(g->height, dpi)) return false;
    if (mode == PAD_SMALL && (width > scale(400, dpi) || height != scale(g->height, dpi))) return false;
    int64_t inset = scale(9, dpi), top = scale(g->top, dpi);
    int64_t gap = scale(mode == PAD_SMALL ? 3 : 4, dpi);
    int cols = g->columns, rows = pad_rows(mode) - g->memory;
    if (g->memory && index < 5) {
        int64_t cell = (width - 2 * inset) * 12;
        if (cell < 60 || !scale(34, dpi)) return false;
        *out = (PadBox){inset * 60 + cell * index, top * 60, cell, scale(34, dpi) * 60};
        return true;
    }
    if (g->memory) {
        top += scale(34, dpi) + gap;
        index -= 5;
    }
    int64_t dx = (width - 2 * inset + gap) * 60 / cols;
    int64_t dy = (height - top - inset + gap) * 60 / rows;
    if (dx < 60 * (gap + 1) || dy < 60 * (gap + 1)) return false;
    *out =
        (PadBox){inset * 60 + index % cols * dx, top * 60 + index / cols * dy, dx - gap * 60, dy - gap * 60};
    return true;
}

bool pad_rect(PadMode mode, int index, int width, int height, int dpi, PadRect *out) {
    PadBox b;
    if (!out || !pad_box(mode, index, width, height, dpi, &b)) return false;
    int x = (int)((b.x + 30) / 60), y = (int)((b.y + 30) / 60);
    *out = (PadRect){x, y, (int)((b.x + b.w + 30) / 60) - x, (int)((b.y + b.h + 30) / 60) - y};
    return true;
}
