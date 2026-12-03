// The page, drawn through a Painter so the pack (op1f_paint_*) and the host renderer (tests/render.cpp) run the same
// code. 480x224, no pitch anywhere: the steps in rows of three bars (a bar is four beats: 16 steps at 1/16, 8 at 1/8,
// 12 at 1/8T, ...), read like text from the top left, ROWS rows at a time. The rows follow the cursor: when it goes
// past the last row shown, the rows move up one (the top one leaves the screen); before the first, down one. The
// sequence itself (its steps, rests included) stands on a slightly lighter ground, so its length - the loop - is seen;
// the cursor may stand past it, on unlit steps. Each step a dot (a bigger one on each beat, and a tick above the line on
// each beat, seen even under a note); a white bar line at each bar; the beat's dot and tick, or the bar line, light
// orange while the cursor is on it (to see where it is). A note an orange mark on its step (a chord a taller one: 2 px
// more a pitch), a note held over several steps ONE continuous bar; the cursor a white mark under its
// step. While the sequence plays, the step playing stands on a light cell with a white line over it, and the rows
// follow it instead of the cursor. A note picked up by the knob shows dimmed where it stands and white where it would
// be put down. Under the rows the big step number: the step playing while the sequence plays, else the cursor's (from
// 1, as endless counts); for a moment after the note value changed, its name. At the bottom left, small, the play
// mode ("last key" or "all keys").
//
// A Painter provides: static void box(void* c, int x, int y, int w, int h, unsigned colour);
//                     static void text(void* c, int x, int y, const char* s, unsigned colour, int scale);
//                     static unsigned colour(int r, int g, int b);
#ifndef ENDLESS_EDIT_SCREEN_H
#define ENDLESS_EDIT_SCREEN_H

#include "seq.h"

namespace ee {

enum { ROWS = 3, BARS_PER_ROW = 3, ROW_H = 30, GRID_TOP = 16, NUMBER_SCALE = 8, NUMBER_Y = 150, SCREEN_W = 480, MODE_X = 4, MODE_Y = 206, MODE_SCALE = 2 };

inline u32 digits(char* out, u32 n) {                         // by subtraction: nothing is divided
    char d[12];
    u32 k = 0, at = 0;
    do {
        u32 tens = 0;
        while (n >= 10u) { n -= 10u; ++tens; }
        d[k++] = (char)('0' + n);
        n = tens;
    } while (n != 0u && k < sizeof d);
    while (k > 0) out[at++] = d[--k];
    out[at] = 0;
    return at;
}

// The grid for a note value: three bars a row, a step's width in 1/256 px (480 * 256 / steps in a row, from a table:
// nothing is divided on the unit).
struct Layout {
    u32 cols, bar, beat, cell_q8;
    explicit Layout(u32 value) {
        static const unsigned short q8[VALUES] = { 10240, 5120, 3413, 2560, 1706, 1280 };   // 12, 24, 36, 48, 72, 96 steps
        bar = value_bar(value);
        beat = bar >> 2;
        cols = bar * (u32)BARS_PER_ROW;
        cell_q8 = q8[value < (u32)VALUES ? value : (u32)VALUE_START];
    }
    int x(u32 col) const { return (int)((col * cell_q8) >> 8); }
    int cell() const { return (int)(cell_q8 >> 8); }
    u32 row_of(u32 step) const {                              // by subtraction
        u32 r = 0;
        while (step >= cols) { step -= cols; ++r; }
        return r;
    }
};

// Which rows are shown: kept between frames by the caller.
struct View { u32 top; };

// The rows moved so the cursor's row is shown.
inline void follow(View& v, const Layout& L, u32 cursor) {
    u32 r = L.row_of(cursor);
    if (r < v.top) v.top = r;
    if (r >= v.top + (u32)ROWS) v.top = r - (u32)ROWS + 1u;
}

// A bar `high` px high from step `at` over `span` steps, split at each row's end; only the parts on the rows shown. A
// gap of 4 px between notes on wide steps, 1 px on narrow ones.
template <class P>
void paint_span(void* c, const View& v, const Layout& L, u32 at, u32 span, int high, unsigned colour) {
    u32 r = L.row_of(at), col = at - r * L.cols;
    const int gap = L.cell() >= 10 ? 4 : 1;
    while (span > 0) {
        u32 here = L.cols - col < span ? L.cols - col : span;
        if (r >= v.top && r < v.top + (u32)ROWS) {
            int x0 = L.x(col), x1 = L.x(col + here);
            P::box(c, x0 + gap / 2, GRID_TOP + (int)(r - v.top) * ROW_H + (ROW_H - high) / 2, x1 - x0 - gap, high, colour);
        }
        span -= here;
        col = 0;
        ++r;
    }
}

// A note's mark: 6 px, 2 px more for each pitch of a chord past the first.
inline int note_high(const Step& s) { return 6 + 2 * (int)(s.count > 1 ? s.count - 1 : 0); }

// `show_value`: the note value just changed: its name in place of the step number for a moment.
template <class P>
void paint_screen(void* c, const Seq& s, View& v, bool show_value) {
    const unsigned dim = P::colour(0x33, 0x36, 0x3b), beat = P::colour(0x8a, 0x8d, 0x92), white = P::colour(0xff, 0xff, 0xff);
    const unsigned lit = P::colour(0x1e, 0x21, 0x26), lit_dim = P::colour(0x48, 0x4b, 0x50);
    const unsigned orange = P::colour(0xff, 0x7a, 0x1a), faded = P::colour(0x6a, 0x36, 0x12), play = P::colour(0x5a, 0x60, 0x68);
    const unsigned marked = P::colour(0xff, 0xc0, 0x80);         // light orange: the beat or bar the cursor is on
    const Layout L(s.value);
    const int half = L.cell() >> 1;
    const bool playing = s.playing && s.pos < s.length;
    follow(v, L, playing ? s.pos : s.cursor);
    for (int r = 0; r < ROWS; ++r) {                           // the ground, the dots and the bar lines, step by step
        u32 first = (v.top + (u32)r) * L.cols;
        int top = GRID_TOP + r * ROW_H, mid = top + ROW_H / 2;
        if (first < s.length) {
            u32 n = s.length - first < L.cols ? s.length - first : L.cols;
            P::box(c, 0, top + 2, L.x(n), ROW_H - 4, lit);
        }
        if (playing && s.pos >= first && s.pos < first + L.cols) {   // the step playing
            u32 pc = s.pos - first;
            P::box(c, L.x(pc), top + 2, L.x(pc + 1) - L.x(pc), ROW_H - 4, play);
            P::box(c, L.x(pc), top, L.x(pc + 1) - L.x(pc), 2, white);
        }
        u32 in_beat = 0, in_bar = 0;
        for (u32 col = 0; col < L.cols; ++col) {
            u32 i = first + col;
            if (i >= (u32)STEPS_MOST) break;
            int x = L.x(col);
            const bool here = i == s.cursor;                   // the cursor on a beat or a bar: its mark light orange
            if (in_beat == 0) {
                P::box(c, x + half - 2, mid - 2, 4, 4, here ? marked : beat);
                if (in_bar != 0) P::box(c, x + half - 1, mid - 12, 2, 3, here ? marked : beat);   // over a note's top: always seen
            }
            else P::box(c, x + half - 1, mid - 1, 2, 2, i < s.length ? lit_dim : dim);
            if (in_bar == 0) P::box(c, x, mid - 11, 2, 22, here ? marked : white);
            if (++in_beat == L.beat) in_beat = 0;
            if (++in_bar == L.bar) in_bar = 0;
        }
    }
    for (u32 k = 0; k < s.length; ++k) {                       // the notes: a bar from a NOTE through its TIEs
        if (s.steps[k].kind != NOTE) continue;
        u32 span = 1;
        while (k + span < s.length && s.steps[k + span].kind == TIE) ++span;
        paint_span<P>(c, v, L, k, span, note_high(s.steps[k]), s.moving && k == s.from ? faded : orange);
    }
    if (s.moving) paint_span<P>(c, v, L, s.cursor, s.span, note_high(s.steps[s.from]), white);   // where it would go
    u32 cr = L.row_of(s.cursor);                               // the cursor: a white mark under its step, if shown
    if (cr >= v.top && cr < v.top + (u32)ROWS) {
        u32 cc = s.cursor - cr * L.cols;
        int cw = L.cell() - 2 < 3 ? 3 : L.cell() - 2;
        if (cw > 8) cw = 8;
        P::box(c, L.x(cc) + half - cw / 2, GRID_TOP + (int)(cr - v.top) * ROW_H + ROW_H / 2 + 9, cw, 2, white);
    }
    char text[12];
    const char* shown = text;
    if (show_value) shown = value_name(s.value);
    else digits(text, (s.playing ? s.pos : s.cursor) + 1u);
    u32 n = 0;
    while (shown[n]) ++n;
    int wide = (6 * (int)n - 1) * NUMBER_SCALE;
    P::text(c, SCREEN_W / 2 - wide / 2, NUMBER_Y, shown, orange, NUMBER_SCALE);
    P::text(c, MODE_X, MODE_Y, mode_name(s.mode), beat, MODE_SCALE);
}

}  // namespace ee

#endif
