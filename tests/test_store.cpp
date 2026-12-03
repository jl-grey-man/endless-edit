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
    CHECK(n == 4 + 5);

    Seq q; q.clear(); q.enter_down(10, 10); q.enter_up();
    CHECK(deserialize(w, n, q));
    CHECK(q.length == 5 && q.cursor == 3 && q.steps[0].kind == NOTE && q.steps[1].kind == EMPTY);
    CHECK(q.steps[2].kind == NOTE && q.steps[3].kind == TIE && q.steps[4].kind == TIE && q.steps[4].velocity == 1);
    CHECK(q.playing == 0 && q.entering == 0);

    Seq keep; keep.clear(); keep.enter_down(50, 50); keep.enter_up();
    u32 b[FILE_WORDS_MOST];
    for (u32 i = 0; i < n; ++i) b[i] = w[i];
    b[0] ^= 1;               CHECK(!deserialize(b, n, keep));     // magic
    b[0] = w[0];             CHECK(!deserialize(b, n - 1, keep)); // cut short
    b[1] = STEPS_MOST + 1;   CHECK(!deserialize(b, n, keep));     // too many steps
    b[1] = w[1]; b[2] = STEPS_MOST; CHECK(!deserialize(b, n, keep)); // cursor past the last step there is room for
    b[2] = 9; { Seq c; c.clear(); CHECK(deserialize(b, n, c) && c.cursor == 9 && c.length == 5); }   // past the end: fine
    b[2] = w[2]; b[3] = VALUES; CHECK(!deserialize(b, n, keep)); // no such note value
    b[3] = w[3]; b[6] = 2u | (64u << 8) | (1u << 16);           // a TIE behind a rest (step 2 after the rest on step 1)
    CHECK(!deserialize(b, n, keep));
    b[6] = w[6]; b[7] = 2u | (61u << 8) | (1u << 16);            // a TIE of another pitch
    CHECK(!deserialize(b, n, keep));
    b[7] = w[7]; b[4] = 1u | (60u << 8);                          // a NOTE with velocity 0
    CHECK(!deserialize(b, n, keep));
    b[4] = 3u;               CHECK(!deserialize(b, n, keep));     // no such kind
    CHECK(keep.length == 1 && keep.steps[0].pitch == 50);

    Seq e; e.clear();
    n = serialize(e, w);
    CHECK(n == 4 && deserialize(w, n, keep) && keep.length == 0 && keep.value == (u32)VALUE_START);

    // the note value is kept
    Seq v; v.clear(); v.change_value(-1); v.change_value(-1);   // 1/16 -> 1/8T -> 1/8
    n = serialize(v, w);
    CHECK(deserialize(w, n, keep) && keep.value == 1u);       // two longer than 1/16 (index 3): 1/8 (index 1)
    // a version 2 file ("EED2", no note value word) is still read, at 1/16
    u32 old[5] = { 0x32444545u, 2u, 1u, 1u | (60u << 8) | (100u << 16), 0u };
    Seq o; o.clear();
    CHECK(deserialize(old, 5, o) && o.length == 2 && o.cursor == 1 && o.value == (u32)VALUE_START && o.steps[0].pitch == 60);
    CHECK(!deserialize(old, 4, o));

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("ok\n");
    return 0;
}
