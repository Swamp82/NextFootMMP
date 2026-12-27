/* Host test for md400_mustang.h. MSVC: cl /W4 tests\test_mustang.c */
#include <stdio.h>
#include "../apps/spp_and_le/examples/trans_data/md400_mustang.h"

static int failed, checks;
#define CHECK(x) do { checks++; if (!(x)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static mustang_t s;
static uint32_t now;
static uint8_t out[MUSTANG_PACKET_MAX];

static int is_hex(uint8_t n, const char *hex)
{
    char text[2 * MUSTANG_PACKET_MAX + 1] = "";
    uint8_t i;
    for (i = 0; i < n; ++i) sprintf(text + 2 * i, "%02x", out[i]);
    if (strcmp(text, hex)) { printf("got %s want %s\n", text, hex); return 0; }
    return 1;
}
/* Run the 2 ms pump until something other than a heartbeat or a read is sent. */
static uint8_t pump(uint32_t limit)
{
    uint32_t end = now + limit;
    for (; now != end; now += 2) {
        uint8_t n = mustang_next(&s, now, out), beat = s.sending == MUSTANG_SEND_BEAT || s.sending == MUSTANG_SEND_READ;
        if (!n) continue;
        mustang_sent(&s, now);
        if (!beat) return n;
    }
    return 0;
}
static void midi(uint8_t a, uint8_t b, uint8_t c, uint8_t n)
{
    uint8_t m[3]; m[0] = a; m[1] = b; m[2] = c;
    mustang_midi(&s, m, n);
}
static void amp_slot(uint8_t slot)
{
    uint8_t f[] = {0x35, 0, 10, 0x12, 8, 0x08, 1, 0x2a, 4, 0x08, 0, 0x20, 1};
    f[10] = slot;
    mustang_notify(&s, f, sizeof(f), now);
}
static void start(uint32_t at)
{
    int i;
    now = at; mustang_reset(&s, now);
    for (i = 0; i < MUSTANG_HELLO_STEPS; ++i) pump(1000);
}

static char names[MUSTANG_PRESETS + 1][MUSTANG_NAME_LEN];
/* Send an outer response, split like the amp does. `last` marks middle parts 0x35 too. */
static void amp_reply(uint8_t kind, const uint8_t *body, uint32_t length, uint8_t part, uint8_t last)
{
    static uint8_t m[8192];
    uint8_t f[260];
    uint32_t n = 0, inner = length, outer, at;
    outer = 2 + (kind > 15 ? 2 : 1) + (length > 127 ? 2 : 1) + length;
    m[n++] = 0x12;
    if (outer > 127) { m[n++] = (uint8_t)(outer | 0x80); m[n++] = (uint8_t)(outer >> 7); } else m[n++] = (uint8_t)outer;
    m[n++] = 0x08; m[n++] = 2;
    if (kind > 15) { m[n++] = (uint8_t)(kind << 3 | 0x82); m[n++] = (uint8_t)(kind >> 4); } else m[n++] = (uint8_t)(kind << 3 | 2);
    if (inner > 127) { m[n++] = (uint8_t)(inner | 0x80); m[n++] = (uint8_t)(inner >> 7); } else m[n++] = (uint8_t)inner;
    memcpy(m + n, body, length); n += length;
    for (at = 0; at < n; at += part) {
        uint8_t size = (uint8_t)(n - at < part ? n - at : part);
        f[0] = at + size >= n ? 0x35 : at ? (last ? 0x35 : 0x34) : 0x33;
        f[1] = 0; f[2] = size; memcpy(f + 3, m + at, size);
        mustang_notify(&s, f, (uint16_t)(size + 3), now);
    }
}
static void amp_effect(uint8_t effect, uint8_t bypass)
{
    uint8_t b[32], n = 0, k = (uint8_t)strlen(mustang_nodes[effect]);
    b[n++] = 0x0a; b[n++] = k; memcpy(b + n, mustang_nodes[effect], k); n = (uint8_t)(n + k);
    b[n++] = 0x12; b[n++] = 6; memcpy(b + n, "bypass", 6); n = (uint8_t)(n + 6);
    if (bypass) { b[n++] = 0x30; b[n++] = 1; }
    amp_reply(9, b, n, 117, 0);
}
static void amp_dial(uint8_t dial, float value, uint8_t sent)
{
    const char *param = mustang_params[MUSTANG_EFFECTS + dial];
    uint8_t b[32] = {0x0a}, n = 1, k = (uint8_t)strlen(param);
    const char *node = mustang_nodes[MUSTANG_EFFECTS + dial];
    b[n++] = (uint8_t)strlen(node); memcpy(b + n, node, strlen(node)); n = (uint8_t)(n + strlen(node));
    b[n++] = 0x12;
    b[n++] = k; memcpy(b + n, param, k); n = (uint8_t)(n + k);
    if (sent) { b[n++] = 0x1d; memcpy(b + n, &value, 4); n = (uint8_t)(n + 4); }
    amp_reply(9, b, n, 117, 0);
}
static void dials(void)
{
    mustang_view_t v;
    int i, sets = 0, reads = 0;
    uint32_t last = 0;

    /* Integer conversion matches the PC's floats, both ways. */
    for (i = -9999; i <= 9999; ++i) {
        float a = (float)i / 100.0f, b = (float)i / 10.0f; uint32_t x, y;
        memcpy(&x, &a, 4); memcpy(&y, &b, 4);
        if (mustang_float(i, 100) != x || mustang_float(i, 10) != y ||
            mustang_scaled(x, 100) != i || (i > -1270 && i < 1270 && mustang_scaled(y, 10) != i)) break;
    }
    CHECK(i == 10000);
    CHECK(mustang_scaled(0x7f800000u, 100) == 30000 && mustang_scaled(0xffffffffu, 10) == -30000);
    CHECK(mustang_scaled(0, 100) == 0 && mustang_scaled(1, 100) == 0);

    start(5000); s.names = names; amp_slot(4); pump(400);
    mustang_dial(&s, 0, 1); CHECK(pump(100) == 0); /* value not known yet */
    amp_dial(0, 0.4f, 1); amp_dial(1, -25.0f, 1);
    mustang_view(&s, &v); CHECK(v.dial_known == 3 && !v.dial_none);
    for (i = 2; i < MUSTANG_DIALS; ++i) amp_dial((uint8_t)i, 0.5f, 1);
    mustang_view(&s, &v);
    CHECK(v.dial_known == 63 && v.dials[0] == 40 && v.dials[1] == -250);
    mustang_dial(&s, 1, -1);
    CHECK(is_hex(pump(100), "3500170a15a201120a03616d701206766f6c756d651d0000ccc1")); /* -25.5 dB */
    amp_dial(0, 0, 0); mustang_dial(&s, 0, -4); /* zero is left out; already at the end */
    CHECK(pump(100) == 0); mustang_view(&s, &v); CHECK(v.dials[0] == 0 && v.dial_known == 63);
    amp_dial(0, 0.4f, 1);
    amp_dial(1, -25.0f, 1); mustang_view(&s, &v); CHECK(v.dials[1] == -255); /* late answer */

    /* Turning quickly: spaced messages, last value sent, then read back. */
    for (i = 0; i < 1500; ++i, now += 2) {
        if (i < 300 && i % 10 == 0) mustang_dial(&s, 0, 1);
        if (!mustang_next(&s, now, out)) continue;
        if (s.sending == MUSTANG_SEND_DIAL) {
            CHECK(!sets || now - last >= MUSTANG_DIAL_GAP_MS); last = now; sets++;
        } else if (s.sending == MUSTANG_SEND_READ) {
            CHECK(i > 300); if (s.sending_arg >= MUSTANG_EFFECTS) reads++; }
        mustang_sent(&s, now);
    }
    CHECK(sets > 5 && sets < 16 && reads == 2);
    mustang_view(&s, &v); CHECK(v.dials[0] == 100);
    amp_dial(0, 0.98f, 1); mustang_view(&s, &v); CHECK(v.dials[0] == 98); /* the amp decides */

    /* Volume: small steps up, stops at the limit, never lowers a louder preset. */
    mustang_dial(&s, 1, 5); mustang_view(&s, &v); CHECK(v.dials[1] == -245);
    for (i = 0; i < 100; ++i) mustang_dial(&s, 1, 5);
    mustang_view(&s, &v); CHECK(v.dials[1] == MUSTANG_VOLUME_MAX);
    for (i = 0; i < 100; ++i) mustang_dial(&s, 1, -5);
    mustang_view(&s, &v); CHECK(v.dials[1] == -400);
    pump(1000); pump(1000); amp_dial(1, -4.0f, 1); mustang_dial(&s, 1, 2);
    mustang_view(&s, &v); CHECK(v.dials[1] == -40 && !s.dial_pending);

    /* A change never lands on another preset, whoever changes it. */
    mustang_dial(&s, 0, -1); mustang_step(&s, 1); CHECK(pump(100) == 9); CHECK(pump(300) == 0);
    amp_slot(5); CHECK(pump(700) == 0); mustang_view(&s, &v); CHECK(!v.dial_known);
    amp_dial(0, 0.5f, 1); mustang_dial(&s, 0, 1); amp_slot(9); CHECK(pump(700) == 0);

    /* Radio busy: the newest value still goes out. */
    amp_dial(0, 0.5f, 1); mustang_dial(&s, 0, 1);
    for (i = 0; i < 20; ++i, now += 2) if (mustang_next(&s, now, out)) mustang_failed(&s, now);
    mustang_dial(&s, 0, 1); CHECK(pump(600) == 24); mustang_view(&s, &v); CHECK(v.dials[0] == 54);
}

/* Bass, middle, treble and reverb level. */
static void tone(void)
{
    mustang_view_t v;
    float f;
    int i, reads = 0;
    start(6000); s.names = names; amp_slot(4); pump(600);
    amp_dial(2, 0.5f, 1); amp_dial(4, 0.98f, 1); amp_dial(5, 0.4f, 1);
    mustang_view(&s, &v); CHECK(v.dials[2] == 50 && v.dials[4] == 98 && v.dials[5] == 40 && !v.reverb_db);
    mustang_dial(&s, 2, 1);
    CHECK(is_hex(pump(100), "3500150a13a201100a03616d701204626173731db81e053f")); /* bass 0.52 */
    mustang_dial(&s, 4, 5); mustang_view(&s, &v); CHECK(v.dials[4] == 100); pump(100);
    mustang_dial(&s, 5, 5);
    CHECK(is_hex(pump(100), "35001a0a18a201150a067265766572621206776574" "6c766c1d0000003f")); /* reverb 0.5 */
    mustang_dial(&s, 3, 1); CHECK(pump(100) == 0); /* middle was never reported */
    pump(6000); mustang_view(&s, &v); CHECK(v.dial_none >> 3 & 1); CHECK(!(v.dial_none & 0x34));
    for (i = 0; i < 2000; ++i, now += 2) if (mustang_next(&s, now, out)) { /* and it stops asking */
        if (s.sending == MUSTANG_SEND_READ) reads++;
        mustang_sent(&s, now);
    }
    CHECK(!reads);

    /* One reverb keeps its level in dB. It must never be sent as 0 to 1. */
    amp_slot(5); mustang_view(&s, &v); CHECK(!v.dial_none && !v.dial_known); pump(600);
    amp_dial(5, -15.0f, 1); mustang_view(&s, &v); CHECK(v.reverb_db && v.dials[5] == -150);
    mustang_dial(&s, 5, 2); i = pump(100); memcpy(&f, out + i - 4, 4); CHECK(i == 29 && f == -14.0f);
    for (i = 0; i < 100; ++i) mustang_dial(&s, 5, 5);
    mustang_view(&s, &v); CHECK(v.dials[5] == 0);
    pump(100); pump(1000); amp_dial(5, 0, 0); mustang_view(&s, &v); CHECK(v.reverb_db && v.dials[5] == 0);
    mustang_dial(&s, 5, -1); mustang_view(&s, &v); CHECK(v.dials[5] == -5);
    for (i = 0; i < 100; ++i) mustang_dial(&s, 5, -5);
    mustang_view(&s, &v); CHECK(v.dials[5] == MUSTANG_REVERB_DB_MIN);
    amp_slot(6); amp_dial(5, 0.4f, 1); mustang_view(&s, &v); CHECK(!v.reverb_db && v.dials[5] == 40);
}

/* Favorites load by number; choosing the current preset again reloads it. */
static void favorites(void)
{
    mustang_view_t v;
    start(7000); s.names = names; amp_slot(4); pump(600);
    CHECK(mustang_favorite_turn(MUSTANG_NONE, 41, 3) == 41 && mustang_favorite_turn(MUSTANG_NONE, MUSTANG_NONE, 1) == 0);
    CHECK(mustang_favorite_turn(41, 7, 1) == 42 && mustang_favorite_turn(99, 7, 1) == 0 && mustang_favorite_turn(2, 7, -5) == 97);
    mustang_select(&s, MUSTANG_NONE); mustang_view(&s, &v); CHECK(v.preset == 4 && !v.pending); /* empty */
    mustang_select(&s, 77); CHECK(is_hex(pump(100), "3500060a044202084d")); amp_slot(77);
    mustang_view(&s, &v); CHECK(v.preset == 77 && !v.pending && v.previous == 4);
    pump(600); amp_dial(0, 0.5f, 1); mustang_dial(&s, 0, 5); pump(100);
    mustang_select(&s, 77); CHECK(pump(100) == 9); amp_slot(77);
    mustang_view(&s, &v); CHECK(v.preset == 77 && !v.pending && v.previous == 4 && !v.dial_known);
}

static void amp_tuner(uint8_t on)
{
    uint8_t b[] = {0x08, 1, 0x10, 1};
    amp_reply(21, b, on ? 4 : 2, 117, 0);
}
/* Tuner with the sound off. Only the exact tuner messages may ever go out: the
 * numbers next to them start a restore or a factory reset. */
static void quiet(void)
{
    mustang_view_t v;
    int i;
    start(8000); s.names = names; amp_slot(4); pump(600); amp_dial(1, -20.0f, 1);
    mustang_quiet(&s, 1);
    CHECK(is_hex(pump(100), "3500041a020806"));
    CHECK(is_hex(pump(100), "3500170a15a201120a03616d701206766f6c756d651d000020c2")); /* -40 dB */
    mustang_view(&s, &v); CHECK(v.quiet && v.muted && !v.tuner_on);
    amp_tuner(1); mustang_view(&s, &v); CHECK(v.tuner_on);
    mustang_dial(&s, 1, 2); CHECK(!s.dial_pending); /* knobs can't undo it by accident */
    pump(1000); amp_dial(1, -40.0f, 1); mustang_view(&s, &v); CHECK(v.muted && v.dials[1] == -400);
    mustang_quiet(&s, 0);
    CHECK(is_hex(pump(100), "3500041a020807"));
    CHECK(is_hex(pump(100), "3500170a15a201120a03616d701206766f6c756d651d0000a0c1")); /* back to -20 dB */
    amp_tuner(0); mustang_view(&s, &v); CHECK(!v.quiet && !v.muted && !v.tuner_on && v.dials[1] == -200);

    /* Tuner switched off on the amp itself: the sound comes back. */
    pump(1000); amp_dial(1, -20.0f, 1); mustang_quiet(&s, 1); pump(100); pump(100); amp_tuner(1); amp_tuner(0);
    mustang_view(&s, &v); CHECK(!v.quiet && v.dials[1] == -200);
    CHECK(pump(100) == 26); CHECK(pump(300) == 0); /* volume only */

    /* An amp that never confirms the tuner is still muted, and a late answer doesn't end it. */
    pump(1000); amp_dial(1, -20.0f, 1); mustang_quiet(&s, 1); pump(100); pump(100); amp_tuner(0);
    mustang_view(&s, &v); CHECK(v.quiet && v.muted);
    /* Another preset chosen on the amp is muted too, and gets its own volume back. */
    amp_slot(5); mustang_view(&s, &v); CHECK(v.quiet && !v.muted); pump(300);
    amp_dial(1, -12.0f, 1); mustang_view(&s, &v); CHECK(v.muted && v.dials[1] == -400); CHECK(pump(100) == 26);
    mustang_quiet(&s, 0); mustang_view(&s, &v); CHECK(v.dials[1] == -120); pump(100); pump(100);

    /* Volume not known yet: muted as soon as it is. */
    amp_slot(6); mustang_quiet(&s, 1); mustang_view(&s, &v); CHECK(v.quiet && !v.muted);
    CHECK(pump(100) == 7); amp_dial(1, -15.0f, 1); mustang_view(&s, &v); CHECK(v.muted);
    CHECK(pump(100) == 26);

    /* Link lost while muted: the volume is put back after reconnecting, the tuner stopped. */
    mustang_reset(&s, 8900); now = 9000; mustang_reset(&s, now); s.names = names;
    for (i = 0; i < MUSTANG_HELLO_STEPS; ++i) pump(1000);
    mustang_view(&s, &v); CHECK(!v.quiet); CHECK(is_hex(pump(100), "3500041a020807"));
    amp_slot(6); pump(300); amp_dial(1, -40.0f, 1); mustang_view(&s, &v); CHECK(v.dials[1] == -150);
    CHECK(pump(100) == 26); pump(1000); amp_dial(1, -40.0f, 1); CHECK(!s.dial_pending); /* once */

    /* From power-on nothing is resumed, even on preset 1 at the lowest volume. */
    memset(&s, 0, sizeof(s)); start(9000); amp_slot(0); pump(300); amp_dial(1, -40.0f, 1);
    CHECK(s.dials[1] == -400 && !s.dial_pending && !s.tuner_send);

    /* Whatever is asked, no other modal message leaves after the greeting. */
    for (i = 0; i < 3000; ++i, now += 2) {
        uint8_t n;
        if (i % 37 == 0) mustang_quiet(&s, (uint8_t)(i / 37 & 1));
        if (i % 301 == 0) mustang_select(&s, (uint8_t)(i % 100));
        if (i % 411 == 0) amp_slot((uint8_t)(i % 100));
        n = mustang_next(&s, now, out);
        if (!n) continue;
        if (out[3] == 0x1a) CHECK(n == 7 && out[2] == 4 && out[4] == 2 && out[5] == 8 && (out[6] == 6 || out[6] == 7));
        if (i % 5) mustang_sent(&s, now); else mustang_failed(&s, now);
    }
}

static void amp_eq(uint8_t eq)
{
    uint8_t n = eq ? 4 : 2, b[] = {0x35, 0, 0, 0x12, 0, 0x9a, 1, 0, 8, 1, 0x10, 0};
    b[2] = (uint8_t)(n + 5); b[4] = (uint8_t)(n + 3); b[7] = n; b[11] = eq;
    mustang_notify(&s, b, (uint16_t)(n + 8), now);
}
static uint8_t eq_shown(void) { mustang_view_t v; mustang_view(&s, &v); return v.eq; }
static void eq_knob(void)
{
    int i, sets = 0, reads = 0;
    start(9000); s.names = names; amp_slot(4); pump(400);
    CHECK(eq_shown() == MUSTANG_NONE);
    /* Unknown: turning changes nothing, but asks the amp, once. */
    mustang_dial(&s, MUSTANG_DIAL_EQ, 1); CHECK(eq_shown() == MUSTANG_NONE);
    for (i = 0; i < 2000; ++i, now += 2) {
        if (!mustang_next(&s, now, out)) continue;
        CHECK(s.sending != MUSTANG_SEND_EQ);
        if (s.sending == MUSTANG_SEND_EQ_READ) { CHECK(is_hex(8, "3500050a03ca0100")); reads++; }
        mustang_sent(&s, now);
    }
    CHECK(reads == 1);
    { /* captured from a real amp: EQ3, then Flat */
        static const uint8_t eq3[] = {0x35,0,0x0b,0x12,9,8,2,0x9a,1,4,8,1,0x10,2}, flat[] = {0x35,0,7,0x12,5,0x9a,1,2,8,1};
        mustang_notify(&s, eq3, sizeof(eq3), now); CHECK(eq_shown() == 2);
        mustang_notify(&s, flat, sizeof(flat), now); CHECK(eq_shown() == 0);
    }
    mustang_dial(&s, MUSTANG_DIAL_EQ, -1); CHECK(!s.eq_pending);
    /* A fast spin shows every step but sends only where it stops. */
    for (i = 0, reads = 0; i < 2000; ++i, now += 2) {
        if (i < 300 && i % 50 == 0) mustang_dial(&s, MUSTANG_DIAL_EQ, 5);
        if (i == 120) CHECK(eq_shown() == 3);
        if (!mustang_next(&s, now, out)) continue;
        if (s.sending == MUSTANG_SEND_EQ) { sets++; CHECK(i > 300 && is_hex(12, "3500090a07d20104080110" "06")); }
        if (s.sending == MUSTANG_SEND_EQ_READ) reads++;
        mustang_sent(&s, now);
    }
    CHECK(sets == 1 && reads == 1 && eq_shown() == 6); /* not answered, so asked */
    amp_eq(5); CHECK(eq_shown() == 5); /* the amp decides, also from its buttons */
    for (i = 0; i < 20; ++i) mustang_dial(&s, MUSTANG_DIAL_EQ, 1);
    CHECK(eq_shown() == 8);
    amp_eq(1); CHECK(eq_shown() == 8); /* late answer */
    amp_slot(9); CHECK(eq_shown() == 8 && s.eq_pending); /* not part of a preset */
    for (i = 0; i < 20; ++i) mustang_dial(&s, MUSTANG_DIAL_EQ, -1);
    for (i = 0, sets = 0; i < 600; ++i, now += 2) {
        if (!mustang_next(&s, now, out)) continue;
        if (s.sending == MUSTANG_SEND_EQ) {
            CHECK(is_hex(10, "3500070a05d201020801"));
            if (++sets < 3) { mustang_failed(&s, now); continue; } /* radio busy */
        }
        mustang_sent(&s, now);
        if (s.sending == MUSTANG_SEND_NOTHING && sets == 3 && s.eq_check) amp_eq(0);
    }
    CHECK(sets == 3 && !s.eq_check && eq_shown() == 0);
    amp_eq(9); CHECK(eq_shown() == MUSTANG_NONE);
    start(20000); CHECK(eq_shown() == MUSTANG_NONE);
}

static void amp_time(const char *node, const char *name, float value)
{
    uint8_t b[32], n = 0, k = (uint8_t)strlen(node), l = (uint8_t)strlen(name);
    b[n++] = 0x0a; b[n++] = k; memcpy(b + n, node, k); n = (uint8_t)(n + k);
    b[n++] = 0x12; b[n++] = l; memcpy(b + n, name, l); n = (uint8_t)(n + l);
    b[n++] = 0x1d; memcpy(b + n, &value, 4); n = (uint8_t)(n + 4);
    amp_reply(9, b, n, 117, 0);
}
static uint16_t delay_shown(void) { mustang_view_t v; mustang_view(&s, &v); return v.delay_ms; }
static int asked, delays;
static float sent_time;
static void run(uint32_t ms)
{
    uint32_t end = now + ms;
    for (; now != end; now += 2) {
        uint8_t n = mustang_next(&s, now, out);
        if (!n) continue;
        CHECK(n <= MUSTANG_PACKET_MAX && out[2] == n - 3);
        if (s.sending == MUSTANG_SEND_DELAY_READ) asked++;
        if (s.sending == MUSTANG_SEND_DELAY) { delays++; memcpy(&sent_time, out + n - 4, 4); }
        mustang_sent(&s, now);
    }
}
static void tap_after(uint32_t ms) { run(ms); mustang_tap(&s, now); }
static void tempo(void)
{
    int i;
    for (i = 30; i <= 2000; ++i) { /* the amp takes 30 to 1500 ms */
        float a = (float)i / 1000.0f; uint32_t b; int r;
        memcpy(&b, &a, 4); r = mustang_scaled(b, 250) * 4;
        if (mustang_float(i, 1000) != b || r < i - 2 || r > i + 2) break;
    }
    CHECK(i == 2001);

    start(4000); s.names = names; amp_slot(4); run(600);
    mustang_tap(&s, now); run(400); CHECK(!asked && !delays); /* closed */
    mustang_tap_open(&s, 1); run(200); CHECK(asked == 3);
    amp_time("mod", "time", 0.9f); CHECK(s.tap_time == MUSTANG_NONE);
    amp_time("delay", "dlytime", 0.4f); CHECK(delay_shown() == 400);
    run(2000); CHECK(!s.tap_none && !delays);

    /* 120 BPM, a little uneven, tapped on a 10 ms clock. */
    mustang_tap(&s, now); run(20); CHECK(!delays && delay_shown() == 400);
    tap_after(490); run(40); CHECK(delays == 1 && delay_shown() == 510 && sent_time == 0.51f);
    tap_after(450); tap_after(510); tap_after(490); run(40);
    CHECK(delays == 4 && delay_shown() >= 495 && delay_shown() <= 505);
    amp_time("delay", "dlytime", 0.7f); CHECK(delay_shown() != 700); /* late answer */
    mustang_tap(&s, now); CHECK(s.tap_lit == 0); /* bounce */
    /* A new tempo takes over at once. */
    tap_after(260); run(40); CHECK(delay_shown() == 300 && delays == 5);
    /* After a pause nothing changes until the second tap. */
    tap_after(3000); run(40); CHECK(delays == 5 && delay_shown() == 300);
    tap_after(1860); run(40); CHECK(delays == 6 && delay_shown() == 1500); /* longest */
    run(2500); amp_time("delay", "dlytime", 0.25f); CHECK(delay_shown() == 252 || delay_shown() == 248); /* its own TAP button */

    /* Exact bytes: delay, dlytime, 0.5 s. */
    mustang_tap(&s, now); run(500); mustang_tap(&s, now);
    for (i = 0; i < 100; ++i, now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_DELAY) break;
        mustang_sent(&s, now);
    }
    CHECK(is_hex(29, "35001a0a18a201150a0564656c61791207646c7974696d651d0000003f"));
    mustang_failed(&s, now); delays = 0; run(100); CHECK(delays == 1 && sent_time == 0.5f); /* radio busy */

    /* Another preset: nothing carries over, and tapping before the answer still counts. */
    asked = delays = 0;
    mustang_tap(&s, now); amp_slot(7); CHECK(delay_shown() == 0); run(10);
    mustang_tap(&s, now); tap_after(400); run(200); CHECK(asked == 3 && !delays && delay_shown() == 400);
    amp_time("delay", "delaytime", 0.8f); run(100); CHECK(delays == 1 && sent_time == 0.4f && delay_shown() == 400);
    /* A preset without a delay says so, and is asked again only by tapping. */
    asked = 0; amp_slot(8); run(3000); CHECK(asked == 3 && s.tap_none);
    mustang_tap(&s, now); CHECK(!s.tap_none); run(2500); CHECK(asked == 6 && s.tap_none && delays == 1);
    /* Closed: a preset change asks nothing. */
    mustang_tap_open(&s, 0); asked = 0; amp_slot(9); run(1000); CHECK(!asked);
    /* No taps while another preset loads. */
    mustang_tap_open(&s, 1); run(100); amp_time("delay", "time", 0.5f); mustang_step(&s, 1);
    delays = 0; mustang_tap(&s, now); mustang_tap(&s, now + 400); run(100); CHECK(!delays && !s.tap_used);
}

static void screen_state(void)
{
    static uint8_t list[4096], junk[3000];
    mustang_view_t v;
    uint32_t n = 0;
    uint8_t part, len;
    uint16_t bits;
    int i;

    for (i = 0; i < MUSTANG_PRESETS; ++i) {
        char t[20]; sprintf(t, "PRESET  No %-5d", i + 1);
        list[n++] = 0x0a; list[n++] = 16; memcpy(list + n, t, 16); n += 16;
    }
    memset(junk, 0xa5, sizeof(junk));
    for (part = 5; part < 125; part = (uint8_t)(part + 4)) {
        start(1000); s.names = names; memset(names, 0x55, sizeof(names));
        amp_reply(4, junk, sizeof(junk), part, part & 4);   /* a whole preset: ignored */
        amp_reply(12, list, n, part, part & 4);
        amp_slot(41); mustang_view(&s, &v);
        CHECK(v.names_rev && v.names && v.favorites[3] == MUSTANG_NONE);
        CHECK(!strcmp(v.name, "PRESET  No 42   ") && v.preset == 41 && !v.pending && !v.known);
        CHECK(!memcmp(names[99], "PRESET  No 100  ", 16) && names[100][0] == 0x55);
    }
    /* No storage: names are skipped without touching anything. */
    s.names = 0; amp_reply(12, list, n, 117, 0); mustang_view(&s, &v); CHECK(!v.name[0]); s.names = names;

    /* The pedal asks for all four states and shows what the amp says. */
    for (bits = 0, i = 0; i < 400; ++i, now += 2) {
        if (!(len = mustang_next(&s, now, out))) continue;
        if (s.sending == MUSTANG_SEND_READ) {
            if (!s.sending_arg) CHECK(is_hex(len, "3500130a115a0f0a0573746f6d701206627970617373"));
            bits |= (uint16_t)(1u << s.sending_arg);
        }
        mustang_sent(&s, now);
    }
    CHECK(bits == MUSTANG_ALL);
    for (i = 0; i < MUSTANG_DIALS; ++i) amp_dial((uint8_t)i, 0.5f, 1);
    amp_effect(0, 1); amp_effect(1, 0); amp_effect(3, 1); mustang_view(&s, &v);
    CHECK(v.known == 0x0b && (v.on & v.known) == 0x02);
    for (bits = 0, i = 0; i < 3000; ++i, now += 2) { /* only the missing one is asked again */
        if (!mustang_next(&s, now, out)) continue;
        if (s.sending == MUSTANG_SEND_READ) { CHECK(s.sending_arg == 2); bits++; }
        mustang_sent(&s, now);
    }
    CHECK(bits == MUSTANG_READ_TRIES);

    /* A switch press shows at once; an old answer does not undo it. */
    mustang_toggle(&s, 0); mustang_view(&s, &v); CHECK(v.on & 1);
    amp_effect(0, 1); mustang_view(&s, &v); CHECK(v.on & 1);
    CHECK(is_hex(pump(100), "3500160a14a201110a0573746f6d7012066279706173733000"));
    amp_effect(0, 1); mustang_view(&s, &v); CHECK(!(v.on & 1)); /* later change on the amp */

    /* Spinning the knob: one request at a time, newest wins, never lost. */
    for (i = 0; i < 7; ++i) mustang_step(&s, 1);
    mustang_view(&s, &v); CHECK(v.preset == 48 && v.pending && !v.known && !strncmp(v.name, "PRESET  No 49", 13));
    CHECK(pump(100) == 9 && out[8] == 48);
    mustang_step(&s, 5); mustang_step(&s, -1); CHECK(pump(300) == 0);
    amp_slot(48); mustang_view(&s, &v); CHECK(v.preset == 52 && v.pending);
    CHECK(pump(100) == 9 && out[8] == 52); amp_slot(52);
    mustang_view(&s, &v); CHECK(v.preset == 52 && !v.pending && v.previous == 48);
    mustang_select(&s, s.previous); CHECK(pump(100) == 9 && out[8] == 48);
    /* Not confirmed: fall back to the preset the amp is really on. */
    pump(1000); mustang_view(&s, &v); CHECK(v.preset == 52 && !v.pending);
    mustang_step(&s, 50); mustang_view(&s, &v); CHECK(v.preset == 2);
    mustang_step(&s, -10); mustang_view(&s, &v); CHECK(v.preset == 92);

    /* Saving on the amp renames the preset. */
    { uint8_t b[] = {0x08, 52, 0x12, 5, 'S', 'o', 'l', 'o', 0xc3};
      start(0); s.names = names; amp_slot(52); amp_reply(13, b, sizeof(b), 117, 0);
      mustang_view(&s, &v); CHECK(!strcmp(v.name, "Solo?")); }
    /* A reply that lost its end does not swallow what follows. */
    { uint8_t cut[] = {0x33, 0, 4, 0x12, 100, 0x2a, 90};
      mustang_notify(&s, cut, sizeof(cut), now); now += 1500; amp_slot(7); CHECK(s.slot == 7); }
}

int main(void)
{
    static const char *const hello[] = {"3500021a00", "3500040a023a00", "3500040a027200",
        "3500060a0422020801", "3500050a03b20100", "3500050a03ca0100", "3500041a020801"};
    uint32_t t, last;
    int i, beats;
    uint8_t n;

    /* Startup matches the captured sequence; MIDI waits for it. */
    now = 5; mustang_reset(&s, now); midi(0xc0, 71, 0, 2);
    for (i = 0; i < 7; ++i) { n = pump(1000); CHECK(is_hex(n, hello[i])); }
    CHECK(is_hex(pump(1000), "3500060a0442020847")); /* captured: preset 72 */
    amp_slot(71); midi(0xc5, 0, 0, 2);  CHECK(is_hex(pump(100), "3500060a0442020800"));
    amp_slot(0); midi(0xc0, 99, 0, 2); CHECK(is_hex(pump(100), "3500060a0442020863"));
    midi(0xc0, 100, 0, 2); CHECK(pump(1000) == 0);

    /* Heartbeat: exact bytes and never 500 ms apart, across timer wrap. */
    start(0xfffffc00u); last = now; beats = 0;
    for (t = 0; t < 5000; t += 2, now += 2) {
        if ((n = mustang_next(&s, now, out)) != 0) {
            CHECK(is_hex(n, "3500050a03c20100"));
            CHECK(now - last < 300); last = now; beats++;
            mustang_sent(&s, now);
        }
    }
    CHECK(beats >= 19);

    /* Next/previous follow the amp, wrap, and ignore button release. */
    start(0);
    midi(0xb0, 102, 127, 3); CHECK(pump(1000) == 0); /* preset unknown */
    amp_slot(99);
    midi(0xb0, 102, 127, 3); CHECK(pump(100) && out[8] == 0);
    midi(0xb0, 102, 0, 3);   CHECK(pump(1000) == 0);
    amp_slot(0);
    midi(0xb0, 103, 127, 3); CHECK(pump(100) && out[8] == 99);
    pump(1000); amp_slot(10); /* changed on the amp itself */
    midi(0xb0, 102, 127, 3); midi(0xb0, 102, 127, 3);
    CHECK(pump(100) && out[8] == 12); CHECK(pump(1000) == 0);

    /* Effects. */
    start(0);
    midi(0xb0, 104, 0, 3);
    CHECK(is_hex(pump(100), "3500160a14a201110a0573746f6d7012066279706173733001"));
    midi(0xb0, 107, 127, 3);
    CHECK(is_hex(pump(100), "3500170a15a201120a0672657665726212066279706173733000"));
    midi(0xb0, 105, 0, 3); midi(0xb0, 106, 0, 3);
    CHECK(pump(100) == 23); CHECK(pump(100) == 25); CHECK(pump(1000) == 0);

    /* An effect change waits for the preset, by confirmation or timeout. */
    midi(0xc0, 5, 0, 2); midi(0xb0, 104, 127, 3);
    CHECK(pump(100) == 9); CHECK(pump(300) == 0);
    amp_slot(5); CHECK(pump(100) > 9);
    midi(0xc0, 6, 0, 2); midi(0xb0, 104, 0, 3);
    CHECK(pump(100) == 9); CHECK(pump(1000) > 9);
    midi(0xb0, 104, 0, 3); midi(0xc0, 7, 0, 2); /* stale effect dropped */
    CHECK(pump(100) == 9); CHECK(pump(1000) == 0);

    /* Split messages, running status, real-time bytes and SysEx. */
    { uint8_t a[] = {0xf0, 0x7d, 0xf8, 5, 6}, b[] = {7, 0xf7, 9, 0xc0}, c[] = {0xfe, 20, 21};
      mustang_midi(&s, a, sizeof(a)); mustang_midi(&s, b, sizeof(b)); CHECK(pump(1000) == 0);
      mustang_midi(&s, c, sizeof(c)); CHECK(pump(100) == 9 && out[8] == 21); }
    midi(0x90, 102, 127, 3); midi(0xb0, 7, 127, 3); CHECK(pump(1000) == 0);

    /* Radio busy: retry, then give up without stalling heartbeats. */
    midi(0xc0, 30, 0, 2);
    for (i = 0; i < 100; ++i, now += 2) if (mustang_next(&s, now, out)) mustang_failed(&s, now);
    CHECK(pump(1000) == 9 && out[8] == 30);
    midi(0xb0, 104, 0, 3); now += 700;
    for (i = 0; i < 3000; ++i, now += 2) {
        if (!mustang_next(&s, now, out)) continue;
        if (s.sending == MUSTANG_SEND_EFFECT) mustang_failed(&s, now); else mustang_sent(&s, now);
    }
    CHECK(!s.effect_pending);

    /* Replies: join split ones, survive cut-off ones and random bytes. */
    amp_slot(3);
    { uint8_t first[] = {0x33, 0, 1, 0x12}, tail[] = {0x35, 0, 10, 0x12, 8, 8, 1, 0x2a, 4, 8, 9, 0x20, 1};
      mustang_notify(&s, first, 4, now); mustang_notify(&s, tail, sizeof(tail), now); CHECK(s.slot == 3); /* 0x33 opened a different message */
      now += 1500;
      mustang_notify(&s, tail, sizeof(tail), now); CHECK(s.slot == 9); }
    { uint8_t zero[] = {0x35, 0, 8, 0x12, 6, 8, 1, 0x2a, 2, 0x20, 1};
      mustang_notify(&s, zero, sizeof(zero), now); CHECK(s.slot == 0); }
    { uint32_t r = 1; static uint8_t g[260]; int k;
      for (i = 0; i < 300000; ++i) {
        uint16_t len = (uint16_t)(3 + (r >> 8) % 40);
        for (k = 0; k < len; ++k) { r = r * 1664525u + 1013904223u; g[k] = (uint8_t)(r >> 24); }
        g[0] = (uint8_t)(0x33 + (r >> 9) % 3); now += r >> 22; g[1] = 0; g[2] = (uint8_t)(len - 3); if (i & 1) g[3] = 0x12;
        mustang_notify(&s, g, len, now);
        if (s.slot >= MUSTANG_PRESETS || s.rx_used > MUSTANG_BODY_MAX) break;
      }
      CHECK(i == 300000); }

    screen_state();
    dials(); tone(); favorites(); quiet();
    eq_knob();
    tempo();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
