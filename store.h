// A sequence as a file: words in the unit's own byte order, so a file is read back by the pack that wrote it.
//   word 0  "EED3"   word 1  the steps' count   word 2  the cursor   word 3  the note value (seq.h's index)
//   then a word for each step: kind | pitch << 8 | velocity << 16   (kind 0 rest, 1 note, 2 tie)
// Version 2 files ("EED2": no word 3, the steps from word 3) are still read, with the note value 1/16.
// deserialize() takes a file only whole and sound: the right magic and size, a known note value, a NOTE with a pitch
// and a velocity, a TIE only behind a NOTE or a TIE of the same pitch. Anything else is refused and the sequence given
// is left as it was.
#ifndef ENDLESS_EDIT_STORE_H
#define ENDLESS_EDIT_STORE_H

#include "seq.h"

namespace ee {

enum { FILE_MAGIC = 0x33444545u /* "EED3" */, FILE_MAGIC_2 = 0x32444545u /* "EED2" */, FILE_HEAD = 4, FILE_HEAD_2 = 3,
       FILE_WORDS_MOST = FILE_HEAD + STEPS_MOST };

// How many words were written to out (room FILE_WORDS_MOST).
inline u32 serialize(const Seq& s, u32* out) {
    out[0] = (u32)FILE_MAGIC;
    out[1] = s.length;
    out[2] = s.cursor;
    out[3] = s.value;
    for (u32 i = 0; i < s.length; ++i) {
        out[FILE_HEAD + i] = (u32)s.steps[i].kind | ((u32)s.steps[i].pitch << 8) | ((u32)s.steps[i].velocity << 16);
    }
    return (u32)FILE_HEAD + s.length;
}

inline bool deserialize(const u32* in, u32 words, Seq& out) {
    if (words < (u32)FILE_HEAD_2 || (in[0] != (u32)FILE_MAGIC && in[0] != (u32)FILE_MAGIC_2)) return false;
    const u32 head = in[0] == (u32)FILE_MAGIC ? (u32)FILE_HEAD : (u32)FILE_HEAD_2;
    if (words < head || in[1] > (u32)STEPS_MOST || words != head + in[1]) return false;
    u32 length = in[1], cursor = in[2], value = head == (u32)FILE_HEAD ? in[3] : (u32)VALUE_START;
    if (cursor >= (u32)STEPS_MOST || value >= (u32)VALUES) return false;   // the cursor may stand past the end
    const u32* step = in + head;
    for (u32 i = 0; i < length; ++i) {
        u32 w = step[i], kind = w & 255u, pitch = (w >> 8) & 255u, velocity = (w >> 16) & 255u;
        if ((w >> 24) != 0u || kind > (u32)TIE) return false;
        if (kind != (u32)EMPTY && (pitch > (u32)PITCH_MOST || velocity < 1u || velocity > 127u)) return false;
        if (kind == (u32)TIE) {
            u32 before = i > 0 ? step[i - 1] : 0u;
            if (i == 0 || (before & 255u) == (u32)EMPTY || ((before >> 8) & 255u) != pitch) return false;
        }
    }
    out.clear();
    for (u32 i = 0; i < length; ++i) {
        u32 w = step[i];
        out.steps[i].kind = (u8)(w & 255u);
        out.steps[i].pitch = (u8)((w >> 8) & 255u);
        out.steps[i].velocity = (u8)((w >> 16) & 255u);
    }
    out.length = length;
    out.cursor = cursor;
    out.value = value;
    return true;
}

}  // namespace ee

#endif
