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
/* Run the 2 ms pump until something other than a heartbeat is sent. */
static uint8_t pump(uint32_t limit)
{
    uint32_t end = now + limit;
    for (; now != end; now += 2) {
        uint8_t n = mustang_next(&s, now, out), beat = s.sending == MUSTANG_SEND_BEAT;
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
    mustang_notify(&s, f, sizeof(f));
}
static void start(uint32_t at)
{
    int i;
    now = at; mustang_reset(&s, now);
    for (i = 0; i < MUSTANG_HELLO_STEPS; ++i) pump(1000);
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
    midi(0xc5, 0, 0, 2);  CHECK(is_hex(pump(100), "3500060a0442020800"));
    midi(0xc0, 99, 0, 2); CHECK(is_hex(pump(100), "3500060a0442020863"));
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

    /* Replies: skip long ones, survive every truncation and random bytes. */
    amp_slot(3);
    { uint8_t first[] = {0x33, 0, 1, 0x12}, tail[] = {0x35, 0, 10, 0x12, 8, 8, 1, 0x2a, 4, 8, 9, 0x20, 1};
      mustang_notify(&s, first, 4); mustang_notify(&s, tail, sizeof(tail)); CHECK(s.slot == 3);
      mustang_notify(&s, tail, sizeof(tail)); CHECK(s.slot == 9); }
    { uint8_t zero[] = {0x35, 0, 8, 0x12, 6, 8, 1, 0x2a, 2, 0x20, 1};
      mustang_notify(&s, zero, sizeof(zero)); CHECK(s.slot == 0); }
    { uint32_t r = 1; static uint8_t g[260]; int k;
      for (i = 0; i < 300000; ++i) {
        uint16_t len = (uint16_t)(3 + (r >> 8) % 40);
        for (k = 0; k < len; ++k) { r = r * 1664525u + 1013904223u; g[k] = (uint8_t)(r >> 24); }
        g[0] = 0x35; g[1] = 0; g[2] = (uint8_t)(len - 3); if (i & 1) g[3] = 0x12;
        mustang_notify(&s, g, len);
        if (s.slot >= MUSTANG_PRESETS) break;
      }
      CHECK(i == 300000); }

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
