// Host renderer: draws the page with screen.h into a 480x224 image and writes it as PPM (to look at, 2x scaled by the
// converter). Usage: render <out.ppm> [m|s|a|b|l|p|0-5[n]] (m: a note picked up, s: scrolled, a: play mode all keys, b/l: cursor on a beat/bar line, p: playing, 0-5: that note value, n: its name shown). The 5x7 text is drawn with a tiny font (digits, / and the letters the page uses).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "../screen.h"

static unsigned char img[224][480][3];

struct HostPainter {
    static unsigned colour(int r, int g, int b) { return ((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b; }
    static void box(void*, int x, int y, int w, int h, unsigned col) {
        for (int j = y; j < y + h; ++j) for (int i = x; i < x + w; ++i) {
            if (i < 0 || j < 0 || i >= 480 || j >= 224) continue;
            img[j][i][0] = (col >> 16) & 255; img[j][i][1] = (col >> 8) & 255; img[j][i][2] = col & 255;
        }
    }
    static void text(void* c, int x, int y, const char* s, unsigned col, int scale) {
        static const char* F[10] = { "01110100011001110101110011000101110", "00100011000010000100001000010001110",
            "01110100010000100010001000100011111", "11110000010000101110000010000111110", "00010001100101010010111110001000010",
            "11111100001111000001000010000111110", "01110100001000011110100011000101110", "11111000010001000100010000100001000",
            "01110100011000101110100011000101110", "01110100011000101111000010000101110" };
        for (; *s; ++s, x += 6 * scale) {
            static const char *SLASH = "00001000010001000100010001000010000", *TEE = "11111001000010000100001000010000100";
            static const char* LETTERS = "aklesyt ";                  // small letters: the firmware's font has no capitals
            static const char* L[8] = { "00000000000111000001011111000101111", "10000100001001010100110001010010010",
                "01100001000010000100001000010001110", "00000000000111010001111111000001110", "00000000000111110000011100000111110",
                "00000000001000110001011110000101110", "01000010001110001000010000100100110",
                "00000000000000000000000000000000000" };
            const char* g = *s == '/' ? SLASH : *s == 'T' ? TEE : 0;
            for (int k = 0; !g && LETTERS[k]; ++k) if (*s == LETTERS[k]) g = L[k];
            if (!g) g = F[*s - '0'];
            for (int r = 0; r < 7; ++r) for (int k = 0; k < 5; ++k) if (g[r * 5 + k] == '1') box(c, x + k * scale, y + r * scale, scale, scale, col);
        }
    }
};

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    ee::Seq s;
    s.clear();
    // a demo sequence: single notes, a note held over 3 steps, rests, a note held across the end of row one
    const int seq[][2] = { {60,1},{62,1},{64,3},{0,0},{67,1},{0,0},{65,2},{64,1},{60,1},{0,0},{0,0},{62,4},{60,1},{64,1},{67,1},{72,6},
                           {0,0},{70,1},{69,1},{67,2},{65,1},{64,1},{62,1},{60,2} };
    for (auto& n : seq) {
        if (!n[1]) { s.rest(); continue; }
        s.enter_down((ee::u32)n[0], 100);
        for (int k = 1; k < n[1]; ++k) s.enter_tie();
        s.enter_up();
    }
    s.enter_down(60, 100); s.enter_down(64, 100); s.enter_down(67, 100); s.enter_tie(); s.enter_tie();   // a chord, 3 steps
    s.enter_up(); s.enter_up(); s.enter_up();
    for (int i = 0; i < 9; ++i) s.rest();
    s.enter_down(60, 100); for (int k = 0; k < 4; ++k) s.enter_tie(); s.enter_up();     // runs over the row end
    ee::View v; v.top = 0;
    if (argc > 2 && argv[2][0] == 'm') { s.move_cursor(-20); s.click(); s.move_cursor(6); }   // a note picked up
    if (argc > 2 && argv[2][0] == 's') s.move_cursor(200 - (int)s.cursor);                  // scrolled past bar 9
    if (argc > 2 && argv[2][0] == 'a') s.change_mode(1);                                     // play mode all keys
    if (argc > 2 && argv[2][0] == 'b') s.move_cursor(52 - (int)s.cursor);                   // cursor on a beat (step 53)
    if (argc > 2 && argv[2][0] == 'l') s.move_cursor(32 - (int)s.cursor);                   // cursor on a bar line (step 33)
    if (argc > 2 && argv[2][0] == 'p') {                                                     // playing, on step 21
        ee::Event out[ee::EVENTS_MOST];
        s.play_down(60);
        for (int i = 0; i < 20 * ee::PULSES_SIXTEENTH + 1; ++i) s.pulse(out);
    }
    bool name = false;
    if (argc > 2 && argv[2][0] >= '0' && argv[2][0] <= '5') {                                // a note value, its name shown
        while (s.value > (ee::u32)(argv[2][0] - '0')) s.change_value(-1);
        while (s.value < (ee::u32)(argv[2][0] - '0')) s.change_value(1);
        name = argv[2][1] == 'n';
    }
    ee::paint_screen<HostPainter>(nullptr, s, v, name);
    FILE* f = std::fopen(argv[1], "wb");
    std::fprintf(f, "P6\n480 224\n255\n");
    std::fwrite(img, 1, sizeof img, f);
    std::fclose(f);
    return 0;
}
