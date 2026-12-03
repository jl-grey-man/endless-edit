// Host tests for screen.h: what is drawn, checked through a recording painter.
#include <cstdio>
#include <cstring>
#include "../screen.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

struct Box { int x, y, w, h; unsigned col; };
static Box boxes[2048]; static int nb;
static char shown[16], small[16]; static int small_x, small_y, small_scale;
struct Rec {
    static unsigned colour(int r, int g, int b) { return ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b; }
    static void box(void*, int x, int y, int w, int h, unsigned col) { if (nb < 2048) boxes[nb++] = Box{x, y, w, h, col}; }
    static void text(void*, int x, int y, const char* s, unsigned, int scale) {
        if (scale == ee::NUMBER_SCALE) { std::strcpy(shown, s); return; }
        std::strcpy(small, s); small_x = x; small_y = y; small_scale = scale;
    }
};
static const unsigned ORANGE = 0xff7a1au, WHITE = 0xffffffu, FADED = 0x6a3612u, LIT = 0x1e2126u, PLAY = 0x5a6068u, BEAT = 0x8a8d92u, MARKED = 0xffc080u;
using namespace ee;
enum { COLS = 48, CELL_W = 10 };                     // the grid at 1/16 (the start)

static int notes(Box* first) { int n = 0; for (int i = 0; i < nb; ++i) if (boxes[i].col == ORANGE && boxes[i].h == 6) { if (!n && first) *first = boxes[i]; ++n; } return n; }
static int lit(Box* first) { int n = 0; for (int i = 0; i < nb; ++i) if (boxes[i].col == LIT) { if (!n && first) *first = boxes[i]; ++n; } return n; }
static void tap(Seq& s, u32 p) { s.enter_down(p, 100); s.enter_up(); }

int main() {
    Seq s; s.clear();
    View v; v.top = 0;
    // empty: no notes, the cursor on the first step at the top left, the number 1
    nb = 0; paint_screen<Rec>(nullptr, s, v, false);
    CHECK(notes(nullptr) == 0 && std::strcmp(shown, "1") == 0);
    bool cursor = false; for (int i = 0; i < nb; ++i) cursor = cursor || (boxes[i].col == WHITE && boxes[i].w == 8 && boxes[i].x == 1 && boxes[i].y < GRID_TOP + ROW_H);
    CHECK(cursor);

    // the cursor on a bar line: that line light orange; on a beat: its dot and tick; between beats: nothing
    auto marked = [](int* bar_line) { int n = 0; for (int i = 0; i < nb; ++i) if (boxes[i].col == MARKED) { ++n; if (bar_line && boxes[i].w == 2 && boxes[i].h == 22) *bar_line = boxes[i].x; } return n; };
    int line_x = -1;
    CHECK(marked(&line_x) == 2 && line_x == 0);           // step 1: the bar line and the beat dot under it
    s.move_cursor(4);                                    // step 5: the second beat
    nb = 0; paint_screen<Rec>(nullptr, s, v, false);
    line_x = -1; CHECK(marked(&line_x) == 2 && line_x == -1);   // dot and tick, no bar line
    s.move_cursor(-3);                                   // step 2: no beat
    nb = 0; paint_screen<Rec>(nullptr, s, v, false);
    CHECK(marked(nullptr) == 0);
    s.move_cursor(-1);

    // the play mode, small at the bottom left: "last key" at the start, "all keys" after shift + the ochre knob
    CHECK(std::strcmp(small, "last key") == 0 && small_x < 10 && small_y + 7 * small_scale <= 224 && small_y > NUMBER_Y);
    { Seq md; md.clear(); md.change_mode(1); View mv; mv.top = 0; nb = 0; paint_screen<Rec>(nullptr, md, mv, false); }
    CHECK(std::strcmp(small, "all keys") == 0);
    nb = 0; paint_screen<Rec>(nullptr, s, v, false);

    // a note over three steps is ONE bar; no pitch rows: two notes of different pitch on the same row
    tap(s, 60); s.enter_down(72, 100); s.enter_tie(); s.enter_tie(); s.enter_up();
    nb = 0; paint_screen<Rec>(nullptr, s, v, false);
    CHECK(notes(nullptr) == 2);
    int y0 = -1, y1 = -2, wide = 0;
    for (int i = 0; i < nb; ++i) if (boxes[i].col == ORANGE && boxes[i].h == 6) { if (y0 < 0) y0 = boxes[i].y; else { y1 = boxes[i].y; wide = boxes[i].w; } }
    CHECK(y0 == y1);                                     // same row: no pitch
    CHECK(wide == 3 * CELL_W - 4);
    CHECK(std::strcmp(shown, "5") == 0);                 // the cursor is on step 5

    // a held note across the end of a row is split in two bars, one on each row
    Seq w; w.clear();
    for (int i = 0; i < 46; ++i) w.rest();
    w.enter_down(60, 100); for (int i = 0; i < 3; ++i) w.enter_tie(); w.enter_up();   // steps 47..50
    nb = 0; paint_screen<Rec>(nullptr, w, v, false);
    CHECK(notes(nullptr) == 2);
    // every row shown is whole: three bars each, a bar line at each ("a last row of only 2 bars is ugly")
    int lines = 0; for (int i = 0; i < nb; ++i) lines += boxes[i].col == WHITE && boxes[i].w == 2;
    CHECK(lines == 9);
    // playing shows the step playing
    Seq p; p.clear(); tap(p, 60); tap(p, 62); tap(p, 64);
    p.play_down(60); Event out[EVENTS_MOST]; for (int i = 0; i < PULSES_SIXTEENTH + 1; ++i) p.pulse(out);
    nb = 0; paint_screen<Rec>(nullptr, p, v, false);
    CHECK(std::strcmp(shown, "2") == 0);

    // the sequence's own steps on a lighter ground, as long as the sequence; none on an empty one
    Seq g; g.clear(); tap(g, 60); g.rest(); g.rest();
    View gv; gv.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, g, gv, false);
    CHECK(lit(nullptr) == 1);
    Box gb; lit(&gb); CHECK(gb.x == 0 && gb.w == 3 * CELL_W);
    // a note on bar 7 (step 97): the ground grows to it, over whole rows; the rows follow the cursor
    g.move_cursor(96 - 3); tap(g, 62);                   // the cursor now on step 98, the third row
    nb = 0; paint_screen<Rec>(nullptr, g, gv, false);
    CHECK(gv.top == 0 && lit(nullptr) == 3);
    // past bar 9: the rows move up one, the first leaves the screen
    g.move_cursor(3 * COLS - (int)g.cursor);             // the first step of bar 10, the fourth row
    nb = 0; paint_screen<Rec>(nullptr, g, gv, false);
    CHECK(gv.top == 1 && std::strcmp(shown, "145") == 0);
    Box nb0; CHECK(notes(&nb0) == 1 && nb0.y < GRID_TOP + 2 * ROW_H && nb0.y > GRID_TOP + ROW_H);   // bar 7 now on the second row
    bool low = false; for (int i = 0; i < nb; ++i) low = low || (boxes[i].col == WHITE && boxes[i].w == 8 && boxes[i].y > GRID_TOP + 2 * ROW_H);
    CHECK(low);                                          // the cursor on the last row shown
    g.move_cursor(-1000);                                // back to the start: the rows move back
    nb = 0; paint_screen<Rec>(nullptr, g, gv, false);
    CHECK(gv.top == 0);
    // a picked-up note: dimmed where it stands, white where it would go
    Seq m; m.clear(); m.enter_down(60, 100); m.enter_tie(); m.enter_up();
    m.move_cursor(-2); m.click(); m.move_cursor(4);
    View mv; mv.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, m, mv, false);
    int dimmed = 0, ghost = 0;
    for (int i = 0; i < nb; ++i) { dimmed += boxes[i].col == FADED && boxes[i].h == 6; ghost += boxes[i].col == WHITE && boxes[i].h == 6 && boxes[i].x == 4 * CELL_W + 2; }
    CHECK(dimmed == 1 && ghost == 1 && notes(nullptr) == 0);

    // the note value 1/8: a bar is 8 steps, a row 24 steps of 20 px; still three bars a row
    Seq e8; e8.clear(); e8.change_value(-1); e8.change_value(-1);
    tap(e8, 60); tap(e8, 62);
    View ev; ev.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, e8, ev, false);
    lines = 0; for (int i = 0; i < nb; ++i) lines += boxes[i].col == WHITE && boxes[i].w == 2;
    CHECK(lines == 9);
    Box n8; notes(&n8); CHECK(n8.x == 2 && n8.w == 16);
    Box l8; lit(&l8); CHECK(l8.w == 2 * 20);
    e8.move_cursor(24 * 3 - (int)e8.cursor);             // step 73: the fourth row at 1/8
    nb = 0; paint_screen<Rec>(nullptr, e8, ev, false);
    CHECK(ev.top == 1);
    // 1/8T and 1/16T: rows of 36 and 72 steps fill the width without running over it
    for (int val = 0; val < VALUES; ++val) {
        Seq t; t.clear(); while (t.value > (u32)val) t.change_value(-1); while (t.value < (u32)val) t.change_value(1);
        View tv; tv.top = 0;
        nb = 0; paint_screen<Rec>(nullptr, t, tv, false);
        int right = 0; for (int i = 0; i < nb; ++i) if (boxes[i].x + boxes[i].w > right && boxes[i].h < 50) right = boxes[i].x + boxes[i].w;
        if (!(right <= 480 && right > 460)) std::printf("value %d: right edge %d\n", val, right);
        CHECK(right <= 480 && right > 460);
    }
    // just after a change: the value's name in place of the step number
    nb = 0; paint_screen<Rec>(nullptr, e8, ev, true);
    CHECK(std::strcmp(shown, "1/8") == 0);

    // while playing: the step playing on a light cell with a white line over it; the number is that step
    Seq pl; pl.clear(); for (int i = 0; i < 6; ++i) tap(pl, 60 + i);
    pl.move_cursor(-(int)pl.cursor);
    pl.play_down(60); for (int i = 0; i < 2 * PULSES_SIXTEENTH + 1; ++i) pl.pulse(out);   // into step 3 (index 2)
    View pv; pv.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, pl, pv, false);
    int cells = 0, over = 0;
    for (int i = 0; i < nb; ++i) {
        if (boxes[i].col == PLAY) { cells++; CHECK(boxes[i].x == 2 * CELL_W && boxes[i].w == CELL_W); }
        if (boxes[i].col == WHITE && boxes[i].h == 2 && boxes[i].w == CELL_W && boxes[i].x == 2 * CELL_W && boxes[i].y == GRID_TOP) over++;
    }
    CHECK(cells == 1 && over == 1 && std::strcmp(shown, "3") == 0);
    // the rows follow the step playing, not the cursor
    Seq lg; lg.clear(); lg.move_end(5 * COLS); lg.move_cursor(4 * COLS + 2); tap(lg, 60);   // a note on the fifth row
    lg.move_cursor(-(int)lg.cursor);
    lg.play_down(60); for (int i = 0; i < (4 * COLS + 2) * PULSES_SIXTEENTH + 1; ++i) lg.pulse(out);
    View lv; lv.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, lg, lv, false);
    CHECK(lv.top == 2);
    bool cur = false; for (int i = 0; i < nb; ++i) cur = cur || (boxes[i].col == WHITE && boxes[i].w == 8);
    CHECK(!cur);                                         // the cursor's row (the first) is not shown: no mark
    // the beats are seen under a note: a tick over each beat that is not a bar, above the note's top
    Seq bt; bt.clear(); bt.enter_down(60, 100); for (int i = 0; i < 15; ++i) bt.enter_tie(); bt.enter_up();   // a whole bar
    View bv; bv.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, bt, bv, false);
    Box whole; notes(&whole);
    int ticks = 0; for (int i = 0; i < nb; ++i) if (boxes[i].col == BEAT && boxes[i].h == 3 && boxes[i].y < GRID_TOP + ROW_H && boxes[i].x < 16 * CELL_W) { ++ticks; CHECK(boxes[i].y + 3 <= whole.y); }
    CHECK(ticks == 3);                                   // beats 2, 3, 4 (beat 1 is the bar line)
    // a chord: a taller mark, 2 px more a pitch
    Seq cd; cd.clear(); cd.enter_down(60, 100); cd.enter_down(64, 100); cd.enter_down(67, 100);
    View cv; cv.top = 0;
    nb = 0; paint_screen<Rec>(nullptr, cd, cv, false);
    int tall = 0; for (int i = 0; i < nb; ++i) tall += boxes[i].col == ORANGE && boxes[i].h == 10;
    CHECK(tall == 1);

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("ok\n");
    return 0;
}
