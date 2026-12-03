// endless-edit: the OP-1's endless sequencer, made editable. A level-5 pack (a sequencer of its own) started from
// upstream examples/echo (same card layout, same thread rules). The sequence's logic is seq.h, the page screen.h, the
// file store.h; the host tests drive all three. See docs/topics/endless-edit.md.
//
// As endless (TE's guide): shift + a key enters its note on the cursor and the cursor moves on at the last key's up;
// more keys pressed while it is held join it on the same step (a chord, up to 6); holding the keys and pressing > makes
// the note a step longer each time; shift + > a rest; shift + < the last step away; a key without shift plays the
// sequence while held, transposed so that its first note's lowest pitch is the key's note. Nothing plays by itself.
// The editing added here: the blue knob moves the cursor (with shift: takes away every note it lands on); shift pressed
// and let go alone takes away the note under the cursor; a click of the blue knob on a note picks it up, the knob moves
// it, a second click puts it down (seq.h). The second (ochre) knob sets the note value (1/4 .. 1/32, as endless's blue
// knob does; ours is taken by the cursor); its name shows for a moment in place of the step number. Shift + the ochre
// knob sets the play mode ("last key" / "all keys": what more keys held do), shown small at the bottom left. The third (grey)
// knob moves the end of the sequence. The arrow keys are the octave keys, 36 (<) and 37 (>) as the firmware counts its
// keys: taken only for the uses above, else they go on and shift the octave as usual.
//
// Threads (as echo): `key` and the keyboard keys, shift and the arrows in the input function may come on the audio
// thread; `tick` on the sequencer thread; the knob on the key thread. None of them writes a line. All they share is
// changed inside op1f_mask sections, and no call of the base's is made inside one. The frame function reads, writes
// the files and the lines.

#include "build_r3_card.h"
#include "seq.h"
#include "screen.h"
#include "store.h"

#define NOINLINE __attribute__((noinline))

typedef unsigned int u32;
typedef unsigned char u8;

enum { HOSTS = 2, PLACES = 128, PLACE_OF_KEY = 53, SOURCES = 2 };
enum { KEY_LEVEL_5 = 32, TICK_LEVEL_5 = 32, FRAME_LEVEL_4 = 40, INPUT_LEVEL_4 = 40, ASK = 0, FOLDER = 0, SETTLE_MS = 1000 };
enum { KEY_LEFT = 36, KEY_RIGHT = 37, KEY_SHIFT = 38, KNOB_BLUE = 0, KNOB_SECOND = 1, KNOB_THIRD = 2, CLICK_BLUE = 54, VALUE_SHOWN_MS = 1500, TURNS_MOST = 8, SAID_MOST = 32 };
enum { DID_NOTHING = 0, DID_ENTER = 1, DID_PLAY = 2 };

static const char LOG_FILE[] = "op1f/endless_edit.cpp";            // the log shows "endless_edit"
static const char FILES[HOSTS][10] = { "synth.eed", "drum.eed" };  // a sequence each, in the pack's own folder

extern "C" const Op1fCard op1f_card_endless_edit OP1F_NAMED("op1f_card_endless_edit");

// One instrument's sequence and what each key held did. Changed only inside op1f_mask sections.
struct Host {
    ee::Seq seq;
    u8 did[SOURCES][PLACES];                              // `key`'s: what the key's down did (DID_*)
    u8 sounded[SOURCES][PLACES];                          // `key`'s: the note of an entering or playing key, + 1
    u32 stops, stops_seen;                                // `run` counts its calls; `key` forgets the held keys when it sees a new count
    u32 started;
};

static Host hosts[HOSTS];
static volatile u32 shown_where, shown_how;
static volatile u32 shift_alone;                          // shift is down and nothing else has been done with it
static volatile u32 refused, seen_left, seen_right;       // notes the base refused; the arrows taken (for the log)

static struct {
    u32 started, stood, refusal_said, said;
    u32 seen[HOSTS], saved[HOSTS], changed_at[HOSTS];
    u32 said_left, said_right;
    u32 file[ee::FILE_WORDS_MOST];
    ee::Seq seq;                                          // a copy of the shown instrument's sequence, to paint or write
    ee::View view[HOSTS];                                 // the rows each instrument's page shows
    u32 value_seen[HOSTS], value_at[HOSTS], value_known[HOSTS];   // the note value last painted; when it changed
} state;

static void play(const ee::Event* out, u32 n) {
    for (u32 i = 0; i < n; ++i) {
        u32 ok = out[i].on ? op1f_note_on(&op1f_card_endless_edit, out[i].pitch, out[i].velocity, 0)
                           : op1f_note_off(&op1f_card_endless_edit, out[i].pitch, 0);
        if (!ok) ++refused;
    }
}

// ---------------------------------------------------------------- the sequencer's calls

static NOINLINE int key_down(Host* h, u32 source, u32 place, const Op1fKey* e) {
    u32 did = DID_NOTHING;
    u32 was = op1f_mask();
    if (e->shift || h->seq.entering) {                    // a key down while entering joins the chord, shift or not
        shift_alone = 0;
        if (h->seq.enter_down(e->note, e->velocity)) did = DID_ENTER;
    } else if (h->seq.play_down(e->note)) {
        did = DID_PLAY;
    }
    h->did[source][place] = (u8)did;
    h->sounded[source][place] = (u8)(did != DID_NOTHING ? e->note + 1u : 0u);
    op1f_unmask(was);
    if (did == DID_ENTER && !op1f_note_on(&op1f_card_endless_edit, e->note, e->velocity, 0)) ++refused;   // heard as it is entered
    return did != DID_NOTHING;
}

static NOINLINE void key_up(Host* h, u32 source, u32 place) {
    ee::Event out[ee::EVENTS_MOST];
    u32 n = 0, sounded = 0;
    u32 was = op1f_mask();
    u32 did = h->did[source][place], note = h->sounded[source][place];
    h->did[source][place] = DID_NOTHING;
    if (did == DID_ENTER) {
        h->seq.enter_up();
        sounded = note;
    } else if (did == DID_PLAY && note) {
        n = h->seq.play_up(note - 1u, out);
    }
    op1f_unmask(was);
    if (sounded) op1f_note_off(&op1f_card_endless_edit, sounded - 1u, 0);
    play(out, n);
}

// A key or a MIDI note. A down is taken when it enters a note or plays the sequence; its up then comes here too. A
// down that does neither (an empty sequence, a second key while entering) goes to the instrument as usual.
extern "C" int endless_edit_key(const Op1fKey* e) OP1F_NAMED("endless_edit_key");
extern "C" int endless_edit_key(const Op1fKey* e) {
    if (e->bytes < (u32)KEY_LEVEL_5 || e->host >= (u32)HOSTS || e->note > 127u) return 0;
    int place = e->key + PLACE_OF_KEY;
    if (place < 0 || place >= (int)PLACES) return 0;
    u32 source = e->from == (u32)OP1F_FROM_MIDI ? 1u : 0u;
    Host* h = &hosts[e->host];
    u32 was = op1f_mask();
    if (h->stops_seen != h->stops) {                      // a stop or a start since: the keys held before are forgotten
        h->stops_seen = h->stops;
        for (u32 i = 0; i < (u32)PLACES; ++i) { h->did[0][i] = h->did[1][i] = 0; h->sounded[0][i] = h->sounded[1][i] = 0; }
    }
    op1f_unmask(was);
    if (e->what == (u32)OP1F_DOWN) {
        if (e->velocity == 0 || e->velocity > 127u) return 0;
        return key_down(h, source, (u32)place, e);
    }
    if (e->what == (u32)OP1F_UP) key_up(h, source, (u32)place);
    return 1;
}

// Switched on, or to stop sounding: whatever plays stops; the sequence and the cursor stay. At a stop the base ends
// every note this pack left sounding once this call has come back.
extern "C" void endless_edit_run(unsigned host, unsigned how) OP1F_NAMED("endless_edit_run");
extern "C" void endless_edit_run(unsigned host, unsigned how) {
    (void)how;
    if (host >= (u32)HOSTS) return;
    Host* h = &hosts[host];
    ee::Event out[ee::EVENTS_MOST];
    u32 was = op1f_mask();
    if (!h->started) {
        h->started = 1;
        h->seq.clear();
    } else {
        h->seq.stop(out);
    }
    ++h->stops;
    op1f_unmask(was);
}

// Each pulse of the clock: the sequence plays only while a key holds it.
extern "C" void endless_edit_tick(const Op1fTick* now) OP1F_NAMED("endless_edit_tick");
extern "C" void endless_edit_tick(const Op1fTick* now) {
    if (now->bytes < (u32)TICK_LEVEL_5 || now->host >= (u32)HOSTS) return;
    Host* h = &hosts[now->host];
    ee::Event out[ee::EVENTS_MOST];
    u32 was = op1f_mask();
    if (!h->started) {
        h->started = 1;
        h->seq.clear();
    }
    u32 n = h->seq.pulse(out);
    op1f_unmask(was);
    play(out, n);
}

extern "C" void endless_edit_shown(unsigned where, unsigned how) OP1F_NAMED("endless_edit_shown");
extern "C" void endless_edit_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
}

// ---------------------------------------------------------------- the page's keys and knob

// An arrow down on the page: > with an entering key held is always a tie (never the octave); shift + > a rest;
// shift + < the last step away. Anything else is not taken: the arrow shifts the octave as usual.
static NOINLINE int arrow(Host* h, u32 right, u32 shift) {
    u32 taken = 0;
    u32 was = op1f_mask();
    if (right && h->seq.entering) {
        h->seq.enter_tie();
        taken = 1;
    } else if (right && shift) {
        h->seq.rest();
        taken = 1;
    } else if (!right && shift) {
        h->seq.delete_last();
        taken = 1;
    }
    op1f_unmask(was);
    if (taken && shift) shift_alone = 0;
    return (int)taken;
}

static NOINLINE void end_turn(Host* h, int by) {
    u32 was = op1f_mask();
    h->seq.move_end(by);
    op1f_unmask(was);
}

static NOINLINE void turn(Host* h, int dir, u32 shift) {
    u32 was = op1f_mask();
    h->seq.move_cursor(dir);
    if (shift) h->seq.remove_at_cursor();
    op1f_unmask(was);
}

static NOINLINE void value_turn(Host* h, int dir) {
    u32 was = op1f_mask();
    h->seq.change_value(dir);
    op1f_unmask(was);
}

static NOINLINE void mode_turn(Host* h, int dir) {
    u32 was = op1f_mask();
    h->seq.change_mode(dir);
    op1f_unmask(was);
}

static NOINLINE void knob_click(Host* h) {
    u32 was = op1f_mask();
    h->seq.click();
    op1f_unmask(was);
}

static NOINLINE void shift_up(Host* h) {
    u32 was = op1f_mask();
    h->seq.remove_at_cursor();
    op1f_unmask(was);
}

// Offered every key and knob event while the page is the one on the screen. The arrows and shift come on the audio
// thread: counters and the sequence only, no line.
extern "C" int endless_edit_input(const Op1fInput* e) OP1F_NAMED("endless_edit_input");
extern "C" int endless_edit_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_4) return 0;
    u32 down = e->what == (u32)OP1F_DOWN || e->what == (u32)OP1F_DOWN_SHIFT ? 1u : 0u;
    if (e->key != (u32)KEY_SHIFT && (down || e->what == (u32)OP1F_TURN)) shift_alone = 0;   // shift + anything (COM, a mode key, ...) is no shift alone
    if (!e->mine) return 0;
    Host* h = &hosts[shown_where & 1u];
    u32 shift = e->shift || e->what == (u32)OP1F_DOWN_SHIFT ? 1u : 0u;
    if (e->what == (u32)OP1F_TURN && e->key == (u32)KNOB_THIRD) {    // the end, a step a detent (at most TURNS_MOST)
        int steps = e->turn >> 10;
        if (steps > (int)TURNS_MOST) steps = TURNS_MOST;
        if (steps < -(int)TURNS_MOST) steps = -(int)TURNS_MOST;
        if (steps != 0) end_turn(h, steps);
        return 1;
    }
    if (e->what == (u32)OP1F_TURN && e->key == (u32)KNOB_SECOND) {   // one value a turn, however far; with shift the play mode
        if (e->turn >> 10 == 0) return 1;
        if (shift) mode_turn(h, e->turn < 0 ? -1 : 1);
        else value_turn(h, e->turn < 0 ? -1 : 1);
        return 1;
    }
    if (e->what == (u32)OP1F_TURN) {
        if (e->key != (u32)KNOB_BLUE) return 0;
        int steps = e->turn >> 10;                                    // 1024 a step; more than 0 one way
        int dir = steps < 0 ? -1 : 1;
        if (steps < 0) steps = -steps;
        if (steps > TURNS_MOST) steps = TURNS_MOST;
        if (shift) shift_alone = 0;
        for (int k = 0; k < steps; ++k) turn(h, dir, shift);
        return 1;
    }
    if (e->key == (u32)CLICK_BLUE) {                                 // the blue knob's click (key thread): taken, note or not
        if (e->what != (u32)OP1F_DOWN) return e->what == (u32)OP1F_UP;
        knob_click(h);
        return 1;
    }
    if (e->key == (u32)KEY_SHIFT) {
        if (down) {
            shift_alone = 1;
            return OP1F_SEEN;                                         // shift still works as shift; its up comes here too
        }
        if (e->what == (u32)OP1F_UP && shift_alone) {
            shift_alone = 0;
            shift_up(h);
        }
        return 0;
    }
    if (e->key == (u32)KEY_RIGHT || e->key == (u32)KEY_LEFT) {
        if (!down) return 1;                                          // the up of an arrow taken (an up not taken never comes)
        u32 right = e->key == (u32)KEY_RIGHT ? 1u : 0u;
        int taken = arrow(h, right, shift);
        if (taken) {
            if (right) ++seen_right; else ++seen_left;
        }
        return taken;
    }
    return 0;
}

// ---------------------------------------------------------------- the frame function's work

struct PackPainter {
    static unsigned colour(int r, int g, int b) { return OP1F_COLOUR(r, g, b); }
    static void box(void* c, int x, int y, int w, int h, unsigned col) { op1f_paint_box(c, x, y, w, h, col); }
    static void text(void* c, int x, int y, const char* s, unsigned col, int scale) { op1f_paint_text(c, x, y, s, col, scale); }
};

static NOINLINE void load_host(u32 i) {
    int got = op1f_read(&op1f_card_endless_edit, FOLDER, FILES[i], state.file, sizeof state.file);
    if (got < 0) {
        op1f_log(3, LOG_FILE, 3, "endless_edit: no %s read at the start (answer %d): an empty sequence", FILES[i], got);
        return;
    }
    if ((got & 3) || !ee::deserialize(state.file, (u32)got >> 2, state.seq)) {
        op1f_log(2, LOG_FILE, 4, "endless_edit: %s of %d bytes is not this pack's sequence: an empty one", FILES[i], got);
        return;
    }
    Host* h = &hosts[i];
    u32 was = op1f_mask();
    h->seq.copy_from(state.seq);
    h->started = 1;
    op1f_unmask(was);
    op1f_log(3, LOG_FILE, 5, "endless_edit: %s read at the start: %u steps", FILES[i], state.seq.length);
}

// A sequence that changed and has been still for a second (or whose page is gone) is written; one a frame.
static NOINLINE void save_host(u32 i, const Op1fFrame* now, u32 on_page) {
    Host* h = &hosts[i];
    u32 was = op1f_mask();
    u32 ver = h->seq.version;
    if (ver != state.seen[i]) {
        state.seen[i] = ver;
        state.changed_at[i] = now->ms;
    }
    if (ver == state.saved[i] || now->disk || (on_page && now->ms - state.changed_at[i] < (u32)SETTLE_MS)) {
        op1f_unmask(was);
        return;
    }
    state.seq.copy_from(h->seq);
    op1f_unmask(was);
    u32 words = ee::serialize(state.seq, state.file);
    int answer = op1f_write(&op1f_card_endless_edit, FOLDER, FILES[i], state.file, words << 2);
    if (answer == (int)(words << 2)) {
        state.saved[i] = ver;
        op1f_log(3, LOG_FILE, 6, "endless_edit: %s written: %u steps", FILES[i], state.seq.length);
    } else {
        op1f_log(2, LOG_FILE, 7, "endless_edit: %s could not be written (answer %d)", FILES[i], answer);   // tried again next frame
    }
}

// Which arrow key did what, on the log (to check the keys' numbers on the unit): when the counts move, at most 32 lines.
static void say_arrows() {
    u32 l = seen_left, r = seen_right;
    if ((l == state.said_left && r == state.said_right) || state.said >= (u32)SAID_MOST) return;
    state.said_left = l;
    state.said_right = r;
    ++state.said;
    op1f_log(3, LOG_FILE, 8, "endless_edit: arrows taken: key 36 (<) %u, key 37 (>) %u", l, r);
}

extern "C" void endless_edit_frame(const Op1fFrame* now) OP1F_NAMED("endless_edit_frame");
extern "C" void endless_edit_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    if (!state.started) {
        state.started = 1;
        for (u32 i = 0; i < (u32)HOSTS; ++i) load_host(i);
    }
    if (!state.stood) {
        if (op1f_page_stand_in(&op1f_card_endless_edit, ASK, 0)) {
            state.stood = 1;
            op1f_log(3, LOG_FILE, 1, "endless_edit: its page stands in for the sequencer's screen");
        } else if (!state.refusal_said) {
            state.refusal_said = 1;
            op1f_log(2, LOG_FILE, 2, "endless_edit: the base did not take its page");
        }
    }
    say_arrows();
    u32 on_page = now->page == &op1f_card_endless_edit ? 1u : 0u;
    save_host(now->frame & 1u, now, on_page);                         // one instrument a frame
    if (on_page && now->canvas != 0) {
        u32 i = shown_where & 1u;
        Host* h = &hosts[i];
        u32 was = op1f_mask();
        state.seq.copy_from(h->seq);
        op1f_unmask(was);
        if (!state.value_known[i] || state.seq.value != state.value_seen[i]) {
            if (state.value_known[i]) state.value_at[i] = now->ms | 1u;   // 0 stays "never"
            state.value_known[i] = 1;
            state.value_seen[i] = state.seq.value;
        }
        bool show_value = state.value_at[i] != 0 && now->ms - state.value_at[i] < (u32)VALUE_SHOWN_MS;
        ee::paint_screen<PackPainter>(now->canvas, state.seq, state.view[i], show_value);
    }
}
