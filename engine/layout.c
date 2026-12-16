#include "layout.h"

#define CTRL(c) (PAD_CTRL | (c))
#define S(l,c,k) {l,c,STD_KEY_##k,NULL}
static const PadKey standard[] = {
    S("MC",CTRL('L'),MC), S("MR",CTRL('R'),MR), S("M+",CTRL('+'),MPLUS), S("M−",CTRL('-'),MMINUS), S("MS",CTRL('M'),MS),
    S("%",'%',PERCENT), S("CE",127,CE), S("C",27,C), S("⌫",8,BACKSPACE),
    S("1/x",'R',RECIPROCAL), S("x²",'Q',SQUARE), S("√x",'@',SQRT), S("÷",'/',DIVIDE),
    S("7",'7',7), S("8",'8',8), S("9",'9',9), S("×",'*',MULTIPLY),
    S("4",'4',4), S("5",'5',5), S("6",'6',6), S("−",'-',SUBTRACT),
    S("1",'1',1), S("2",'2',2), S("3",'3',3), S("+",'+',ADD),
    S("±",'N',NEGATE), S("0",'0',0), S(".",'.',POINT), S("=",'=',EQUALS)
};
#define T(l,c,t) {l,c,SCI_TEXT,t}
#define D(n) T(#n,'0'+n,#n)
/* Group constants and the numeric power base so adjacent operands cannot fuse. */
static const PadKey scientific[] = {
    T("sin",'S',"sin("), T("asin",CTRL('S'),"asin("), T("(", '(', "("), T(")",')',")"), {"C",27,SCI_CLEAR,NULL}, {"⌫",8,SCI_ERASE,NULL},
    T("cos",'C',"cos("), T("acos",CTRL('O'),"acos("), D(7), D(8), D(9), T("÷",'/',"/"),
    T("tan",'T',"tan("), T("atan",CTRL('T'),"atan("), D(4), D(5), D(6), T("×",'*',"*"),
    T("log",'L',"log("), T("10^x",CTRL('L'),"(10)^("), D(1), D(2), D(3), T("−",'-',"-"),
    T("ln",'N',"ln("), T("e^x",'X',"exp("), D(0), T(".",'.',"."), {"=",'=',SCI_EQUAL,NULL}, T("+",'+',"+"),
    T("√x",'@',"sqrt("), T("∛x",'B',"cbrt("), T("root",'R',"root("), T(",",',',","), T("abs",'A',"abs("), T("ans",'U',"(ans)"),
    T("π",'P',"(pi)"), T("e",'E',"(e)"), T("x^y",'^',"^"), T("n!",'!',"!"), T("mod",'%',"%")
};
#define P(l,c,k) {l,c,PROG_KEY_##k,NULL}
static const PadKey programmer[] = {
    P("A",'A',A), P("B",'B',B), P("C",'C',C), P("D",'D',D), P("E",'E',E), P("F",'F',F),
    P("AND",'&',AND), P("OR",'|',OR), P("XOR",'^',XOR), P("NOT",'~',NOT), P("NAND",'N',NAND), P("NOR",'O',NOR),
    P("LSH",'<',SHL), P("LSR",'>',SHR_LOGICAL), P("ASR",'S',SHR_ARITHMETIC), P("CE",127,CE), P("Clear",27,CLEAR), P("⌫",8,BACKSPACE),
    P("ROL",'L',ROL), P("ROR",'R',ROR), P("7",'7',7), P("8",'8',8), P("9",'9',9), P("÷",'/',DIVIDE),
    P("RCL",CTRL('L'),RCL), P("RCR",CTRL('R'),RCR), P("4",'4',4), P("5",'5',5), P("6",'6',6), P("×",'*',MULTIPLY),
    P("mod",'%',MOD), P("1",'1',1), P("2",'2',2), P("3",'3',3), P("−",'-',SUBTRACT),
    P("±",'Z',NEGATE), P("0",'0',0), P("=",'=',EQUALS), P("+",'+',ADD)
};

typedef struct { const PadKey *keys; int count, widest; int columns[7]; } Grid;
#define GRID(a,w,...) {a, sizeof a / sizeof *a, w, {__VA_ARGS__}}
static const Grid grids[] = {
    GRID(standard,5,5,4,4,4,4,4,4),
    GRID(scientific,6,6,6,6,6,6,6,5),
    GRID(programmer,6,6,6,6,6,6,5,4)
};

int pad_rows(PadMode mode) { return (unsigned)mode <= PAD_PROG ? 7 : 0; }
int pad_columns(PadMode mode, int row) { return row >= 0 && row < pad_rows(mode) ? grids[mode].columns[row] : 0; }
int pad_count(PadMode mode) { return pad_rows(mode) ? grids[mode].count : 0; }
const PadKey *pad_key(PadMode mode, int index) {
    return index >= 0 && index < pad_count(mode) ? &grids[mode].keys[index] : NULL;
}

/* Split the span plus one trailing gap at exact integer boundaries. */
static int edge(int span, int gap, int index, int count) { return (int)(((int64_t)span + gap) * index / count); }
/* Standard has a separate memory strip. Round each shared edge, never a running width. */
static int track(int span, int gap, int i, int count) {
    return (int)((((int64_t)span + gap) * i + count / 2) / count);
}

static bool standard_rect(int index, int width, int height, int dpi, PadRect *out) {
    int memory = (int)((34LL * dpi + 48) / 96);
    int gap = (int)((4LL * dpi + 48) / 96);
    int64_t min = (40LL * dpi + 95) / 96;
    if (!memory) memory = 1;
    if (width < 5 * min || width < 4 * min + 3LL * gap || height < memory + 6 * min + 5LL * gap) return false;
    if (index < 5) {
        int left = track(width, 0, index, 5);
        *out = (PadRect){left, 0, track(width, 0, index + 1, 5) - left, memory};
        return true;
    }
    int col = (index - 5) % 4, row = (index - 5) / 4, grid = height - memory;
    int x = track(width, gap, col, 4), y = memory + track(grid, gap, row, 6);
    int right = col == 3 ? width : track(width, gap, col + 1, 4) - gap;
    int bottom = row == 5 ? height : memory + track(grid, gap, row + 1, 6) - gap;
    *out = (PadRect){x, y, right - x, bottom - y};
    return true;
}

bool pad_rect(PadMode mode, int index, int width, int height, int dpi, PadRect *out) {
    if (!out || !pad_key(mode, index) || dpi <= 0) return false;
    if (mode == PAD_STD) return standard_rect(index, width, height, dpi, out);
    int gap = (int)(((int64_t)dpi * 2 + 48) / 96);
    int64_t minimum = ((int64_t)dpi * 40 + 95) / 96;
    int rows = pad_rows(mode);
    if (width < (minimum + gap) * grids[mode].widest - gap || height < (minimum + gap) * rows - gap) return false;
    int row = 0;
    while (index >= grids[mode].columns[row])
        index -= grids[mode].columns[row++];
    int cols = grids[mode].columns[row];
    int x = edge(width, gap, index, cols), y = edge(height, gap, row, rows);
    int right = index + 1 == cols ? width : edge(width, gap, index + 1, cols) - gap;
    int bottom = row + 1 == rows ? height : edge(height, gap, row + 1, rows) - gap;
    *out = (PadRect){x, y, right - x, bottom - y};
    return true;
}
