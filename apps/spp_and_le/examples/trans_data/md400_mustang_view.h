/* The Mustang Micro Plus screen, 320 x 176, modelled on the amp's own display:
 * boxed preset number, two-line name, and one tile above each footswitch.
 *
 * The includer defines MV_FILL(x, y, w, h, color) and
 * MV_TEXT(x, y, text, length, scale, ink, background). MV_TEXT paints whole
 * 5 x 8 cells, so text of the same length can be replaced without flicker.
 * tools/preview_mustang.py draws the same code on a PC. */
#ifndef MD400_MUSTANG_VIEW_H
#define MD400_MUSTANG_VIEW_H
#include "md400_mustang.h"
#include "md400_mustang_logo.h"

#include "md400_version.h"

#define MV_SITE_1 "swampguitargear.github.io" /* the update page, on two lines */
#define MV_SITE_2 "/NEXFOOT_MMP"
#define MV_ABOUT  MUSTANG_LAYOUT_ABOUT
#define MV_BLACK  0x0000
#define MV_WHITE  0xffff
#define MV_GRAY   0x8410
#define MV_DARK   0x4208
#define MV_RED    0xf800
#define MV_BOX_X  8
#define MV_BOX_Y  26
#define MV_BOX_W  108
#define MV_BOX_H  78
#define MV_HINT_Y 106
#define MV_HINT_INK 0xad55
#define MV_LINE   4
#define MV_NAME_X 126
#define MV_TILE_Y 116
#define MV_TILE_H 56
#define MV_TILE_W 74

#define MV_LOGO_STEPS    33 /* the words, then 32 strips of the logo */
#define MV_BRAND         15 /* letters in SWAMP GUITAR GEAR */
#define MV_WELCOME_STEPS (MV_LOGO_STEPS + 3 * (MV_BRAND + 4)) /* two sweeps over the letters, the second twice as fast */

static const uint16_t mv_colors[4] = {0xfc60, 0x4d9f, 0x3f0c, 0xf6e6}; /* one per footswitch */

typedef struct {
    mustang_view_t v;
    uint8_t valid, dots, red;
} mustang_drawn_t;

static uint8_t mv_length(const char *text)
{
    uint8_t n = 0;
    while (text[n]) n++;
    return n;
}

static void mv_frame(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t t, uint16_t color)
{
    MV_FILL(x, y, w, t, color);
    MV_FILL(x, y + h - t, w, t, color);
    MV_FILL(x, y + t, t, h - 2 * t, color);
    MV_FILL(x + w - t, y + t, t, h - 2 * t, color);
}

static void mv_center(uint16_t x, uint16_t w, uint16_t y, const char *text, uint8_t scale,
                      uint16_t ink, uint16_t background)
{
    uint8_t n = mv_length(text);
    uint16_t used = (uint16_t)(n * 6 * scale - scale);
    MV_TEXT(x + (w - used) / 2, y, text, n, scale, ink, background);
}

static uint8_t mv_digits(char *out, uint8_t number)
{
    uint8_t n = 0;
    if (number >= 100) out[n++] = (char)('0' + number / 100);
    if (number >= 10) out[n++] = (char)('0' + number / 10 % 10);
    out[n++] = (char)('0' + number % 10);
    out[n] = 0;
    return n;
}

/* The amp stores two lines of 8. Names saved elsewhere may only fit if split at a space. */
static void mv_split(const char *name, char line[2][9])
{
    uint8_t n = mv_length(name), cut = 8, next = 8, i;
    while (n && name[n - 1] == ' ') n--;
    if (n > 8 && name[7] != ' ' && name[8] != ' ') {
        for (i = 8; i > 0; --i) {
            if (name[i - 1] == ' ' && n - i <= 8) { cut = (uint8_t)(i - 1); next = i; break; }
        }
    }
    while (next < n && name[next] == ' ') next++;
    memset(line, ' ', 18);
    for (i = 0; i < cut && i < n; ++i) line[0][i] = name[i];
    for (i = 0; next + i < n && i < 8; ++i) line[1][i] = name[next + i];
    line[0][8] = line[1][8] = 0;
}

static void mv_number(const mustang_view_t *v, uint8_t clear)
{
    static const uint8_t scales[4] = {0, 8, 8, 5}; /* a cell is 8 rows high: stay inside the box */
    char text[4] = "--";
    uint8_t n = 2, scale;
    if (v->link == MUSTANG_LINK_READY && v->preset < MUSTANG_PRESETS) n = mv_digits(text, (uint8_t)(v->preset + 1));
    scale = scales[n];
    if (clear) MV_FILL(MV_BOX_X + MV_LINE, MV_BOX_Y + MV_LINE, MV_BOX_W - 2 * MV_LINE, MV_BOX_H - 2 * MV_LINE, MV_BLACK);
    mv_center(MV_BOX_X, MV_BOX_W, (uint16_t)(MV_BOX_Y + (MV_BOX_H - 7 * scale) / 2 - 1), text, scale,
              v->link == MUSTANG_LINK_READY ? MV_WHITE : MV_DARK, MV_BLACK);
}

/* Tenths as "6.5" or "-25.0"; returns the length, at most 5. */
static uint8_t mv_tenths(char *to, int value)
{
    uint8_t n = 0;
    if (value < 0) { to[n++] = '-'; value = -value; }
    if (value > 999) value = 999;
    if (value >= 100) to[n++] = (char)('0' + value / 100);
    to[n++] = (char)('0' + value / 10 % 10);
    to[n++] = '.';
    to[n++] = (char)('0' + value % 10);
    return n;
}

/* "6.5" for gain (0 to 10), "-25.0 dB" for volume, "EQ 6" and its name. */
static void mv_dial(const mustang_view_t *v, char line[2][9])
{
    static const char *const names[2] = {"GAIN    ", "VOLUME  "};
    static const char *const eqs[MUSTANG_EQS] = {"FLAT    ", "BRIGHT-1", "BRIGHT-2", "LOW -1  ", "LOW -2  ",
                                                 "BRIGHT+1", "BRIGHT+2", "BASS +1 ", "BASS +2 "};
    uint8_t i = (uint8_t)(v->dial - 1), n, k;
    if (i == 1 && v->boost) i = 8; /* the volume knob sets it now */
    if (i > 7) { /* solo boost: 9 on, 10 off, 11 no room */
        mv_split(i == 8 ? "BOOST ON" : i == 9 ? "BOOST   OFF" : "ALREADY AT MAX", line);
        if (i == 8) {
            memcpy(line[1], "+       ", 9);
            n = mv_tenths(line[1] + 1, v->boost_by);
            memcpy(line[1] + 1 + n, " dB", 3);
            for (k = (uint8_t)(n + 4); k < 8; ++k) line[1][k] = ' ';
        }
        return;
    }
    if (i > 3) { /* what holding a switch did: 5 assigned, 6 volume, 7 not allowed, 8 not stored */
        mv_split(i == 4 ? "PEDAL   SET" : i == 5 ? "PEDAL:  VOLUME" : i == 6 ? "NOT FOR PEDAL" : "NOT     SAVED", line);
        return;
    }
    memcpy(line[1], "--      ", 9);
    if (i == 3) {
        uint8_t percent = (uint8_t)((v->exp * 100 + 63) / 127);
        memcpy(line[0], "PEDAL   ", 9);
        if (v->pedal) {
            const char *label = mustang_settings[(v->pedal & 63) - 1].label;
            for (k = 0; k < 6; ++k) line[0][k] = ' ';
            for (k = 0; label[k]; ++k) line[0][k] = label[k];
            if (!v->pedal_here) { memcpy(line[1], "NOT HERE", 9); return; }
        }
        memset(line[1], ' ', 8);
        n = 0;
        if (percent >= 100) line[1][n++] = '1';
        if (percent >= 10) line[1][n++] = (char)('0' + percent / 10 % 10);
        line[1][n++] = (char)('0' + percent % 10);
        line[1][n] = '%';
        return;
    }
    if (i >= 2) {
        memcpy(line[0], "EQ      ", 9);
        if (v->eq >= MUSTANG_EQS) return;
        line[0][3] = (char)('1' + v->eq);
        memcpy(line[1], eqs[v->eq], 9);
        return;
    }
    memcpy(line[0], names[i], 9);
    if (!(v->dial_known & (1u << i))) return;
    n = mv_tenths(line[1], v->dials[i]);
    for (k = n; k < 8; ++k) line[1][k] = ' ';
    if (i == 1) memcpy(line[1] + n, n <= 5 ? " dB" : "dB", n <= 5 ? 3 : 2);
}

/* "120 BPM" over "500 ms". */
static uint8_t mv_count(char *to, uint16_t value)
{
    char digits[5];
    uint8_t n = 0, i;
    do digits[n++] = (char)('0' + value % 10); while ((value /= 10) && n < 5);
    for (i = 0; i < n; ++i) to[i] = digits[n - 1 - i];
    return n;
}

static void mv_tempo(const mustang_view_t *v, char line[2][9])
{
    uint8_t n, at = v->tap_at;
    uint16_t beat, period = at == 1 ? v->mod_ms : at == 2 ? v->delay_ms : v->hall_ms;
    if (at < MUSTANG_EFFECTS && (v->tap_none & (1u << at))) { mv_split("NO TEMPOHERE", line); return; }
    beat = at < MUSTANG_EFFECTS ? (uint16_t)v->dials[at] : 0;
    if (beat < 30) { mv_split("TAP TEMPO", line); return; }
    memset(line, ' ', 18);
    n = mv_count(line[0], (uint16_t)((60000u + beat / 2) / beat));
    memcpy(line[0] + n, " BPM", 4);
    n = mv_count(line[1], period);
    memcpy(line[1] + n, " ms", 3);
    line[0][8] = line[1][8] = 0;
}

static void mv_name(const mustang_view_t *v)
{
    char line[2][9];
    uint16_t ink = v->pending ? MV_GRAY : MV_WHITE;
    if (v->link == MUSTANG_LINK_BT_OFF) mv_split("BT IS   OFF", line);
    else if (v->link == MUSTANG_LINK_SEARCH) mv_split("LOOKING FOR AMP", line);
    else if (v->layout == MUSTANG_LAYOUT_BT) {
        uint8_t i, n;
        mv_split(v->amp_lock ? "AMP     LOCKED" : "AMP     ANY AMP", line);
        for (i = 0; i < 4; ++i) {
            n = (uint8_t)(v->amp[i / 2] >> (i & 1 ? 0 : 4) & 15);
            line[0][4 + i] = (char)(n < 10 ? '0' + n : 'A' - 10 + n);
        }
    }
    else if (v->preset >= MUSTANG_PRESETS) mv_split("READING AMP", line);
    else if (v->save && v->layout != 6) mv_split(v->save == 1 ? "SAVING" : v->save == 2 ? "SAVED" : "NOT     SAVED", line);
    else if (v->dial) mv_dial(v, line);
    else if (v->layout == 6) mv_split(v->tuner_on ? "TUNER ONSEE AMP" : v->muted ? "MUTED" : "ONE     MOMENT", line);
    else if (v->layout == 7) mv_split("SAVE    CHANGES?", line);
    else if (v->layout == 9) mv_split("EXIT    EDITING?", line);
    else if (v->layout == 10 && !mustang_setting_at(v->set_model, 0, 0)) mv_split("NO SETTINGS", line);
    else if (v->layout == 2) mv_tempo(v, line);
    else mv_split(v->name[0] ? v->name : "PRESET", line);
    MV_TEXT(MV_NAME_X, MV_BOX_Y + 6, line[0], 8, 4, ink, MV_BLACK);
    MV_TEXT(MV_NAME_X, MV_BOX_Y + 42, line[1], 8, 4, ink, MV_BLACK);
}

/* A setting's value as the screen has it, and how far its bar goes in hundredths. */
static uint8_t mv_setting(char *to, int value, uint8_t unit, int *bar)
{
    uint8_t n;
    int low = mustang_units[unit].min;
    *bar = (value - low) * 100 / (mustang_units[unit].max - low);
    if (unit == MUSTANG_UNIT_S) return mv_count(to, (uint16_t)(value < 0 ? 0 : value * 10)); /* ms */
    if (unit != MUSTANG_UNIT_HZ || value >= 1000) return mv_tenths(to, unit == MUSTANG_UNIT_HZ ? value / 10 : value);
    n = mv_count(to, (uint16_t)(value < 0 ? 0 : value / 100));
    to[n++] = '.'; to[n++] = (char)('0' + value / 10 % 10); to[n++] = (char)('0' + value % 10);
    return n;
}

/* A tone knob's value and bar, drawn over the old ones so turning doesn't flicker. */
static void mv_tone(const mustang_view_t *v, uint8_t i)
{
    uint16_t x = (uint16_t)(i * 80 + 3), full = MV_TILE_W - 16, bar = 0;
    uint8_t dial = (uint8_t)(MUSTANG_DIAL_TONE + i), bit = (uint8_t)(1u << dial), n = 2, at;
    char number[6], text[6] = "     ";
    int value = v->dials[dial];
    uint8_t at_set = v->layout == 10 ? mustang_setting_at(v->set_model, v->set_page, i) : 0;
    uint16_t y = v->layout == 10 ? MV_TILE_Y + 20 : MV_TILE_Y + 27, y_bar = v->layout == 10 ? MV_TILE_Y + 37 : MV_TILE_Y + 46;
    if (v->layout == 10 && !at_set) return;
    if (v->dial_known & bit) {
        if (at_set) n = mv_setting(number, value, mustang_settings[at_set - 1].unit, &value);
        else n = mv_tenths(number, value);
        if (!at_set && dial == MUSTANG_DIAL_REVERB && v->reverb_db) value = (value - MUSTANG_REVERB_DB_MIN) / 3;
        bar = (uint16_t)(value <= 0 ? 0 : value >= 100 ? full : value * full / 100);
    } else if (v->dial_none & bit) {
        n = 3; memcpy(number, "N/A", 3);
    } else memcpy(number, "--", 2);
    at = (uint8_t)((5 - n) / 2);
    memcpy(text + at, number, n);
    /* An even length sits half a cell left of the middle. */
    MV_TEXT(x + (MV_TILE_W - 58) / 2, y, text, 5, 2,
            v->dial_known & bit ? MV_WHITE : MV_DARK, MV_BLACK);
    if (bar) MV_FILL(x + 8, y_bar, bar, 4, mv_colors[i]);
    if (bar < full) MV_FILL(x + 8 + bar, y_bar, full - bar, 4, MV_DARK);
}

/* Bits that decide how a favorite's tile looks: 1 current, 2 just stored, 4 not saved. */
static uint8_t mv_favorite_look(const mustang_view_t *v, uint8_t i)
{
    uint8_t look = v->layout == 5 ? v->favorite_edit == i :
                   v->favorites[i] < MUSTANG_PRESETS && v->favorites[i] == v->preset;
    if (v->favorite_note & (1u << i)) look |= v->favorite_failed ? 6 : 2;
    return look;
}

static void mv_favorite(const mustang_view_t *v, uint8_t i)
{
    uint16_t x = (uint16_t)(i * 80 + 3), ink, fill;
    uint8_t slot = v->favorites[i], look = mv_favorite_look(v, i), k;
    char number[4], name[MUSTANG_NAME_LEN + 1], line[2][9];
    fill = look & 1 ? mv_colors[i] : MV_BLACK;
    ink = look & 1 ? MV_BLACK : MV_WHITE;
    MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, fill);
    if (!(look & 1)) mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 2, slot < MUSTANG_PRESETS ? mv_colors[i] : MV_DARK);
    if (look & 2) {
        mv_center(x, MV_TILE_W, MV_TILE_Y + 21, look & 4 ? "ERROR" : "SAVED", 2, ink, fill);
        return;
    }
    if (slot >= MUSTANG_PRESETS) {
        mv_center(x, MV_TILE_W, MV_TILE_Y + 14, "--", 2, MV_GRAY, fill);
        mv_center(x, MV_TILE_W, MV_TILE_Y + 37, v->layout == 5 ? "TURN KNOB" : "HOLD B", 1, MV_GRAY, fill);
        return;
    }
    mv_digits(number, (uint8_t)(slot + 1));
    mv_center(x, MV_TILE_W, MV_TILE_Y + 6, number, 3, ink, fill);
    if (!v->names) return;
    memcpy(name, v->names[slot], MUSTANG_NAME_LEN);
    name[MUSTANG_NAME_LEN] = 0;
    mv_split(name, line);
    for (slot = 0; slot < 2; ++slot) {
        for (k = 8; k && line[slot][k - 1] == ' '; --k) line[slot][k - 1] = 0;
        if (k) mv_center(x, MV_TILE_W, (uint16_t)(MV_TILE_Y + 33 + slot * 10), line[slot], 1, ink, fill);
    }
}

static void mv_tile(const mustang_view_t *v, uint8_t i)
{
    static const char *const effects[4] = {"STOMP", "MOD", "DELAY", "REVERB"};
    static const char *const moves[4] = {"PREV", "NEXT", "LAST", "+10"};
    uint16_t x = (uint16_t)(i * 80 + 3), ink, fill;
    const char *state;
    char number[6];

    if (v->layout == 2) {
        uint8_t none = (v->tap_none >> i) & 1, lit = !none && i == v->tap_lit;
        uint16_t beat = (uint16_t)v->dials[i];
        fill = lit ? mv_colors[i] : MV_BLACK; ink = lit ? MV_BLACK : none ? MV_DARK : MV_WHITE;
        MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, fill);
        if (!lit) mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 2, none ? MV_DARK : mv_colors[i]);
        mv_center(x, MV_TILE_W, MV_TILE_Y + 6, effects[i], 1, ink, fill);
        if (none || beat < 30) {
            mv_center(x, MV_TILE_W, MV_TILE_Y + 25, none ? "--" : "TAP", 2, ink, fill);
            return;
        }
        number[mv_count(number, (uint16_t)((60000u + beat / 2) / beat))] = 0; /* at most 3 digits: a beat is 60 ms or more */
        mv_center(x, MV_TILE_W, MV_TILE_Y + 17, number, 2, ink, fill);
        mv_center(x, MV_TILE_W, MV_TILE_Y + 36, mustang_divisions[i ? (v->dials[4] >> (4 * (i - 1))) & 15 : MUSTANG_QUARTER].name, 2, ink, fill);
        return;
    }
    if (v->layout == 3 || v->layout == 10) {
        static const char *const tones[4] = {"BASS", "MIDDLE", "TREBLE", "REVERB"};
        uint8_t at = v->layout == 10 ? mustang_setting_at(v->set_model, v->set_page, i) : 0;
        MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, MV_BLACK);
        if (v->layout == 10) { /* what the switch does */
            static const char *const keys[4] = {"SAVE", "SAVE+EXIT", "EXIT", "BACK"};
            mv_center(x, MV_TILE_W, MV_TILE_Y + 45, keys[i], 1, MV_WHITE, MV_BLACK);
        }
        mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 1, v->layout == 10 && !at ? MV_DARK : mv_colors[i]);
        if (v->layout == 10 && !at) return;
        if (at && v->pedal == ((v->set_model ? mustang_model_effect(v->set_model) : 0) << 6 | at)) { /* the pedal has it */
            MV_FILL(x, MV_TILE_Y, MV_TILE_W, 20, mv_colors[i]);
            mv_center(x, MV_TILE_W, MV_TILE_Y + 4, mustang_settings[at - 1].label, 2, MV_BLACK, mv_colors[i]);
        } else mv_center(x, MV_TILE_W, v->layout == 10 ? MV_TILE_Y + 4 : MV_TILE_Y + 7, at ? mustang_settings[at - 1].label : tones[i], 2, mv_colors[i], MV_BLACK);
        mv_tone(v, i);
        return;
    }
    if (v->layout == 9) { /* the same places as in the settings */
        uint8_t can = i > 1 || v->swapped;
        MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, i == 3 ? mv_colors[2] : MV_BLACK);
        if (i != 3) mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 2, can ? MV_WHITE : MV_DARK);
        if (!can) return;
        mv_center(x, MV_TILE_W, MV_TILE_Y + 13, i == 3 ? "STAY" : i == 2 ? "EXIT" : "SAVE", 2, i == 3 ? MV_BLACK : MV_WHITE, i == 3 ? mv_colors[2] : MV_BLACK);
        if (i == 1) mv_center(x, MV_TILE_W, MV_TILE_Y + 32, "+EXIT", 2, MV_WHITE, MV_BLACK);
        if (i == 2 && v->swapped) mv_center(x, MV_TILE_W, MV_TILE_Y + 36, "NO SAVE", 1, MV_WHITE, MV_BLACK);
        return;
    }
    if (v->layout == MUSTANG_LAYOUT_BT) {
        static const char *const tops[4] = {"NEXT", "LOCK", "BT", "BACK"};
        uint8_t bt = v->link != MUSTANG_LINK_BT_OFF, on = i == 1 ? v->amp_lock : i == 2 && bt;
        uint8_t can = i > 1 || (i ? v->amp_lock || v->link == MUSTANG_LINK_READY : bt);
        fill = on ? mv_colors[i] : MV_BLACK; ink = on ? MV_BLACK : can ? MV_WHITE : MV_DARK;
        MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, fill);
        if (!on) mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 2, ink);
        mv_center(x, MV_TILE_W, MV_TILE_Y + (i == 3 ? 21 : 10), i || !v->amp_lock ? tops[i] : "FIND", 2, ink, fill);
        if (i != 3) mv_center(x, MV_TILE_W, MV_TILE_Y + 32, i ? (on ? "ON" : "OFF") : v->amp_lock ? "AGAIN" : "AMP", 2, ink, fill);
        return;
    }
    if (v->layout == 7) { /* A or B: yes. C or D: no. */
        if (i & 1) return;
        MV_FILL(x, MV_TILE_Y, 154, MV_TILE_H, i ? MV_BLACK : mv_colors[2]);
        if (i) mv_frame(x, MV_TILE_Y, 154, MV_TILE_H, 2, MV_WHITE);
        mv_center(x, 154, MV_TILE_Y + 18, i ? "NO" : "YES", 3, i ? MV_WHITE : MV_BLACK, i ? MV_BLACK : mv_colors[2]);
        return;
    }
    if (v->layout == 4 || v->layout == 5) { mv_favorite(v, i); return; }
    if (v->layout && v->layout != 8) {
        fill = MV_BLACK; ink = MV_WHITE;
        MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, fill);
        mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 2, MV_WHITE);
        if (i == 2 && v->previous < MUSTANG_PRESETS) {
            mv_digits(number, (uint8_t)(v->previous + 1));
            mv_center(x, MV_TILE_W, MV_TILE_Y + 10, moves[i], 2, ink, fill);
            mv_center(x, MV_TILE_W, MV_TILE_Y + 32, number, 2, ink, fill);
        } else {
            if (i == 2) ink = MV_DARK;
            mv_center(x, MV_TILE_W, MV_TILE_Y + 21, moves[i], 2, ink, fill);
        }
        return;
    }
    if (!(v->known & (1u << i))) { fill = MV_BLACK; ink = MV_DARK; state = "--"; }
    else if (v->on & (1u << i)) { fill = mv_colors[i]; ink = MV_BLACK; state = "ON"; }
    else { fill = MV_BLACK; ink = MV_GRAY; state = "OFF"; }
    MV_FILL(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, fill);
    if (fill == MV_BLACK) mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 1, MV_DARK);
    if (v->models[i] == MUSTANG_NONE) { /* nothing here to switch */
        MV_FILL(x + 1, MV_TILE_Y + 1, MV_TILE_W - 2, MV_TILE_H - 2, MV_BLACK);
        mv_frame(x, MV_TILE_Y, MV_TILE_W, MV_TILE_H, 1, MV_DARK);
        mv_center(x, MV_TILE_W, MV_TILE_Y + 10, "NO", 2, MV_DARK, MV_BLACK);
        mv_center(x, MV_TILE_W, MV_TILE_Y + 32, effects[i], 2, MV_DARK, MV_BLACK);
        return;
    }
    if (v->models[i] && v->models[i] <= MUSTANG_MODELS) {
        const char *bottom = mustang_models[v->models[i] - 1].bottom;
        mv_center(x, MV_TILE_W, MV_TILE_Y + (bottom[0] ? 5 : 13), mustang_models[v->models[i] - 1].top, 2, ink, fill);
        if (bottom[0]) mv_center(x, MV_TILE_W, MV_TILE_Y + 23, bottom, 2, ink, fill);
        mv_center(x, MV_TILE_W, MV_TILE_Y + 43, state, 1, ink, fill);
        return;
    }
    mv_center(x, MV_TILE_W, MV_TILE_Y + 10, effects[i], 2, ink, fill);
    mv_center(x, MV_TILE_W, MV_TILE_Y + 32, state, 2, ink, fill);
}

/* Five rows of the logo, starting at row y. */
static void mv_logo_rows(uint16_t left, uint16_t top, uint8_t y)
{
    uint8_t end = (uint8_t)(y + 5), x, from;
    for (; y < end; ++y) {
        const uint8_t *row = mv_logo + y * (MV_LOGO_SIZE / 8);
        for (x = 0; x < MV_LOGO_SIZE; ++x) {
            if (!(row[x / 8] & (0x80 >> (x % 8)))) continue;
            from = x;
            while (x < MV_LOGO_SIZE && (row[x / 8] & (0x80 >> (x % 8)))) x++;
            MV_FILL(left + from, top + y, x - from, 1, MV_WHITE);
        }
    }
}

/* One letter of the name, on three lines beside the logo. */
static void mv_brand(uint8_t at, uint16_t ink)
{
    uint8_t line = at < 5 ? 0 : at < 11 ? 1 : 2;
    static const uint8_t from[3] = {0, 5, 11}, left[3] = {198, 189, 207};
    if (at < MV_BRAND) MV_TEXT((uint16_t)(left[line] + (at - from[line]) * 18), 14 + 26 * line, "SWAMPGUITARGEAR" + at, 1, 3, ink, MV_BLACK);
}

/* Shown once at power-on: the logo is drawn from the top while a sound wave grows
 * beside it in the switch colors, then the switch colors run through the name. Call with 0, 1, ... MV_WELCOME_STEPS - 1. */
static void mustang_welcome_paint(uint8_t step)
{
    static const uint8_t half[16] = {4, 9, 16, 10, 20, 30, 18, 26, 32, 21, 28, 15, 22, 11, 7, 3};
    uint8_t i;
    if (!step) {
        MV_FILL(0, 0, 320, 176, MV_BLACK);
        mv_center(168, 148, 20, "WELCOME", 3, MV_WHITE, MV_BLACK);
        mv_center(168, 148, 54, "MUSTANG", 2, MV_GRAY, MV_BLACK);
        mv_center(168, 148, 74, "MICRO PLUS", 2, MV_GRAY, MV_BLACK);
        mv_center(168, 148, 91, MUSTANG_VERSION, 1, MV_HINT_INK, MV_BLACK);
    } else if (step >= MV_LOGO_STEPS) {
        step -= MV_LOGO_STEPS;
        if (!step) MV_FILL(168, 10, 148, 80, MV_BLACK);
        if (step < 2 * (MV_BRAND + 4)) {
            if (step & 1) return;
            step /= 2;
        } else step -= 2 * (MV_BRAND + 4);
        for (i = 0; i < 5; ++i) if (step >= i) mv_brand((uint8_t)(step - i), i < 4 ? mv_colors[i] : MV_WHITE);
    } else {
        mv_logo_rows(4, 8, (uint8_t)((step - 1) * 5));
        if (step & 1) return;
        i = (uint8_t)(step / 2 - 1);
        MV_FILL(171 + i * 9, 132 - half[i], 6, 2 * half[i], mv_colors[i / 4]);
    }
}

/* "TAPE DELAY     1/2" */
static void mv_settings_title(const mustang_view_t *v)
{
    char text[19] = "                  ";
    const char *top = mustang_models[v->set_model - 1].top, *bottom = mustang_models[v->set_model - 1].bottom;
    uint8_t n = mv_length(top), pages = mustang_setting_pages(v->set_model);
    memcpy(text, top, n);
    memcpy(text + n + 1, bottom, mv_length(bottom));
    if (pages > 1) { text[15] = (char)('1' + v->set_page); text[16] = '/'; text[17] = (char)('0' + pages); }
    MV_TEXT(8, 5, text, 18, 2, mv_colors[0], MV_BLACK);
}

/* On the screens where B+C works */
static uint8_t mv_boosted(const mustang_view_t *v)
{
    return v->boost && (v->layout < 2 || v->layout == 3 || v->layout == 4);
}

/* One small line above the tiles: what the controls do here. At most 53 letters. */
static const char *mv_hint(const mustang_view_t *v)
{
    static const char *const hints[11] = {
        "HOLD A MUTE  B FAVS  C TAP  D TONE  EDIT: PRESETS",
        "HOLD A MUTE  B FAVS  C TAP  D TONE  EDIT: FAVS",
        "TAP IN TIME   TURN: DIVISION   EDIT: BACK",
        "TURN: ADJUST   HOLD D: CHANGE EFFECTS   EDIT: BACK",
        "HOLD A MUTE  B FAVS  C TAP  D TONE  EDIT: EFFECTS",
        "TURN: CHOOSE PRESET   PRESS: LISTEN   EDIT: DONE",
        "",
        "EDIT: KEEP EDITING",
        "TURN: CHANGE EFFECT   PRESS: SETTINGS   EDIT: EXIT",
        "SAVE REPLACES THIS PRESET IN THE AMP",
        "TURN: ADJUST   HOLD SWITCH: PEDAL   EDIT: NEXT",
    };
    if (v->layout == MUSTANG_LAYOUT_BT)
        return v->link == MUSTANG_LINK_BT_OFF ? "PRESS C TO TURN BLUETOOTH ON" :
               v->amp_lock ? "LOCK ON: CONNECTS TO THIS AMP ONLY" : "LOCK OFF: CONNECTS TO ANY MUSTANG MICRO PLUS";
    if (v->link != MUSTANG_LINK_READY)
        return v->amp_lock ? "LOCKED TO ONE AMP    HOLD C+D: CHANGE" : "HOLD A+B: ABOUT    HOLD C+D: BLUETOOTH";
    if (v->leaving) return "KEEP HOLDING: MIDI SCREENS.  TO RETURN: OFF AND ON";
    if (mv_boosted(v)) return v->layout == 3 ? "BOOST ON    B+C: NORMAL VOLUME" : "BOOST ON    KNOB 3: HOW MUCH    B+C: NORMAL VOLUME";
    return v->layout == 9 && !v->swapped ? "NOTHING NEW TO SAVE" : hints[v->layout];
}

/* What this firmware is, and where it comes from. */
static void mv_about(void)
{
    MV_FILL(0, 0, 320, 176, MV_BLACK);
    mv_center(0, 320, 8, "NEXFOOT MMP", 3, MV_WHITE, MV_BLACK);
    mv_center(0, 320, 36, MUSTANG_VERSION, 2, mv_colors[0], MV_BLACK);
    mv_center(0, 320, 58, "BY SWAMP GUITAR GEAR", 2, MV_WHITE, MV_BLACK);
    mv_center(0, 320, 82, "BASED ON THE LIVTRA OPEN SOURCE FIRMWARE", 1, MV_HINT_INK, MV_BLACK);
    mv_center(0, 320, 94, "UNOFFICIAL: NOT FROM LIVTRA OR FENDER", 1, MV_HINT_INK, MV_BLACK);
    mv_center(0, 320, 113, "UPDATES AND MANUAL:", 1, MV_HINT_INK, MV_BLACK);
    mv_center(0, 320, 126, MV_SITE_1, 2, mv_colors[1], MV_BLACK);
    mv_center(0, 320, 143, MV_SITE_2, 2, mv_colors[1], MV_BLACK);
    mv_center(0, 320, 166, "PRESS ANY SWITCH TO GO BACK", 1, MV_HINT_INK, MV_BLACK);
}

/* Paints only what changed since the last call. Set d->valid to 0 to repaint all. */
static void mustang_view_paint(mustang_drawn_t *d, const mustang_view_t *v, uint8_t dots, uint8_t red)
{
    uint8_t all = !d->valid || d->v.layout == MV_ABOUT, i;
    uint8_t bt = v->layout == MUSTANG_LAYOUT_BT;
    uint8_t link = all || d->v.link != v->link || (d->v.layout == MUSTANG_LAYOUT_BT) != bt;
    uint8_t was = d->v.preset, is = v->preset;
    uint8_t area = (d->v.layout >= 6 || v->layout >= 6) && d->v.layout != v->layout; /* the tiles make way for a message */
    uint8_t quiet = area || (v->layout == 6 && (d->v.muted != v->muted || d->v.tuner_on != v->tuner_on));
    uint8_t head = bt ? 4 : v->layout == 5 || v->layout == 7 ? 1 : v->layout == 10 ? 3 : v->layout >= 8 ? 2 : 0;
    uint8_t head_was = d->v.layout == MUSTANG_LAYOUT_BT ? 4 : d->v.layout == 5 || d->v.layout == 7 ? 1 : d->v.layout == 10 ? 3 : d->v.layout >= 8 ? 2 : 0;
    uint8_t page = v->layout == 10 && (d->v.set_model != v->set_model || d->v.set_page != v->set_page || d->v.pedal != v->pedal);
    if (bt && (d->v.amp_lock != v->amp_lock || memcmp(d->v.amp, v->amp, sizeof(v->amp)))) page = 1;
    uint8_t tap = (d->v.layout == 2) != (v->layout == 2) || (v->layout == 2 && (d->v.tap_none != v->tap_none || d->v.dial_known != v->dial_known || d->v.tap_at != v->tap_at ||
                                       memcmp(d->v.dials, v->dials, sizeof(v->dials))));

    if (v->layout == MV_ABOUT) {
        if (!d->valid || d->v.layout != MV_ABOUT) mv_about();
        d->v = *v;
        d->valid = 1;
        return;
    }
    if (all) {
        MV_FILL(0, 0, 320, 176, MV_BLACK);
        mv_frame(MV_BOX_X, MV_BOX_Y, MV_BOX_W, MV_BOX_H, MV_LINE, MV_WHITE);
    }
    if (head == 3) { if (all || page || head_was != 3) mv_settings_title(v); }
    else if (all || head != head_was)
        MV_TEXT(8, 5, head == 1 ? "EDIT FAVOURITES   " : bt ? "BLUETOOTH         " : head ? "CHANGE EFFECTS    " : "MUSTANG MICRO PLUS", 18, 2,
                head ? mv_colors[0] : MV_GRAY, MV_BLACK);
    if (link) MV_TEXT(244, 5, "BT", 2, 2, v->link == MUSTANG_LINK_READY ? MV_WHITE : MV_DARK, MV_BLACK);
    if (all || d->dots != dots || d->red != red) {
        for (i = 0; i < 3; ++i) MV_FILL(282 + i * 11, 9, 6, 6, i < dots ? (red ? MV_RED : MV_WHITE) : MV_DARK);
    }
    if (v->memory && (all || d->v.memory != v->memory)) { /* for testing: the pedal restarts if this runs out */
        char text[8] = "MEM    ";
        mv_digits(text + 4, (uint8_t)(v->memory - 1));
        for (i = 4; i < 7; ++i) if (!text[i]) text[i] = ' ';
        MV_TEXT(272, 18, text, 7, 1, MV_GRAY, MV_BLACK);
    }
    if (link || was != is) {
        uint8_t a = was >= 99 ? 3 : was >= 9 ? 2 : 1, b = is >= 99 ? 3 : is >= 9 ? 2 : 1;
        mv_number(v, (uint8_t)(link || a != b || was >= MUSTANG_PRESETS || is >= MUSTANG_PRESETS));
    }
    if (link || was != is || tap || quiet || page || (v->layout == 2 && (d->v.delay_ms != v->delay_ms || d->v.mod_ms != v->mod_ms || d->v.hall_ms != v->hall_ms)) || d->v.pending != v->pending || d->v.dial != v->dial || d->v.save != v->save ||
        (v->dial && (d->v.dial_known != v->dial_known || d->v.eq != v->eq || d->v.exp != v->exp || d->v.pedal != v->pedal || d->v.pedal_here != v->pedal_here ||
                     d->v.boost_by != v->boost_by || memcmp(d->v.dials, v->dials, sizeof(v->dials)))) ||
        memcmp(d->v.name, v->name, sizeof(v->name))) mv_name(v);
    if (link || quiet) MV_FILL(0, MV_TILE_Y, 320, 176 - MV_TILE_Y, MV_BLACK);
    if (all || mv_hint(&d->v) != mv_hint(v)) {
        MV_FILL(0, MV_HINT_Y, 320, 7, MV_BLACK);
        if (*mv_hint(v)) mv_center(0, 320, MV_HINT_Y, mv_hint(v), 1, mv_boosted(v) && !v->leaving ? mv_colors[0] : MV_HINT_INK, MV_BLACK);
    }
    if (v->link != MUSTANG_LINK_READY && !bt) {
        if (link && v->link == MUSTANG_LINK_BT_OFF) {
            mv_center(0, 320, 136, "PRESS EDIT TO TURN ON", 2, MV_WHITE, MV_BLACK);
        } else if (link) {
            mv_center(0, 320, 122, "TURN ON THE AMP", 2, MV_WHITE, MV_BLACK);
            mv_center(0, 320, 148, "AND CLOSE FENDER TONE", 2, MV_GRAY, MV_BLACK);
        }
    } else if (v->layout == 6) {
        if (link || quiet) {
            mv_center(0, 320, 122, v->muted ? "SOUND IS OFF" : "SOUND IS ON", 2, v->muted ? mv_colors[0] : MV_GRAY, MV_BLACK);
            mv_center(0, 320, 148, "PRESS A SWITCH TO PLAY", 2, MV_WHITE, MV_BLACK);
        }
    } else {
        for (i = 0; i < 4; ++i) {
            uint8_t bit = (uint8_t)(1u << i);
            if (!link && !page && (v->layout == 3 || v->layout == 10) && d->v.layout == v->layout) {
                uint8_t dial = (uint8_t)(MUSTANG_DIAL_TONE + i);
                if (d->v.dials[dial] != v->dials[dial] || d->v.reverb_db != v->reverb_db ||
                    (((d->v.dial_known ^ v->dial_known) | (d->v.dial_none ^ v->dial_none)) >> dial & 1)) mv_tone(v, i);
            } else if (!link && (v->layout == 4 || v->layout == 5) && d->v.layout == v->layout) {
                if (d->v.favorites[i] != v->favorites[i] || d->v.names_rev != v->names_rev ||
                    mv_favorite_look(&d->v, i) != mv_favorite_look(v, i)) mv_tile(v, i);
            } else if (link || tap || page || d->v.layout != v->layout ||
                (v->layout == 2 ? (d->v.tap_lit != v->tap_lit && (i == v->tap_lit || i == d->v.tap_lit)) :
                 v->layout == 9 ? d->v.swapped != v->swapped :
                 v->layout && v->layout != 8 ? (i == 2 && d->v.previous != v->previous)
                           : (d->v.models[i] != v->models[i] ||
                              (((d->v.known ^ v->known) | ((d->v.on ^ v->on) & v->known)) & bit))))
                mv_tile(v, i);
        }
    }
    d->v = *v;
    d->dots = dots;
    d->red = red;
    d->valid = 1;
}
#endif
