// Host tests for store.h.
#include <cstdio>
#include "../store.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
using namespace ee;

int main() {
    Seq s; s.clear();
    s.enter_down(60, 100); s.enter_up(); s.rest(); s.enter_down(64, 1); s.enter_tie(); s.enter_tie(); s.enter_up();
    s.move_cursor(-2);
    u32 w[FILE_WORDS_MOST];
    u32 n = serialize(s, w);
    CHECK(n == 5 + 5 + 2);                                // a head, a word a step, a word a pitch

    Seq q; q.clear(); q.enter_down(10, 10); q.enter_up();
    CHECK(deserialize(w, n, q));
    CHECK(q.length == 5 && q.cursor == 3 && q.steps[0].kind == NOTE && q.steps[1].kind == EMPTY);
    CHECK(q.steps[2].kind == NOTE && q.steps[3].kind == TIE && q.steps[4].kind == TIE && q.steps[2].velocity[0] == 1);
    CHECK(q.playing == 0 && q.entering == 0);

    Seq keep; keep.clear(); keep.enter_down(50, 50); keep.enter_up();
    u32 b[FILE_WORDS_MOST];
    for (u32 i = 0; i < n; ++i) b[i] = w[i];
    b[0] ^= 1;               CHECK(!deserialize(b, n, keep));     // magic
    b[0] = w[0];             CHECK(!deserialize(b, n - 1, keep)); // cut short
    b[n] = 0;                CHECK(!deserialize(b, n + 1, keep)); // a word too many
    b[1] = STEPS_MOST + 1;   CHECK(!deserialize(b, n, keep));     // too many steps
    b[1] = w[1]; b[2] = STEPS_MOST; CHECK(!deserialize(b, n, keep)); // cursor past the last step there is room for
    b[2] = 9; { Seq c; c.clear(); CHECK(deserialize(b, n, c) && c.cursor == 9 && c.length == 5); }   // past the end: fine
    b[2] = w[2]; b[3] = VALUES; CHECK(!deserialize(b, n, keep)); // no such note value
    b[3] = w[3]; b[4] = MODES;  CHECK(!deserialize(b, n, keep)); // no such play mode
    b[4] = w[4];
    // one-step files, each wrong in one way
    const u32 M = FILE_MAGIC;
    { u32 f[] = { M, 2, 0, 3, 0, 0, 2 };                                 CHECK(!deserialize(f, 7, keep)); }   // a TIE behind a rest
    { u32 f[] = { M, 1, 0, 3, 0, 2 };                                    CHECK(!deserialize(f, 6, keep)); }   // a TIE first
    { u32 f[] = { M, 1, 0, 3, 0, 1 };                                    CHECK(!deserialize(f, 6, keep)); }   // a NOTE of no pitch
    { u32 f[] = { M, 1, 0, 3, 0, 1u | (1u << 8), 60 };                   CHECK(!deserialize(f, 7, keep)); }   // velocity 0
    { u32 f[] = { M, 1, 0, 3, 0, 1u | (2u << 8), 60u | (9u << 8), 60u | (9u << 8) }; CHECK(!deserialize(f, 8, keep)); }   // a pitch twice
    { u32 f[] = { M, 1, 0, 3, 0, 0u | (1u << 8), 60u | (9u << 8) };      CHECK(!deserialize(f, 7, keep)); }   // a rest with a pitch
    { u32 f[] = { M, 1, 0, 3, 0, 1u | (7u << 8), 1, 2, 3, 4, 5, 6, 7 };  CHECK(!deserialize(f, 13, keep)); }  // 7 pitches
    { u32 f[] = { M, 1, 0, 3, 0, 3 };                                    CHECK(!deserialize(f, 6, keep)); }   // no such kind
    { u32 f[] = { M, 1, 0, 3, 0, 1u | (1u << 8), 200u | (9u << 8) };     CHECK(!deserialize(f, 7, keep)); }   // pitch past 127
    CHECK(keep.length == 1 && keep.steps[0].pitch[0] == 50);

    // a chord is kept whole
    Seq ch; ch.clear();
    ch.enter_down(60, 100); ch.enter_down(64, 90); ch.enter_down(67, 80); ch.enter_tie();
    ch.enter_up(); ch.enter_up(); ch.enter_up();
    n = serialize(ch, w);
    CHECK(n == 5 + 2 + 3);
    Seq cr; cr.clear();
    CHECK(deserialize(w, n, cr) && cr.length == 2 && cr.steps[0].count == 3 && cr.steps[0].pitch[2] == 67);
    CHECK(cr.steps[0].velocity[1] == 90 && cr.steps[1].kind == TIE);

    Seq e; e.clear();
    n = serialize(e, w);
    CHECK(n == 5 && deserialize(w, n, keep) && keep.length == 0 && keep.value == (u32)VALUE_START);

    // the note value is kept
    Seq v; v.clear(); v.change_value(-1); v.change_value(-1);   // 1/16 -> 1/8T -> 1/8
    n = serialize(v, w);
    CHECK(deserialize(w, n, keep) && keep.value == 1u);       // two longer than 1/16 (index 3): 1/8 (index 1)
    // the play mode is kept
    Seq pm; pm.clear(); pm.change_mode(1);
    n = serialize(pm, w);
    CHECK(w[4] == (u32)ALL_KEYS && deserialize(w, n, keep) && keep.mode == (u32)ALL_KEYS);
    // a version 4 file ("EED4": no play mode word) is still read, as LAST_KEY
    u32 v4[7] = { 0x34444545u, 2u, 1u, 2u, 1u | (1u << 8), 60u | (100u << 8), 2u };
    Seq t4; t4.clear(); t4.change_mode(1);
    CHECK(deserialize(v4, 7, t4) && t4.mode == (u32)LAST_KEY && t4.value == 2u && t4.steps[0].pitch[0] == 60 && t4.steps[1].kind == TIE);
    // a version 2 file ("EED2", no note value word) is still read, at 1/16
    u32 old[5] = { 0x32444545u, 2u, 1u, 1u | (60u << 8) | (100u << 16), 0u };
    Seq o; o.clear();
    CHECK(deserialize(old, 5, o) && o.length == 2 && o.cursor == 1 && o.value == (u32)VALUE_START && o.steps[0].pitch[0] == 60);
    CHECK(!deserialize(old, 4, o));
    // a version 3 file ("EED3": a word a step, one pitch in it) is still read
    u32 v3[6] = { 0x33444545u, 2u, 1u, 1u, 1u | (60u << 8) | (100u << 16), 2u | (60u << 8) | (100u << 16) };
    Seq t3; t3.clear();
    CHECK(deserialize(v3, 6, t3) && t3.value == 1u && t3.steps[0].count == 1 && t3.steps[0].pitch[0] == 60 && t3.steps[1].kind == TIE);

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("ok\n");
    return 0;
}
