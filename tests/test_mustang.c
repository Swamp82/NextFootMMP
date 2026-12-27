/* Host test for md400_mustang.h. MSVC: cl /W4 tests\test_mustang.c */
#include <stdio.h>
/* On the pedal other tasks run whenever the lock is free. */
static int locked, lock_errors;
static void (*between)(void);
static void test_unlock(void) { if (--locked) lock_errors++; if (between) between(); }
#define MUSTANG_LOCK() do { if (locked++) lock_errors++; } while (0)
#define MUSTANG_UNLOCK() test_unlock()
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
        uint8_t n = mustang_next(&s, now, out), beat = s.sending == MUSTANG_SEND_BEAT || s.sending == MUSTANG_SEND_READ || s.sending == MUSTANG_SEND_TEMPO_READ;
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
/* What the amp was last told about its volume, in tenths; 1 if nothing was sent. */
static int volume_sent(uint32_t limit)
{
    int last = 1; uint32_t end = now + limit;
    for (; now != end; now += 2) {
        uint8_t n = mustang_next(&s, now, out);
        if (!n) continue;
        if (s.sending == MUSTANG_SEND_DIAL && s.sending_arg == 1) {
            uint32_t v = out[n - 4] | (uint32_t)out[n - 3] << 8 | (uint32_t)out[n - 2] << 16 | (uint32_t)out[n - 1] << 24;
            last = mustang_scaled(v, 10);
        }
        if (s.sending == MUSTANG_SEND_SAVE) CHECK(s.vol_out == s.dials[1]); /* never the pedalled volume */
        mustang_sent(&s, now);
    }
    return last;
}
static void amp_saved(uint8_t slot, const char *name);
static void expression(void)
{
    mustang_view_t v;
    int i, high = -400;
    memset(&s, 0, sizeof(s)); start(8000); s.names = names; memcpy(names[4], "PEDAL           ", MUSTANG_NAME_LEN);
    amp_slot(4); pump(600); amp_dial(1, -20.0f, 1);
    CHECK(volume_sent(2000) == 1); /* no pedal: nothing sent */
    mustang_expression(&s, 127); CHECK(volume_sent(1000) == 1); /* toe down is the preset's volume */
    mustang_expression(&s, 0); CHECK(volume_sent(200) == -400);
    amp_dial(1, -40.0f, 1); pump(1000); amp_dial(1, -40.0f, 1); mustang_view(&s, &v); CHECK(v.dials[1] == -200 && v.exp == 0);
    for (i = 0; i < 128; ++i) { mustang_expression(&s, (uint8_t)i); if (mustang_volume(&s) < high) break; high = mustang_volume(&s); }
    CHECK(i == 128 && high == -200); /* rises evenly, never above the preset */
    CHECK(volume_sent(200) == -200); CHECK(volume_sent(3000) == 1); /* settles */
    /* The knob still moves the toe-down volume. */
    mustang_expression(&s, 0); volume_sent(200); mustang_dial(&s, 1, 2); CHECK(volume_sent(200) == -400);
    mustang_expression(&s, 127); CHECK(volume_sent(200) == -190);
    /* Saving puts the preset's own volume in place first, and the pedal's back afterwards. */
    mustang_expression(&s, 0); volume_sent(200); mustang_save(&s, now); CHECK(s.save == 1);
    CHECK(volume_sent(400) == -190); CHECK(s.save_sent); amp_saved(4, "PEDAL"); CHECK(s.save == 2);
    CHECK(volume_sent(200) == -400);
    /* The next preset starts where the pedal is. */
    mustang_select(&s, 5); CHECK(volume_sent(100) == 1); amp_slot(5); pump(300); amp_dial(1, -12.0f, 1);
    CHECK(volume_sent(200) == -400); mustang_expression(&s, 127); CHECK(volume_sent(200) == -120);
    /* Mute wins over the pedal, and gives back the pedal's volume. */
    mustang_expression(&s, 64); i = volume_sent(200); CHECK(i < -120 && i > -400);
    mustang_quiet(&s, 1); CHECK(volume_sent(200) == -400); mustang_expression(&s, 127); CHECK(volume_sent(500) == 1);
    mustang_expression(&s, 64); mustang_quiet(&s, 0); CHECK(volume_sent(200) == i); amp_tuner(0);
    /* Link lost, reset twice: the amp still has the low volume, which isn't the preset's. */
    mustang_reset(&s, now); mustang_expression(&s, 127); mustang_reset(&s, now); s.names = names;
    for (i = 0; i < MUSTANG_HELLO_STEPS; ++i) pump(1000);
    amp_slot(5); pump(300); amp_dial(1, (float)s.vol_out / 10.0f, 1); mustang_view(&s, &v); CHECK(v.dials[1] == -120);
    CHECK(volume_sent(300) == -120);
    /* ... unless the amp has another volume by then. */
    mustang_expression(&s, 0); volume_sent(200); mustang_reset(&s, now); s.names = names;
    for (i = 0; i < MUSTANG_HELLO_STEPS; ++i) pump(1000);
    amp_slot(5); pump(300); amp_dial(1, -30.0f, 1); mustang_view(&s, &v); CHECK(v.dials[1] == -300);
    CHECK(volume_sent(300) == -400);
    memset(&s, 0, sizeof(s));
}

static void boost(void)
{
    mustang_view_t v;
    int i;
    memset(&s, 0, sizeof(s)); start(8000); s.names = names; memcpy(names[4], "BOOST           ", MUSTANG_NAME_LEN);
    CHECK(!mustang_boost(&s)); /* volume not known yet */
    amp_slot(4); CHECK(!mustang_boost(&s)); pump(600); amp_dial(1, -20.0f, 1);
    mustang_view(&s, &v); CHECK(!v.boost && v.boost_by == 40);
    CHECK(mustang_boost(&s) == 1); CHECK(volume_sent(200) == -160); CHECK(volume_sent(2000) == 1); /* once */
    amp_dial(1, -16.0f, 1); mustang_view(&s, &v); CHECK(v.boost && v.dials[1] == -200); /* the preset's own stays known */
    CHECK(mustang_boost(&s) == 2); CHECK(volume_sent(200) == -200); CHECK(volume_sent(3000) == 1);
    amp_dial(1, -20.0f, 1); mustang_view(&s, &v); CHECK(!v.boost && v.dials[1] == -200);
    /* Never above the limit, whatever the preset's volume. */
    for (i = -400; i <= 0; ++i) {
        uint8_t did;
        s.dials[1] = (int16_t)i; s.boost = 0; did = mustang_boost(&s);
        CHECK(did == (i <= -400 || i >= -100 ? 3 : 1));
        CHECK(mustang_volume(&s) == (did == 3 ? i : i > -140 ? -100 : i + 40));
    }
    s.dials[1] = -120; s.boost = 0; s.dial_pending = 0; mustang_boost(&s); CHECK(volume_sent(200) == -100);
    mustang_dial(&s, 1, 2); CHECK(volume_sent(200) == 1 && !s.boost_set); /* no room: a higher setting stays */
    mustang_dial(&s, 1, -1); CHECK(volume_sent(200) == -105 && s.boost_set == 15 && s.dials[1] == -120);
    CHECK(mustang_boost(&s) == 2); CHECK(volume_sent(200) == -120);
    /* The volume knob sets the boost while it is on, from 1 to 10 dB and never above the limit. */
    s.dials[1] = -300; CHECK(mustang_boost(&s) == 1); CHECK(volume_sent(200) == -285);
    mustang_dial(&s, 1, 9); CHECK(volume_sent(200) == -275); /* 1 dB at a time */
    for (i = 0; i < 40; ++i) { mustang_dial(&s, 1, 2); CHECK(mustang_volume(&s) <= -200); }
    CHECK(s.boost_set == 95 || s.boost_set == 100); mustang_dial(&s, 1, 1); CHECK(s.boost_set == 100);
    CHECK(volume_sent(200) == -200 && s.dials[1] == -300);
    s.dials[1] = -130; CHECK(mustang_boost_by(&s) == 30); mustang_dial(&s, 1, 1); CHECK(s.boost_set == 100 && mustang_volume(&s) == -100);
    s.dials[1] = -300; mustang_dial(&s, 1, -99); CHECK(s.boost_set == 10); CHECK(volume_sent(200) == -290);
    CHECK(mustang_boost(&s) == 2); CHECK(volume_sent(200) == -300);
    mustang_dial(&s, 1, 1); CHECK(s.dials[1] == -295 && s.boost_set == 10); volume_sent(200); /* off: the normal volume again */
    for (i = -395; i < -100; ++i) { /* whatever was set, at every volume */
        int set;
        for (set = 10; set <= 100; set += 5) {
            int k;
            for (k = -2; k <= 2; ++k) {
                s.dials[1] = (int16_t)i; s.boost = 1; s.boost_set = (uint8_t)set; mustang_dial(&s, 1, k);
                CHECK(mustang_volume(&s) <= -100 && s.boost_set >= 10 && s.boost_set <= 100);
            }
        }
    }
    s.boost = 0; s.boost_set = 40; s.dial_pending = 0;
    s.dials[1] = -200; CHECK(mustang_boost(&s) == 1); CHECK(volume_sent(200) == -160);
    /* A save stores the normal volume, then the boost is back. */
    mustang_save(&s, now); CHECK(volume_sent(400) == -200); CHECK(s.save_sent); amp_saved(4, "BOOST"); CHECK(volume_sent(200) == -160);
    /* Mute wins, and gives the boost back. */
    mustang_quiet(&s, 1); CHECK(!mustang_boost(&s)); CHECK(volume_sent(300) == -400);
    mustang_quiet(&s, 0); CHECK(volume_sent(300) == -160); amp_tuner(0);
    /* The volume pedal goes from almost silent to the boosted volume. */
    mustang_expression(&s, 0); CHECK(volume_sent(200) == -400); mustang_expression(&s, 127); CHECK(volume_sent(200) == -160);
    CHECK(mustang_boost(&s) == 2); CHECK(volume_sent(200) == -200); s.exp_used = 0;
    /* Another preset starts without it, chosen here or on the amp. */
    mustang_boost(&s); volume_sent(200); mustang_select(&s, 5); CHECK(!mustang_boost(&s)); CHECK(volume_sent(100) == 1);
    amp_slot(5); pump(300); amp_dial(1, -30.0f, 1); mustang_view(&s, &v); CHECK(!v.boost && v.dials[1] == -300); CHECK(volume_sent(300) == 1);
    mustang_boost(&s); volume_sent(200); amp_slot(6); CHECK(!s.boost); pump(300); amp_dial(1, -30.0f, 1); CHECK(volume_sent(300) == 1);
    /* Link lost while boosted: the amp is still loud, so the normal volume is put back. */
    mustang_boost(&s); CHECK(volume_sent(200) == -260); mustang_reset(&s, now); mustang_reset(&s, now); s.names = names; CHECK(s.boost_set == 40);
    for (i = 0; i < MUSTANG_HELLO_STEPS; ++i) pump(1000);
    amp_slot(6); pump(300); amp_dial(1, -26.0f, 1); mustang_view(&s, &v); CHECK(!v.boost && v.dials[1] == -300);
    CHECK(volume_sent(300) == -300); CHECK(volume_sent(3000) == 1);
    memset(&s, 0, sizeof(s));
}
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

static const uint8_t doc_amp[] = {241,6,123,34,110,111,100,101,84,121,112,101,34,58,34,112,114,101,115,101,116,34,44,20,0,40,73,100,18,0,241,13,118,101,114,115,105,111,110,34,58,34,49,46,49,34,44,34,110,117,109,73,110,112,117,116,115,34,58,50,14,0,53,79,117,116,15,0,245,17,105,110,102,111,34,58,123,34,100,105,115,112,108,97,121,78,97,109,101,34,58,34,83,105,109,117,108,97,116,111,114,32,104,0,2,9,0,242,48,95,105,100,34,58,34,53,102,51,99,49,97,53,50,45,55,101,48,98,45,52,99,56,101,45,57,97,52,52,45,50,98,54,100,49,48,101,55,99,51,48,49,34,44,34,97,117,116,104,111,114,34,58,34,34,44,34,115,111,117,114,99,101,63,0,243,14,34,44,34,116,105,109,101,115,116,97,109,112,34,58,48,46,48,44,34,99,114,101,97,116,101,100,95,97,116,17,0,114,112,114,111,100,117,99,116,49,0,241,29,109,117,115,116,97,110,103,45,108,116,120,34,44,34,105,115,95,102,97,99,116,111,114,121,95,100,101,102,97,117,108,116,34,58,102,97,108,115,101,44,34,98,112,109,64,0,242,0,125,44,34,97,117,100,105,111,71,114,97,112,104,34,58,58,1,66,115,34,58,91,10,0,1,48,1,83,115,116,111,109,112,65,1,3,85,1,241,1,100,115,112,85,110,105,116,34,44,34,70,101,110,100,101,114,40,0,244,7,65,67,68,95,67,111,109,112,114,101,115,115,111,114,83,105,109,112,108,101,34,44,44,0,246,5,80,97,114,97,109,101,116,101,114,115,34,58,123,34,98,121,112,97,115,115,143,0,1,15,0,3,93,0,179,80,111,115,116,34,44,34,99,111,109,112,189,1,87,58,49,125,125,44,146,0,63,109,111,100,144,0,20,223,70,108,97,110,103,101,114,84,114,105,97,110,103,143,0,42,243,31,114,97,116,101,104,122,34,58,48,46,53,44,34,100,101,112,116,104,34,58,49,46,48,44,34,108,114,112,104,97,115,101,34,58,48,46,50,44,34,102,100,98,107,108,118,108,14,0,49,119,101,116,13,0,1,41,0,243,12,116,97,112,84,105,109,101,66,80,77,34,58,49,50,48,46,48,44,34,110,111,116,101,68,105,118,105,135,2,74,111,102,102,34,234,0,31,97,122,1,22,143,84,119,105,110,54,53,71,84,114,1,5,243,5,118,111,108,117,109,101,34,58,45,50,53,46,48,44,34,103,97,116,101,80,94,1,211,34,108,111,119,34,44,34,99,97,98,115,105,109,133,1,241,5,54,53,116,119,110,34,44,34,103,97,105,110,34,58,48,46,52,44,34,98,178,1,243,4,48,46,54,44,34,109,105,100,34,58,48,46,56,44,34,116,114,101,98,21,0,67,98,105,97,115,43,0,250,7,115,97,103,34,58,49,44,34,98,114,105,103,104,116,115,119,34,58,116,114,117,101,219,0,95,100,101,108,97,121,199,1,20,67,77,111,100,68,47,0,15,79,2,31,131,114,101,34,44,34,109,105,120,156,0,132,102,101,101,100,98,97,99,107,15,0,113,98,108,111,119,99,117,116,15,3,134,44,34,102,98,104,105,103,104,16,0,97,100,108,121,116,105,109,222,1,102,52,44,34,109,111,100,8,2,17,50,16,0,3,11,2,1,31,0,113,100,108,121,109,111,100,116,36,3,100,48,44,34,112,97,110,46,0,17,49,239,1,53,112,97,110,47,0,2,32,0,8,47,0,15,32,2,33,111,114,101,118,101,114,98,70,1,20,2,172,3,255,3,76,97,114,103,101,77,111,100,117,108,97,116,101,100,72,97,108,108,51,2,5,15,165,3,10,1,86,1,4,224,2,33,45,49,85,2,83,100,101,99,97,121,25,2,65,100,119,101,108,7,3,130,56,44,34,100,105,102,102,117,35,3,97,54,44,34,116,111,110,80,1,21,54,72,3,54,48,46,52,97,3,1,74,0,6,148,1,242,1,52,125,125,93,44,34,99,111,110,110,101,99,116,105,111,110,157,4,84,105,110,112,117,116,176,4,10,214,5,193,105,110,100,101,120,34,58,48,125,44,34,111,192,5,9,39,0,2,59,4,5,36,0,47,125,44,76,0,17,31,49,76,0,16,2,163,4,14,152,0,11,113,0,15,149,0,2,4,98,5,15,151,0,12,9,75,0,15,148,0,4,11,75,0,15,150,0,5,11,39,0,15,152,0,4,2,126,4,15,150,0,12,11,75,0,15,152,0,4,9,75,0,15,150,0,5,9,37,0,15,148,0,4,4,55,4,15,150,0,12,9,75,0,15,148,0,4,11,75,0,15,150,0,5,11,39,0,15,152,0,4,5,138,3,15,153,0,12,11,78,0,15,155,0,4,12,78,0,15,156,0,5,12,40,0,15,157,0,4,3,72,7,15,157,0,14,12,79,0,15,158,0,4,12,79,0,81,49,125,125,93,125,14,5,121,105,102,105,97,98,108,101,115,3,4,242,0,20,112,2,8,176,73,100,34,58,34,109,105,120,34,125,125};
static const uint8_t doc_a[] = {241,6,123,34,110,111,100,101,84,121,112,101,34,58,34,112,114,101,115,101,116,34,44,20,0,40,73,100,18,0,240,3,105,110,102,111,34,58,123,34,100,105,115,112,108,97,121,78,97,109,49,0,241,4,115,97,121,32,92,34,70,101,110,100,101,114,73,100,92,34,32,92,92,62,0,16,116,29,0,224,34,125,44,34,97,117,100,105,111,71,114,97,112,104,61,0,0,107,0,66,115,34,58,91,117,0,1,97,0,81,115,116,111,109,112,52,0,5,134,0,96,100,115,112,85,110,105,135,0,4,89,0,243,3,34,58,34,65,67,68,95,71,114,101,101,110,98,111,120,34,44,34,36,0,160,80,97,114,97,109,101,116,101,114,115,95,0,247,20,98,121,112,97,115,115,34,58,102,97,108,115,101,44,34,108,101,118,101,108,34,58,48,46,53,44,34,112,34,58,34,34,125,125,44,122,0,63,109,111,100,120,0,16,207,68,85,66,83,95,85,110,107,110,111,119,110,120,0,51,31,97,240,0,22,143,84,119,105,110,54,53,71,84,120,0,51,95,100,101,108,97,121,242,0,16,0,106,1,255,4,66,111,105,108,101,114,80,108,97,116,101,84,97,112,101,76,105,116,101,133,0,51,111,114,101,118,101,114,98,134,0,20,143,78,101,119,84,104,105,110,103,123,0,39,210,93,44,34,99,111,110,110,101,99,116,105,111,110,122,2,80,105,110,112,117,116,46,2,0,141,2,1,131,2,5,246,2,236,105,110,100,101,120,34,58,48,125,44,34,111,117,116,39,0,4,170,2,4,38,0,80,125,125,93,125,125};
static const uint8_t doc_b[] = {241,6,123,34,110,111,100,101,84,121,112,101,34,58,34,112,114,101,115,101,116,34,44,20,0,40,73,100,18,0,240,3,105,110,102,111,34,58,123,34,100,105,115,112,108,97,121,78,97,109,49,0,241,4,115,97,121,32,92,34,70,101,110,100,101,114,73,100,92,34,32,92,92,62,0,16,116,29,0,255,24,97,104,99,109,106,117,117,104,105,121,98,115,121,114,121,117,100,97,109,108,121,97,112,115,107,112,105,113,108,117,115,100,99,113,114,103,107,98,103,39,0,255,255,255,255,255,255,112,224,34,125,44,34,97,117,100,105,111,71,114,97,112,104,225,6,0,15,7,66,115,34,58,91,25,7,1,5,7,97,114,101,118,101,114,98,217,6,5,43,7,96,100,115,112,85,110,105,44,7,4,254,6,243,3,34,58,34,65,67,68,95,83,112,114,105,110,103,54,53,34,44,34,36,0,160,80,97,114,97,109,101,116,101,114,115,96,0,247,20,98,121,112,97,115,115,34,58,102,97,108,115,101,44,34,108,101,118,101,108,34,58,48,46,53,44,34,112,34,58,34,34,125,125,44,123,0,95,100,101,108,97,121,122,0,20,67,77,111,100,68,47,0,15,122,0,48,63,97,109,112,120,0,20,143,74,99,109,56,48,48,71,84,242,0,51,63,109,111,100,120,0,20,255,0,84,114,101,109,111,108,111,72,97,114,109,111,110,105,99,127,0,51,63,115,116,111,249,0,22,127,66,105,103,70,117,122,122,250,0,41,210,93,44,34,99,111,110,110,101,99,116,105,111,110,119,2,80,105,110,112,117,116,42,2,0,138,2,1,128,2,5,151,9,236,105,110,100,101,120,34,58,48,125,44,34,111,117,116,39,0,4,187,0,4,38,0,80,125,125,93,125,125};
static void amp_doc(const uint8_t *packed, uint32_t size, uint8_t part)
{
    static uint8_t b[4096];
    uint32_t n = 0;
    b[n++] = 0x0a; b[n++] = (uint8_t)(size | 0x80); b[n++] = (uint8_t)(size >> 7);
    memcpy(b + n, packed, size);
    amp_reply(4, b, n + size, part, 0);
}
static int is_model(uint8_t effect, const char *top, const char *bottom)
{
    mustang_view_t v;
    mustang_view(&s, &v);
    return v.models[effect] && v.models[effect] <= MUSTANG_MODELS &&
           !strcmp(mustang_models[v.models[effect] - 1].top, top) &&
           !strcmp(mustang_models[v.models[effect] - 1].bottom, bottom);
}
static void amp_rate(const char *node, const char *param, float value)
{
    uint8_t b[32] = {0x0a}, n = 1, k = (uint8_t)strlen(node);
    b[n++] = k; memcpy(b + n, node, k); n = (uint8_t)(n + k);
    k = (uint8_t)strlen(param); b[n++] = 0x12; b[n++] = k; memcpy(b + n, param, k); n = (uint8_t)(n + k);
    b[n++] = 0x1d; memcpy(b + n, &value, 4); n = (uint8_t)(n + 4);
    amp_reply(9, b, n, 117, 0);
}
static void amp_swap(const char *node, const char *id)
{
    uint8_t b[60], n = 0, k = (uint8_t)strlen(node);
    b[n++] = 0x0a; b[n++] = k; memcpy(b + n, node, k); n = (uint8_t)(n + k);
    k = (uint8_t)strlen(id); b[n++] = 0x12; b[n++] = k; memcpy(b + n, id, k);
    amp_reply(15, b, n + k, 117, 0);
}
/* Speeds of the delay and modulation, and the lights that show them. */
static void lights(void)
{
    mustang_view_t v;
    mustang_lights_t l;
    uint32_t t, lit[4] = {0, 0, 0, 0}, flashes[4] = {0, 0, 0, 0};
    int i, asked = 0, rate = 0;
    uint8_t was = 0, is;
    start(5000); s.names = names; amp_slot(4);
    for (i = 0; i < 3000; ++i, now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_TEMPO_READ) { asked++;
            if (s.sending_arg == MUSTANG_TIMES) rate += is_hex((uint8_t)(out[2] + 3), "3500110a0f5a0d0a036d6f641206726174" "65687a"); }
        mustang_sent(&s, now); }
    CHECK(asked == MUSTANG_TEMPOS * MUSTANG_TEMPO_TRIES && rate == MUSTANG_TEMPO_TRIES);
    amp_rate("mod", "ratehz", 0.5f); amp_rate("delay", "dlytime", 0.4f); mustang_view(&s, &v);
    CHECK(v.mod_ms == 2000 && v.delay_ms == 400);
    amp_rate("mod", "ratehz", 0.0f); amp_rate("reverb", "ratehz", 3.0f); mustang_view(&s, &v); CHECK(v.mod_ms == 2000);
    amp_slot(7); mustang_view(&s, &v); CHECK(!v.mod_ms && !v.delay_ms);
    amp_rate("delay", "time", 0.5f); amp_rate("mod", "ratehz", 5.0f); asked = 0;
    for (i = 0; i < 3000; ++i, now += 2) if (mustang_next(&s, now, out)) {
        asked += s.sending == MUSTANG_SEND_TEMPO_READ; mustang_sent(&s, now); }
    CHECK(!asked);

    /* Not before the names, nor about places without an effect; and few of them. */
    {
        static uint8_t window[MUSTANG_WINDOW];
        uint32_t chosen = now, first = 0;
        s.window = window; amp_slot(8); asked = rate = 0;
        for (i = 0; i < 600; ++i, now += 2) if (mustang_next(&s, now, out)) {
            asked += s.sending == MUSTANG_SEND_TEMPO_READ; mustang_sent(&s, now); }
        CHECK(!asked);
        s.models_seen = 1; s.models[1] = MUSTANG_NONE; s.models[2] = 18; s.select_ms = chosen = now;
        for (i = 0; i < 4000; ++i, now += 2) if (mustang_next(&s, now, out)) {
            if (s.sending == MUSTANG_SEND_TEMPO_READ) { asked++; rate += s.sending_arg == MUSTANG_TIMES; if (!first) first = now; }
            mustang_sent(&s, now); }
        CHECK(asked == MUSTANG_TIMES * MUSTANG_TEMPO_TRIES && !rate && first - chosen >= MUSTANG_TEMPO_MS);
        s.window = 0;
        memset(&v, 0, sizeof(v)); v.on = 0x0f; v.known = 0x07; CHECK(mustang_present(&v) == 0x07);
        v.models[0] = 1; v.models[1] = MUSTANG_NONE; CHECK(mustang_present(&v) == 0x05);
    }

    /* Stomp on, modulation on at 5 Hz, delay off at 500 ms, reverb off. */
    memset(&l, 0, sizeof(l));
    for (t = 10000; t < 20000; t += 2) {
        is = mustang_lights(&l, 15, 3, 200, 500, 0, 9000, t);
        for (i = 0; i < 4; ++i) { lit[i] += is >> i & 1; flashes[i] += (is & ~was) >> i & 1; }
        was = is;
    }
    CHECK(lit[0] == 5000 && lit[1] > 2450 && lit[1] < 2750 && flashes[1] >= 48 && flashes[1] <= 50);
    CHECK(lit[2] == flashes[2] && flashes[2] >= 19 && flashes[2] <= 20); /* each lasts one call */
    CHECK(lit[3] == flashes[3] && flashes[3] >= 4 && flashes[3] <= 5);
    /* On the beat of the last tap; a slow one still shows it is on; lit at once when switched on. */
    memset(&l, 0, sizeof(l)); mustang_lights(&l, 4, 4, 0, 500, 0, 9000, 10000);
    CHECK(mustang_lights(&l, 4, 4, 0, 500, 0, 9000, 11010) == 4 && mustang_lights(&l, 4, 4, 0, 500, 0, 9000, 11300) == 0);
    mustang_lights(&l, 2, 0, 10000, 0, 0, 0, 29898);
    CHECK(mustang_lights(&l, 2, 0, 10000, 0, 0, 0, 29900) == 0 && mustang_lights(&l, 2, 2, 10000, 0, 0, 0, 29902) == 2);
    CHECK(mustang_lights(&l, 2, 2, 10000, 0, 0, 0, 39500) == 2 && mustang_lights(&l, 2, 2, 10000, 0, 0, 0, 39700) == 0);
    CHECK(mustang_lights(&l, 0, 15, 200, 500, 0, 0, 40000) == 0); /* state not known */
}

/* The names of the effects, from the packed preset. */
static void models(void)
{
    static uint8_t guarded[MUSTANG_WINDOW + 2], junk[sizeof(doc_b)];
    static const uint8_t swap[] = {0x0a, 3, 'm', 'o', 'd', 0x12, 14, 'A', 'C', 'D', '_', 'C', 'h', 'o', 'r', 'u', 's', 'S', 'i', 'n', 'e'};
    mustang_view_t v;
    uint32_t i, k, seed = 1;
    int asked = 0;
    guarded[0] = guarded[MUSTANG_WINDOW + 1] = 0xa5;
    start(5000); s.names = names; amp_slot(4);
    for (i = 0; i < 2000; ++i, now += 2) if (mustang_next(&s, now, out)) { /* no room to unpack: not asked */
        CHECK(s.sending != MUSTANG_SEND_MODELS); mustang_sent(&s, now); }
    amp_doc(doc_amp, sizeof(doc_amp), 117); mustang_view(&s, &v); CHECK(!v.models[0]);

    start(5000); s.names = names; s.window = guarded + 1; amp_slot(4);
    CHECK(is_hex(pump(300), "3500060a0422020801"));
    amp_doc(doc_amp, sizeof(doc_amp), 117);
    CHECK(is_model(0, "COMP", "") && is_model(1, "FLANGE", "") && is_model(2, "MOD", "DELAY") && is_model(3, "MOD", "HALL"));
    CHECK(pump(3000) == 0); /* and not asked again */
    amp_doc(doc_a, sizeof(doc_a), 1); mustang_view(&s, &v);
    CHECK(is_model(0, "GREEN", "BOX") && v.models[1] == MUSTANG_NONE && is_model(2, "TAPE", "DELAY") && !v.models[3]);
    amp_doc(doc_b, sizeof(doc_b), 250); /* longer than the window */
    CHECK(is_model(0, "BIG", "FUZZ") && is_model(1, "HARM", "TREM") && is_model(2, "MOD", "DELAY") && is_model(3, "SPRING", ""));
    amp_reply(15, swap, sizeof(swap), 117, 0); CHECK(is_model(1, "CHORUS", ""));

    /* Another preset: old names go at once, and a late reply for the old one is ignored. */
    mustang_select(&s, 9); mustang_view(&s, &v); CHECK(!v.models[0] && !v.models[1]);
    amp_doc(doc_a, sizeof(doc_a), 117); mustang_view(&s, &v); CHECK(!v.models[0]);
    CHECK(pump(100) == 9); amp_slot(9);
    for (i = 0; i < 5000; ++i, now += 2) if (mustang_next(&s, now, out)) { /* no answer: a few tries only */
        asked += s.sending == MUSTANG_SEND_MODELS; mustang_sent(&s, now); }
    CHECK(asked == MUSTANG_READ_TRIES);

    /* Damaged data never writes outside the window, and the next good preset still works. */
    for (i = 0; i < 3000; ++i) {
        uint32_t size = i & 1 ? sizeof(doc_a) : sizeof(doc_b);
        memcpy(junk, i & 1 ? doc_a : doc_b, size);
        for (k = 0; k < 4; ++k) { seed = seed * 1103515245u + 12345u; junk[(seed >> 8) % size] = (uint8_t)(seed >> 24); }
        amp_doc(junk, size - (seed >> 4) % 9, 117);
    }
    CHECK(guarded[0] == 0xa5 && guarded[MUSTANG_WINDOW + 1] == 0xa5);
    amp_doc(doc_amp, sizeof(doc_amp), 117); CHECK(is_model(0, "COMP", "") && is_model(3, "MOD", "HALL"));
}

static void amp_saved(uint8_t slot, const char *name)
{
    uint8_t b[24], n = 0, k = (uint8_t)strlen(name);
    if (slot) { b[n++] = 0x08; b[n++] = slot; }
    b[n++] = 0x12; b[n++] = k; memcpy(b + n, name, k); n = (uint8_t)(n + k);
    amp_reply(13, b, n, 117, 0);
}
static int saves(uint32_t limit) /* how many go out, with the last left in out */
{
    int count = 0;
    uint32_t end = now + limit;
    static uint8_t kept[MUSTANG_PACKET_MAX];
    for (; now != end; now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_SAVE) { count++; memcpy(kept, out, sizeof(kept)); }
        mustang_sent(&s, now);
    }
    memcpy(out, kept, sizeof(kept));
    return count;
}
static void saving(void)
{
    static uint8_t window[MUSTANG_WINDOW];
    mustang_view_t v;
    int i;
    start(5000); s.names = names; s.window = window; amp_slot(99);
    memcpy(names[99], "Editor test     ", MUSTANG_NAME_LEN);
    pump(600); amp_doc(doc_amp, sizeof(doc_amp), 117);
    CHECK(!saves(20000)); /* never by itself */
    mustang_swap(&s, 1, 1, now); mustang_view(&s, &v); CHECK(v.swapped && !v.save);
    CHECK(!saves(100));
    /* Only after the amp confirms the effect; once; with the reference's bytes. */
    mustang_save(&s, now); CHECK(!saves(600)); mustang_view(&s, &v); CHECK(v.save == 1);
    amp_swap("mod", "ACD_Vibratone"); CHECK(saves(1000) == 1);
    CHECK(is_hex((uint8_t)(out[2] + 3), "3500130a112a0f0a0b456469746f7220746573741063"));
    mustang_save(&s, now); CHECK(!saves(500));
    amp_saved(98, "Other"); mustang_view(&s, &v); CHECK(v.save == 1); /* another preset's answer */
    amp_saved(99, "Editor test"); mustang_view(&s, &v); CHECK(v.save == 2 && !v.swapped);
    CHECK(!saves(MUSTANG_SAVE_SHOW_MS + 100)); mustang_view(&s, &v); CHECK(!v.save);
    /* No answer: said so, and not repeated. */
    mustang_swap(&s, 1, 1, now); amp_swap("mod", "ACD_Vibratone"); s.swap_pending = 0;
    mustang_save(&s, now); CHECK(saves(1000) == 1); CHECK(!saves(3100)); mustang_view(&s, &v); CHECK(v.save == 3 && v.swapped);
    CHECK(!saves(10000));
    /* The amp refuses the effect: nothing is saved. */
    amp_doc(doc_amp, sizeof(doc_amp), 117); mustang_swap(&s, 1, 1, now); mustang_save(&s, now);
    CHECK(!saves(3000)); CHECK(!s.save || s.save == 3);
    /* Another preset before it went out, here or on the amp: nothing is saved. */
    for (i = 0; i < 2; ++i) {
        saves(5000); amp_doc(doc_amp, sizeof(doc_amp), 117); s.models_seen = 1; s.save = 0;
        mustang_swap(&s, 1, 1, now); mustang_save(&s, now); CHECK(s.save == 1);
        if (i) amp_slot(50); else { mustang_select(&s, 40); CHECK(!saves(300)); amp_slot(40); }
        CHECK(!s.save && !s.swapped && !saves(5000));
    }
    /* Not while muted, without a name, or while a preset loads. */
    mustang_quiet(&s, 1); mustang_save(&s, now); CHECK(s.save == 3 && !saves(5000)); mustang_quiet(&s, 0); saves(3000);
    memset(names[50], ' ', MUSTANG_NAME_LEN); mustang_save(&s, now); CHECK(s.save == 3 && !saves(5000));
    memcpy(names[50], "CAF?", 4); mustang_save(&s, now); CHECK(s.save == 3 && !saves(5000));
    memcpy(names[50], "A   ", 4); s.resume = 51; mustang_save(&s, now); CHECK(!saves(5000) && s.save != 2); s.resume = 0;
    mustang_select(&s, 3); mustang_save(&s, now); CHECK(s.save == 3); amp_slot(3); CHECK(!saves(5000));
    /* The first preset keeps its zero, and the longest name fits. */
    amp_slot(0); memcpy(names[0], "ABCDEFGHIJKLMNOP", MUSTANG_NAME_LEN); mustang_save(&s, now); CHECK(saves(2000) == 1);
    CHECK(out[2] == 24 && out[8] == 16 && out[25] == 0x10 && out[26] == 0);
    amp_saved(0, "ABCDEFGHIJKLMNOP"); CHECK(s.save == 2);
}

/* Answers for everything asked in the next while, 0.5 for each; returns how many. */
static int amp_answers(uint32_t limit)
{
    int count = 0;
    uint32_t end = now + limit;
    for (; now != end; now += 2) if (mustang_next(&s, now, out)) {
        uint8_t kind = s.sending, arg = s.sending_arg;
        mustang_sent(&s, now);
        if (kind == MUSTANG_SEND_SETTING_READ) {
            amp_rate(mustang_nodes[s.set_effect], mustang_settings[mustang_setting_at(s.set_model, s.set_page, arg) - 1].id, 0.5f);
            count++;
        }
    }
    return count;
}
static void settings(void)
{
    static uint8_t window[MUSTANG_WINDOW];
    mustang_view_t v;
    uint8_t i, k, at, seen, most = 0;
    int j, count;
    for (i = 0; i < MUSTANG_MODELS; ++i) { /* the tables hold together */
        for (seen = 0, k = 0; k < MUSTANG_SETTINGS; ++k) {
            at = mustang_model_settings[i][k];
            CHECK(at <= sizeof(mustang_settings) / sizeof(mustang_settings[0]));
            if (!at) { seen = 1; continue; }
            CHECK(!seen); /* no gaps */
            CHECK(strlen(mustang_settings[at - 1].label) <= 6);
            j = mustang_set_packet("reverb", mustang_settings[at - 1].id, 0, out);
            CHECK(j <= MUSTANG_PACKET_MAX); if (j > most) most = (uint8_t)j;
        }
        CHECK(strlen(mustang_models[i].top) + 1 + strlen(mustang_models[i].bottom) <= 15);
    }
    CHECK(!strcmp(mustang_models[18].bottom, "DELAY") && mustang_model_settings[7][0] == 0 && mustang_setting_pages(20) == 3);
    start(5000); s.names = names; s.window = window; amp_slot(4);
    CHECK(!mustang_settings_open(&s, 1)); /* not known yet what is there */
    pump(300); amp_doc(doc_amp, sizeof(doc_amp), 117); pump(1000); amp_answers(6000);
    s.models[1] = 13; /* flanger: five settings */
    CHECK(mustang_settings_open(&s, 1)); mustang_view(&s, &v); CHECK(v.set_model == 13 && !v.dial_known && !s.swapped);
    mustang_setting(&s, 0, 1); CHECK(!s.set_pending); /* not before the amp has said what it is */
    CHECK(amp_answers(500) == 4); mustang_view(&s, &v);
    CHECK((v.dial_known >> 2) == 15 && v.dials[2] == 50 && v.dials[3] == 50 && !v.swapped);
    mustang_setting(&s, 0, 1); mustang_setting(&s, 1, 3); CHECK(s.swapped && s.set_values[0] == 52 && s.set_values[1] == 56);
    for (j = 0; j < 100 && !((k = mustang_next(&s, now, out)) != 0 && s.sending == MUSTANG_SEND_SETTING); ++j, now += 2) if (s.sending) mustang_sent(&s, now);
    CHECK(is_hex(k, "3500170a15a201120a036d6f641206726174" "65687a" "1db81e053f")); mustang_sent(&s, now);
    amp_rate("mod", "ratehz", 9.0f); CHECK(s.set_values[0] == 52); /* an answer lagging behind the knob */
    CHECK(amp_answers(1500) == 2 && s.set_values[0] == 50); /* read back: the amp decides */
    /* Limits; and a value beyond them is kept, not pulled in. */
    for (i = 0; i < 60; ++i) mustang_setting(&s, 3, 5);
    CHECK(s.set_values[3] == 90);
    for (i = 0; i < 60; ++i) mustang_setting(&s, 3, -5);
    CHECK(s.set_values[3] == 0);
    amp_answers(2000); amp_rate("mod", "fdbklvl", 0.96f); CHECK(s.set_values[3] == 96); mustang_setting(&s, 3, 2); CHECK(s.set_values[3] == 96);
    for (i = 0; i < 90; ++i) mustang_setting(&s, 0, 5);
    CHECK(s.set_values[0] == 1000);
    for (i = 0; i < 90; ++i) mustang_setting(&s, 0, -5);
    CHECK(s.set_values[0] == 10);
    /* Next page: the last change still goes out, as what it was. */
    s.set_turn = 1; CHECK(s.set_page == 0);
    for (count = 0, j = 0; j < 200; ++j, now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_SETTING) { count++; CHECK(out[16] == 'r' || out[15] == 'r'); }
        mustang_sent(&s, now);
    }
    CHECK(count == 1 && s.set_page == 1); CHECK(amp_answers(1500) >= 0); mustang_view(&s, &v); CHECK((v.dial_known >> 2) == 1);
    mustang_setting(&s, 1, 1); CHECK(!s.set_pending); /* nothing on that knob */
    /* Then the next effect, past the ones without settings, and round again. */
    s.models[2] = MUSTANG_NONE; s.models[3] = 24; s.models[0] = 8;
    s.set_turn = 1; amp_answers(500); CHECK(s.set_open && s.set_effect == 3 && s.set_page == 0 && s.set_known == 15);
    s.set_turn = 1; amp_answers(500); CHECK(s.set_effect == 1 && s.set_page == 0 && s.set_known == 15);
    s.models[3] = 0; s.set_turn = 1; amp_answers(500); CHECK(s.set_page == 1); /* the only one left */
    s.set_turn = 1; amp_answers(500); CHECK(s.set_effect == 1 && s.set_page == 0 && s.set_open);
    mustang_settings_open(&s, MUSTANG_NONE); CHECK(mustang_settings_open(&s, 0)); /* the compressor leads on */
    s.set_turn = 1; amp_answers(500); CHECK(s.set_effect == 1);
    /* Closing keeps the change, and saving waits for it. */
    amp_answers(2500); mustang_setting(&s, 1, 1); CHECK(s.set_pending); mustang_settings_open(&s, MUSTANG_NONE); mustang_view(&s, &v); CHECK(!v.set_model && v.swapped);
    memcpy(names[4], "Editor test     ", MUSTANG_NAME_LEN); mustang_save(&s, now); CHECK(s.save == 1);
    for (count = 0, j = 0; j < 400; ++j, now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_SETTING) { CHECK(!count); count = 1; }
        if (s.sending == MUSTANG_SEND_SAVE) { CHECK(count == 1); count = 2; }
        mustang_sent(&s, now);
    }
    CHECK(count == 2); amp_saved(4, "Editor test"); CHECK(!s.swapped);
    /* A preset without that setting: said so, not asked for ever. */
    CHECK(mustang_settings_open(&s, 1)); for (count = 0, j = 0; j < 5000; ++j, now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_SETTING_READ) count++;
        mustang_sent(&s, now);
    }
    mustang_view(&s, &v); CHECK(count == 4 + 4 * MUSTANG_READ_TRIES && (v.dial_none >> 2) == 15);
    /* Radio busy: tried again. */
    CHECK(mustang_settings_open(&s, 1)); amp_answers(1000); mustang_setting(&s, 2, 1);
    for (j = 0; j < 200 && !(mustang_next(&s, now, out) && s.sending == MUSTANG_SEND_SETTING); ++j, now += 2) if (s.sending) mustang_sent(&s, now);
    CHECK(j < 200 && !s.set_pending); mustang_failed(&s, now); CHECK(s.set_pending == 4);
    /* The effect goes, or another preset comes: closed, and nothing sent to the wrong one. */
    s.models[1] = 12; pump(2); CHECK(!s.set_open && !s.set_pending);
    s.models[1] = 13; CHECK(mustang_settings_open(&s, 1)); amp_answers(1000); mustang_setting(&s, 2, 1); mustang_select(&s, 9);
    CHECK(!s.set_open && !s.set_pending); amp_slot(9);
    for (j = 0; j < 1000; ++j, now += 2) if (mustang_next(&s, now, out)) { CHECK(s.sending != MUSTANG_SEND_SETTING); mustang_sent(&s, now); }
    /* Freshly swapped: its settings are read only once it is in place. */
    amp_doc(doc_amp, sizeof(doc_amp), 117); mustang_swap(&s, 2, 1, now); k = s.models[2]; CHECK(mustang_settings_open(&s, 2));
    for (j = 0; j < 400; ++j, now += 2) if (mustang_next(&s, now, out)) { CHECK(s.sending != MUSTANG_SEND_SETTING_READ); mustang_sent(&s, now); }
    amp_swap("delay", mustang_models[k - 1].id); CHECK(amp_answers(1000) == 4 && s.set_open);
    /* dB, up by at most 1 at a time and never past 0. */
    s.models[0] = 2; CHECK(mustang_settings_open(&s, 0)); amp_answers(600); s.set_values[2] = -100;
    mustang_setting(&s, 2, 5); CHECK(s.set_values[2] == -90); for (i = 0; i < 90; ++i) mustang_setting(&s, 2, 5); CHECK(s.set_values[2] == 0);
}

/* Another effect in the same place. */
static void swaps(void)
{
    static uint8_t window[MUSTANG_WINDOW];
    mustang_view_t v;
    uint8_t i, k;
    for (i = 0; i < MUSTANG_EFFECTS; ++i) /* every packet fits, and names an effect that belongs there */
        for (k = (uint8_t)(mustang_model_first[i] + 1); k <= mustang_model_first[i + 1]; ++k) {
            CHECK(5 + 3 + 4 + strlen(mustang_nodes[i]) + strlen(mustang_models[k - 1].id) <= MUSTANG_PACKET_MAX);
            CHECK(mustang_swap_packet(i, k, out) == out[2] + 3 && out[4] == out[2] - 2 && out[7] == out[4] - 3);
        }
    start(5000); s.names = names; s.window = window; amp_slot(4);
    mustang_swap(&s, 0, 1, now); CHECK(!s.swap_pending); /* not known yet what is there */
    pump(300); amp_doc(doc_amp, sizeof(doc_amp), 117); pump(1000); pump(1000);
    amp_effect(1, 0); amp_rate("mod", "ratehz", 1.0f); amp_dial(5, -20.0f, 1);
    /* Turning past several: only the last goes out. */
    mustang_swap(&s, 1, 1, now); mustang_swap(&s, 1, 3, now); CHECK(is_model(1, "VIBRA", "TONE"));
    CHECK(is_hex(pump(600), "3500190a178a01140a036d6f64120d4143445f5669627261746f6e65"));
    CHECK(pump(100) == 0);
    amp_swap("mod", "ACD_Vibratone"); mustang_view(&s, &v); CHECK(is_model(1, "VIBRA", "TONE") && !v.mod_ms && !s.swap_wait);
    CHECK(s.read_pending & 2); /* on or off is asked again */
    pump(3000); CHECK(s.tempo_tries);
    /* Each place keeps to its own effects, in a circle. */
    mustang_swap(&s, 3, 1, now); CHECK(is_model(3, "LARGE", "HALL")); mustang_swap(&s, 3, -1, now); CHECK(is_model(3, "MOD", "HALL"));
    mustang_swap(&s, 0, -1, now); CHECK(is_model(0, "OCTO", "BOT"));
    CHECK(pump(600) && pump(600)); amp_swap("stomp", "ACD_Octobot"); amp_swap("reverb", "ACD_FenderSmallRoom");
    mustang_view(&s, &v); CHECK(is_model(3, "SMALL", "ROOM") && !v.reverb_db && !(v.dial_known >> 5 & 1)); /* the amp decides */
    /* Refused or lost: the preset is read again. */
    mustang_swap(&s, 0, 1, now); CHECK(pump(400) > 9); CHECK(pump(2000) == 9);
    amp_doc(doc_amp, sizeof(doc_amp), 117); CHECK(is_model(0, "COMP", ""));
    /* Radio busy: still sent. Another preset: not any more. */
    mustang_swap(&s, 0, 1, now); now += 300;
    for (k = 0; k < 250 && !(mustang_next(&s, now, out) && s.sending == MUSTANG_SEND_SWAP); ++k, now += 2)
        if (s.sending) mustang_sent(&s, now);
    CHECK(k < 250);
    mustang_failed(&s, now); CHECK(pump(300) == 28);
    amp_swap("stomp", "ACD_Sustain"); mustang_swap(&s, 0, 1, now); mustang_select(&s, 8); CHECK(pump(100) == 9);
    amp_slot(8); CHECK(pump(600) == 9); for (i = 0; i < 5; ++i) CHECK(pump(1000) <= 9);
    /* An empty place takes its first effect. */
    amp_doc(doc_a, sizeof(doc_a), 117); mustang_swap(&s, 1, 1, now); CHECK(is_model(1, "CHORUS", ""));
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
        if (s.sending == MUSTANG_SEND_DELAY_READ && s.sending_arg < MUSTANG_TIMES) asked++;
        if (s.sending == MUSTANG_SEND_DELAY) { delays++; memcpy(&sent_time, out + n - 4, 4); }
        mustang_sent(&s, now);
    }
}
static void tap_after(uint32_t ms) { run(ms); mustang_tap(&s, 2, now); }
static void tempos(void)
{
    mustang_view_t v;
    int i, k;
    start(4000); s.names = names; amp_slot(4); run(600); mustang_tap_open(&s, 1); run(200);
    amp_time("mod", "ratehz", 2.0f); amp_time("delay", "time", 0.4f); amp_time("reverb", "ratehz", 1.0f); run(900);
    mustang_view(&s, &v); CHECK(v.mod_ms == 500 && v.delay_ms == 400 && v.hall_ms == 1000 && v.dial_known == 14 && v.tap_none == 1);
    CHECK(v.dials[1] == 500 && v.dials[2] == 400 && v.dials[3] == 1000 && v.dials[4] == 0x444);
    /* Each switch sets its own, and leaves the others alone. */
    delays = 0; mustang_tap(&s, 1, now); run(600); mustang_tap(&s, 1, now); run(60); CHECK(delays == 1 && sent_time > 1.666f && sent_time < 1.667f);
    mustang_tap(&s, 2, now); run(300); mustang_tap(&s, 2, now); run(60); CHECK(delays == 2 && sent_time == 0.3f);
    mustang_tap(&s, 3, now); run(800); mustang_tap(&s, 3, now); run(60); CHECK(delays == 3 && sent_time == 1.25f);
    mustang_view(&s, &v); CHECK(v.mod_ms == 600 && v.delay_ms == 300 && v.hall_ms == 800 && v.tap_at == 3);
    /* One tap on each is not a tempo. */
    run(2500); mustang_tap(&s, 1, now); run(300); mustang_tap(&s, 2, now); run(300); mustang_tap(&s, 1, now); run(300); CHECK(delays == 3);
    /* Divisions: right is shorter. The beat stays. */
    run(300); mustang_tap_turn(&s, 2, 1, now); run(100); CHECK(delays == 4 && sent_time == 0.225f); /* dotted eighth */
    mustang_tap_turn(&s, 2, 5, now); mustang_tap_turn(&s, 2, 1, now); run(100); CHECK(delays == 5 && sent_time == 0.15f);
    mustang_view(&s, &v); CHECK(v.dials[2] == 300 && v.dials[4] == 0x474 && v.mod_ms == 600);
    amp_time("delay", "time", 0.15f); mustang_view(&s, &v); CHECK(v.dials[4] == 0x474);
    run(1000); amp_time("delay", "time", 0.15f); mustang_view(&s, &v); CHECK(v.dials[2] == 300 && v.dials[4] == 0x474); /* the same: nothing new */
    /* Tapping keeps the division. */
    mustang_tap(&s, 2, now); run(500); mustang_tap(&s, 2, now); run(60); CHECK(sent_time == 0.25f);
    mustang_tap_turn(&s, 2, -1, now); CHECK(s.tap_div[2] == 7); /* the press may nudge the knob */
    /* Never past what the amp can do. */
    for (i = 1; i < 4; ++i) for (k = -30; k < 30; ++k) {
        now += 300; mustang_tap_turn(&s, (uint8_t)i, k < 0 ? -1 : 1, now); mustang_view(&s, &v);
        CHECK(v.delay_ms >= 30 && v.delay_ms <= 1500 && v.mod_ms >= 100 && v.mod_ms <= 10000 && v.hall_ms >= 100 && v.hall_ms <= 10000);
        CHECK(s.tap_div[i] < MUSTANG_DIVISIONS);
    }
    for (i = 150; i <= 2000; ++i) for (k = 0; k < MUSTANG_DIVISIONS; ++k) {
        uint8_t e = (uint8_t)(1 + (i & 1));
        s.tap_beat[e] = (uint16_t)i; s.tap_div[e] = (uint8_t)k; mustang_tap_apply(&s, e);
        if (!mustang_tap_fits(e, *mustang_period(&s, e))) break;
    }
    CHECK(i == 2001);
    /* Stomps have none, and a preset without an effect says so. */
    run(1000); delays = 0; mustang_tap(&s, 0, now); run(400); mustang_tap(&s, 0, now); run(100); mustang_view(&s, &v); CHECK(!delays && v.tap_at == 0 && (v.tap_none & 1));
    amp_slot(9); s.models[1] = MUSTANG_NONE; s.models[3] = 24; run(100); mustang_view(&s, &v); CHECK((v.tap_none & 10) == 10 && !(v.tap_none & 4) && !v.mod_ms);
    delays = 0; mustang_tap(&s, 1, now); run(400); mustang_tap(&s, 1, now); run(400); CHECK(!delays);
    /* Closed: the knobs' own values are back. */
    mustang_tap_open(&s, 0); amp_dial(1, -20.0f, 1); mustang_view(&s, &v); CHECK(v.dials[1] == -200);
}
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
    mustang_tap(&s, 2, now); run(400); CHECK(!asked && !delays); /* closed */
    mustang_tap_open(&s, 1); run(200); CHECK(asked == 3);
    amp_time("mod", "time", 0.9f); CHECK(s.tap_time == MUSTANG_NONE);
    amp_time("delay", "dlytime", 0.4f); CHECK(delay_shown() == 400);
    run(2000); CHECK(!(s.tap_none & 4) && !delays);

    /* 120 BPM, a little uneven, tapped on a 10 ms clock. */
    mustang_tap(&s, 2, now); run(20); CHECK(!delays && delay_shown() == 400);
    tap_after(490); run(40); CHECK(delays == 1 && delay_shown() == 510 && sent_time == 0.51f);
    tap_after(450); tap_after(510); tap_after(490); run(40);
    CHECK(delays == 4 && delay_shown() >= 495 && delay_shown() <= 505);
    amp_time("delay", "dlytime", 0.7f); CHECK(delay_shown() != 700); /* late answer */
    mustang_tap(&s, 2, now); CHECK(s.tap_lit == 2); /* bounce */
    /* A new tempo takes over at once. */
    tap_after(260); run(40); CHECK(delay_shown() == 300 && delays == 5);
    /* After a pause nothing changes until the second tap. */
    tap_after(3000); run(40); CHECK(delays == 5 && delay_shown() == 300);
    tap_after(1860); run(40); CHECK(delays == 6 && delay_shown() == 1425); /* too long for the amp: a dotted eighth */
    run(2500); amp_time("delay", "dlytime", 0.25f); CHECK(delay_shown() == 252 || delay_shown() == 248); /* its own TAP button */

    /* Exact bytes: delay, dlytime, 0.5 s. */
    mustang_tap(&s, 2, now); run(500); mustang_tap(&s, 2, now);
    for (i = 0; i < 100; ++i, now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_DELAY) break;
        mustang_sent(&s, now);
    }
    CHECK(is_hex(29, "35001a0a18a201150a0564656c61791207646c7974696d651d0000003f"));
    mustang_failed(&s, now); delays = 0; run(100); CHECK(delays == 1 && sent_time == 0.5f); /* radio busy */

    /* Another preset: nothing carries over, and tapping before the answer still counts. */
    asked = delays = 0;
    mustang_tap(&s, 2, now); amp_slot(7); CHECK(delay_shown() == 0); run(10);
    mustang_tap(&s, 2, now); tap_after(400); run(200); CHECK(asked == 3 && !delays && delay_shown() == 400);
    amp_time("delay", "delaytime", 0.8f); run(100); CHECK(delays == 1 && sent_time == 0.4f && delay_shown() == 400);
    /* A preset without a delay says so, and is asked again only by tapping. */
    asked = 0; amp_slot(8); run(3000); CHECK(asked == 3 && (s.tap_none & 4));
    mustang_tap(&s, 2, now); CHECK(!(s.tap_none & 4)); run(2500); CHECK(asked == 6 && (s.tap_none & 4) && delays == 1);
    /* Closed: a preset change asks nothing. */
    mustang_tap_open(&s, 0); asked = 0; amp_slot(9); run(1000); CHECK(!asked);
    /* No taps while another preset loads. */
    mustang_tap_open(&s, 1); run(100); amp_time("delay", "time", 0.5f); mustang_step(&s, 1);
    delays = 0; mustang_tap(&s, 2, now); mustang_tap(&s, 2, now + 400); run(100); CHECK(!delays && !s.tap_used);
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

/* Another task changes preset, or the link restarts, at any point while a preset arrives. */
static uint32_t when, passed, last_size, longest;
static uint8_t what, storm_window[MUSTANG_WINDOW + 2];
static void interrupt_it(void)
{
    if (s.doc_size > last_size && s.doc_size - last_size > longest) longest = s.doc_size - last_size;
    last_size = s.doc_size;
    if (passed++ != when) return;
    if (what == 0) mustang_select(&s, 9);
    else if (what == 1) { mustang_reset(&s, now); s.names = names; s.window = storm_window + 1; }
    else { mustang_reset(&s, now); s.names = names; } /* the Mustang screen closed */
}
static void storm(void)
{
    mustang_view_t v;
    memset(storm_window, 0xa5, sizeof(storm_window));
    longest = 0;
    for (what = 0; what < 3; ++what)
        for (when = 0; when < 1500; when += 7) {
            between = 0;
            start(5000); s.names = names; s.window = storm_window + 1; amp_slot(4);
            passed = last_size = 0; between = interrupt_it;
            amp_doc(doc_amp, sizeof(doc_amp), 117);
            between = 0;
            mustang_view(&s, &v);
            if (passed > when) CHECK(!v.models[0] && !v.models[1] && !v.models[2] && !v.models[3] && !s.doc_left);
            if (what != 2) { /* and the next one still works */
                now += 2000; start(5000); s.names = names; s.window = storm_window + 1; amp_slot(9);
                amp_doc(doc_amp, sizeof(doc_amp), 117); CHECK(is_model(0, "COMP", "") && is_model(3, "MOD", "HALL"));
            }
        }
    CHECK(storm_window[0] == 0xa5 && storm_window[MUSTANG_WINDOW + 1] == 0xa5);
    CHECK(longest && longest <= MUSTANG_COPY_STEP + 1);
    CHECK(!locked && !lock_errors);
    printf("at most %u letters unpacked without a pause\n", longest);

    /* Browsing quickly asks for no preset until it pauses. */
    {
        int i, reads = 0;
        start(5000); s.names = names; s.window = storm_window + 1; amp_slot(4); pump(2000);
        for (i = 0; i < 30; ++i) {
            uint32_t end = now + 150;
            mustang_step(&s, 1);
            for (; now < end; now += 2) if (mustang_next(&s, now, out)) {
                reads += s.sending == MUSTANG_SEND_MODELS;
                if (s.sending == MUSTANG_SEND_PRESET) { uint8_t slot = s.sending_arg; mustang_sent(&s, now); amp_slot(slot); }
                else mustang_sent(&s, now);
            }
        }
        CHECK(!reads);
        for (i = 0; i < 1000; ++i, now += 2) if (mustang_next(&s, now, out)) { reads += s.sending == MUSTANG_SEND_MODELS; mustang_sent(&s, now); }
        CHECK(reads >= 1);
    }
}

/* How many times the pedal's setting was sent in the next while; out keeps the last. */
static int pedal_sent(uint32_t limit)
{
    int count = 0; uint32_t end = now + limit; uint8_t last[MUSTANG_PACKET_MAX];
    for (; now != end; now += 2) if (mustang_next(&s, now, out)) {
        if (s.sending == MUSTANG_SEND_PEDAL) { count++; memcpy(last, out, sizeof(last)); }
        CHECK(!(s.sending == MUSTANG_SEND_DIAL && s.sending_arg == 1) || !mustang_pedal(&s) || s.vol_out == s.dials[1]);
        mustang_sent(&s, now);
    }
    if (count) memcpy(out, last, sizeof(last));
    return count;
}
static void pedal(void)
{
    static uint8_t window[MUSTANG_WINDOW], pedals[MUSTANG_PRESETS];
    mustang_view_t v;
    int i, k, before, value;
    for (i = 1; i <= MUSTANG_MODELS; ++i) for (k = 0; k < 4; ++k) if (i > mustang_model_first[k] && i <= mustang_model_first[k + 1]) CHECK(mustang_model_effect((uint8_t)i) == k);
    for (i = 1; i <= (int)(sizeof(mustang_settings) / sizeof(mustang_settings[0])); ++i) {
        CHECK(i < 64);
        for (before = -9999, k = 0; k < 128; ++k) { value = mustang_pedal_value((uint8_t)i, (uint8_t)k); if (value < before) break; before = value; }
        CHECK(k == 128 && before == mustang_units[mustang_settings[i - 1].unit].max);
        CHECK(mustang_pedal_value((uint8_t)i, 0) == mustang_units[mustang_settings[i - 1].unit].min);
    }
    CHECK(!mustang_pedal_valid(0) && !mustang_pedal_valid(255) && !mustang_pedal_valid(2) && mustang_pedal_valid(1) && !mustang_pedal_valid(64) && mustang_pedal_valid(64 | 20));
    memset(&s, 0, sizeof(s)); start(5000); s.names = names; s.window = window; amp_slot(4); s.pedals = pedals;
    pump(300); amp_doc(doc_amp, sizeof(doc_amp), 117); amp_dial(1, -20.0f, 1); amp_answers(6000);
    s.models[1] = 13; mustang_settings_open(&s, 1); amp_answers(600);
    /* Not touched yet: assigning sends nothing. */
    CHECK(mustang_pedal_assign(&s, 3) == 1 && pedals[4] == (64 | 20)); CHECK(pedal_sent(1000) == 0);
    mustang_expression(&s, 127); CHECK(pedal_sent(200) == 1);
    CHECK(!memcmp(out + 10, "mod", 3) && !memcmp(out + 15, "fdbklvl", 7) && !memcmp(out + 23, "\x66\x66\x66\x3f", 4)); /* 0.9 */
    mustang_view(&s, &v); CHECK(v.pedal == (64 | 20) && v.pedal_here && v.dials[5] == 90 && !v.swapped); /* capped, and on screen */
    mustang_expression(&s, 0); CHECK(pedal_sent(200) == 1 && s.set_values[3] == 0); CHECK(pedal_sent(3000) == 0);
    CHECK(mustang_volume(&s) == s.dials[1]); /* no longer a volume pedal here */
    for (i = 0, k = 0; k < 100; ++k) { mustang_expression(&s, (uint8_t)k); i += pedal_sent(10); }
    CHECK(i > 5 && i <= 21); /* spaced while it moves */
    pedal_sent(200); CHECK(s.ped_out == mustang_pedal_value(20, 99));
    /* The knob still works until the foot moves again. */
    amp_answers(1500); mustang_setting(&s, 3, -2); CHECK(pedal_sent(500) == 0); mustang_expression(&s, 50); CHECK(pedal_sent(200) == 1);
    /* Radio busy: tried again. */
    mustang_expression(&s, 90); for (k = 0; k < 200 && !(mustang_next(&s, now, out) && s.sending == MUSTANG_SEND_PEDAL); ++k, now += 2) if (s.sending) mustang_sent(&s, now);
    CHECK(k < 200); mustang_failed(&s, now); CHECK(pedal_sent(200) == 1);
    /* Another effect without that setting: nothing is sent; with it: sent once it is in place. */
    s.models[1] = 12; pump(2); CHECK(pedal_sent(500) == 0); mustang_view(&s, &v); CHECK(v.pedal && !v.pedal_here);
    s.models_seen = 1; mustang_swap(&s, 1, 1, now); CHECK(pedal_sent(600) == 0); amp_swap("mod", mustang_models[s.models[1] - 1].id); CHECK(pedal_sent(300) == 1);
    /* Another preset has a volume pedal, and it comes back with this one. */
    mustang_select(&s, 7); CHECK(pedal_sent(100) == 0); amp_slot(7); pump(300); amp_dial(1, -20.0f, 1); s.models[1] = 13;
    CHECK(pedal_sent(500) == 0 && s.vol_out == mustang_volume(&s) && s.vol_out < -200);
    mustang_select(&s, 4); pump(100); amp_slot(4); CHECK(pedal_sent(300) == 0); amp_dial(1, -20.0f, 1); s.models[1] = 13; CHECK(pedal_sent(300) == 1); CHECK(mustang_volume(&s) == -200);
    /* The same switch again: volume. Loud settings are refused, empty places ignored. */
    s.models_seen = 1; mustang_settings_open(&s, 1); amp_answers(1500); CHECK(mustang_pedal_assign(&s, 3) == 2 && !pedals[4]); CHECK(volume_sent(300) < -200);
    s.models[0] = 1; mustang_settings_open(&s, 0); CHECK(mustang_pedal_assign(&s, 1) == 3 && !pedals[4]); CHECK(mustang_pedal_assign(&s, 0) == 1);
    s.models[0] = 5; pump(2); mustang_settings_open(&s, 0); CHECK(mustang_pedal_assign(&s, 3) == 0 && pedals[4] == 1);
    mustang_reset(&s, now); CHECK(s.pedals == pedals);
    memset(&s, 0, sizeof(s));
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
    dials(); tone(); favorites(); expression(); boost(); quiet(); models(); storm(); lights(); swaps(); saving(); settings();
    eq_knob();
    tempo(); tempos(); pedal();
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
