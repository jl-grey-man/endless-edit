// The sequence of endless-edit, working like the OP-1's own endless sequencer (TE's guide, "endless sequencer"),
// with editing on top. Pure logic: no firmware calls, no stdlib, nothing divided; the host tests drive it.
//
// A sequence is a row of steps, at most STEPS_MOST, as many as were entered: `length` is the sequence's own length, the
// loop played and the part shown lit. A step is empty (a rest), a NOTE, or a TIE: a TIE continues the note before it,
// so a note held over three steps is NOTE, TIE, TIE and sounds (and is drawn) as ONE note. A cursor stands on any step
// 0 to STEPS_MOST - 1, past the sequence's end too (the knob goes through bars with nothing in them); what is
// entered there makes the sequence that long, the steps between rests.
//
// Entering (shift held, as in endless):
//   a key down        its note is written on the cursor (overwriting what stood there; a note it cuts ends before it)
//   > while it is held   one more step of that note (a TIE); every > one more
//   the key up        the cursor moves on, past the note and its ties
//   shift + >         a rest on the cursor, the cursor moves on
//   shift + <         the last step taken away
// Editing (added here):
//   the blue knob     moves the cursor; with shift held, every note the cursor lands on is taken away
//   shift alone (pressed and let go with nothing else) takes away the note under the cursor
//   a click of the blue knob on a note picks it up: the knob then moves it (the cursor shows where its start goes; it
//   still plays where it stood); a second click puts it down there, over what stands there (a note it lands on ends
//   before it or is taken away). While a note is picked up nothing is entered or taken away.
// Note value (endless's "note value"; TE: "If you set 1/16, one bar in tape will be 16 notes"): how long a step is,
// one of 1/4, 1/8, 1/8T, 1/16 (the start), 1/16T, 1/32. The steps stay as they are; only their length changes. A bar is
// always four beats (the OP-1 has no other metre), so it holds 4, 8, 12, 16, 24 or 32 steps.
// Playing (no shift): a key held plays the sequence from its first step, transposed so the first note is the key's
// note; another key held as well transposes from the next note on; the last key up stops it. Nothing plays by itself.
#ifndef ENDLESS_EDIT_SEQ_H
#define ENDLESS_EDIT_SEQ_H

namespace ee {

typedef unsigned int u32;
typedef unsigned char u8;

enum { STEPS_MOST = 1024, PITCH_MOST = 127, VALUES = 6, VALUE_START = 3 /* 1/16 */, PULSES_SIXTEENTH = 24 };

// For each note value: the clock's pulses in a step (96 to a beat), the steps in a bar, its name.
inline u32 value_pulses(u32 v) { static const u8 t[VALUES] = { 96, 48, 32, 24, 16, 12 }; return t[v < (u32)VALUES ? v : (u32)VALUE_START]; }
inline u32 value_bar(u32 v) { static const u8 t[VALUES] = { 4, 8, 12, 16, 24, 32 }; return t[v < (u32)VALUES ? v : (u32)VALUE_START]; }
inline const char* value_name(u32 v) {
    static const char t[VALUES][6] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    return t[v < (u32)VALUES ? v : (u32)VALUE_START];
}
enum { EMPTY = 0, NOTE = 1, TIE = 2 };

struct Step { u8 kind, pitch, velocity, pad; };      // a TIE carries its note's pitch and velocity too
struct Event { u8 on, pitch, velocity, pad; };       // on 1 = op1f_note_on, 0 = op1f_note_off

struct Seq {
    Step steps[STEPS_MOST];
    u32 length, cursor;
    u32 entering, next;                             // a key held while entering; where the cursor goes at its up
    u32 playing, keys, pos, sub;                    // playing; keys held for playing; the step playing; the pulse in it
    int transpose, sounding;                        // the playing transposition; the pitch sounding, -1 none
    u32 version;                                    // counts every change of the steps (the pack saves when it moves)
    u32 moving, from, span;                         // a note picked up by the knob: its first step and its steps
    u32 value;                                      // the note value: an index of the tables above

    void clear() {
        for (u32 i = 0; i < (u32)STEPS_MOST; ++i) { steps[i].kind = EMPTY; steps[i].pitch = steps[i].velocity = steps[i].pad = 0; }
        length = cursor = entering = next = playing = keys = pos = sub = 0;
        moving = from = span = 0;
        value = (u32)VALUE_START;
        transpose = 0;
        sounding = -1;
        version = 0;
    }

    // ---- entering ----

    bool enter_down(u32 pitch, u32 velocity) {
        if (entering || moving || pitch > (u32)PITCH_MOST || cursor >= (u32)STEPS_MOST) return false;
        cut(cursor);
        put(cursor, NOTE, pitch, velocity);
        entering = 1;
        next = cursor + 1u;
        return true;
    }

    // > while the entering key is held: the note one step longer.
    bool enter_tie() {
        if (!entering || next >= (u32)STEPS_MOST) return false;
        const Step& n = steps[cursor];
        cut(next);
        put(next, TIE, n.pitch, n.velocity);
        ++next;
        return true;
    }

    bool enter_up() {
        if (!entering) return false;
        entering = 0;
        cursor = next;
        return true;
    }

    bool rest() {
        if (entering || moving || cursor >= (u32)STEPS_MOST) return false;
        cut(cursor);
        put(cursor, EMPTY, 0, 0);
        ++cursor;
        return true;
    }

    bool delete_last() {
        if (entering || moving || length == 0) return false;
        --length;
        steps[length].kind = EMPTY;
        if (cursor > length) cursor = length;
        ++version;
        return true;
    }

    // ---- editing ----

    // The cursor moved by `by` steps, anywhere from the first step to the last there is room for. A picked-up note
    // goes with it, as far as its whole length fits.
    bool move_cursor(int by) {
        if (entering) return false;
        int to = (int)cursor + by;
        int most = moving ? STEPS_MOST - (int)span : STEPS_MOST - 1;
        if (to < 0) to = 0;
        if (to > most) to = most;
        if ((u32)to == cursor) return false;
        cursor = (u32)to;
        return true;
    }

    // The note under the cursor taken away (its first step and its ties become rests); the steps stay.
    bool remove_at_cursor() {
        if (entering || moving || cursor >= length) return false;
        u32 s = cursor;
        while (s > 0 && steps[s].kind == TIE) --s;
        if (steps[s].kind != NOTE) return false;
        steps[s].kind = EMPTY;
        for (u32 i = s + 1u; i < length && steps[i].kind == TIE; ++i) steps[i].kind = EMPTY;
        ++version;
        return true;
    }

    // The note value one longer (by < 0) or shorter (by > 0), held inside the table. Saved with the sequence.
    bool change_value(int by) {
        int to = (int)value + (by < 0 ? -1 : by > 0 ? 1 : 0);
        if (to < 0 || to >= (int)VALUES || (u32)to == value) return false;
        value = (u32)to;
        ++version;
        return true;
    }

    // A click of the blue knob: on a note, picks it up (the cursor to its start); with a note picked up, puts it down
    // on the cursor. False when it did nothing (no note under the cursor).
    bool click() {
        if (entering) return false;
        if (moving) return drop();
        int s = note_of(cursor);
        if (s < 0) return false;
        from = (u32)s;
        span = 1;
        while (from + span < length && steps[from + span].kind == TIE) ++span;
        moving = 1;
        cursor = from;
        return true;
    }

    // ---- playing ----

    // A key down without shift. False when there is nothing to play: the key is then left to the instrument.
    bool play_down(u32 pitch) {
        int first = -1;
        for (u32 i = 0; i < length && first < 0; ++i) {
            if (steps[i].kind == NOTE) first = steps[i].pitch;
        }
        if (first < 0) return false;
        transpose = (int)pitch - first;
        ++keys;
        if (!playing) {
            playing = 1;
            pos = sub = 0;
        }
        return true;
    }

    // A playing key up. Returns how many events were written (0 or 1: the note sounding ended at the last key up).
    u32 play_up(Event* out) {
        if (keys > 0) --keys;
        if (keys > 0 || !playing) return 0;
        playing = 0;
        return end_sounding(out);
    }

    // Stop at once (the sequencer switched off): nothing sounds, the steps stay.
    u32 stop(Event* out) {
        playing = keys = 0;
        entering = 0;
        return end_sounding(out);
    }

    // One clock pulse. At the first pulse of a step: a NOTE ends what sounds and begins; a TIE goes on; a rest ends
    // what sounds. Returns how many events were written (at most 2).
    u32 pulse(Event* out) {
        if (!playing || length == 0) return 0;
        if (pos >= length) pos = 0;
        u32 n = 0;
        if (sub == 0) {
            const Step& s = steps[pos];
            if (s.kind != TIE) n = end_sounding(out);
            if (s.kind == NOTE) {
                int p = (int)s.pitch + transpose;
                if (p < 0) p = 0;
                if (p > PITCH_MOST) p = PITCH_MOST;
                out[n].on = 1; out[n].pitch = (u8)p; out[n].velocity = s.velocity; out[n].pad = 0;
                ++n;
                sounding = p;
            }
        }
        if (++sub >= value_pulses(value)) {                // >=: the value may have become shorter mid-step
            sub = 0;
            if (++pos >= length) pos = 0;
        }
        return n;
    }

    // The note a step belongs to: its first step (itself for a NOTE), or -1 for a rest.
    int note_of(u32 i) const {
        if (i >= length) return -1;
        while (i > 0 && steps[i].kind == TIE) --i;
        return steps[i].kind == NOTE ? (int)i : -1;
    }

private:
    // The picked-up note taken from where it stood and written from the cursor on: what it lands on is cut (a note
    // running into it ends before it, ties of a note it covers that run on past it become rests).
    bool drop() {
        moving = 0;
        if (cursor == from) return true;
        const u8 pitch = steps[from].pitch, velocity = steps[from].velocity;
        for (u32 i = from; i < from + span; ++i) steps[i].kind = EMPTY;
        for (u32 i = 0; i < span; ++i) {
            u32 at = cursor + i;
            if (i == 0) cut(at);
            put(at, i == 0 ? NOTE : TIE, pitch, velocity);
        }
        u32 after = cursor + span;
        for (u32 k = after; k < length && steps[k].kind == TIE; ++k) steps[k].kind = EMPTY;
        return true;
    }

    u32 end_sounding(Event* out) {
        if (sounding < 0) return 0;
        out[0].on = 0; out[0].pitch = (u8)sounding; out[0].velocity = 0; out[0].pad = 0;
        sounding = -1;
        return 1;
    }

    // Before step i is written: a note that runs on into step i ends before it (its ties from i on become rests),
    // and the ties of a note standing on i become rests.
    void cut(u32 i) {
        if (i >= length) return;
        for (u32 k = i + 1u; k < length && steps[k].kind == TIE; ++k) steps[k].kind = EMPTY;
    }

    void put(u32 i, u32 kind, u32 pitch, u32 velocity) {
        steps[i].kind = (u8)kind;
        steps[i].pitch = (u8)pitch;
        steps[i].velocity = (u8)(kind == EMPTY ? 0 : velocity < 1 ? 1 : velocity > 127 ? 127 : velocity);
        steps[i].pad = 0;
        if (i >= length) {
            for (u32 k = length; k < i; ++k) steps[k].kind = EMPTY;
            length = i + 1u;
        }
        ++version;
    }
};

}  // namespace ee

#endif
