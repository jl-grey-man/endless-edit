// The sequence of endless-edit, working like the OP-1's own endless sequencer (TE's guide, "endless sequencer"),
// with editing on top. Pure logic: no firmware calls, no stdlib, nothing divided; the host tests drive it.
//
// A sequence is a row of steps, at most STEPS_MOST: `length` is the sequence's own length, the loop played and the part
// shown lit. A step is empty (a rest), a NOTE, or a TIE: a TIE continues the note before it, so a note held over three
// steps is NOTE, TIE, TIE and sounds (and is drawn) as ONE note. A NOTE is a chord of 1 to CHORD_MOST pitches, each with
// its velocity: every key held down together while entering lands on the same step. A cursor stands on any step 0 to
// STEPS_MOST - 1, past the sequence's end too (the knob goes through bars with nothing in them); what is entered there
// makes the sequence that long, the steps between rests.
//
// Entering (shift held, as in endless):
//   a key down        its note is written on the cursor (overwriting what stood there; a note it cuts ends before it);
//                     more keys down while it is held join it on the same step (a chord)
//   > while held      one more step of that note (a TIE); every > one more
//   the last key up   the cursor moves on, past the note and its ties
//   shift + >         a rest on the cursor, the cursor moves on
//   shift + <         the last step taken away
// Editing (added here):
//   the blue knob     moves the cursor; with shift held, every note the cursor lands on is taken away
//   shift alone (pressed and let go with nothing else) takes away the note under the cursor
//   a click of the blue knob on a note picks it up: the knob then moves it (the cursor shows where its start goes; it
//   still plays where it stood); a second click puts it down there, over what stands there (a note it lands on ends
//   before it or is taken away). While a note is picked up nothing is entered or taken away.
//   the grey knob     moves the end (the length), at any time, from an empty sequence too: longer adds rests (or shows
//                     again steps a shorter end had hidden), shorter hides the steps past it. Notes taken away leave
//                     their steps: the length only changes by the end, entering past it, or shift + <.
// Note value (endless's "note value"; TE: "If you set 1/16, one bar in tape will be 16 notes"): how long a step is,
// one of 1/4, 1/8, 1/8T, 1/16 (the start), 1/16T, 1/32. The steps stay as they are; only their length changes. A bar is
// always four beats (the OP-1 has no other metre), so it holds 4, 8, 12, 16, 24 or 32 steps.
// Playing (no shift): a key held plays the sequence from its first step, transposed so the first note's lowest pitch is
// the key's note; the last key up stops it. `pos` is the step playing. Nothing plays by itself. What more keys held do
// is the play mode (Jens 2026-12-03; shift + the ochre knob), saved with the sequence:
//   LAST_KEY (the start)  the key pressed last transposes the sequence from the next note on (one sequence)
//   ALL_KEYS              every key held plays its own transposed copy, all in step, from the next note on; a key let
//                         go ends what its copy sounds. All copies share CHORD_MOST voices: past that, and a pitch that
//                         already sounds, are left out.
#ifndef ENDLESS_EDIT_SEQ_H
#define ENDLESS_EDIT_SEQ_H

namespace ee {

typedef unsigned int u32;
typedef unsigned char u8;

enum { STEPS_MOST = 1024, PITCH_MOST = 127, CHORD_MOST = 6, EVENTS_MOST = 2 * CHORD_MOST,
       VALUES = 6, VALUE_START = 3 /* 1/16 */, PULSES_SIXTEENTH = 24 };
enum { LAST_KEY = 0, ALL_KEYS = 1, MODES = 2 };

inline const char* mode_name(u32 m) { return m == (u32)ALL_KEYS ? "all keys" : "last key"; }   // small letters: the firmware's font has no capitals

// For each note value: the clock's pulses in a step (96 to a beat), the steps in a bar, its name.
inline u32 value_pulses(u32 v) { static const u8 t[VALUES] = { 96, 48, 32, 24, 16, 12 }; return t[v < (u32)VALUES ? v : (u32)VALUE_START]; }
inline u32 value_bar(u32 v) { static const u8 t[VALUES] = { 4, 8, 12, 16, 24, 32 }; return t[v < (u32)VALUES ? v : (u32)VALUE_START]; }
inline const char* value_name(u32 v) {
    static const char t[VALUES][6] = { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    return t[v < (u32)VALUES ? v : (u32)VALUE_START];
}
enum { EMPTY = 0, NOTE = 1, TIE = 2 };

// A NOTE holds `count` pitches; a TIE and a rest hold none (a TIE sounds the NOTE before it).
struct Step { u8 kind, count, pad[2]; u8 pitch[CHORD_MOST], velocity[CHORD_MOST]; };
struct Event { u8 on, pitch, velocity, pad; };       // on 1 = op1f_note_on, 0 = op1f_note_off

// A step copied field by field. Never `a = b` for a Step: it is all bytes (aligned 1), so the compiler copies it with a
// call to memcpy, which a pack does not have (open-field: no memcpy; the name is left unresolved and the call crashes).
inline void copy_step(Step& to, const Step& from) {
    to.kind = from.kind; to.count = from.count; to.pad[0] = from.pad[0]; to.pad[1] = from.pad[1];
    for (u32 i = 0; i < (u32)CHORD_MOST; ++i) { to.pitch[i] = from.pitch[i]; to.velocity[i] = from.velocity[i]; }
}

struct Seq {
    Step steps[STEPS_MOST];                         // past `length` they are kept (the end may come back over them)
    u32 length, cursor;
    u32 entering, next;                             // keys held while entering; where the cursor goes at the last up
    u32 playing, keys, pos, sub;                    // playing; keys held for playing; the step playing; the pulse in it
    int transpose;                                  // the playing transposition
    u32 sounding;                                   // how many pitches sound (in `heard`)
    u8 heard[CHORD_MOST], pad[2];
    u8 heard_by[CHORD_MOST], pad2[2];               // ALL_KEYS: the key whose copy sounds each (its pitch)
    u32 held;                                       // ALL_KEYS: the keys held (at most CHORD_MOST), their pitches and
    u8 held_pitch[CHORD_MOST], pad3[2];             //   transpositions (+ 128)
    u8 held_shift[CHORD_MOST], pad4[2];
    u32 mode;                                       // LAST_KEY or ALL_KEYS
    u32 version;                                    // counts every change of the steps (the pack saves when it moves)
    u32 moving, from, span;                         // a note picked up by the knob: its first step and its steps
    u32 value;                                      // the note value: an index of the tables above

    void clear() {
        for (u32 i = 0; i < (u32)STEPS_MOST; ++i) empty(i);
        length = cursor = entering = next = playing = keys = pos = sub = 0;
        transpose = 0;
        sounding = held = 0;
        mode = (u32)LAST_KEY;
        version = 0;
        moving = from = span = 0;
        value = (u32)VALUE_START;
    }

    // Everything but the steps past the end: what a painter or the file needs (the pack copies this under a mask).
    void copy_from(const Seq& o) {
        for (u32 i = 0; i < o.length; ++i) copy_step(steps[i], o.steps[i]);
        length = o.length; cursor = o.cursor; entering = o.entering; next = o.next;
        playing = o.playing; keys = o.keys; pos = o.pos; sub = o.sub; transpose = o.transpose;
        sounding = o.sounding; held = o.held; mode = o.mode;
        for (u32 i = 0; i < (u32)CHORD_MOST; ++i) {
            heard[i] = o.heard[i]; heard_by[i] = o.heard_by[i]; held_pitch[i] = o.held_pitch[i]; held_shift[i] = o.held_shift[i];
        }
        version = o.version; moving = o.moving; from = o.from; span = o.span; value = o.value;
    }

    // ---- entering ----

    // A key down with shift. The first key writes its note on the cursor; a key down while others are held joins the
    // chord on the same step (false when the chord is full or the pitch is in it already: the key is not taken).
    bool enter_down(u32 pitch, u32 velocity) {
        if (moving || pitch > (u32)PITCH_MOST || cursor >= (u32)STEPS_MOST) return false;
        if (entering) {
            Step& s = steps[cursor];
            if (s.count >= (u32)CHORD_MOST) return false;
            for (u32 i = 0; i < s.count; ++i) if (s.pitch[i] == pitch) return false;
            s.pitch[s.count] = (u8)pitch;
            s.velocity[s.count] = clamp_velocity(velocity);
            ++s.count;
            ++entering;
            ++version;
            return true;
        }
        cut(cursor);
        Step n;
        n.kind = NOTE; n.count = 1; n.pad[0] = n.pad[1] = 0;
        n.pitch[0] = (u8)pitch; n.velocity[0] = clamp_velocity(velocity);
        for (u32 i = 1; i < (u32)CHORD_MOST; ++i) n.pitch[i] = n.velocity[i] = 0;
        place(cursor, n);
        entering = 1;
        next = cursor + 1u;
        return true;
    }

    // > while entering keys are held: the note one step longer.
    bool enter_tie() {
        if (!entering || next >= (u32)STEPS_MOST) return false;
        cut(next);
        Step t;
        blank(t, TIE);
        place(next, t);
        ++next;
        return true;
    }

    // An entering key up: at the last one the cursor moves on.
    bool enter_up() {
        if (!entering) return false;
        if (--entering == 0) cursor = next;
        return true;
    }

    bool rest() {
        if (entering || moving || cursor >= (u32)STEPS_MOST) return false;
        cut(cursor);
        Step r;
        blank(r, EMPTY);
        place(cursor, r);
        ++cursor;
        return true;
    }

    bool delete_last() {
        if (entering || moving || length == 0) return false;
        --length;
        empty(length);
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

    // The end moved by `by` steps (the grey knob), between 0 and STEPS_MOST. Steps it comes back over are shown again
    // as they were, except a TIE that would follow nothing (its note was cut away meanwhile): that becomes a rest.
    bool move_end(int by) {
        if (entering) return false;
        int to = (int)length + by;
        if (to < 0) to = 0;
        if (to > STEPS_MOST) to = STEPS_MOST;
        if ((u32)to == length) return false;
        for (u32 k = length; k < (u32)to; ++k) {
            if (steps[k].kind == TIE && (k == 0 || steps[k - 1].kind == EMPTY)) empty(k);
        }
        length = (u32)to;
        ++version;
        return true;
    }

    // The note under the cursor taken away (its first step and its ties become rests); the steps stay.
    bool remove_at_cursor() {
        if (entering || moving || cursor >= length) return false;
        u32 s = cursor;
        while (s > 0 && steps[s].kind == TIE) --s;
        if (steps[s].kind != NOTE) return false;
        empty(s);
        for (u32 i = s + 1u; i < (u32)STEPS_MOST && steps[i].kind == TIE; ++i) empty(i);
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

    // The play mode, one way or the other (shift + the ochre knob), held inside LAST_KEY..ALL_KEYS. Saved.
    bool change_mode(int by) {
        u32 to = by < 0 ? (u32)LAST_KEY : by > 0 ? (u32)ALL_KEYS : mode;
        if (to == mode) return false;
        mode = to;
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
            if (steps[i].kind == NOTE) first = lowest(steps[i]);
        }
        if (first < 0) return false;
        transpose = (int)pitch - first;
        ++keys;
        if (held < (u32)CHORD_MOST) {                       // kept in both modes, so a mode change while playing works
            held_pitch[held] = (u8)pitch;
            held_shift[held] = (u8)(transpose + 128);
            ++held;
        }
        if (!playing) {
            playing = 1;
            pos = sub = 0;
        }
        return true;
    }

    // A playing key up (`pitch` the key's note). Returns how many events were written (room EVENTS_MOST): what sounded
    // ended at the last key up; in ALL_KEYS, what this key's copy sounded ended at once.
    u32 play_up(u32 pitch, Event* out) {
        if (keys > 0) --keys;
        bool was_held = false;
        for (u32 i = 0; i < held; ++i) {
            if (held_pitch[i] != pitch) continue;
            for (u32 k = i + 1u; k < held; ++k) { held_pitch[k - 1u] = held_pitch[k]; held_shift[k - 1u] = held_shift[k]; }
            --held;
            was_held = true;
            break;
        }
        if (!playing) return 0;
        if (keys == 0) {
            playing = 0;
            held = 0;
            return end_sounding(out);
        }
        return mode == (u32)ALL_KEYS && was_held ? end_by(pitch, out) : 0u;
    }

    // Stop at once (the sequencer switched off): nothing sounds, the steps stay.
    u32 stop(Event* out) {
        playing = keys = held = 0;
        entering = 0;
        return end_sounding(out);
    }

    // One clock pulse. At the first pulse of a step: a NOTE ends what sounds and begins its pitches; a TIE goes on; a
    // rest ends what sounds. Returns how many events were written (room EVENTS_MOST).
    u32 pulse(Event* out) {
        if (!playing) return 0;
        if (length == 0) return end_sounding(out);
        if (pos >= length) pos = 0;
        u32 n = 0;
        if (sub == 0) {
            const Step& s = steps[pos];
            if (s.kind != TIE) n = end_sounding(out);
            if (s.kind == NOTE && mode == (u32)ALL_KEYS) {
                for (u32 k = 0; k < held; ++k) n = begin(s, (int)held_shift[k] - 128, held_pitch[k], out, n);
            } else if (s.kind == NOTE) {
                n = begin(s, transpose, 0, out, n);
            }
        }
        if (++sub >= value_pulses(value)) {                 // >=: the value may have become shorter mid-step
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

    static int lowest(const Step& s) {
        int low = PITCH_MOST + 1;
        for (u32 i = 0; i < s.count; ++i) if ((int)s.pitch[i] < low) low = s.pitch[i];
        return low;
    }

private:
    static u8 clamp_velocity(u32 v) { return (u8)(v < 1 ? 1 : v > 127 ? 127 : v); }

    static void blank(Step& s, u32 kind) {
        s.kind = (u8)kind; s.count = 0; s.pad[0] = s.pad[1] = 0;
        for (u32 i = 0; i < (u32)CHORD_MOST; ++i) s.pitch[i] = s.velocity[i] = 0;
    }

    void empty(u32 i) { blank(steps[i], EMPTY); }

    // The picked-up note taken from where it stood and written from the cursor on: what it lands on is cut (a note
    // running into it ends before it, ties of a note it covers that run on past it become rests).
    bool drop() {
        moving = 0;
        if (cursor == from) return true;
        Step chord;
        copy_step(chord, steps[from]);
        for (u32 i = from; i < from + span; ++i) empty(i);
        cut(cursor);
        place(cursor, chord);
        Step t;
        blank(t, TIE);
        for (u32 i = 1; i < span; ++i) place(cursor + i, t);
        for (u32 k = cursor + span; k < (u32)STEPS_MOST && steps[k].kind == TIE; ++k) empty(k);
        return true;
    }

    // A NOTE's pitches begun, moved by `by`, for the key `by_key`: each that has a voice left and does not sound yet.
    u32 begin(const Step& s, int by, u32 by_key, Event* out, u32 n) {
        for (u32 i = 0; i < s.count && sounding < (u32)CHORD_MOST; ++i) {
            int p = (int)s.pitch[i] + by;
            if (p < 0) p = 0;
            if (p > PITCH_MOST) p = PITCH_MOST;
            bool there = false;
            for (u32 j = 0; j < sounding; ++j) there = there || heard[j] == (u8)p;
            if (there) continue;
            out[n].on = 1; out[n].pitch = (u8)p; out[n].velocity = s.velocity[i]; out[n].pad = 0;
            ++n;
            heard_by[sounding] = (u8)by_key;
            heard[sounding++] = (u8)p;
        }
        return n;
    }

    // What the copy of the key `key` sounds, ended; the rest sound on.
    u32 end_by(u32 key, Event* out) {
        u32 n = 0, kept = 0;
        for (u32 i = 0; i < sounding; ++i) {
            if (heard_by[i] == key) { out[n].on = 0; out[n].pitch = heard[i]; out[n].velocity = 0; out[n].pad = 0; ++n; continue; }
            heard[kept] = heard[i]; heard_by[kept] = heard_by[i]; ++kept;
        }
        sounding = kept;
        return n;
    }

    u32 end_sounding(Event* out) {
        u32 n = sounding;
        for (u32 i = 0; i < n; ++i) { out[i].on = 0; out[i].pitch = heard[i]; out[i].velocity = 0; out[i].pad = 0; }
        sounding = 0;
        return n;
    }

    // Before step i is written: the ties of a note standing on i become rests (a note running into i ends before it,
    // since i is overwritten). Ties past the end too, so none is left to come back by the end.
    void cut(u32 i) {
        for (u32 k = i + 1u; k < (u32)STEPS_MOST && steps[k].kind == TIE; ++k) empty(k);
    }

    // Step i written; past the end the sequence grows to it, the steps between becoming rests.
    void place(u32 i, const Step& s) {
        if (i >= length) {
            for (u32 k = length; k < i; ++k) empty(k);
            length = i + 1u;
        }
        copy_step(steps[i], s);
        ++version;
    }
};

}  // namespace ee

#endif
