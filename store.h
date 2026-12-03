// A sequence as a file: words in the unit's own byte order, so a file is read back by the pack that wrote it.
//   word 0  "EED5"   word 1  the steps' count   word 2  the cursor   word 3  the note value (seq.h's index)
//   word 4  the play mode (seq.h: LAST_KEY 0, ALL_KEYS 1)
//   then for each step a word kind | count << 8 (kind 0 rest, 1 note, 2 tie; count = pitches, 1-6 for a note, 0 else),
//   and for a note `count` words pitch | velocity << 8.
// Older files are still read (play mode LAST_KEY): "EED4" (as EED5 without word 4), "EED3" (as EED4's head, then a word a step: kind | pitch << 8 | velocity << 16, one pitch)
// and "EED2" (the same steps, no note value word: 1/16).
// deserialize() takes a file only whole and sound: the right magic and size, a known note value, a NOTE with 1 to 6
// pitches and velocities, a TIE only behind a NOTE or a TIE. Anything else is refused and the sequence given is left
// as it was.
#ifndef ENDLESS_EDIT_STORE_H
#define ENDLESS_EDIT_STORE_H

#include "seq.h"

namespace ee {

enum { FILE_MAGIC = 0x35444545u /* "EED5" */, FILE_MAGIC_4 = 0x34444545u /* "EED4" */, FILE_MAGIC_3 = 0x33444545u /* "EED3" */, FILE_MAGIC_2 = 0x32444545u /* "EED2" */,
       FILE_HEAD = 5, FILE_HEAD_4 = 4, FILE_HEAD_2 = 3, FILE_WORDS_MOST = FILE_HEAD + STEPS_MOST * (1 + CHORD_MOST) };

// How many words were written to out (room FILE_WORDS_MOST).
inline u32 serialize(const Seq& s, u32* out) {
    out[0] = (u32)FILE_MAGIC;
    out[1] = s.length;
    out[2] = s.cursor;
    out[3] = s.value;
    out[4] = s.mode;
    u32 at = (u32)FILE_HEAD;
    for (u32 i = 0; i < s.length; ++i) {
        const Step& st = s.steps[i];
        u32 count = st.kind == NOTE ? st.count : 0u;
        out[at++] = (u32)st.kind | (count << 8);
        for (u32 k = 0; k < count; ++k) out[at++] = (u32)st.pitch[k] | ((u32)st.velocity[k] << 8);
    }
    return at;
}

// A step read into `to`, or false when it is not sound. `before` is the kind of the step before (EMPTY for the first).
inline bool read_step(Step& to, u32 kind, u32 count, const u32* notes, u32 before) {
    if (kind > (u32)TIE) return false;
    if (kind == (u32)NOTE ? (count < 1u || count > (u32)CHORD_MOST) : count != 0u) return false;
    if (kind == (u32)TIE && before == (u32)EMPTY) return false;
    to.kind = (u8)kind; to.count = (u8)count; to.pad[0] = to.pad[1] = 0;
    for (u32 k = 0; k < (u32)CHORD_MOST; ++k) to.pitch[k] = to.velocity[k] = 0;
    for (u32 k = 0; k < count; ++k) {
        u32 pitch = notes[k] & 255u, velocity = (notes[k] >> 8) & 255u;
        if ((notes[k] >> 16) != 0u || pitch > (u32)PITCH_MOST || velocity < 1u || velocity > 127u) return false;
        for (u32 j = 0; j < k; ++j) if (to.pitch[j] == pitch) return false;
        to.pitch[k] = (u8)pitch;
        to.velocity[k] = (u8)velocity;
    }
    return true;
}

// Reads into `steps` (room STEPS_MOST); false when not sound.
inline bool read_steps(const u32* in, u32 words, u32 length, bool old, Step* steps) {
    u32 at = 0, before = (u32)EMPTY;
    for (u32 i = 0; i < length; ++i) {
        if (at >= words) return false;
        u32 w = in[at++], kind = w & 255u, count;
        u32 note[1];
        const u32* notes = in + at;
        if (old) {                                            // kind | pitch << 8 | velocity << 16, one pitch
            if ((w >> 24) != 0u) return false;
            count = kind == (u32)NOTE ? 1u : 0u;
            note[0] = ((w >> 8) & 255u) | (((w >> 16) & 255u) << 8);
            notes = note;
        } else {
            if ((w >> 16) != 0u) return false;
            count = (w >> 8) & 255u;
            if (count > (u32)CHORD_MOST || at + count > words) return false;
            at += count;
        }
        if (!read_step(steps[i], kind, count, notes, before)) return false;
        before = kind;
    }
    return at == words;
}

inline bool deserialize(const u32* in, u32 words, Seq& out) {
    if (words < (u32)FILE_HEAD_2) return false;
    const bool v5 = in[0] == (u32)FILE_MAGIC, v4 = in[0] == (u32)FILE_MAGIC_4, v3 = in[0] == (u32)FILE_MAGIC_3,
               v2 = in[0] == (u32)FILE_MAGIC_2;
    if (!v5 && !v4 && !v3 && !v2) return false;
    const u32 head = v5 ? (u32)FILE_HEAD : v2 ? (u32)FILE_HEAD_2 : (u32)FILE_HEAD_4;
    if (words < head || in[1] > (u32)STEPS_MOST) return false;
    u32 length = in[1], cursor = in[2], value = v2 ? (u32)VALUE_START : in[3], mode = v5 ? in[4] : (u32)LAST_KEY;
    if (cursor >= (u32)STEPS_MOST || value >= (u32)VALUES || mode >= (u32)MODES) return false;   // the cursor may stand past the end
    static Step read[STEPS_MOST];                             // read whole first: `out` stays as it was if refused
    if (!read_steps(in + head, words - head, length, v3 || v2, read)) return false;
    out.clear();
    for (u32 i = 0; i < length; ++i) copy_step(out.steps[i], read[i]);
    out.length = length;
    out.cursor = cursor;
    out.value = value;
    out.mode = mode;
    return true;
}

}  // namespace ee

#endif
