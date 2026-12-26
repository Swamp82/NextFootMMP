/* Fender Mustang Micro Plus control for Nexfoot.
 *
 * Turns the MIDI the pedal already sends into the amp's own BLE messages:
 *   Program Change 0..99   select amp preset 1..100
 *   CC 102 / 103 (>= 64)   next / previous preset
 *   CC 104..107            stomp, mod, delay, reverb: >= 64 on, < 64 off
 * Any MIDI channel. Everything else is ignored.
 *
 * Only reads, heartbeats, preset selection and unsaved live edits are sent;
 * nothing here writes to the amp's preset memory.
 *
 * Pure logic without SDK calls, so tests/test_mustang.c can run it on a PC.
 * The caller serializes access between the TX pump and the GATT callback. */
#ifndef MD400_MUSTANG_H
#define MD400_MUSTANG_H
#include <stdint.h>
#include <string.h>

#define MUSTANG_PRESETS       100
#define MUSTANG_NONE          0xff
#define MUSTANG_PACKET_MAX    40
#define MUSTANG_CC_NEXT       102
#define MUSTANG_CC_PREV       103
#define MUSTANG_CC_EFFECT     104
#define MUSTANG_EFFECTS       4
#define MUSTANG_HELLO_STEPS   7
#define MUSTANG_HELLO_GAP_MS  150
#define MUSTANG_BEAT_MS       250 /* the amp needs one at least every 500 ms */
#define MUSTANG_FRAME_GAP_MS  20
#define MUSTANG_CONFIRM_MS    600
#define MUSTANG_FAIL_LIMIT    250 /* pump ticks, about 0.5 s */

/* 90559580-b707-11ee-acb1-7b7e30f1af54 */
static const uint8_t mustang_service_uuid[16] = {
    0x90, 0x55, 0x95, 0x80, 0xb7, 0x07, 0x11, 0xee, 0xac, 0xb1, 0x7b, 0x7e, 0x30, 0xf1, 0xaf, 0x54};
/* 820a7e34-4e0a-4f90-8520-04ebce35a3a1, pedal to amp */
static const uint8_t mustang_request_uuid[16] = {
    0x82, 0x0a, 0x7e, 0x34, 0x4e, 0x0a, 0x4f, 0x90, 0x85, 0x20, 0x04, 0xeb, 0xce, 0x35, 0xa3, 0xa1};
/* 1017adcc-dcbc-4387-a59f-2546b2ea5bb0, amp to pedal */
static const uint8_t mustang_response_uuid[16] = {
    0x10, 0x17, 0xad, 0xcc, 0xdc, 0xbc, 0x43, 0x87, 0xa5, 0x9f, 0x25, 0x46, 0xb2, 0xea, 0x5b, 0xb0};

enum {
    MUSTANG_SEND_NOTHING = 0,
    MUSTANG_SEND_HELLO,
    MUSTANG_SEND_BEAT,
    MUSTANG_SEND_PRESET,
    MUSTANG_SEND_EFFECT,
};

typedef struct {
    uint32_t last_tx_ms;
    uint32_t last_beat_ms;
    uint32_t select_ms;
    uint16_t failures;
    uint8_t hello;          /* startup messages sent so far */
    uint8_t slot;           /* zero-based preset the amp last confirmed */
    uint8_t wanted;         /* preset waiting to be sent */
    uint8_t selecting;      /* preset sent, not yet confirmed */
    uint8_t effect_pending; /* bit per effect */
    uint8_t effect_on;      /* bit per effect */
    uint8_t sending;        /* what mustang_next() last returned */
    uint8_t sending_arg;
    uint8_t status;         /* MIDI parser */
    uint8_t data[2];
    uint8_t used;
    uint8_t sysex;
    uint8_t multi;          /* inside a multi-frame reply */
} mustang_t;

static inline void mustang_reset(mustang_t *s, uint32_t now)
{
    memset(s, 0, sizeof(*s));
    s->slot = s->wanted = s->selecting = MUSTANG_NONE;
    s->last_beat_ms = now;
    s->last_tx_ms = now - MUSTANG_HELLO_GAP_MS;
}

/* ---- MIDI in ---- */

static inline void mustang_step(mustang_t *s, uint8_t forward)
{
    uint8_t from = s->wanted != MUSTANG_NONE ? s->wanted
                 : s->selecting != MUSTANG_NONE ? s->selecting : s->slot;
    if (from >= MUSTANG_PRESETS) return; /* current preset not known yet */
    s->wanted = (uint8_t)((from + (forward ? 1 : MUSTANG_PRESETS - 1)) % MUSTANG_PRESETS);
    s->effect_pending = 0;
}

static inline void mustang_message(mustang_t *s)
{
    uint8_t kind = s->status & 0xf0, a = s->data[0], b = s->data[1];
    if (kind == 0xc0) {
        if (a < MUSTANG_PRESETS) {
            s->wanted = a;
            s->effect_pending = 0; /* belonged to the previous preset */
        }
    } else if (kind == 0xb0) {
        if (a == MUSTANG_CC_NEXT || a == MUSTANG_CC_PREV) {
            if (b >= 64) mustang_step(s, a == MUSTANG_CC_NEXT);
        } else if (a >= MUSTANG_CC_EFFECT && a < MUSTANG_CC_EFFECT + MUSTANG_EFFECTS) {
            uint8_t bit = (uint8_t)(1u << (a - MUSTANG_CC_EFFECT));
            s->effect_on = b >= 64 ? (uint8_t)(s->effect_on | bit) : (uint8_t)(s->effect_on & ~bit);
            s->effect_pending |= bit;
        }
    }
}

/* Raw MIDI byte stream; messages may be split between calls. */
static inline void mustang_midi(mustang_t *s, const uint8_t *in, uint16_t length)
{
    uint16_t i;
    for (i = 0; i < length; ++i) {
        uint8_t b = in[i];
        if (b >= 0xf8) continue;
        if (b & 0x80) {
            s->sysex = b == 0xf0;
            s->status = b < 0xf0 ? b : 0;
            s->used = 0;
            continue;
        }
        if (s->sysex || !s->status) continue;
        s->data[s->used++] = b;
        if (s->used == (((s->status & 0xe0) == 0xc0) ? 1 : 2)) {
            s->used = 0;
            mustang_message(s);
        }
    }
}

/* ---- to the amp ---- */

static inline uint8_t mustang_effect_packet(uint8_t effect, uint8_t on, uint8_t *out)
{
    static const char *const nodes[MUSTANG_EFFECTS] = {"stomp", "mod", "delay", "reverb"};
    uint8_t name = (uint8_t)strlen(nodes[effect]);
    uint8_t body = (uint8_t)(2 + name + 2 + 6 + 2), n = 0;
    out[n++] = 0x35; out[n++] = 0; out[n++] = (uint8_t)(body + 5);
    out[n++] = 0x0a; out[n++] = (uint8_t)(body + 3);   /* toneRequest */
    out[n++] = 0xa2; out[n++] = 0x01; out[n++] = body; /* setParameterRequest */
    out[n++] = 0x0a; out[n++] = name;
    memcpy(out + n, nodes[effect], name); n = (uint8_t)(n + name);
    out[n++] = 0x12; out[n++] = 6;
    memcpy(out + n, "bypass", 6); n = (uint8_t)(n + 6);
    out[n++] = 0x30; out[n++] = on ? 0 : 1;
    return n;
}

/* Next packet due at `now`, or 0. Call mustang_sent() or mustang_failed() after. */
static inline uint8_t mustang_next(mustang_t *s, uint32_t now, uint8_t out[MUSTANG_PACKET_MAX])
{
    static const uint8_t hello[MUSTANG_HELLO_STEPS][10] = { /* length, bytes */
        {5, 0x35, 0, 2, 0x1a, 0x00},
        {7, 0x35, 0, 4, 0x0a, 0x02, 0x3a, 0x00},
        {7, 0x35, 0, 4, 0x0a, 0x02, 0x72, 0x00},
        {9, 0x35, 0, 6, 0x0a, 0x04, 0x22, 0x02, 0x08, 0x01},
        {8, 0x35, 0, 5, 0x0a, 0x03, 0xb2, 0x01, 0x00},
        {8, 0x35, 0, 5, 0x0a, 0x03, 0xca, 0x01, 0x00},
        {7, 0x35, 0, 4, 0x1a, 0x02, 0x08, 0x01},
    };
    static const uint8_t beat[8] = {0x35, 0, 5, 0x0a, 0x03, 0xc2, 0x01, 0x00};
    uint32_t idle = now - s->last_tx_ms;
    uint8_t i;

    s->sending = MUSTANG_SEND_NOTHING;
    if (s->hello < MUSTANG_HELLO_STEPS) {
        if (idle < MUSTANG_HELLO_GAP_MS) return 0;
        s->sending = MUSTANG_SEND_HELLO;
        memcpy(out, hello[s->hello] + 1, hello[s->hello][0]);
        return hello[s->hello][0];
    }
    if (idle < MUSTANG_FRAME_GAP_MS) return 0;
    if (now - s->last_beat_ms >= MUSTANG_BEAT_MS) {
        s->sending = MUSTANG_SEND_BEAT;
        memcpy(out, beat, sizeof(beat));
        return sizeof(beat);
    }
    if (s->wanted != MUSTANG_NONE) {
        static const uint8_t select[8] = {0x35, 0, 6, 0x0a, 0x04, 0x42, 0x02, 0x08};
        s->sending = MUSTANG_SEND_PRESET;
        s->sending_arg = s->wanted;
        memcpy(out, select, sizeof(select));
        out[8] = s->wanted; /* below 128, so one varint byte */
        return 9;
    }
    /* Let a new preset finish loading, or it would undo the effect change. */
    if (s->selecting != MUSTANG_NONE) {
        if (now - s->select_ms < MUSTANG_CONFIRM_MS) return 0;
        s->selecting = MUSTANG_NONE;
    }
    for (i = 0; i < MUSTANG_EFFECTS; ++i) {
        if (s->effect_pending & (1u << i)) {
            uint8_t on = (s->effect_on >> i) & 1;
            s->sending = MUSTANG_SEND_EFFECT;
            s->sending_arg = (uint8_t)(i | (on << 4));
            return mustang_effect_packet(i, on, out);
        }
    }
    return 0;
}

static inline void mustang_finish(mustang_t *s, uint32_t now, uint8_t delivered)
{
    uint8_t arg = s->sending_arg;
    /* Heartbeats still getting through must not hide a stuck command. */
    if (s->sending != MUSTANG_SEND_BEAT || !delivered) s->failures = 0;
    s->last_tx_ms = now;
    switch (s->sending) {
    case MUSTANG_SEND_HELLO:
        s->hello++;
        s->last_beat_ms = now;
        break;
    case MUSTANG_SEND_BEAT:
        s->last_beat_ms = now;
        break;
    case MUSTANG_SEND_PRESET:
        /* Keep a newer request that arrived while this one went out. */
        if (s->wanted == arg) s->wanted = MUSTANG_NONE;
        if (delivered) { s->selecting = arg; s->select_ms = now; }
        break;
    case MUSTANG_SEND_EFFECT:
        if (((s->effect_on >> (arg & 0x0f)) & 1) == (arg >> 4))
            s->effect_pending &= (uint8_t)~(1u << (arg & 0x0f));
        break;
    default:
        break;
    }
    s->sending = MUSTANG_SEND_NOTHING;
}

static inline void mustang_sent(mustang_t *s, uint32_t now) { mustang_finish(s, now, 1); }

/* Retry on later ticks, but never let one packet block the heartbeat forever. */
static inline void mustang_failed(mustang_t *s, uint32_t now)
{
    if (++s->failures >= MUSTANG_FAIL_LIMIT) mustang_finish(s, now, 0);
}

/* ---- from the amp ---- */

static inline uint8_t mustang_varint(const uint8_t *p, uint16_t end, uint16_t *at, uint32_t *value)
{
    uint8_t shift = 0;
    *value = 0;
    while (*at < end && shift < 35) {
        uint8_t b = p[(*at)++];
        *value |= (uint32_t)(b & 0x7f) << shift;
        if (!(b & 0x80)) return 1;
        shift += 7;
    }
    return 0;
}

/* Read one protobuf field. For length-delimited fields *value is the length
 * and *body the offset of the content. Returns 0 at the end or if malformed. */
static inline uint8_t mustang_field(const uint8_t *p, uint16_t end, uint16_t *at,
                                    uint32_t *number, uint16_t *body, uint32_t *value)
{
    uint32_t tag;
    if (*at >= end || !mustang_varint(p, end, at, &tag)) return 0;
    *number = tag >> 3;
    *body = 0;
    switch (tag & 7) {
    case 0: return mustang_varint(p, end, at, value);
    case 1: *value = 8; break;
    case 2: if (!mustang_varint(p, end, at, value)) return 0; break;
    case 5: *value = 4; break;
    default: return 0;
    }
    if (*value > (uint32_t)(end - *at)) return 0;
    *body = *at;
    *at = (uint16_t)(*at + *value);
    return 1;
}

/* One notification. Tracks the selected preset, also when it is changed on the
 * amp itself. That status is a single frame; longer replies are skipped. */
static inline void mustang_notify(mustang_t *s, const uint8_t *p, uint16_t length)
{
    uint16_t at = 3, body;
    uint32_t number, value;
    if (length < 3 || p[0] < 0x33 || p[0] > 0x35 || p[1]) return;
    if (p[0] != 0x35) { s->multi = 1; return; }
    if (s->multi) { s->multi = 0; return; }
    if (p[2] != length - 3) return;
    while (mustang_field(p, length, &at, &number, &body, &value)) {
        uint16_t status_at = body, status_end = (uint16_t)(body + value);
        if (number != 2 || !body) continue;
        while (mustang_field(p, status_end, &status_at, &number, &body, &value)) {
            uint16_t in = body, in_end = (uint16_t)(body + value);
            uint32_t slot = 0, loaded = 0; /* protobuf leaves out zeros */
            if (number != 5 || !body) continue;
            while (mustang_field(p, in_end, &in, &number, &body, &value)) {
                if (body) continue;
                if (number == 1) slot = value;
                else if (number == 4) loaded = value;
            }
            if (loaded == 1 && slot < MUSTANG_PRESETS) {
                s->slot = (uint8_t)slot;
                if (s->selecting == s->slot) s->selecting = MUSTANG_NONE;
            }
        }
    }
}
#endif
