"""Draw the pedal's Mustang screen on a PC, with the firmware's own drawing code and font.

  python tools/preview_mustang.py OUTPUT_FOLDER   (needs Pillow and a C compiler, $CC or cc)
"""
import os
import re
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "apps/spp_and_le/examples/trans_data"
MAIN = r"""
static uint8_t tone_known = 0x3f, tone_none, db; static int16_t tones[4] = {60, 52, 48, 40};
static uint8_t models[4]; static uint8_t muted, tuner; static uint8_t favs[4] = {0, 41, 99, 255}, edit = 255, note, failed; static char names[100][16];
static uint8_t tap_at = 255, tap_div; static int16_t beats[5]; static uint8_t has, here, pedal, leaving, swapped, sm, sp; static uint8_t dial, eq = 0xff, lit = 0xff, none; static uint16_t ms;
static void save(const char *file)
{
    FILE *f = fopen(file, "wb"); int i;
    fprintf(f, "P6 320 176 255\n");
    for (i = 0; i < 320 * 176; ++i) {
        u16 c = screen[i];
        fputc((c >> 11) * 255 / 31, f); fputc(((c >> 5) & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f);
    }
    fclose(f);
}
static uint8_t boost, by = 40, locked;
static void show(const char *file, mustang_drawn_t *d, uint8_t link, uint8_t layout, uint8_t preset, uint8_t pending,
                 uint8_t known, uint8_t on, uint8_t previous, const char *name)
{
    mustang_view_t v;
    mustang_drawn_t fresh; static u16 kept[320 * 176];
    memset(&v, 0, sizeof(v)); memset(&fresh, 0, sizeof(fresh));
    v.amp_lock = locked; v.amp[0] = 0x3f; v.amp[1] = 0xa2; v.boost = boost; v.boost_by = by; v.swapped = swapped; v.leaving = leaving; v.exp = pedal; v.pedal = has; v.pedal_here = here; v.set_model = sm; v.set_page = sp; v.link = link; v.layout = layout; v.preset = preset; v.pending = pending;
    v.known = known; v.on = on; v.previous = previous; strncpy(v.name, name, 16);
    v.dial = dial; v.dial_known = layout == 3 || layout == 10 ? tone_known : dial == 1 ? 1 : 3; v.dial_none = tone_none; v.reverb_db = db; memcpy(v.dials + 2, tones, sizeof(tones)); v.eq = eq; v.tap_lit = lit; v.tap_none = none; v.delay_ms = ms; memcpy(v.favorites, favs, 4); v.favorite_edit = edit; v.favorite_note = note; v.favorite_failed = failed; v.names = (const char (*)[16])names; memcpy(v.models, models, 4); v.muted = muted; v.tuner_on = tuner; v.dials[0] = 65; v.dials[1] = -255;
    v.tap_at = tap_at; if (layout == 2) { memcpy(v.dials, beats, sizeof(beats)); v.mod_ms = 1000; v.hall_ms = 800; }
    mustang_view_paint(d, &v, 3, 0);
    /* Updating in place must look the same as a full repaint. */
    memcpy(kept, screen, sizeof(screen)); memset(screen, 0x55, sizeof(screen));
    mustang_view_paint(&fresh, &v, 3, 0);
    if (memcmp(kept, screen, sizeof(screen))) { printf("%s: partial repaint differs\n", file); bad = 1; }
    save(file);
}
int main(void)
{
    static mustang_drawn_t d; uint8_t step;
    memset(screen, 0x55, sizeof(screen));
    for (step = 0; step < MV_WELCOME_STEPS; ++step) {
        mustang_welcome_paint(step);
        if (step == 14) save("01-welcome-growing.ppm");
        if (step == MV_LOGO_STEPS - 1) save("011-welcome-logo.ppm");
        if (step == MV_LOGO_STEPS + 22) save("012-welcome-name.ppm");
    }
    save("02-welcome.ppm");
    show("1-search.ppm", &d, 1, 0, 255, 0, 0, 0, 255, "");
    show("2-reading.ppm", &d, 2, 0, 255, 0, 0, 15, 255, "");
    show("3-effects.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    show("4-loading.ppm", &d, 2, 0, 41, 1, 0, 15, 0, "SURF    TWANG   ");
    show("5-user-name.ppm", &d, 2, 0, 41, 0, 15, 2, 0, "Jumpy big lead");
    show("6-presets.ppm", &d, 2, 1, 99, 0, 15, 2, 41, "MARSHALLCRUNCH");
    show("7-bt-off.ppm", &d, 0, 1, 99, 0, 15, 2, 41, "MARSHALLCRUNCH");
    show("8-back.ppm", &d, 2, 0, 9, 0, 13, 5, 99, "WWWWWWWWgggggggg");
    dial = 1; show("9-gain.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    dial = 2; show("91-volume.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    dial = 3; show("92-unknown.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    dial = 4; pedal = 95; show("922-pedal.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    pedal = 127; show("923-toe.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  "); pedal = 0; show("924-heel.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  "); dial = 3;
    eq = 5; show("921-eq.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    eq = 3; show("922-eq.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    dial = 0; show("93-name.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    none = 1; show("941-tap.ppm", &d, 2, 2, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    beats[1] = 500; beats[2] = 500; beats[3] = 800; beats[4] = 0x452; tap_at = 2; lit = 2; ms = 375; show("942-tempo.ppm", &d, 2, 2, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    lit = 255; tap_at = 1; beats[1] = 1500; beats[4] = 0x463; show("943-slow.ppm", &d, 2, 2, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    lit = 255; none = 9; tap_at = 3; show("944-none.ppm", &d, 2, 2, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    show("945-after.ppm", &d, 2, 0, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    lit = 0xff; none = 0;
    show("951-tone.ppm", &d, 2, 3, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    tones[0] = 100; tones[1] = 0; tones[3] = -155; db = 1;
    show("952-tone-db.ppm", &d, 2, 3, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    tone_known = 0x2b; tone_none = 4;
    show("953-tone-none.ppm", &d, 2, 3, 0, 0, 15, 13, 255, "DRIVEN  DELUXE  ");
    show("954-after.ppm", &d, 2, 1, 0, 0, 15, 13, 41, "DRIVEN  DELUXE  ");
    memcpy(names[0], "DRIVEN  DELUXE  ", 16); memcpy(names[41], "SURF    TWANG   ", 16); memcpy(names[99], "MARSHALLCRUNCH", 14);
    show("961-favorites.ppm", &d, 2, 4, 0, 0, 15, 13, 41, "DRIVEN  DELUXE  ");
    show("962-favorite-2.ppm", &d, 2, 4, 41, 1, 0, 15, 0, "SURF    TWANG   ");
    note = 8; favs[3] = 41;
    show("963-saved.ppm", &d, 2, 4, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    failed = 1; show("964-failed.ppm", &d, 2, 4, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    note = failed = 0; show("965-after.ppm", &d, 2, 4, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    show("9651-store.ppm", &d, 2, 5, 99, 0, 15, 13, 0, "MARSHALLCRUNCH");
    favs[1] = 255; edit = 3; favs[3] = 98; show("9652-store-empty.ppm", &d, 2, 5, 98, 0, 15, 13, 0, "CLEAN");
    show("96521-ask.ppm", &d, 2, 7, 98, 0, 15, 13, 0, "CLEAN");
    show("96522-back.ppm", &d, 2, 5, 98, 0, 15, 13, 0, "CLEAN");
    show("96523-ask.ppm", &d, 2, 7, 98, 0, 15, 13, 0, "CLEAN");
    note = 10; favs[1] = 98; show("9653-stored.ppm", &d, 2, 4, 98, 0, 15, 13, 0, "CLEAN");
    note = 0; show("966-effects.ppm", &d, 2, 0, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    show("971-wait.ppm", &d, 2, 6, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    muted = 1; show("972-muted.ppm", &d, 2, 6, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    tuner = 1; show("973-tuner.ppm", &d, 2, 6, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    show("974-back.ppm", &d, 2, 0, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    models[0] = 1; models[1] = 14; models[2] = 19; models[3] = 24; show("981-models.ppm", &d, 2, 0, 41, 0, 15, 13, 0, "SURF    TWANG   ");
    models[0] = 3; models[1] = 255; models[2] = 21; models[3] = 25; show("982-models.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    models[0] = 10; models[1] = 17; models[2] = 0; models[3] = 22; show("983-models.ppm", &d, 2, 0, 41, 0, 7, 3, 0, "SURF    TWANG   ");
    models[0] = 11; models[1] = 13; models[2] = 255; models[3] = 23; show("984-models.ppm", &d, 2, 0, 41, 0, 15, 11, 0, "SURF    TWANG   ");
    show("985-change.ppm", &d, 2, 8, 41, 0, 15, 11, 0, "SURF    TWANG   ");
    models[2] = 18; show("986-changed.ppm", &d, 2, 8, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    swapped = 1; show("986a-ask.ppm", &d, 2, 9, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    { static const int16_t sets[4][4] = {{40, 46, -120, 32}, {120, 70, 40, 90}, {1000, 0, 0, 0}, {40, 45, 60, 0}}; int16_t kept[4]; uint8_t known = tone_known, none = tone_none; tone_none = 0; tone_known = 0x3f;
      memcpy(kept, tones, 8);
      swapped = 0; show("986a-none.ppm", &d, 2, 9, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      sm = 19; memcpy(tones, sets[0], 8); show("986b-tape.ppm", &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      has = 2 << 6 | 26; here = 1; show("986b2-assigned.ppm", &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      for (dial = 5; dial < 9; ++dial) { char f[24]; sprintf(f, "986b%d-note.ppm", dial); show(f, &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   "); }
      dial = 4; pedal = 95; show("986b9-moving.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   "); here = 0; show("986ba-nothere.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   "); dial = 0; has = 0;
      sm = 20; sp = 0; memcpy(tones, sets[3], 8); show("986c-mod1.ppm", &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      sp = 1; memcpy(tones, sets[1], 8); show("986d-mod2.ppm", &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      sp = 2; memcpy(tones, sets[2], 8); show("986e-mod3.ppm", &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      sm = 8; sp = 0; tone_known = 0; show("986f-comp.ppm", &d, 2, 10, 41, 0, 15, 15, 0, "SURF    TWANG   ");
      sm = 0; tone_known = known; tone_none = none; memcpy(tones, kept, 8); show("986g-back.ppm", &d, 2, 8, 41, 0, 15, 15, 0, "SURF    TWANG   "); }
    show("987-tone.ppm", &d, 2, 3, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    leaving = 1; show("9871-leaving.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    leaving = 0; boost = 1; dial = 9; show("9881-boost.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    by = 100; dial = 2; show("98811-most.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    by = 65; show("98812-turn.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    dial = 0; show("9882-boosted.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    show("9883-tap.ppm", &d, 2, 2, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    boost = 0; dial = 10; show("9884-off.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    dial = 11; show("9885-max.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   "); dial = 0;
    show("9886-about.ppm", &d, 2, 11, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    show("9887-about-search.ppm", &d, 1, 11, 255, 0, 0, 0, 255, "");
    show("9888-search.ppm", &d, 1, 0, 255, 0, 0, 0, 255, "");
    show("9891-bt.ppm", &d, 2, 12, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    locked = 1; show("9892-bt-locked.ppm", &d, 2, 12, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    show("9893-bt-search.ppm", &d, 1, 12, 255, 0, 0, 0, 255, "");
    show("9894-search-locked.ppm", &d, 1, 0, 255, 0, 0, 0, 255, "");
    locked = 0; show("9895-bt-search.ppm", &d, 1, 12, 255, 0, 0, 0, 255, "");
    show("9896-bt-off.ppm", &d, 0, 12, 255, 0, 0, 0, 255, "");
    show("9897-off.ppm", &d, 0, 0, 255, 0, 0, 0, 255, "");
    show("9898-bt.ppm", &d, 2, 12, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    show("988-back.ppm", &d, 2, 0, 41, 0, 15, 15, 0, "SURF    TWANG   ");
    if (outside) printf("%d pixels outside the screen\n", outside);
    return bad || outside;
}
"""


def function(text, name):
    start = re.search(r"^static [^\n;]*\b" + name + r"\([^;{]*\)\s*\{", text, re.M).start()
    return text[start:text.index("\n}\n", start) + 3]


def main():
    out = Path(sys.argv[1]).resolve()
    out.mkdir(parents=True, exist_ok=True)
    text = (SOURCE / "md400_display.c").read_text(encoding="utf-8")
    parts = [function(text, n) for n in ("md400_lcd_font5x7", "md400_daw_draw_descender", "md400_daw_draw_text")]
    code = """#include <stdio.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16;
#define BIT(n) (1u << (n))
#define MD400_LCD_HEIGHT 176
#define MD400_LCD_HW_SPI_ENABLE 1
static u8 md400_lcd_font_mixed_case; static u16 screen[320 * 176]; static int outside, bad;
static void md400_lcd_fill_rect(int x, int y, int w, int h, u16 c)
{ int i, j; for (j = y; j < y + h; ++j) for (i = x; i < x + w; ++i)
  if (i < 0 || i > 319 || j < 0 || j > 175) outside++; else screen[j * 320 + i] = c; }
static const u8 *md400_lcd_font5x7(char ch);
static void md400_lcd_blit_glyph(u16 x, u16 y, char ch, u8 scale, u16 fg, u16 bg)
{ const u8 *r = md400_lcd_font5x7(ch); int i, j; for (j = 0; j < 7; ++j) for (i = 0; i < 5; ++i)
  md400_lcd_fill_rect(x + i * scale, y + j * scale, scale, scale, r[j] & BIT(4 - i) ? fg : bg); }
""" + "\n".join(parts) + """
#define MV_FILL md400_lcd_fill_rect
#define MV_TEXT md400_daw_draw_text
#include "md400_mustang_view.h"
""" + MAIN
    (out / "preview.c").write_text(code, encoding="utf-8")
    exe = out / "preview.exe"
    compiler = os.environ.get("CC", "cc")
    if Path(compiler).stem == "cl":
        command = [compiler, "/nologo", "/W3", "/D_CRT_SECURE_NO_WARNINGS", f"/I{SOURCE}", "preview.c", f"/Fe{exe}"]
    else:
        command = [compiler, "-Wall", f"-I{SOURCE}", "preview.c", "-o", str(exe)]
    subprocess.run(command, cwd=out, check=True)
    subprocess.run([str(exe)], cwd=out, check=True)
    for ppm in sorted(out.glob("*.ppm")):
        Image.open(ppm).save(ppm.with_suffix(".png"), optimize=True)
        ppm.unlink()


if __name__ == "__main__":
    main()
