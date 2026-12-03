// Host tests for seq.h, written from the user's description of endless (2026-12-03) and TE's endless guide.
#include <cstdio>
#include <string>
#include "../seq.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
using namespace ee;

static void tap(Seq& s, u32 pitch) { s.enter_down(pitch, 100); s.enter_up(); }

int main() {
    Seq s; s.clear();
    Event out[EVENTS_MOST];

    // nothing runs by itself: pulses with no key held play nothing and move nothing
    for (int i = 0; i < 500; ++i) CHECK(s.pulse(out) == 0);
    CHECK(s.cursor == 0 && s.length == 0);

    // "press and release: the note lands on 1, the step moves on to 2; press again: the note on 2, it counts on to 3"
    tap(s, 60);
    CHECK(s.length == 1 && s.steps[0].kind == NOTE && s.steps[0].pitch[0] == 60 && s.cursor == 1);
    tap(s, 62);
    CHECK(s.length == 2 && s.steps[1].pitch[0] == 62 && s.cursor == 2);

    // "hold a note and press right twice: the note over 3, 4 and 5 without a break"
    CHECK(s.enter_down(64, 90));
    CHECK(s.enter_tie() && s.enter_tie());
    CHECK(s.cursor == 2);                                  // the cursor moves at the up
    CHECK(s.enter_up() && s.cursor == 5 && s.length == 5);
    CHECK(s.steps[2].kind == NOTE && s.steps[3].kind == TIE && s.steps[4].kind == TIE && s.steps[2].pitch[0] == 64);
    CHECK(s.note_of(4) == 2 && s.note_of(3) == 2);
    CHECK(!s.enter_tie());                                 // > with no key held is no tie

    // shift + > a rest; shift + < the last step away
    CHECK(s.rest() && s.length == 6 && s.steps[5].kind == EMPTY && s.cursor == 6);
    CHECK(s.delete_last() && s.length == 5 && s.cursor == 5);

    // the cursor: moved by the knob, past the sequence's end too ("even the ones without a note"); nothing changes
    CHECK(s.move_cursor(-10) && s.cursor == 0);
    CHECK(!s.move_cursor(-1));
    CHECK(s.move_cursor(100) && s.cursor == 100 && s.length == 5);
    CHECK(s.move_cursor(5000) && s.cursor == (u32)STEPS_MOST - 1 && !s.move_cursor(1));
    s.move_cursor(-(int)STEPS_MOST); s.move_cursor(5);

    // overwriting a step inside a long note cuts the note there
    s.move_cursor(-2);                                     // on step 4 (index 3), a TIE of the long note
    tap(s, 67);
    CHECK(s.steps[2].kind == NOTE && s.steps[3].kind == NOTE && s.steps[3].pitch[0] == 67 && s.steps[4].kind == EMPTY);
    CHECK(s.cursor == 4);

    // shift alone: the note under the cursor away (the whole of a long note, wherever the cursor is on it)
    Seq t; t.clear();
    tap(t, 60); t.enter_down(62, 100); t.enter_tie(); t.enter_tie(); t.enter_up(); tap(t, 64);
    t.move_cursor(-2);                                     // on the middle TIE of the long note
    CHECK(t.remove_at_cursor());
    CHECK(t.steps[1].kind == EMPTY && t.steps[2].kind == EMPTY && t.steps[3].kind == EMPTY && t.steps[4].kind == NOTE);
    CHECK(t.length == 5);                                  // the steps stay: the timing of what follows does not move
    CHECK(!t.remove_at_cursor());                          // nothing there any more

    // shift + knob: every note the cursor lands on away
    Seq u; u.clear();
    for (int i = 0; i < 6; ++i) tap(u, 60 + i);
    u.move_cursor(-100);
    for (int i = 0; i < 3; ++i) { u.move_cursor(1); u.remove_at_cursor(); }
    CHECK(u.steps[0].kind == NOTE && u.steps[1].kind == EMPTY && u.steps[2].kind == EMPTY && u.steps[3].kind == EMPTY && u.steps[4].kind == NOTE);

    // playing: a key plays the sequence with its note as the first note; it does not move the cursor
    Seq p; p.clear();
    tap(p, 60); p.enter_down(64, 100); p.enter_tie(); p.enter_up(); p.rest(); tap(p, 67);   // C, E E, rest, G
    u32 cursor_before = p.cursor;
    CHECK(p.play_down(62));                                // D: transpose +2
    int ons = 0, first = -1, when_e = -1, when_off_e = -1, t0 = 0;
    for (; t0 < 5 * PULSES_SIXTEENTH; ++t0) {
        u32 n = p.pulse(out);
        for (u32 i = 0; i < n; ++i) {
            if (out[i].on) { ++ons; if (first < 0) first = out[i].pitch; if (out[i].pitch == 66) when_e = t0; }
            else { if (out[i].pitch == 66) when_off_e = t0; }
        }
    }
    CHECK(first == 62);                                    // the first note is the key's note
    CHECK(ons == 3);                                       // C, E (once: held over two steps), G
    CHECK(when_e == 1 * PULSES_SIXTEENTH && when_off_e == 3 * PULSES_SIXTEENTH);   // E sounds two steps, ends at the rest
    CHECK(p.cursor == cursor_before);
    // the last key up stops it and ends what sounds
    u32 n = p.play_up(62, out);
    CHECK(p.playing == 0 && n == 1 && out[0].on == 0);
    for (int i = 0; i < 100; ++i) CHECK(p.pulse(out) == 0);
    // nothing to play: the key is left to the instrument
    Seq e; e.clear();
    CHECK(!e.play_down(60));
    e.rest(); CHECK(!e.play_down(60));

    // two keys held: the second transposes, the first up does not stop it
    p.play_down(60); p.play_down(65);
    CHECK(p.transpose == 5 && p.keys == 2);
    CHECK(p.play_up(60, out) == 0 && p.playing == 1);
    p.play_up(65, out);
    CHECK(p.playing == 0);

    // full: 128 steps, then nothing more is entered
    Seq f; f.clear();
    for (int i = 0; i < STEPS_MOST; ++i) tap(f, 60);
    CHECK(f.length == (u32)STEPS_MOST && !f.enter_down(60, 100) && !f.rest());

    // a note entered past the end ("a note on bar 7"): the sequence grows to it, the steps between are rests
    Seq g; g.clear();
    tap(g, 60);
    g.move_cursor(6 * 16 - 1);                             // the first step of bar 7
    tap(g, 62);
    CHECK(g.length == 6 * 16 + 1 && g.steps[96].kind == NOTE && g.steps[50].kind == EMPTY && g.cursor == 97);
    CHECK(g.rest() && g.length == 98);

    // the knob's click: on a note picks it up, the knob moves it, a second click puts it down there
    Seq m; m.clear();
    tap(m, 60); m.enter_down(64, 90); m.enter_tie(); m.enter_tie(); m.enter_up(); tap(m, 67);   // C, E E E, G (steps 0..4)
    m.move_cursor(-3);                                     // on the middle of E
    u32 before = m.version;
    CHECK(m.click() && m.moving && m.cursor == 1 && m.span == 3);   // the cursor goes to the note's start
    CHECK(m.version == before);                            // nothing changed yet: it still plays where it stood
    CHECK(!m.enter_down(70, 100) && !m.rest() && !m.delete_last() && !m.remove_at_cursor());
    m.move_cursor(8);                                      // E to steps 9..11, past the end
    CHECK(m.click() && !m.moving);
    CHECK(m.steps[1].kind == EMPTY && m.steps[2].kind == EMPTY && m.steps[3].kind == EMPTY);
    CHECK(m.steps[9].kind == NOTE && m.steps[9].pitch[0] == 64 && m.steps[9].velocity[0] == 90);
    CHECK(m.steps[10].kind == TIE && m.steps[11].kind == TIE && m.length == 12);
    CHECK(m.steps[0].kind == NOTE && m.steps[4].kind == NOTE && m.steps[4].pitch[0] == 67);
    CHECK(m.version > before);
    // put down over another note: E onto step 3 covers G (step 4); the note before (C) is not touched
    m.move_cursor(1);                                      // on E's middle (step 10)
    m.click(); CHECK(m.cursor == 9);
    m.move_cursor(-6);                                     // to step 3: E over 3..5
    m.click();
    CHECK(m.steps[3].kind == NOTE && m.steps[3].pitch[0] == 64 && m.steps[4].kind == TIE && m.steps[5].kind == TIE);
    CHECK(m.steps[6].kind == EMPTY && m.steps[9].kind == EMPTY && m.steps[0].pitch[0] == 60);
    // put down inside a long note: that note ends before it, its ties beyond become rests
    Seq k; k.clear();
    k.enter_down(60, 100); for (int i = 0; i < 5; ++i) k.enter_tie(); k.enter_up(); tap(k, 70);   // C over 0..5, A# on 6
    k.move_cursor(-1); k.click();                          // on 6: A# picked up
    k.move_cursor(-4);                                     // to step 2
    k.click();
    CHECK(k.steps[0].kind == NOTE && k.steps[1].kind == TIE && k.steps[2].kind == NOTE && k.steps[2].pitch[0] == 70);
    CHECK(k.steps[3].kind == EMPTY && k.steps[5].kind == EMPTY && k.steps[6].kind == EMPTY);
    // a click on nothing does nothing; a picked-up note put back where it stood changes nothing
    Seq z; z.clear(); z.rest();
    z.move_cursor(-1); CHECK(!z.click() && !z.moving);
    tap(m, 0); m.move_cursor(-(int)m.cursor); u32 vz = m.version;
    CHECK(m.click() && m.click() && m.version == vz);
    // a picked-up note goes no further than its whole length fits
    Seq q; q.clear(); q.enter_down(60, 100); q.enter_tie(); q.enter_up();
    q.move_cursor(-2); q.click(); q.move_cursor(5000);
    CHECK(q.cursor == (u32)STEPS_MOST - 2);

    // the note value: 1/16 at the start; a step lasts its pulses (96 to a beat); the steps stay when it changes
    Seq nv; nv.clear();
    CHECK(nv.value == (u32)VALUE_START && value_pulses(nv.value) == 24 && value_bar(nv.value) == 16);
    tap(nv, 60); tap(nv, 62);
    u32 vv = nv.version;
    CHECK(nv.change_value(-1) && nv.change_value(-1) && value_pulses(nv.value) == 48 && value_bar(nv.value) == 8);   // 1/8
    CHECK(nv.version > vv && nv.length == 2 && nv.steps[1].pitch[0] == 62);
    nv.play_down(60);
    int second = -1;
    for (int t = 0; t < 200 && second < 0; ++t) { u32 k = nv.pulse(out); for (u32 i = 0; i < k; ++i) if (out[i].on && out[i].pitch == 62) second = t; }
    CHECK(second == 48);                                   // the second step begins an eighth (48 pulses) in
    nv.play_up(60, out);
    CHECK(nv.change_value(-1) && !nv.change_value(-1) && nv.value == 0u && std::string(value_name(0)) == "1/4");
    for (int i = 0; i < 10; ++i) nv.change_value(1);
    CHECK(nv.value == (u32)VALUES - 1 && value_pulses(nv.value) == 12 && value_bar(nv.value) == 32);   // 1/32
    // shortened mid-step: the step ends at once instead of running on
    Seq sh; sh.clear(); tap(sh, 60); tap(sh, 62); for (int i = 0; i < 3; ++i) sh.change_value(-1);   // 1/4
    sh.play_down(60); for (int t = 0; t < 50; ++t) sh.pulse(out);
    for (int i = 0; i < 3; ++i) sh.change_value(1);    // 1/16 while 50 pulses into a step of 96
    int at = -1;
    for (int t = 0; t < 5 && at < 0; ++t) { u32 k = sh.pulse(out); for (u32 i = 0; i < k; ++i) if (out[i].on && out[i].pitch == 62) at = t; }
    CHECK(at == 1);                                        // the pulse after: the next step

    // a chord: every key pressed while entering lands on the same step; the cursor moves on at the last key up
    Seq c; c.clear();
    CHECK(c.enter_down(60, 100) && c.enter_down(64, 90) && c.enter_down(67, 80));
    CHECK(c.length == 1 && c.steps[0].count == 3 && c.steps[0].pitch[1] == 64 && c.steps[0].velocity[2] == 80);
    CHECK(!c.enter_down(64, 50));                          // the same pitch again: not taken
    CHECK(c.enter_tie() && c.length == 2 && c.steps[1].kind == TIE);   // the whole chord held a step longer
    CHECK(c.enter_up() && c.cursor == 0 && c.enter_up() && c.cursor == 0);
    CHECK(c.enter_up() && c.cursor == 2 && !c.enter_up());
    for (u32 i = 0; i < 3; ++i) c.enter_down(70 + i, 100);
    for (u32 i = 0; i < 3; ++i) CHECK(c.enter_down(80 + i, 100) == (i < 3));
    CHECK(!c.enter_down(90, 100) && c.steps[2].count == (u32)CHORD_MOST);   // six at most
    for (int i = 0; i < CHORD_MOST; ++i) c.enter_up();
    CHECK(c.cursor == 3 && c.entering == 0);
    // a chord plays all its pitches together and ends them together; transposed from its lowest pitch
    Seq cp; cp.clear();
    cp.enter_down(64, 100); cp.enter_down(60, 100); cp.enter_down(67, 100); cp.enter_up(); cp.enter_up(); cp.enter_up();
    cp.rest();
    CHECK(cp.play_down(62));                               // D: +2 from the chord's lowest, C
    u32 k0 = cp.pulse(out);
    CHECK(k0 == 3 && out[0].on && out[0].pitch == 66 && out[1].pitch == 62 && out[2].pitch == 69);
    for (int t = 1; t < PULSES_SIXTEENTH; ++t) CHECK(cp.pulse(out) == 0);
    u32 k1 = cp.pulse(out);                                // the rest: all three end
    CHECK(k1 == 3 && !out[0].on && !out[1].on && !out[2].on);
    CHECK(cp.play_up(62, out) == 0);
    // a chord picked up and put down moves whole
    cp.move_cursor(-(int)cp.cursor); cp.click(); cp.move_cursor(3); cp.click();
    CHECK(cp.steps[0].kind == EMPTY && cp.steps[3].kind == NOTE && cp.steps[3].count == 3 && cp.steps[3].pitch[2] == 67);

    // the end (grey knob): moves at any time, from an empty sequence too
    Seq en; en.clear();
    CHECK(en.move_end(5) && en.length == 5 && en.steps[4].kind == EMPTY && en.cursor == 0);
    CHECK(!en.move_end(-10) || en.length == 0);
    CHECK(en.length == 0 && !en.move_end(-1));
    CHECK(en.move_end(5000) && en.length == (u32)STEPS_MOST);
    // notes taken away leave their steps lit; shorter hides steps, longer shows them again
    Seq lt; lt.clear();
    tap(lt, 60); tap(lt, 62); lt.enter_down(64, 100); lt.enter_tie(); lt.enter_tie(); lt.enter_up();   // 60, 62, 64 x3
    lt.move_cursor(-(int)lt.cursor);
    for (int i = 0; i < 5; ++i) { lt.remove_at_cursor(); lt.move_cursor(1); }
    CHECK(lt.length == 5 && lt.note_of(0) < 0 && lt.note_of(4) < 0);
    Seq hd; hd.clear();
    tap(hd, 60); hd.enter_down(64, 100); hd.enter_tie(); hd.enter_tie(); hd.enter_up();   // 60, 64 over 1..3
    CHECK(hd.move_end(-3) && hd.length == 1);
    u32 vh = hd.version;
    CHECK(hd.move_end(3) && hd.length == 4 && hd.steps[1].kind == NOTE && hd.steps[3].kind == TIE && hd.version > vh);
    // a TIE whose note was cut away while hidden does not come back as a tie
    hd.move_end(-2);                                       // steps 2, 3 (ties of 64) hidden
    hd.move_cursor(-(int)hd.cursor + 1); hd.remove_at_cursor();   // 64 on step 1 away: its hidden ties too
    hd.move_end(2);
    CHECK(hd.steps[2].kind == EMPTY && hd.steps[3].kind == EMPTY);
    Seq or_; or_.clear(); or_.enter_down(60, 100); or_.enter_tie(); or_.enter_up();   // 60 over 0..1
    or_.move_end(-1); or_.move_cursor(-(int)or_.cursor); tap(or_, 70);  // overwrite step 0: the hidden tie goes too
    or_.move_end(1);
    CHECK(or_.steps[1].kind == EMPTY);
    // playing while the end moves: past a shorter end it starts over; at no length nothing sounds
    Seq pe; pe.clear(); tap(pe, 60); tap(pe, 62); tap(pe, 64);
    pe.play_down(60); pe.pulse(out);
    pe.move_end(-3);
    u32 ke = pe.pulse(out);
    CHECK(ke == 1 && !out[0].on && out[0].pitch == 60);

    // version moves with every change of the steps, not with the cursor or playing
    Seq v; v.clear();
    tap(v, 60); u32 v1 = v.version; CHECK(v1 > 0);
    v.move_cursor(-1); CHECK(v.version == v1);
    v.play_down(60); v.pulse(out); v.play_up(60, out); CHECK(v.version == v1);
    v.remove_at_cursor(); CHECK(v.version > v1);

    // play mode (shift + ochre knob): LAST_KEY at the start, saved as a change; ALL_KEYS: every key its own copy
    Seq am; am.clear();
    CHECK(am.mode == (u32)LAST_KEY && !am.change_mode(-1));
    u32 av = am.version;
    CHECK(am.change_mode(1) && am.mode == (u32)ALL_KEYS && am.version != av && !am.change_mode(1));
    tap(am, 60); am.enter_down(64, 100); am.enter_tie(); am.enter_up(); tap(am, 67);       // C, E E, G
    CHECK(am.play_down(60) && am.play_down(65));                 // two keys before the first pulse: both copies at once
    u32 a0 = am.pulse(out);
    CHECK(a0 == 2 && out[0].on && out[0].pitch == 60 && out[1].on && out[1].pitch == 65);
    for (int t = 1; t < PULSES_SIXTEENTH; ++t) am.pulse(out);
    u32 a1 = am.pulse(out);                                      // E: C and F end, E and A begin
    CHECK(a1 == 4 && !out[0].on && !out[1].on && out[2].pitch == 64 && out[3].pitch == 69);
    u32 a2 = am.play_up(65, out);                                // the F key let go: only its copy's A ends
    CHECK(a2 == 1 && !out[0].on && out[0].pitch == 69 && am.playing == 1 && am.sounding == 1);
    for (int t = 1; t < 2 * PULSES_SIXTEENTH; ++t) am.pulse(out);
    u32 a3 = am.pulse(out);                                      // G: only the C key's copy now
    CHECK(a3 == 2 && !out[0].on && out[0].pitch == 64 && out[1].on && out[1].pitch == 67);
    CHECK(am.play_up(60, out) == 1 && am.playing == 0 && am.held == 0);
    // the copies share six voices, and a pitch already sounding is not doubled
    Seq vm; vm.clear(); vm.change_mode(1);
    vm.enter_down(60, 100); vm.enter_down(64, 100); vm.enter_down(67, 100); vm.enter_up(); vm.enter_up(); vm.enter_up();
    vm.play_down(60); vm.play_down(64); vm.play_down(72);       // C E G, E G# B, C' E' G': E and G twice, nine wanted
    u32 v0 = vm.pulse(out);
    CHECK(v0 == (u32)CHORD_MOST && vm.sounding == (u32)CHORD_MOST);
    bool twice = false;
    for (u32 i = 0; i < v0; ++i) for (u32 j = i + 1; j < v0; ++j) twice = twice || out[i].pitch == out[j].pitch;
    CHECK(!twice);
    // LAST_KEY as before: the second key transposes, one copy
    Seq lm; lm.clear(); tap(lm, 60);
    lm.play_down(60); lm.play_down(65);
    CHECK(lm.pulse(out) == 1 && out[0].pitch == 65);

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("ok\n");
    return 0;
}
