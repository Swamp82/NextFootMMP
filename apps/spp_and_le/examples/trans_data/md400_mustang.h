/* Fender Mustang Micro Plus control for Nexfoot.
 *
 * Turns the MIDI the pedal already sends into the amp's own BLE messages:
 *   Program Change 0..99   select amp preset 1..100
 *   CC 102 / 103 (>= 64)   next / previous preset
 *   CC 104..107            stomp, mod, delay, reverb: >= 64 on, < 64 off
 * Any MIDI channel. Everything else is ignored.
 *
 * Only reads, heartbeats, preset selection, the EQ setting, the tuner switch and
 * unsaved live edits are sent; nothing here writes to the amp's preset memory.
 *
 * Pure logic without SDK calls, so tests/test_mustang.c can run it on a PC.
 * The caller serializes access between the TX pump and the GATT callback. */
#ifndef MD400_MUSTANG_H
#define MD400_MUSTANG_H
#include <stdint.h>
#include <string.h>

#define MUSTANG_PRESETS       100
/* Held for each byte received, not for a whole notification: unpacking a preset
 * takes too long to keep the radio's interrupts waiting. */
#ifndef MUSTANG_LOCK
#define MUSTANG_LOCK()
#define MUSTANG_UNLOCK()
#endif
#define MUSTANG_COPY_STEP     16   /* letters copied under one lock */
#define MUSTANG_MODELS_MS     400  /* read a preset's effects once browsing pauses */
#define MUSTANG_NONE          0xff
#define MUSTANG_PACKET_MAX    48
#define MUSTANG_SWAP_SETTLE_MS 200 /* swap only to the effect where the knob stops */
#define MUSTANG_SAVE_MS       4000 /* no answer by then: say it was not saved */
#define MUSTANG_SAVE_SHOW_MS  1500
#define MUSTANG_SWAP_CHECK_MS 1000 /* not confirmed by then: read the preset again */
#define MUSTANG_CC_NEXT       102
#define MUSTANG_CC_PREV       103
#define MUSTANG_CC_EFFECT     104
#define MUSTANG_EFFECTS       4
#define MUSTANG_DIALS         6    /* gain, volume, bass, middle, treble, reverb level */
#define MUSTANG_DIAL_TONE     2    /* the first of the second knob page */
#define MUSTANG_DIAL_REVERB   5
#define MUSTANG_DIAL_EQ       MUSTANG_DIALS /* not a dial: the amp's EQ buttons */
#define MUSTANG_EQS           9
#define MUSTANG_EQ_SETTLE_MS  150  /* send only where the knob stops */
#define MUSTANG_EQ_CHECK_MS   800  /* no answer by then: ask */
#define MUSTANG_ITEMS         (MUSTANG_EFFECTS + MUSTANG_DIALS)
#define MUSTANG_ALL           ((1u << MUSTANG_ITEMS) - 1)
#define MUSTANG_DIAL_GAP_MS   50   /* between changes while a knob turns */
#define MUSTANG_DIAL_CHECK_MS 400  /* then read back what the amp kept */
#define MUSTANG_LAYOUT_ABOUT  11
#define MUSTANG_LAYOUT_BT     12
#define MUSTANG_VOLUME_MAX    (-100) /* -10.0 dB: these are headphones */
#define MUSTANG_BOOST         40     /* 4.0 dB louder for a solo until it is set, up to that limit */
#define MUSTANG_BOOST_MIN     10
#define MUSTANG_BOOST_MAX     100
#define MUSTANG_MUTED         (-400) /* -40.0 dB, the lowest volume */
/* ModalContext values. Their neighbors start restores and factory resets: send no others. */
#define MUSTANG_TUNER_ENABLE  6
#define MUSTANG_TUNER_DISABLE 7
#define MUSTANG_TIMES         3    /* names the delay models use for their time */
#define MUSTANG_TAPS          4    /* gaps averaged */
#define MUSTANG_TAP_MIN_MS    150  /* closer than this is contact bounce */
#define MUSTANG_TAP_END_MS    2000 /* after a pause the next tap starts afresh */
#define MUSTANG_DELAY_MIN_MS  30
#define MUSTANG_DELAY_MAX_MS  1500
#define MUSTANG_TURN_MIN_MS   100  /* a modulation at 10 Hz */
#define MUSTANG_TURN_MAX_MS   10000
#define MUSTANG_TAP_ASKS      (MUSTANG_TIMES + 2) /* the delay's time by each name, the mod's rate, the reverb's */
#define MUSTANG_TAP_QUIET_MS  800  /* answers may still be about an earlier change */
#define MUSTANG_TAP_NUDGE_MS  200  /* pressing a knob may turn it a little */
#define MUSTANG_HALL          25   /* the one reverb with a rate */
#define MUSTANG_DIVISIONS     10
#define MUSTANG_QUARTER       4
#define MUSTANG_HELLO_STEPS   7
#define MUSTANG_HELLO_GAP_MS  150
#define MUSTANG_BEAT_MS       250 /* the amp needs one at least every 500 ms */
#define MUSTANG_FRAME_GAP_MS  20
#define MUSTANG_CONFIRM_MS    600
#define MUSTANG_NAME_LEN      16
#define MUSTANG_FAVORITES     4
#define MUSTANG_BODY_MAX      64
#define MUSTANG_WINDOW        2048 /* unpacked preset text kept to copy from; a power of two */
#define MUSTANG_WORD_MAX      32
#define MUSTANG_MODELS        25
#define MUSTANG_READ_MS       800  /* ask again for effects not reported by then */
#define MUSTANG_READ_TRIES    3
#define MUSTANG_TEMPOS        (MUSTANG_TIMES + 1) /* the delay's time by each name, then the mod's rate */
#define MUSTANG_TEMPO_TRIES   2
#define MUSTANG_TEMPO_MS      1000 /* after choosing a preset, and once its names are in */
#define MUSTANG_DARK_MS       400  /* the longest a switched-on effect goes dark in each beat */
#define MUSTANG_FAINT_MS      2000 /* between faint blinks at most, and without a tempo */
#define MUSTANG_TOUCH_MS      300  /* lit at once when switched on, whatever the beat */
#define MUSTANG_RX_GAP_MS     1000 /* a reply this late has lost its end */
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
    MUSTANG_SEND_READ,
    MUSTANG_SEND_DIAL,
    MUSTANG_SEND_EQ,
    MUSTANG_SEND_EQ_READ,
    MUSTANG_SEND_DELAY,
    MUSTANG_SEND_DELAY_READ,
    MUSTANG_SEND_TUNER,
    MUSTANG_SEND_MODELS,
    MUSTANG_SEND_TEMPO_READ,
    MUSTANG_SEND_SWAP,
    MUSTANG_SEND_SAVE,
    MUSTANG_SEND_SETTING,
    MUSTANG_SEND_SETTING_READ,
    MUSTANG_SEND_PEDAL,
};

enum { /* reply parser */
    MUSTANG_RX_IDLE = 0,
    MUSTANG_RX_JUNK,
    MUSTANG_RX_SIZE,
    MUSTANG_RX_TAG,
    MUSTANG_RX_SKIP,
    MUSTANG_RX_LENGTH,
    MUSTANG_RX_BODY,
};

/* What the display shows. */
enum { MUSTANG_LINK_BT_OFF = 0, MUSTANG_LINK_SEARCH, MUSTANG_LINK_READY };
typedef struct {
    uint8_t link;
    uint8_t layout;   /* footswitches: 0 effects, 1 presets, 2 tap tempo; 3: tiles show the tone knobs;
                       * 4 favorites, 5 editing them,
                       * 6 tuner and mute, 7 asking whether to save the favorites,
                       * 8 effects, with knobs that swap them, 9 asking whether to save them,
                       * 10 the settings of one effect, shown as dials 2 to 5 */
    uint8_t preset;   /* zero-based, or MUSTANG_NONE */
    uint8_t pending;  /* the amp has not confirmed the preset yet */
    uint8_t known;    /* bit per effect: state reported */
    uint8_t on;       /* bit per effect */
    uint8_t models[MUSTANG_EFFECTS]; /* index into mustang_models plus one; 0 unknown, MUSTANG_NONE empty */
    uint8_t previous; /* preset before this one, or MUSTANG_NONE */
    uint8_t dial;       /* knob to show instead of the name: 1 gain, 2 volume, 3 EQ, or 0 */
    uint8_t dial_known;
    uint8_t dial_none;  /* bit per dial: asked, but this preset has no such setting */
    uint8_t reverb_db;
    int16_t dials[MUSTANG_DIALS]; /* hundredths; volume, and reverb if reverb_db: tenths of a dB */
    uint8_t eq;         /* zero-based, or MUSTANG_NONE */
    uint8_t tap_at;     /* the effect last tapped or turned, or MUSTANG_NONE */
    uint8_t tap_lit;    /* tile lit by every other tap, or MUSTANG_NONE */
    uint8_t tap_none;   /* bit per effect: nothing to set. In layout 2 dials 0 to 3 hold each
                         * effect's beat in ms, and dial 4 the divisions, 4 bits for each */
    uint16_t delay_ms;  /* 0 until known */
    uint16_t mod_ms;    /* one turn of the modulation; 0 until known */
    uint16_t hall_ms;   /* one turn of the reverb's modulation; 0 until known */
    uint32_t beat_ms;   /* time of the last tap for the delay */
    uint8_t favorites[MUSTANG_FAVORITES]; /* zero-based presets, or MUSTANG_NONE */
    uint8_t favorite_edit;   /* the one last turned while editing, or MUSTANG_NONE */
    uint8_t favorite_note;   /* bit per favorite: just stored */
    uint8_t favorite_failed; /* ... but could not be saved */
    uint8_t swapped;         /* an effect or its settings changed and not saved */
    uint8_t exp;             /* expression pedal, 0 to 127 */
    uint8_t pedal;           /* what it controls in this preset: effect << 6 | setting, or 0: the volume */
    uint8_t pedal_here;      /* the preset's effect has that setting */
    uint8_t leaving;         /* EDIT is being held to leave for the MIDI screens */
    uint8_t set_model;       /* model whose settings are open, plus one, or 0 */
    uint8_t set_page;
    uint8_t save;            /* 1 saving to the amp, 2 saved, 3 not saved */
    uint8_t quiet;           /* tuner and mute asked for */
    uint8_t boost;           /* the solo boost is on */
    uint8_t boost_by;        /* how much louder it is, in tenths of a dB */
    uint8_t muted;           /* the volume is down */
    uint8_t tuner_on;        /* the amp says its tuner is on */
    uint8_t names_rev;       /* changes when a name does */
    uint8_t memory;          /* one more than the fewest free 128-byte pages since power-on; 0 hides it */
    const char (*names)[MUSTANG_NAME_LEN]; /* all presets, or 0 */
    char name[MUSTANG_NAME_LEN + 1];
    uint8_t amp_lock;       /* only this amp may connect */
    uint8_t amp[2];         /* a short code that tells amps apart */
} mustang_view_t;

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
    uint8_t previous;       /* preset before the current one */
    uint8_t effect_known;   /* bit per effect: the amp told us its state */
    uint16_t read_pending;  /* bit per effect, then per dial: ask for its state */
    uint8_t dial_known;     /* bit per dial */
    uint8_t dial_pending;
    uint8_t dial_check;
    uint8_t reverb_db;      /* this reverb stores its level in dB, not 0 to 1 */
    int16_t dials[MUSTANG_DIALS];
    uint32_t dial_ms;
    uint8_t quiet;          /* tuner and mute */
    uint8_t muted;          /* mute_volume holds the volume to go back to */
    uint8_t tuner_on;       /* as the amp reports it */
    uint8_t tuner_send;     /* MUSTANG_TUNER_x waiting to be sent, or 0 */
    uint8_t resume;         /* link lost while muted: preset to bring back, plus one, or 0 */
    int16_t mute_volume;
    uint8_t exp;            /* expression pedal: 0 heel to 127 toe */
    uint8_t *pedals;        /* caller's MUSTANG_PRESETS bytes, or 0: as pedal in the view */
    uint8_t ped_at;         /* what was last sent for it, and its value */
    int16_t ped_out;
    uint32_t ped_ms;
    uint8_t exp_used;       /* it has moved since power-on */
    uint8_t exp_resume;     /* link lost with the volume pedalled down: preset, plus one, or 0 */
    int16_t exp_base;       /* ... and the volume that preset really has */
    int16_t vol_out;        /* what the amp was last told, or said */
    uint8_t boost;          /* solo boost, until the preset changes */
    uint8_t boost_set;      /* how much, in tenths of a dB; 0 until it is set */
    uint8_t eq;             /* for every preset; MUSTANG_NONE until reported */
    uint8_t eq_pending;
    uint8_t eq_turned;      /* since the last tick */
    uint8_t eq_check;       /* waiting for the amp to report it */
    uint32_t eq_ms;
    uint8_t tap_open;       /* tap tempo is on screen */
    uint8_t tap_ask;        /* bit per MUSTANG_TAP_ASKS: ask whether the effect has it */
    uint8_t tap_none;       /* bit per effect: asked, and it has none */
    uint8_t tap_known;      /* bit per effect: it has a tempo */
    uint8_t tap_pending;    /* bit per effect: send its tempo */
    uint8_t tap_at;         /* effect the taps are for, or MUSTANG_NONE */
    uint8_t tap_div[MUSTANG_EFFECTS];   /* in mustang_divisions */
    uint16_t tap_beat[MUSTANG_EFFECTS]; /* ms from tap to tap */
    uint32_t tap_sent_ms;
    uint32_t beat_ms;       /* the delay's last tap */
    uint8_t tap_time;       /* the name this delay uses, or MUSTANG_NONE */
    uint8_t tap_used;       /* a tap to measure from */
    uint8_t tap_count;      /* gaps held */
    uint8_t tap_lit;
    uint16_t delay_ms;      /* what the amp plays: beat times division */
    uint16_t mod_ms;
    uint16_t hall_ms;
    uint8_t tempo_ask;      /* bit per MUSTANG_TEMPOS: ask the amp */
    uint8_t tempo_tries;
    uint32_t tempo_ms;
    uint16_t tap_gaps[MUSTANG_TAPS];
    uint32_t tap_ms;
    uint32_t tap_asked_ms;
    uint8_t read_tries;
    uint32_t read_ms;
    char (*names)[MUSTANG_NAME_LEN]; /* caller's storage for all presets, or 0 */
    uint32_t rx_ms;
    uint32_t rx_value;      /* varint being read */
    uint32_t rx_left;       /* bytes left in the message */
    uint32_t rx_body_left;  /* bytes left in the current reply */
    uint8_t rx_shift;
    uint8_t rx_state;
    uint8_t rx_kind;
    uint8_t rx_used;
    uint8_t name_step;      /* 0 tag, 1 length, 2 text, 3 skip text, 4 skip number */
    uint8_t name_left;
    uint8_t name_at;
    uint8_t name_index;
    uint8_t names_rev;
    uint8_t rx_body[MUSTANG_BODY_MAX];
    /* Which effects the preset uses, picked out of the packed preset as it arrives. */
    uint8_t models[MUSTANG_EFFECTS];
    uint8_t models_seen;    /* the current preset has been read */
    uint8_t models_tries;
    uint8_t swap_pending;   /* bit per effect: put models[] in place */
    uint8_t swap_wait;      /* ... sent, not confirmed */
    uint8_t swapped;        /* since the preset was chosen or saved */
    uint8_t save;           /* as in the view */
    uint8_t save_sent;
    uint32_t save_ms;
    uint8_t set_open;       /* the settings of one effect are on screen */
    uint8_t set_effect;
    uint8_t set_model;      /* as in models[] */
    uint8_t set_page;       /* four at a time */
    uint8_t set_turn;       /* next page or effect, once every change has gone out */
    uint8_t set_known;      /* bit per setting on this page, as for the dials */
    uint8_t set_pending;
    uint8_t set_check;
    uint8_t set_ask;
    uint8_t set_tries;
    int16_t set_values[4];
    uint32_t set_ms;
    uint32_t swap_ms;
    uint32_t models_ms;
    uint8_t *window;        /* caller's MUSTANG_WINDOW bytes, or 0: no effect names */
    uint8_t doc_step;       /* 0 tag, 1 length, then LZ4: 2 token, 3 more length, 4 text,
                             * 5 and 6 offset, 7 more length, 8 not understood */
    uint8_t doc_token;
    uint8_t doc_quote;      /* in a string: 1, or 2 after a backslash */
    uint8_t doc_key;        /* the string before this one: 1 nodeId, 2 FenderId */
    uint8_t doc_node;       /* effect being described, or MUSTANG_NONE */
    uint8_t word_used;
    uint16_t doc_offset;
    uint32_t doc_count;
    uint32_t doc_size;      /* unpacked so far */
    uint32_t doc_left;      /* letters still to copy from the window */
    char word[MUSTANG_WORD_MAX];
} mustang_t;

/* The amp's effects, and names for them in two lines of at most six letters. */
static const struct { const char *id, *top, *bottom; } mustang_models[MUSTANG_MODELS] = {
    {"ACD_LargeOverdrive", "OVER", "DRIVE"},
    {"ACD_Greenbox", "GREEN", "BOX"},
    {"ACD_MythicDrive", "MYTHIC", "DRIVE"},
    {"ACD_Blackbox", "BLACK", "BOX"},
    {"ACD_VariFuzz", "VARI", "FUZZ"},
    {"ACD_BigFuzzGT", "BIG", "FUZZ"},
    {"ACD_Octobot", "OCTO", "BOT"},
    {"ACD_CompressorSimple", "COMP", ""},
    {"ACD_Sustain", "SUS", "TAIN"},
    {"ACD_MustangFiveBandEq1", "5-BAND", "EQ"},
    {"ACD_EcFilter", "ENV", "FILTER"},
    {"ACD_ChorusSine", "CHORUS", ""},
    {"ACD_FlangerTriangle", "FLANGE", ""},
    {"ACD_PhaserFender", "PHASER", ""},
    {"ACD_Vibratone", "VIBRA", "TONE"},
    {"ACD_TremoloSine", "TREM", ""},
    {"ACD_TremoloHarmonic", "HARM", "TREM"},
    {"ACD_BoilerPlateMono", "MONO", "DELAY"},
    {"ACD_BoilerPlateTapeLite", "TAPE", "DELAY"},
    {"ACD_ModDelay", "MOD", "DELAY"},
    {"ACD_BoilerPlateReverse", "REVRSE", "DELAY"},
    {"ACD_FenderLargeHall", "LARGE", "HALL"},
    {"ACD_FenderSmallRoom", "SMALL", "ROOM"},
    {"ACD_Spring65", "SPRING", ""},
    {"ACD_FenderLargeModulatedHall", "MOD", "HALL"},
};
/* Where each effect's own models start in that list. */
static const uint8_t mustang_model_first[MUSTANG_EFFECTS + 1] = {0, 11, 17, 21, MUSTANG_MODELS};
static inline uint8_t mustang_model_effect(uint8_t model)
{
    uint8_t i = 0;
    while (i < MUSTANG_EFFECTS - 1 && model > mustang_model_first[i + 1]) ++i;
    return i;
}

static const char *const mustang_nodes[MUSTANG_ITEMS] = {"stomp", "mod", "delay", "reverb", "amp", "amp",
                                                         "amp", "amp", "amp", "reverb"};
static const char *const mustang_params[MUSTANG_ITEMS] = {"bypass", "bypass", "bypass", "bypass",
                                                          "gain", "volume", "bass", "mid", "treb", "wetlvl"};
static const char *const mustang_times[MUSTANG_TIMES] = {"delaytime", "dlytime", "time"};
/* Longest first, in twelfths of a beat. */
static const struct { const char *name; uint8_t length; } mustang_divisions[MUSTANG_DIVISIONS] = {
    {"2/1", 96}, {"1/1", 48}, {"1/2", 24}, {"1/4.", 18}, {"1/4", 12}, {"1/8.", 9}, {"1/4T", 8}, {"1/8", 6}, {"1/8T", 4}, {"1/16", 3},
};
/* Units per 1.0 as the amp stores it, step per click, and limits. */
static const int16_t mustang_dial_scale[MUSTANG_DIALS] = {100, 10, 100, 100, 100, 100};
static const int16_t mustang_dial_step[MUSTANG_DIALS] = {2, 5, 2, 2, 2, 2};
static const int16_t mustang_dial_min[MUSTANG_DIALS] = {0, -400, 0, 0, 0, 0};
static const int16_t mustang_dial_max[MUSTANG_DIALS] = {100, MUSTANG_VOLUME_MAX, 100, 100, 100, 100};
#define MUSTANG_REVERB_DB_MIN (-300) /* the modulated hall: -30 to 0 dB */

/* What each effect's knobs are called, by the amp and on screen, and their units. */
enum { MUSTANG_UNIT_R = 0, MUSTANG_UNIT_FB, MUSTANG_UNIT_DB, MUSTANG_UNIT_WET, MUSTANG_UNIT_EQ, MUSTANG_UNIT_HZ, MUSTANG_UNIT_S };
#define MUSTANG_SETTINGS 9 /* the most any effect has */
static const struct { const char *id, *label; uint8_t unit; } mustang_settings[] = {
    {"gain", "GAIN", MUSTANG_UNIT_R},
    {"level", "LEVEL", MUSTANG_UNIT_R},
    {"lowtone", "BASS", MUSTANG_UNIT_R},
    {"midtone", "MIDDLE", MUSTANG_UNIT_R},
    {"hightone", "TREBLE", MUSTANG_UNIT_R},
    {"tone", "TONE", MUSTANG_UNIT_R},
    {"outputlevel", "OUTPUT", MUSTANG_UNIT_DB},
    {"mix", "MIX", MUSTANG_UNIT_R},
    {"treble", "TREBLE", MUSTANG_UNIT_R},
    {"output", "OUTPUT", MUSTANG_UNIT_R},
    {"octdown", "OCT DN", MUSTANG_UNIT_R},
    {"octup", "OCT UP", MUSTANG_UNIT_R},
    {"sensitivity", "SENS", MUSTANG_UNIT_R},
    {"threshold", "THRESH", MUSTANG_UNIT_R},
    {"dampingcoef", "DAMP", MUSTANG_UNIT_R},
    {"ratehz", "RATE", MUSTANG_UNIT_HZ},
    {"depth", "DEPTH", MUSTANG_UNIT_R},
    {"wetlvl", "LEVEL", MUSTANG_UNIT_R},
    {"lrphase", "PHASE", MUSTANG_UNIT_R},
    {"fdbklvl", "FEEDBK", MUSTANG_UNIT_FB},
    {"feedbacklvl", "FEEDBK", MUSTANG_UNIT_FB},
    {"intensity", "DEPTH", MUSTANG_UNIT_R},
    {"delaytime", "TIME", MUSTANG_UNIT_S},
    {"dlytime", "TIME", MUSTANG_UNIT_S},
    {"time", "TIME", MUSTANG_UNIT_S},
    {"feedback", "FEEDBK", MUSTANG_UNIT_FB},
    {"wowlevel", "WOW", MUSTANG_UNIT_R},
    {"chase", "CHASE", MUSTANG_UNIT_R},
    {"fblowcut", "LO CUT", MUSTANG_UNIT_R},
    {"fbhighcut", "HI CUT", MUSTANG_UNIT_R},
    {"modratehz", "MOD HZ", MUSTANG_UNIT_HZ},
    {"moddepth", "MOD DP", MUSTANG_UNIT_R},
    {"panratehz", "PAN HZ", MUSTANG_UNIT_HZ},
    {"pandepth", "PAN DP", MUSTANG_UNIT_R},
    {"decay", "DECAY", MUSTANG_UNIT_R},
    {"dwell", "DWELL", MUSTANG_UNIT_R},
    {"wetlvl", "LEVEL", MUSTANG_UNIT_WET},
    {"low", "LOW", MUSTANG_UNIT_EQ},
    {"lowmid", "LO-MID", MUSTANG_UNIT_EQ},
    {"mid", "MID", MUSTANG_UNIT_EQ},
    {"highmid", "HI-MID", MUSTANG_UNIT_EQ},
    {"high", "HIGH", MUSTANG_UNIT_EQ},
    {"gain", "GAIN", MUSTANG_UNIT_EQ},
};
/* Per 1.0 as the amp stores it, and limits: 0 to 1; feedback, kept short of running away; dB; seconds in hundredths. */
static const struct { int16_t scale, min, max; } mustang_units[] = {
    {100, 0, 100}, {100, 0, 90}, {10, -240, 0}, {10, -300, 0}, {10, -120, 120}, {100, 10, 1000}, {100, 3, 150},
};
/* Per model: places in mustang_settings plus one. */
static const uint8_t mustang_model_settings[MUSTANG_MODELS][MUSTANG_SETTINGS] = {
    {1, 2, 3, 4, 5},
    {1, 6, 7, 8},
    {1, 9, 10},
    {1, 6, 7},
    {1, 2},
    {1, 6, 7},
    {11, 12, 2},
    {0}, /* the compressor only has numbered presets */
    {13, 10},
    {38, 39, 40, 41, 42, 43},
    {2, 14, 15},
    {16, 17, 18},
    {16, 17, 18, 20, 19},
    {16, 17, 18, 21},
    {16, 17, 18, 20},
    {16, 18},
    {16, 22},
    {23, 26, 8},
    {24, 26, 37, 27},
    {24, 26, 8, 29, 30, 31, 32, 33, 34},
    {25, 26, 2, 28},
    {35, 36, 6, 18},
    {35, 36, 6, 18},
    {35, 36, 6, 18},
    {35, 36, 6, 37, 17, 16},
};

/* Place in mustang_settings plus one, or 0 if that knob has nothing to do. */
static inline uint8_t mustang_setting_at(uint8_t model, uint8_t page, uint8_t knob)
{
    uint8_t i = (uint8_t)(page * 4 + knob);
    return model && model <= MUSTANG_MODELS && knob < 4 && i < MUSTANG_SETTINGS ? mustang_model_settings[model - 1][i] : 0;
}

static inline uint8_t mustang_setting_pages(uint8_t model)
{
    return (uint8_t)(1 + (mustang_setting_at(model, 1, 0) != 0) + (mustang_setting_at(model, 2, 0) != 0));
}

static inline void mustang_reset(mustang_t *s, uint32_t now)
{
    /* The amp keeps the muted volume when the link drops, so put it right afterwards. */
    uint8_t resume = s->muted ? (uint8_t)(s->slot + 1) : s->resume; /* may be reset twice */
    uint8_t off = s->quiet || s->tuner_send == MUSTANG_TUNER_DISABLE;
    int16_t volume = s->mute_volume, out = s->vol_out;
    uint8_t exp = s->exp, used = s->exp_used, back = s->exp_resume;
    int16_t base = s->exp_base;
    uint8_t *pedals = s->pedals;
    uint8_t set = s->boost_set;
    if ((used || s->boost || (s->dial_pending & 2)) && (s->dial_known & 2)) { back = s->muted ? 0 : (uint8_t)(s->slot + 1); base = s->dials[1]; }
    memset(s, 0, sizeof(*s));
    s->pedals = pedals;
    s->boost_set = set;
    s->exp = exp;
    s->exp_used = used;
    s->exp_resume = back;
    s->exp_base = base;
    s->vol_out = out;
    s->resume = resume;
    s->mute_volume = volume;
    s->tuner_send = off ? MUSTANG_TUNER_DISABLE : 0;
    s->slot = s->wanted = s->selecting = s->previous = MUSTANG_NONE;
    s->eq = s->tap_time = s->tap_lit = s->tap_at = MUSTANG_NONE;
    memset(s->tap_div, MUSTANG_QUARTER, sizeof(s->tap_div));
    s->effect_on = (1u << MUSTANG_EFFECTS) - 1;
    s->last_beat_ms = now;
    s->last_tx_ms = now - MUSTANG_HELLO_GAP_MS;
}

/* ---- numbers: the amp uses 32-bit floats, this chip has no unit for them ---- */

static inline uint32_t mustang_float(int value, uint32_t scale)
{
    uint32_t n = value < 0 ? (uint32_t)-value : (uint32_t)value, d = scale, bits = 0;
    int e = 127;
    uint8_t i;
    if (!n) return 0;
    while (n >= 2 * d) { d *= 2; e++; }
    while (n < d) { n *= 2; e--; }
    for (i = 0; i < 24; ++i) {
        bits <<= 1;
        if (n >= d) { n -= d; bits |= 1; }
        n *= 2;
    }
    if (n >= d) bits++; /* a carry out of the top moves into the exponent */
    bits += ((uint32_t)e << 23) - 0x800000u;
    return value < 0 ? bits | 0x80000000u : bits;
}

static inline int mustang_scaled(uint32_t bits, uint32_t scale)
{
    int e = (int)((bits >> 23) & 0xff) - 127, value;
    uint32_t n = ((bits & 0x7fffff) | 0x800000) * scale; /* scale is at most 256 */
    if (e > 7) value = 30000;
    else if (e < -8) value = 0;
    else {
        n = (n >> (22 - e)) + 1;
        value = (int)(n >> 1);
    }
    return bits >> 31 ? -value : value;
}

/* ---- controls ---- */

/* The newest preset asked for, or else the one the amp is on. */
static inline uint8_t mustang_shown(const mustang_t *s)
{
    return s->wanted != MUSTANG_NONE ? s->wanted
         : s->selecting != MUSTANG_NONE ? s->selecting : s->slot;
}

static inline void mustang_models_forget(mustang_t *s)
{
    memset(s->models, 0, sizeof(s->models));
    s->models_seen = s->models_tries = 0;
    s->doc_step = 8; /* one that is arriving is for the old preset */
    s->doc_left = 0;
    s->ped_at = 0;
    s->swap_pending = s->swap_wait = s->swapped = 0;
    s->set_open = s->set_pending = s->set_check = s->set_ask = 0;
    if (s->save == 1 && !s->save_sent) s->save = 0; /* it was for the old preset */
}

/* Another effect in the same place, one per click. Like the knobs, this changes
 * the sound that is loaded and not the stored preset. */
static inline void mustang_swap(mustang_t *s, uint8_t effect, int clicks, uint32_t now)
{
    uint8_t first, last, model;
    if (effect >= MUSTANG_EFFECTS || !clicks || s->quiet || !s->models_seen ||
        s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
    first = (uint8_t)(mustang_model_first[effect] + 1);
    last = mustang_model_first[effect + 1];
    model = s->models[effect];
    if (model < first || model > last) model = clicks > 0 ? first : last; /* empty, or not in the list */
    else if (clicks > 0) model = model == last ? first : (uint8_t)(model + 1);
    else model = model == first ? last : (uint8_t)(model - 1);
    s->doc_step = 8; /* a preset arriving now would undo this */
    s->doc_left = 0;
    s->models[effect] = model;
    s->swap_pending |= (uint8_t)(1u << effect);
    s->swap_ms = now;
    s->swapped = 1;
}

/* Bit per knob that has a setting on this page. */
static inline uint8_t mustang_setting_bits(const mustang_t *s)
{
    uint8_t i, bits = 0;
    for (i = 0; i < 4; ++i) if (mustang_setting_at(s->set_model, s->set_page, i)) bits |= (uint8_t)(1u << i);
    return bits;
}

/* Ask the amp for everything on this page. */
static inline void mustang_settings_read(mustang_t *s)
{
    s->set_known = s->set_pending = s->set_check = s->set_tries = s->set_turn = 0;
    memset(s->set_values, 0, sizeof(s->set_values));
    s->set_ask = mustang_setting_bits(s);
}

/* The settings of the effect in one place, or MUSTANG_NONE to close them. Returns 1 if they opened. */
static inline uint8_t mustang_settings_open(mustang_t *s, uint8_t effect)
{
    if (effect >= MUSTANG_EFFECTS) { s->set_open = s->set_ask = s->set_turn = 0; return 0; } /* changes still go out */
    if (s->quiet || s->set_pending || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE ||
        !s->models[effect] || s->models[effect] > MUSTANG_MODELS) return 0;
    s->set_effect = effect;
    s->set_model = s->models[effect];
    s->set_page = 0;
    s->set_open = 1;
    mustang_settings_read(s);
    return 1;
}

/* The next page, or else the next effect that has settings. */
static inline void mustang_settings_next(mustang_t *s)
{
    uint8_t i, effect;
    s->set_turn = 0;
    if (s->set_page + 1 < mustang_setting_pages(s->set_model)) {
        s->set_page++;
        mustang_settings_read(s);
        return;
    }
    for (i = 1; i <= MUSTANG_EFFECTS; ++i) {
        effect = (uint8_t)((s->set_effect + i) % MUSTANG_EFFECTS);
        if (mustang_setting_at(s->models[effect], 0, 0) && mustang_settings_open(s, effect)) return;
    }
}

static inline void mustang_setting(mustang_t *s, uint8_t knob, int clicks)
{
    uint8_t at = mustang_setting_at(s->set_model, s->set_page, knob), bit = (uint8_t)(1u << knob), unit;
    int from, to, top, low, step;
    if (!s->set_open || !at || s->quiet || !(s->set_known & bit) || s->set_turn || s->save == 1 ||
        s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
    unit = mustang_settings[at - 1].unit;
    from = s->set_values[knob];
    if (unit == MUSTANG_UNIT_HZ) step = from < 100 ? 2 : from < 300 ? 10 : 25;
    else if (unit == MUSTANG_UNIT_S) step = clicks > 1 || clicks < -1 ? 2 : 1;
    else step = unit <= MUSTANG_UNIT_FB ? 2 : 5;
    if (step == 5 && clicks > 2) clicks = 2; /* at most 1 dB louder at a time */
    /* A preset may go beyond these limits: keep what it has. */
    top = mustang_units[unit].max > from ? mustang_units[unit].max : from;
    low = mustang_units[unit].min < from ? mustang_units[unit].min : from;
    to = from + clicks * step;
    if (to > top) to = top;
    if (to < low) to = low;
    if (to == from) return;
    s->set_values[knob] = (int16_t)to;
    s->set_pending |= bit;
    s->swapped = 1;
}

/* Length of the current preset's name without the spaces after it. 0 if it isn't
 * known exactly: '?' may stand for a letter that saving would then lose. */
static inline uint8_t mustang_name_length(const mustang_t *s)
{
    uint8_t n = MUSTANG_NAME_LEN;
    if (!s->names || s->slot >= MUSTANG_PRESETS || memchr(s->names[s->slot], '?', n)) return 0;
    while (n && (!s->names[s->slot][n - 1] || s->names[s->slot][n - 1] == ' ')) n--;
    return n;
}

/* Store the sound that is loaded over the current preset. Only ever on request:
 * this replaces what the amp had there. */
static inline void mustang_save(mustang_t *s, uint32_t now)
{
    if (s->save == 1) return;
    s->save = s->slot < MUSTANG_PRESETS && s->wanted == MUSTANG_NONE && s->selecting == MUSTANG_NONE &&
              !s->quiet && mustang_name_length(s) ? 1 : 3;
    s->save_sent = 0;
    s->save_ms = now;
}

static inline void mustang_select(mustang_t *s, uint8_t slot)
{
    if (slot >= MUSTANG_PRESETS) return;
    s->wanted = slot;
    s->effect_pending = 0; /* belonged to the previous preset */
    s->effect_known = 0;
    mustang_models_forget(s);
    s->dial_known = s->dial_pending = s->dial_check = 0;
    s->muted = s->boost = 0; /* a preset brings its own volume */
    s->read_pending = s->read_tries = 0;
    s->effect_on = (1u << MUSTANG_EFFECTS) - 1;
}

static inline void mustang_step(mustang_t *s, int delta)
{
    int to = mustang_shown(s);
    if (to >= MUSTANG_PRESETS) return; /* current preset not known yet */
    to = (to + delta) % MUSTANG_PRESETS;
    mustang_select(s, (uint8_t)(to < 0 ? to + MUSTANG_PRESETS : to));
}

/* A favorite after turning its knob. An empty one starts at the preset that is playing. */
static inline uint8_t mustang_favorite_turn(uint8_t favorite, uint8_t playing, int clicks)
{
    int to = favorite;
    if (favorite >= MUSTANG_PRESETS) return playing < MUSTANG_PRESETS ? playing : 0;
    to = (to + clicks) % MUSTANG_PRESETS;
    return (uint8_t)(to < 0 ? to + MUSTANG_PRESETS : to);
}

static inline void mustang_effect(mustang_t *s, uint8_t effect, uint8_t on)
{
    uint8_t bit = (uint8_t)(1u << effect);
    s->effect_on = on ? (uint8_t)(s->effect_on | bit) : (uint8_t)(s->effect_on & ~bit);
    s->effect_known |= bit;
    s->effect_pending |= bit;
}

static inline void mustang_toggle(mustang_t *s, uint8_t effect)
{
    if (effect < MUSTANG_EFFECTS && mustang_shown(s) < MUSTANG_PRESETS)
        mustang_effect(s, effect, !((s->effect_on >> effect) & 1));
}

/* A knob turned by some clicks. Ignored until the amp has reported the value,
 * so a turn always starts from the sound that is playing. */
static inline void mustang_boost_turn(mustang_t *s, int clicks);

static inline void mustang_dial(mustang_t *s, uint8_t dial, int clicks)
{
    uint8_t bit, db;
    int to, top, low;
    if (dial == MUSTANG_DIAL_EQ) { /* one setting per click, however fast */
        s->eq_turned = 1;
        if (s->eq >= MUSTANG_EQS) { s->eq_check = 1; return; } /* ask again */
        if (clicks > 0 && s->eq < MUSTANG_EQS - 1) s->eq++;
        else if (clicks < 0 && s->eq) s->eq--;
        else return;
        s->eq_pending = 1;
        return;
    }
    if (dial >= MUSTANG_DIALS || s->quiet) return;
    bit = (uint8_t)(1u << dial);
    if (!(s->dial_known & bit) || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
    if (dial == 1 && clicks > 2) clicks = 2; /* at most 1 dB louder at a time */
    if (dial == 1 && s->boost) { mustang_boost_turn(s, clicks); return; }
    db = dial == MUSTANG_DIAL_REVERB && s->reverb_db;
    top = db ? 0 : mustang_dial_max[dial];
    low = db ? MUSTANG_REVERB_DB_MIN : mustang_dial_min[dial];
    if (s->dials[dial] > top) top = s->dials[dial];
    to = s->dials[dial] + clicks * (db ? 5 : mustang_dial_step[dial]);
    if (to > top) to = top;
    if (to < low) to = low;
    if (to == s->dials[dial]) return;
    s->dials[dial] = (int16_t)to;
    s->dial_pending |= bit;
}

/* Turn the volume right down, once the amp has said what to go back to. */
static inline void mustang_mute(mustang_t *s)
{
    if (s->muted || !(s->dial_known & 2) || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
    s->muted = 1;
    s->mute_volume = s->dials[1];
    if (s->dials[1] <= MUSTANG_MUTED) return;
    s->dials[1] = MUSTANG_MUTED;
    s->dial_pending |= 2;
}

/* The amp's own tuner, with the sound off. The note shows on the amp only. */
static inline void mustang_quiet(mustang_t *s, uint8_t on)
{
    if (s->quiet == on) return;
    s->quiet = on;
    s->tuner_send = on ? MUSTANG_TUNER_ENABLE : MUSTANG_TUNER_DISABLE;
    if (on) { mustang_mute(s); return; }
    s->tuner_on = 0;
    if (!s->muted) return;
    s->muted = 0;
    s->dials[1] = s->mute_volume;
    s->dial_pending |= 2;
}

/* Tap tempo: each effect with a speed or a time has its own. The delay models name
 * theirs differently, so ask which one this preset has. */
static inline uint16_t *mustang_period(mustang_t *s, uint8_t effect)
{
    return effect == 1 ? &s->mod_ms : effect == 2 ? &s->delay_ms : &s->hall_ms;
}

static inline uint8_t mustang_tap_asks(uint8_t effect)
{
    return effect == 1 ? 1u << MUSTANG_TIMES : effect == 2 ? (1u << MUSTANG_TIMES) - 1 :
           effect == 3 ? 2u << MUSTANG_TIMES : 0;
}

static inline void mustang_tap_forget(mustang_t *s, uint8_t effect)
{
    uint8_t bit = (uint8_t)(1u << effect);
    if (!effect) return; /* stomps have no tempo */
    *mustang_period(s, effect) = s->tap_beat[effect] = 0;
    s->tap_div[effect] = MUSTANG_QUARTER;
    s->tap_known &= (uint8_t)~bit;
    s->tap_pending &= (uint8_t)~bit;
    s->tap_none &= (uint8_t)~bit;
    if (effect == 2) s->tap_time = MUSTANG_NONE;
    if (effect == s->tap_at) s->tap_used = s->tap_count = 0;
    if (s->tap_open) s->tap_ask |= mustang_tap_asks(effect);
}

static inline void mustang_tap_open(mustang_t *s, uint8_t open)
{
    uint8_t i;
    s->tap_open = open;
    s->tap_used = s->tap_count = s->tap_ask = 0;
    s->tap_lit = s->tap_at = MUSTANG_NONE;
    for (i = 1; open && i < MUSTANG_EFFECTS; ++i) if (!(s->tap_known & (1u << i))) mustang_tap_forget(s, i);
}

static inline uint32_t mustang_tap_length(const mustang_t *s, uint8_t effect, uint8_t division)
{
    return ((uint32_t)s->tap_beat[effect] * mustang_divisions[division].length + 6) / 12;
}

static inline uint8_t mustang_tap_fits(uint8_t effect, uint32_t ms)
{
    return effect == 2 ? ms >= MUSTANG_DELAY_MIN_MS && ms <= MUSTANG_DELAY_MAX_MS
                       : ms >= MUSTANG_TURN_MIN_MS && ms <= MUSTANG_TURN_MAX_MS;
}

/* Work out the period from the beat. If the amp can't do it, take the nearest division it can. */
static inline void mustang_tap_apply(mustang_t *s, uint8_t effect)
{
    uint8_t *division = &s->tap_div[effect];
    while (*division < MUSTANG_DIVISIONS - 1 && mustang_tap_length(s, effect, *division) > MUSTANG_DELAY_MAX_MS &&
           !mustang_tap_fits(effect, mustang_tap_length(s, effect, *division))) ++*division;
    while (*division && !mustang_tap_fits(effect, mustang_tap_length(s, effect, *division))) --*division;
    *mustang_period(s, effect) = (uint16_t)mustang_tap_length(s, effect, *division);
    s->tap_pending |= (uint8_t)(1u << effect);
}

static inline void mustang_tap(mustang_t *s, uint8_t effect, uint32_t now)
{
    uint32_t gap = now - s->tap_ms, off, sum = 0;
    uint8_t i;
    if (!s->tap_open || effect >= MUSTANG_EFFECTS || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
    if (effect != s->tap_at) { s->tap_at = effect; s->tap_used = 0; s->tap_lit = MUSTANG_NONE; }
    if (s->tap_used && gap < MUSTANG_TAP_MIN_MS) return;
    s->tap_ms = now;
    if (!effect) return;
    if (s->tap_none & (1u << effect)) { s->tap_none &= (uint8_t)~(1u << effect); s->tap_ask |= mustang_tap_asks(effect); s->tap_asked_ms = now; }
    s->tap_lit = s->tap_lit == effect ? MUSTANG_NONE : effect;
    if (effect == 2) s->beat_ms = now;
    if (!s->tap_used || gap > MUSTANG_TAP_END_MS) {
        s->tap_used = 1;
        s->tap_count = 0;
        return;
    }
    /* A clearly different gap is a new tempo, not an uneven tap. */
    off = gap > s->tap_beat[effect] ? gap - s->tap_beat[effect] : s->tap_beat[effect] - gap;
    if (off * 4 > s->tap_beat[effect]) s->tap_count = 0;
    if (s->tap_count == MUSTANG_TAPS) {
        for (i = 1; i < MUSTANG_TAPS; ++i) s->tap_gaps[i - 1] = s->tap_gaps[i];
        s->tap_count--;
    }
    s->tap_gaps[s->tap_count++] = (uint16_t)gap;
    for (i = 0; i < s->tap_count; ++i) sum += s->tap_gaps[i];
    s->tap_beat[effect] = (uint16_t)((sum + s->tap_count / 2) / s->tap_count);
    mustang_tap_apply(s, effect);
}

/* The knob under an effect: the next longer or shorter division, if the amp can do it. */
static inline void mustang_tap_turn(mustang_t *s, uint8_t effect, int clicks, uint32_t now)
{
    uint8_t to;
    if (!s->tap_open || effect >= MUSTANG_EFFECTS || !clicks || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE ||
        (effect == s->tap_at && now - s->tap_ms < MUSTANG_TAP_NUDGE_MS)) return;
    if (effect != s->tap_at) { s->tap_at = effect; s->tap_used = s->tap_count = 0; s->tap_lit = MUSTANG_NONE; }
    if (!(s->tap_known & (1u << effect)) || !s->tap_beat[effect]) return;
    to = s->tap_div[effect];
    if (clicks > 0 ? to >= MUSTANG_DIVISIONS - 1 : !to) return;
    to = (uint8_t)(clicks > 0 ? to + 1 : to - 1);
    if (!mustang_tap_fits(effect, mustang_tap_length(s, effect, to))) return;
    s->tap_div[effect] = to;
    mustang_tap_apply(s, effect);
}

/* The amp reports an effect's period. */
static inline void mustang_tap_report(mustang_t *s, uint8_t effect, uint16_t ms)
{
    uint8_t bit = (uint8_t)(1u << effect), known = s->tap_known & bit;
    uint16_t *period = mustang_period(s, effect), off = *period > ms ? *period - ms : ms - *period;
    s->tap_known |= bit;
    s->tap_none &= (uint8_t)~bit;
    s->tap_ask &= (uint8_t)~mustang_tap_asks(effect);
    if ((s->tap_pending & bit) || (s->tap_used && s->tap_at == effect) || s->sending == MUSTANG_SEND_DELAY ||
        (known && s->tap_sent_ms && s->rx_ms - s->tap_sent_ms < MUSTANG_TAP_QUIET_MS)) return;
    if (known && off <= (effect == 2 ? 4 : ms / 16)) return; /* as set here, but for rounding */
    *period = s->tap_beat[effect] = ms;
    s->tap_div[effect] = MUSTANG_QUARTER;
}

/* ---- MIDI in ---- */

static inline void mustang_message(mustang_t *s)
{
    uint8_t kind = s->status & 0xf0, a = s->data[0], b = s->data[1];
    if (kind == 0xc0) {
        mustang_select(s, a);
    } else if (kind == 0xb0) {
        if (a == MUSTANG_CC_NEXT || a == MUSTANG_CC_PREV) {
            if (b >= 64) mustang_step(s, a == MUSTANG_CC_NEXT ? 1 : -1);
        } else if (a >= MUSTANG_CC_EFFECT && a < MUSTANG_CC_EFFECT + MUSTANG_EFFECTS) {
            mustang_effect(s, (uint8_t)(a - MUSTANG_CC_EFFECT), b >= 64);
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
    uint8_t name = (uint8_t)strlen(mustang_nodes[effect]);
    uint8_t body = (uint8_t)(2 + name + 2 + 6 + 2), n = 0;
    out[n++] = 0x35; out[n++] = 0; out[n++] = (uint8_t)(body + 5);
    out[n++] = 0x0a; out[n++] = (uint8_t)(body + 3);   /* toneRequest */
    out[n++] = 0xa2; out[n++] = 0x01; out[n++] = body; /* setParameterRequest */
    out[n++] = 0x0a; out[n++] = name;
    memcpy(out + n, mustang_nodes[effect], name); n = (uint8_t)(n + name);
    out[n++] = 0x12; out[n++] = 6;
    memcpy(out + n, "bypass", 6); n = (uint8_t)(n + 6);
    out[n++] = 0x30; out[n++] = on ? 0 : 1;
    return n;
}

static inline uint8_t mustang_set_packet(const char *node, const char *param, uint32_t bits, uint8_t *out)
{
    uint8_t where = (uint8_t)strlen(node), name = (uint8_t)strlen(param);
    uint8_t body = (uint8_t)(2 + where + 2 + name + 5), n = 0, i;
    out[n++] = 0x35; out[n++] = 0; out[n++] = (uint8_t)(body + 5);
    out[n++] = 0x0a; out[n++] = (uint8_t)(body + 3);
    out[n++] = 0xa2; out[n++] = 0x01; out[n++] = body; /* setParameterRequest */
    out[n++] = 0x0a; out[n++] = where;
    memcpy(out + n, node, where); n = (uint8_t)(n + where);
    out[n++] = 0x12; out[n++] = name;
    memcpy(out + n, param, name); n = (uint8_t)(n + name);
    out[n++] = 0x1d;
    for (i = 0; i < 4; ++i) out[n++] = (uint8_t)(bits >> (8 * i));
    return n;
}

static inline uint32_t mustang_dial_unit(const mustang_t *s, uint8_t dial)
{
    return dial == MUSTANG_DIAL_REVERB && s->reverb_db ? 10 : (uint32_t)mustang_dial_scale[dial];
}

/* What the pedal controls in the current preset. */
static inline uint8_t mustang_pedal(const mustang_t *s)
{
    return s->pedals && s->slot < MUSTANG_PRESETS ? s->pedals[s->slot] : 0;
}

static inline uint8_t mustang_pedal_here(const mustang_t *s, uint8_t pedal)
{
    uint8_t i, at = pedal & 63, model = s->models[pedal >> 6];
    if (!at || !model || model > MUSTANG_MODELS) return 0;
    for (i = 0; i < MUSTANG_SETTINGS; ++i) if (mustang_model_settings[model - 1][i] == at) return 1;
    return 0;
}

/* Settings that only make the preset louder: with headphones on, leave those to the volume pedal. */
static inline uint8_t mustang_pedal_loud(uint8_t effect, uint8_t at)
{
    uint8_t unit = mustang_settings[at - 1].unit;
    return unit == MUSTANG_UNIT_DB || unit == MUSTANG_UNIT_EQ || (!effect && (at == 2 || at == 10));
}

/* From storage: only what mustang_pedal_assign() could have put there. */
static inline uint8_t mustang_pedal_valid(uint8_t pedal)
{
    uint8_t at = pedal & 63;
    return at && at <= sizeof(mustang_settings) / sizeof(mustang_settings[0]) && !mustang_pedal_loud(pedal >> 6, at);
}

/* Heel to toe is all of the setting's range. */
static inline int16_t mustang_pedal_value(uint8_t at, uint8_t exp)
{
    uint8_t unit = mustang_settings[at - 1].unit;
    int32_t low = mustang_units[unit].min, range = mustang_units[unit].max - low;
    if (unit == MUSTANG_UNIT_HZ) return (int16_t)(low + range * exp / 127 * exp / 127); /* finer where it is slow */
    return (int16_t)(low + range * exp / 127);
}

/* Give the pedal the setting on this knob, or its volume back if it has it already.
 * Returns 1 assigned, 2 volume, 3 not allowed, 0 nothing there. */
static inline uint8_t mustang_pedal_assign(mustang_t *s, uint8_t knob)
{
    uint8_t at = mustang_setting_at(s->set_model, s->set_page, knob), pedal;
    if (!s->pedals || !s->set_open || !at || s->slot >= MUSTANG_PRESETS || s->save == 1 ||
        s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return 0;
    if (mustang_pedal_loud(s->set_effect, at)) return 3;
    pedal = (uint8_t)(s->set_effect << 6 | at);
    s->ped_at = 0;
    if (s->pedals[s->slot] == pedal) { s->pedals[s->slot] = 0; return 2; }
    s->pedals[s->slot] = pedal;
    return 1;
}

/* How much louder a boost makes this preset, in tenths of a dB. Nothing once it is at the limit. */
static inline uint8_t mustang_boost_by(const mustang_t *s)
{
    int room = MUSTANG_VOLUME_MAX - s->dials[1], set = s->boost_set ? s->boost_set : MUSTANG_BOOST;
    if (!(s->dial_known & 2) || room <= 0 || s->dials[1] <= MUSTANG_MUTED) return 0;
    return (uint8_t)(room < set ? room : set);
}

/* The volume knob while boosted: half a dB per click, for every preset. The preset's own volume stays. */
static inline void mustang_boost_turn(mustang_t *s, int clicks)
{
    int room = MUSTANG_VOLUME_MAX - s->dials[1], set = mustang_boost_by(s) + clicks * 5;
    if (room > MUSTANG_BOOST_MAX) room = MUSTANG_BOOST_MAX;
    if (set > room) {
        if (clicks > 0) return; /* keep a higher setting for the presets that have room */
        set = room;
    }
    if (set < MUSTANG_BOOST_MIN) set = MUSTANG_BOOST_MIN;
    s->boost_set = (uint8_t)set;
    s->dial_pending |= 2;
}

/* Solo boost on or off. Returns 1 on, 2 off, 3 no room below the limit, 0 not possible now. */
static inline uint8_t mustang_boost(mustang_t *s)
{
    if (s->quiet || s->muted || !(s->dial_known & 2) || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return 0;
    if (!s->boost && !mustang_boost_by(s)) return 3;
    s->boost = !s->boost;
    s->dial_pending |= 2;
    return s->boost ? 1 : 2;
}

/* The volume the amp should play: dials[1], or a boost above it, with the pedal's toe down, and almost
 * silent with its heel down. A save needs the preset's real volume in place. */
static inline int16_t mustang_volume(const mustang_t *s)
{
    int16_t top = s->dials[1];
    if (s->muted || s->save == 1 || top <= MUSTANG_MUTED) return top;
    if (s->boost) top = (int16_t)(top + mustang_boost_by(s));
    if (!s->exp_used || mustang_pedal(s)) return top;
    return (int16_t)(MUSTANG_MUTED + (int32_t)(top - MUSTANG_MUTED) * s->exp / 127);
}

static inline void mustang_expression(mustang_t *s, uint8_t value)
{
    s->exp = value > 127 ? 127 : value;
    s->exp_used = 1;
}

static inline uint8_t mustang_dial_packet(const mustang_t *s, uint8_t dial, uint8_t *out)
{
    return mustang_set_packet(mustang_nodes[MUSTANG_EFFECTS + dial], mustang_params[MUSTANG_EFFECTS + dial],
                              mustang_float(dial == 1 ? mustang_volume(s) : s->dials[dial], mustang_dial_unit(s, dial)), out);
}

static inline uint8_t mustang_ask_packet(const char *node, const char *what, uint8_t *out)
{
    uint8_t name = (uint8_t)strlen(node), param = (uint8_t)strlen(what);
    uint8_t body = (uint8_t)(2 + name + 2 + param), n = 0;
    out[n++] = 0x35; out[n++] = 0; out[n++] = (uint8_t)(body + 4);
    out[n++] = 0x0a; out[n++] = (uint8_t)(body + 2);
    out[n++] = 0x5a; out[n++] = body; /* getParameterRequest */
    out[n++] = 0x0a; out[n++] = name;
    memcpy(out + n, node, name); n = (uint8_t)(n + name);
    out[n++] = 0x12; out[n++] = param;
    memcpy(out + n, what, param);
    return (uint8_t)(n + param);
}

static inline uint8_t mustang_read_packet(uint8_t item, uint8_t *out)
{
    return mustang_ask_packet(mustang_nodes[item], mustang_params[item], out);
}

static inline uint8_t mustang_swap_packet(uint8_t effect, uint8_t model, uint8_t *out)
{
    const char *node = mustang_nodes[effect], *id = mustang_models[model - 1].id;
    uint8_t name = (uint8_t)strlen(node), size = (uint8_t)strlen(id);
    uint8_t body = (uint8_t)(2 + name + 2 + size), n = 0;
    out[n++] = 0x35; out[n++] = 0; out[n++] = (uint8_t)(body + 5);
    out[n++] = 0x0a; out[n++] = (uint8_t)(body + 3);
    out[n++] = 0x8a; out[n++] = 0x01; out[n++] = body; /* replaceNodeRequest */
    out[n++] = 0x0a; out[n++] = name;
    memcpy(out + n, node, name); n = (uint8_t)(n + name);
    out[n++] = 0x12; out[n++] = size;
    memcpy(out + n, id, size);
    return (uint8_t)(n + size);
}

/* currentPresetSaveRequest: the name, and the preset's own number. */
static inline uint8_t mustang_save_packet(const mustang_t *s, uint8_t *out)
{
    uint8_t name = mustang_name_length(s), body = (uint8_t)(2 + name + 2), n = 0;
    out[n++] = 0x35; out[n++] = 0; out[n++] = (uint8_t)(body + 4);
    out[n++] = 0x0a; out[n++] = (uint8_t)(body + 2);
    out[n++] = 0x2a; out[n++] = body;
    out[n++] = 0x0a; out[n++] = name;
    memcpy(out + n, s->names[s->slot], name); n = (uint8_t)(n + name);
    out[n++] = 0x10; out[n++] = s->slot;
    return n;
}

/* The new effect comes with its own settings. */
static inline void mustang_swapped(mustang_t *s, uint8_t effect)
{
    if (s->set_open && effect == s->set_effect) mustang_settings_read(s);
    s->ped_at = 0; /* the new effect has its own settings */
    s->read_pending |= (uint16_t)(1u << effect);
    if (effect == 3) {
        uint8_t bit = 1u << MUSTANG_DIAL_REVERB;
        s->dial_known &= (uint8_t)~bit; s->dial_pending &= (uint8_t)~bit; s->dial_check &= (uint8_t)~bit;
        s->reverb_db = 0;
        s->read_pending |= (uint16_t)(1u << (MUSTANG_EFFECTS + MUSTANG_DIAL_REVERB));
        s->read_tries = 0;
    }
    mustang_tap_forget(s, effect);
    if (effect == 1 || effect == 2) s->tempo_ask = s->tempo_tries = 0;
}

static inline uint8_t mustang_tempo_packet(uint8_t i, uint8_t *out)
{
    return i < MUSTANG_TIMES ? mustang_ask_packet("delay", mustang_times[i], out)
                             : mustang_ask_packet(i == MUSTANG_TIMES ? "mod" : "reverb", "ratehz", out);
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
    if ((s->set_open || s->set_pending) && s->models[s->set_effect] != s->set_model) { /* that effect is gone */
        mustang_settings_open(s, MUSTANG_NONE);
        s->set_pending = 0;
    }
    if (s->set_turn && s->set_open && !s->set_pending) mustang_settings_next(s);
    if (s->save == 1 && now - s->save_ms >= MUSTANG_SAVE_MS) { s->save = 3; s->save_ms = now; }
    else if (s->save > 1 && now - s->save_ms >= MUSTANG_SAVE_SHOW_MS) s->save = 0;
    if (s->eq_turned) { s->eq_turned = 0; s->eq_ms = now; }
    if (s->tap_used && now - s->tap_ms > MUSTANG_TAP_END_MS) s->tap_used = s->tap_count = 0;
    if (s->tap_open) {
        for (i = 1; i < MUSTANG_EFFECTS; ++i) {
            uint8_t bit = (uint8_t)(1u << i), asks = mustang_tap_asks(i), without;
            if (s->tap_known & bit) continue;
            without = s->models[i] == MUSTANG_NONE || (i == 3 && s->models[3] && s->models[3] != MUSTANG_HALL);
            if (without) s->tap_ask &= (uint8_t)~asks;
            if (without || (!(s->tap_ask & asks) && now - s->tap_asked_ms >= MUSTANG_READ_MS)) s->tap_none |= bit;
        }
        s->tap_none |= 1; /* stomps */
    }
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
    if (s->tuner_send) {
        static const uint8_t modal[6] = {0x35, 0, 4, 0x1a, 0x02, 0x08}; /* modalStatus */
        s->sending = MUSTANG_SEND_TUNER;
        s->sending_arg = s->tuner_send;
        memcpy(out, modal, sizeof(modal));
        out[6] = s->tuner_send == MUSTANG_TUNER_ENABLE ? MUSTANG_TUNER_ENABLE : MUSTANG_TUNER_DISABLE;
        return 7;
    }
    /* One preset at a time: while a knob spins only the newest is sent on. */
    if (s->selecting != MUSTANG_NONE && now - s->select_ms >= MUSTANG_CONFIRM_MS) {
        s->selecting = MUSTANG_NONE;
        s->read_pending = MUSTANG_ALL;
        s->read_tries = 0;
    }
    if (s->selecting != MUSTANG_NONE) return 0; /* loading would undo effect changes */
    if (s->wanted != MUSTANG_NONE) {
        static const uint8_t select[8] = {0x35, 0, 6, 0x0a, 0x04, 0x42, 0x02, 0x08};
        s->sending = MUSTANG_SEND_PRESET;
        s->sending_arg = s->wanted;
        memcpy(out, select, sizeof(select));
        out[8] = s->wanted; /* below 128, so one varint byte */
        return 9;
    }
    if (s->swap_pending && now - s->swap_ms >= MUSTANG_SWAP_SETTLE_MS) {
        for (i = 0; !(s->swap_pending & (1u << i)); ++i) {}
        s->sending = MUSTANG_SEND_SWAP;
        s->sending_arg = i;
        s->swap_pending &= (uint8_t)~(1u << i); /* a turn from now on sets it again */
        return mustang_swap_packet(i, s->models[i], out);
    }
    if (s->swap_wait && !s->swap_pending && now - s->swap_ms >= MUSTANG_SWAP_CHECK_MS) {
        for (i = 0; i < MUSTANG_EFFECTS; ++i) if (s->swap_wait & (1u << i)) mustang_swapped(s, i);
        s->swap_wait = s->models_seen = s->models_tries = 0;
        if (s->save == 1 && !s->save_sent) { s->save = 3; s->save_ms = now; } /* not the sound that was asked for */
    }
    for (i = 0; i < MUSTANG_EFFECTS; ++i) {
        if (s->effect_pending & (1u << i)) {
            uint8_t on = (s->effect_on >> i) & 1;
            s->sending = MUSTANG_SEND_EFFECT;
            s->sending_arg = (uint8_t)(i | (on << 4));
            return mustang_effect_packet(i, on, out);
        }
    }
    if ((s->exp_used || s->boost) && (s->dial_known & 2) && s->vol_out != mustang_volume(s)) s->dial_pending |= 2;
    if (now - s->dial_ms >= MUSTANG_DIAL_GAP_MS) {
        for (i = 0; i < MUSTANG_DIALS; ++i) {
            if (s->dial_pending & (1u << i)) {
                s->sending = MUSTANG_SEND_DIAL;
                s->sending_arg = i;
                s->dial_pending &= (uint8_t)~(1u << i); /* a turn from now on sets it again */
                if (i == 1) s->vol_out = mustang_volume(s);
                return mustang_dial_packet(s, i, out);
            }
        }
    }
    if (now - s->set_ms >= MUSTANG_DIAL_GAP_MS) {
        for (i = 0; i < 4; ++i) {
            uint8_t at = mustang_setting_at(s->set_model, s->set_page, i);
            if (!(s->set_pending & (1u << i)) || !at) continue;
            s->sending = MUSTANG_SEND_SETTING;
            s->sending_arg = i;
            s->set_pending &= (uint8_t)~(1u << i);
            return mustang_set_packet(mustang_nodes[s->set_effect], mustang_settings[at - 1].id,
                                      mustang_float(s->set_values[i], (uint32_t)mustang_units[mustang_settings[at - 1].unit].scale), out);
        }
    }
    i = mustang_pedal(s);
    if (s->exp_used && now - s->ped_ms >= MUSTANG_DIAL_GAP_MS && !s->swap_pending && !s->swap_wait && mustang_pedal_here(s, i)) {
        uint8_t at = i & 63, effect = i >> 6, k;
        int16_t value = mustang_pedal_value(at, s->exp);
        if (s->ped_at != i || s->ped_out != value) {
            s->sending = MUSTANG_SEND_PEDAL;
            s->ped_at = i;
            s->ped_out = value;
            for (k = 0; s->set_open && s->set_effect == effect && k < 4; ++k) { /* follow it on screen */
                if (mustang_setting_at(s->set_model, s->set_page, k) != at) continue;
                s->set_values[k] = value;
                s->set_known |= (uint8_t)(1u << k);
                s->set_check |= (uint8_t)(1u << k);
                s->set_ms = now;
            }
            return mustang_set_packet(mustang_nodes[effect], mustang_settings[at - 1].id,
                                      mustang_float(value, (uint32_t)mustang_units[mustang_settings[at - 1].unit].scale), out);
        }
    }
    for (i = 1; i < MUSTANG_EFFECTS && now - s->tap_sent_ms >= MUSTANG_DIAL_GAP_MS; ++i) {
        if (!(s->tap_pending & s->tap_known & (1u << i))) continue;
        s->sending = MUSTANG_SEND_DELAY;
        s->sending_arg = i;
        s->tap_pending &= (uint8_t)~(1u << i);
        if (i == 2) return mustang_set_packet("delay", mustang_times[s->tap_time], mustang_float(s->delay_ms, 1000), out);
        return mustang_set_packet(mustang_nodes[i], "ratehz", mustang_float(1000, *mustang_period(s, i)), out);
    }
    /* After everything that belongs in the preset has gone out. */
    if (s->save == 1 && !s->save_sent && !s->swap_pending && !s->swap_wait && !s->effect_pending &&
        !s->dial_pending && !s->set_pending && !(s->tap_pending & s->tap_known) && !s->quiet && !s->muted && !s->resume && !s->exp_resume && s->slot < MUSTANG_PRESETS && mustang_name_length(s)) {
        s->sending = MUSTANG_SEND_SAVE;
        return mustang_save_packet(s, out);
    }
    for (i = 0; i < MUSTANG_TAP_ASKS; ++i) {
        if (s->tap_ask & (1u << i)) {
            s->sending = MUSTANG_SEND_DELAY_READ;
            s->sending_arg = i;
            return mustang_tempo_packet(i, out);
        }
    }
    if (s->set_check && !s->set_pending && now - s->set_ms >= MUSTANG_DIAL_CHECK_MS) {
        if (s->set_open) s->set_ask |= s->set_check;
        s->set_check = 0;
    }
    if (s->set_open && !s->swap_pending && !s->swap_wait) { /* a new effect has to be in place first */
        if (!s->set_ask && !s->set_check && s->set_known != mustang_setting_bits(s) &&
            s->set_tries < MUSTANG_READ_TRIES && now - s->set_ms >= MUSTANG_READ_MS) {
            s->set_tries++;
            s->set_ask = (uint8_t)(mustang_setting_bits(s) & ~s->set_known);
        }
        for (i = 0; i < 4; ++i) {
            uint8_t at = mustang_setting_at(s->set_model, s->set_page, i);
            if (!(s->set_ask & (1u << i)) || !at) continue;
            s->sending = MUSTANG_SEND_SETTING_READ;
            s->sending_arg = i;
            return mustang_ask_packet(mustang_nodes[s->set_effect], mustang_settings[at - 1].id, out);
        }
    }
    if (s->eq_pending && now - s->eq_ms >= MUSTANG_EQ_SETTLE_MS) {
        static const uint8_t set[10] = {0x35, 0, 7, 0x0a, 0x05, 0xd2, 0x01, 0x02, 0x08, 0x01};
        s->sending = MUSTANG_SEND_EQ;
        s->eq_pending = 0;
        memcpy(out, set, sizeof(set));
        if (!s->eq) return sizeof(set); /* zero is left out */
        out[2] += 2; out[4] += 2; out[7] += 2;
        out[10] = 0x10; out[11] = s->eq;
        return 12;
    }
    if (s->eq_check && !s->eq_pending && now - s->eq_ms >= MUSTANG_EQ_CHECK_MS) {
        s->sending = MUSTANG_SEND_EQ_READ;
        memcpy(out, hello[5] + 1, hello[5][0]);
        return hello[5][0];
    }
    if (s->dial_check && !s->dial_pending && now - s->dial_ms >= MUSTANG_DIAL_CHECK_MS) {
        s->read_pending |= (uint16_t)(s->dial_check << MUSTANG_EFFECTS);
        s->dial_check = 0;
    }
    if (s->slot < MUSTANG_PRESETS && !s->read_pending && !s->dial_check &&
        (s->effect_known | s->dial_known << MUSTANG_EFFECTS) != MUSTANG_ALL &&
        s->read_tries < MUSTANG_READ_TRIES && now - s->read_ms >= MUSTANG_READ_MS) {
        s->read_tries++;
        s->read_pending = (uint16_t)(~(s->effect_known | s->dial_known << MUSTANG_EFFECTS) & MUSTANG_ALL);
    }
    for (i = 0; i < MUSTANG_ITEMS; ++i) {
        if (s->read_pending & (1u << i)) {
            s->sending = MUSTANG_SEND_READ;
            s->sending_arg = i;
            return mustang_read_packet(i, out);
        }
        if (i == MUSTANG_EFFECTS - 1 && s->window && !s->models_seen && s->slot < MUSTANG_PRESETS &&
            s->models_tries < MUSTANG_READ_TRIES && (s->models_tries ? now - s->models_ms >= MUSTANG_READ_MS : now - s->select_ms >= MUSTANG_MODELS_MS)) {
            s->sending = MUSTANG_SEND_MODELS; /* the current preset, as the startup messages ask for it */
            memcpy(out, hello[3] + 1, hello[3][0]);
            return hello[3][0];
        }
    }
    if (s->slot >= MUSTANG_PRESETS) return 0;
    if (now - s->select_ms < MUSTANG_TEMPO_MS ||
        (s->window && !s->models_seen && s->models_tries < MUSTANG_READ_TRIES)) return 0;
    if (!s->tempo_ask && (!s->mod_ms || !s->delay_ms) && s->tempo_tries < MUSTANG_TEMPO_TRIES &&
        (!s->tempo_tries || now - s->tempo_ms >= MUSTANG_READ_MS)) {
        s->tempo_tries++;
        s->tempo_ask = (uint8_t)((s->delay_ms || s->models[2] == MUSTANG_NONE ? 0 : (1u << MUSTANG_TIMES) - 1) |
                                 (s->mod_ms || s->models[1] == MUSTANG_NONE ? 0 : 1u << MUSTANG_TIMES));
    }
    for (i = 0; i < MUSTANG_TEMPOS; ++i) {
        if (s->tempo_ask & (1u << i)) {
            s->sending = MUSTANG_SEND_TEMPO_READ;
            s->sending_arg = i;
            return mustang_tempo_packet(i, out);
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
    case MUSTANG_SEND_READ:
        s->read_pending &= (uint16_t)~(1u << arg);
        s->read_ms = now;
        break;
    case MUSTANG_SEND_DELAY:
        s->tap_sent_ms = now;
        break;
    case MUSTANG_SEND_DELAY_READ:
        s->tap_ask &= (uint8_t)~(1u << arg);
        s->tap_asked_ms = now;
        break;
    case MUSTANG_SEND_EQ:
        s->eq_ms = now;
        s->eq_check = 1;
        break;
    case MUSTANG_SEND_EQ_READ: /* once; turning the knob asks again */
        s->eq_check = 0;
        break;
    case MUSTANG_SEND_SAVE: /* never sent again by itself */
        s->save_sent = 1;
        s->save_ms = now;
        if (!delivered) s->save = 3;
        break;
    case MUSTANG_SEND_SETTING:
        s->set_ms = now;
        s->set_check |= (uint8_t)(1u << arg);
        break;
    case MUSTANG_SEND_PEDAL:
        s->ped_ms = now;
        break;
    case MUSTANG_SEND_SETTING_READ:
        s->set_ms = now;
        s->set_ask &= (uint8_t)~(1u << arg);
        break;
    case MUSTANG_SEND_SWAP:
        s->swap_wait |= (uint8_t)(1u << arg);
        s->swap_ms = now;
        break;
    case MUSTANG_SEND_TEMPO_READ:
        s->tempo_ask &= (uint8_t)~(1u << arg);
        s->tempo_ms = now;
        break;
    case MUSTANG_SEND_MODELS:
        s->models_tries++;
        s->models_ms = now;
        break;
    case MUSTANG_SEND_TUNER:
        if (s->tuner_send == arg) s->tuner_send = 0;
        break;
    case MUSTANG_SEND_DIAL:
        s->dial_ms = now;
        s->dial_check |= (uint8_t)(1u << arg);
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
    else if (s->sending == MUSTANG_SEND_DIAL) s->dial_pending |= (uint8_t)(1u << s->sending_arg);
    else if (s->sending == MUSTANG_SEND_SETTING) s->set_pending |= (uint8_t)(1u << s->sending_arg);
    else if (s->sending == MUSTANG_SEND_PEDAL) s->ped_at = 0;
    else if (s->sending == MUSTANG_SEND_EQ) s->eq_pending = 1;
    else if (s->sending == MUSTANG_SEND_SWAP) s->swap_pending |= (uint8_t)(1u << s->sending_arg);
    else if (s->sending == MUSTANG_SEND_DELAY) s->tap_pending |= (uint8_t)(1u << s->sending_arg);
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

static inline uint8_t mustang_equals(const uint8_t *p, uint32_t length, const char *text)
{
    return length == strlen(text) && !memcmp(p, text, length);
}

static inline char mustang_printable(uint8_t c) { return c >= 0x20 && c < 0x7f ? (char)c : '?'; }

static inline uint8_t mustang_model(const char *id, uint32_t length)
{
    uint8_t i;
    if (mustang_equals((const uint8_t *)id, length, "DUBS_Unknown") ||
        mustang_equals((const uint8_t *)id, length, "DUBS_Passthru")) return MUSTANG_NONE;
    for (i = 0; i < MUSTANG_MODELS; ++i)
        if (mustang_equals((const uint8_t *)id, length, mustang_models[i].id)) return (uint8_t)(i + 1);
    return 0;
}

static inline uint8_t mustang_effect_node(const char *node, uint32_t length)
{
    uint8_t i;
    for (i = 0; i < MUSTANG_EFFECTS; ++i)
        if (mustang_equals((const uint8_t *)node, length, mustang_nodes[i])) return i;
    return MUSTANG_NONE;
}

/* One letter of the unpacked preset. Only "nodeId":"stomp" and "FenderId":"ACD_..." matter. */
static inline void mustang_doc_letter(mustang_t *s, uint8_t c)
{
    s->window[s->doc_size++ & (MUSTANG_WINDOW - 1)] = c;
    if (s->doc_quote == 2) { s->doc_quote = 1; c = '?'; }
    else if (s->doc_quote && c == '\\') { s->doc_quote = 2; return; }
    else if (c == '"') {
        if (!s->doc_quote) { s->doc_quote = 1; s->word_used = 0; return; }
        s->doc_quote = 0;
        if (s->doc_key == 1) s->doc_node = mustang_effect_node(s->word, s->word_used);
        else if (s->doc_key == 2 && s->doc_node != MUSTANG_NONE)
            s->models[s->doc_node] = mustang_model(s->word, s->word_used);
        if (s->doc_key) s->doc_key = 0;
        else s->doc_key = mustang_equals((const uint8_t *)s->word, s->word_used, "nodeId") ? 1
                        : mustang_equals((const uint8_t *)s->word, s->word_used, "FenderId") ? 2 : 0;
        return;
    }
    if (!s->doc_quote) return;
    if (s->word_used < MUSTANG_WORD_MAX) s->word[s->word_used++] = (char)c;
    else s->word[0] = 0; /* too long to be one of ours */
}

static inline void mustang_doc_copy(mustang_t *s)
{
    uint32_t left = s->doc_count + 4;
    if (!s->doc_offset || s->doc_offset > s->doc_size || left > 4096) { s->doc_step = 8; return; }
    s->doc_left = left;
    s->doc_step = 2;
}

/* Part of the copy; call until doc_left is 0. Text from before the window is
 * lost; a name it was part of stays unknown. */
static inline void mustang_doc_work(mustang_t *s)
{
    uint8_t n;
    for (n = MUSTANG_COPY_STEP; n && s->doc_left; --n, --s->doc_left)
        mustang_doc_letter(s, s->doc_offset > MUSTANG_WINDOW ? '?' :
                           s->window[(s->doc_size - s->doc_offset) & (MUSTANG_WINDOW - 1)]);
}

/* The current preset, an LZ4 block of JSON, unpacked byte by byte as it arrives. */
static inline void mustang_doc_byte(mustang_t *s, uint8_t b)
{
    switch (s->doc_step) {
    case 0:
        s->doc_step = b == 0x0a && s->window && s->wanted == MUSTANG_NONE && s->selecting == MUSTANG_NONE &&
                      !s->swap_pending && s->sending != MUSTANG_SEND_SWAP ? 1 : 8;
        break;
    case 1:
        if (b & 0x80) break;
        s->doc_step = 2;
        s->doc_size = 0;
        s->doc_quote = s->doc_key = 0;
        s->doc_node = MUSTANG_NONE;
        break;
    case 2:
        s->doc_token = b;
        s->doc_count = b >> 4;
        s->doc_step = s->doc_count == 15 ? 3 : s->doc_count ? 4 : 5;
        break;
    case 3:
        s->doc_count += b;
        if (b != 255) s->doc_step = 4;
        break;
    case 4:
        mustang_doc_letter(s, b);
        if (!--s->doc_count) s->doc_step = 5;
        break;
    case 5:
        s->doc_offset = b;
        s->doc_step = 6;
        break;
    case 6:
        s->doc_offset |= (uint16_t)(b << 8);
        s->doc_count = s->doc_token & 15;
        if (s->doc_count == 15) s->doc_step = 7;
        else mustang_doc_copy(s);
        break;
    case 7:
        s->doc_count += b;
        if (b != 255) mustang_doc_copy(s);
        break;
    default:
        break;
    }
}

/* A short reply that is now complete in rx_body. */
static inline void mustang_reply(mustang_t *s)
{
    const uint8_t *p = s->rx_body;
    uint16_t at = 0, end = s->rx_used, body, text[2] = {0, 0};
    uint32_t number, value, size[2] = {0, 0}, first = 0, second = 0, loaded = 0, flag = 0, number32 = 0;
    uint8_t i;

    while (mustang_field(p, end, &at, &number, &body, &value)) {
        if (body && (number == 1 || number == 2)) { text[number - 1] = body; size[number - 1] = value; }
        else if (number == 3 && body && value == 4)
            number32 = p[body] | (uint32_t)p[body + 1] << 8 | (uint32_t)p[body + 2] << 16 | (uint32_t)p[body + 3] << 24;
        else if (number == 1) first = value; /* protobuf leaves out zeros */
        else if (number == 2) second = value;
        else if (number == 4 && !body) loaded = value;
        else if (number == 6 && !body) flag = value;
    }
    if (s->rx_kind == 5) { /* current preset, also when changed on the amp itself */
        uint8_t keep = s->effect_pending;
        if (loaded != 1 || first >= MUSTANG_PRESETS) return;
        if (s->slot == first && s->selecting != first) return;
        if (s->slot != first) s->previous = s->slot;
        s->slot = (uint8_t)first;
        if (s->selecting == s->slot) s->selecting = MUSTANG_NONE;
        s->effect_known &= keep;
        mustang_models_forget(s);
        s->dial_known = s->dial_pending = s->dial_check = 0;
        s->reverb_db = 0;
        s->muted = s->boost = 0;
        s->tempo_ask = s->tempo_tries = 0;
        for (i = 1; i < MUSTANG_EFFECTS; ++i) mustang_tap_forget(s, i);
        s->effect_on = (uint8_t)((s->effect_on & keep) | (~keep & ((1u << MUSTANG_EFFECTS) - 1)));
        s->read_pending = MUSTANG_ALL;
        s->read_tries = 0;
    } else if (s->rx_kind == 9) { /* a parameter: asked for, set, or turned on the amp */
        for (i = 0; s->set_open && i < 4; ++i) { /* some are also a dial or a tempo, so go on below */
            uint8_t bit = (uint8_t)(1u << i), k = mustang_setting_at(s->set_model, s->set_page, i);
            if (!k || !mustang_equals(p + text[0], size[0], mustang_nodes[s->set_effect]) ||
                !mustang_equals(p + text[1], size[1], mustang_settings[k - 1].id)) continue;
            if (((s->set_pending | s->set_check) & bit) || s->sending == MUSTANG_SEND_SETTING || s->swap_pending ||
                s->swap_wait || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) break;
            s->set_known |= bit;
            s->set_values[i] = (int16_t)mustang_scaled(number32, (uint32_t)mustang_units[mustang_settings[k - 1].unit].scale);
            break;
        }
        for (i = 0; i < MUSTANG_DIALS; ++i) {
            uint8_t bit = (uint8_t)(1u << i);
            if (!mustang_equals(p + text[0], size[0], mustang_nodes[MUSTANG_EFFECTS + i]) ||
                !mustang_equals(p + text[1], size[1], mustang_params[MUSTANG_EFFECTS + i])) continue;
            /* While a knob turns, answers lag behind it; the read afterwards counts. */
            if (((s->dial_pending | s->dial_check) & bit) || s->sending == MUSTANG_SEND_DIAL ||
                s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
            if (i == 1) {
                int16_t is = (int16_t)mustang_scaled(number32, 10);
                if ((s->dial_known & bit) && (s->exp_used || s->boost)) return; /* the pedal's volume or the boost, not the preset's */
                if (s->exp_resume && s->exp_resume == s->slot + 1 && is == s->vol_out) {
                    s->dial_known |= bit;
                    s->dials[1] = s->exp_base;
                    s->exp_resume = 0;
                    if (is != s->dials[1]) s->dial_pending |= bit;
                    if (s->quiet) mustang_mute(s);
                    return;
                }
                s->exp_resume = 0;
                s->vol_out = is;
            }
            s->dial_known |= bit;
            if (i == MUSTANG_DIAL_REVERB && number32 >> 31) s->reverb_db = 1; /* only dB goes below 0 */
            s->dials[i] = (int16_t)mustang_scaled(number32, mustang_dial_unit(s, i));
            if (i != 1) return;
            if (s->resume && s->resume == s->slot + 1 && s->dials[1] == MUSTANG_MUTED) {
                s->dials[1] = s->mute_volume;
                if (s->mute_volume != MUSTANG_MUTED) s->dial_pending |= bit;
            }
            s->resume = 0;
            if (s->quiet) mustang_mute(s);
            return;
        }
        for (i = 0; i < MUSTANG_TIMES; ++i) {
            if (!mustang_equals(p + text[0], size[0], "delay") ||
                !mustang_equals(p + text[1], size[1], mustang_times[i])) continue;
            /* 4 ms steps are the finest that fit; no delay has a time of zero. */
            value = (uint32_t)mustang_scaled(number32, 250) * 4;
            if (!number32 || value > 10000 || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
            s->tap_time = i;
            mustang_tap_report(s, 2, (uint16_t)value);
            return;
        }
        i = mustang_equals(p + text[0], size[0], "mod") ? 1 : mustang_equals(p + text[0], size[0], "reverb") ? 3 : 0;
        if (i && mustang_equals(p + text[1], size[1], "ratehz")) {
            int rate = mustang_scaled(number32, 100); /* hundredths of a turn per second */
            if (rate < 5 || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
            mustang_tap_report(s, i, (uint16_t)(100000 / rate));
            return;
        }
        if (!mustang_equals(p + text[1], size[1], "bypass")) return;
        for (i = 0; i < MUSTANG_EFFECTS; ++i) {
            uint8_t bit = (uint8_t)(1u << i);
            if (!mustang_equals(p + text[0], size[0], mustang_nodes[i])) continue;
            /* Not while a change of our own, or another preset, is on its way. */
            if ((s->effect_pending & bit) || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
            s->effect_known |= bit;
            s->effect_on = flag ? (uint8_t)(s->effect_on & ~bit) : (uint8_t)(s->effect_on | bit);
        }
    } else if (s->rx_kind == 15) { /* another effect put in place */
        i = mustang_effect_node((const char *)p + text[0], size[0]);
        if (i == MUSTANG_NONE || s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE) return;
        s->swap_wait &= (uint8_t)~(1u << i);
        mustang_swapped(s, i);
        /* While the knob turns on, answers lag behind it. */
        if (!(s->swap_pending & (1u << i)) && !(s->sending == MUSTANG_SEND_SWAP && s->sending_arg == i))
            s->models[i] = mustang_model((const char *)p + text[1], size[1]);
    } else if (s->rx_kind == 19) { /* EQ: asked for, set, or its buttons pressed */
        if (s->eq_pending || s->sending == MUSTANG_SEND_EQ) return;
        s->eq_check = 0;
        s->eq = second < MUSTANG_EQS ? (uint8_t)second : MUSTANG_NONE;
    } else if (s->rx_kind == 21) { /* tuner on or off, also when switched on the amp */
        if (s->quiet && s->tuner_on && !second) {
            mustang_quiet(s, 0);
            s->tuner_send = 0; /* it is off already */
        }
        s->tuner_on = second != 0;
    } else if (s->rx_kind == 13 && s->names && first < MUSTANG_PRESETS && size[1]) { /* saved */
        char *name = s->names[first];
        memset(name, 0, MUSTANG_NAME_LEN);
        for (i = 0; i < size[1] && i < MUSTANG_NAME_LEN; ++i) name[i] = mustang_printable(p[text[1] + i]);
        s->names_rev++;
        if (s->save == 1 && (s->save_sent || s->sending == MUSTANG_SEND_SAVE) && first == s->slot) {
            s->save = 2;
            s->save_ms = s->rx_ms;
            if (!s->swap_pending && !s->swap_wait && !s->set_pending) s->swapped = 0;
        }
    }
}

/* The list of names is about 2 KB, so it is stored byte by byte as it arrives. */
static inline void mustang_name_byte(mustang_t *s, uint8_t b)
{
    switch (s->name_step) {
    case 0:
        s->name_step = b == 0x0a ? 1 : (b & 7) == 0 ? 4 : 5;
        break;
    case 1:
        if (b & 0x80) { s->name_step = 5; break; } /* no name is that long */
        s->name_left = b;
        s->name_at = 0;
        if (s->names && s->name_index < MUSTANG_PRESETS) memset(s->names[s->name_index], 0, MUSTANG_NAME_LEN);
        if (b) s->name_step = 2;
        else { s->name_step = 0; s->name_index++; }
        break;
    case 2:
        if (s->names && s->name_index < MUSTANG_PRESETS && s->name_at < MUSTANG_NAME_LEN)
            s->names[s->name_index][s->name_at++] = mustang_printable(b);
        if (!--s->name_left) {
            s->name_step = 0;
            if (s->name_index < MUSTANG_PRESETS) s->name_index++;
        }
        break;
    case 4:
        if (!(b & 0x80)) s->name_step = 0;
        break;
    default: /* not understood: ignore the rest of this reply */
        break;
    }
}

/* Returns 1 when a varint in rx_value is complete. */
static inline uint8_t mustang_rx_varint(mustang_t *s, uint8_t b)
{
    if (s->rx_shift < 32) s->rx_value |= (uint32_t)(b & 0x7f) << s->rx_shift;
    if (b & 0x80) {
        s->rx_shift = (uint8_t)(s->rx_shift + 7);
        if (s->rx_shift > 63) s->rx_state = MUSTANG_RX_JUNK;
        return 0;
    }
    s->rx_shift = 0;
    return 1;
}

static inline void mustang_rx_body(mustang_t *s, uint32_t length)
{
    s->rx_body_left = length;
    s->rx_used = 0;
    s->name_step = s->name_index = s->doc_step = 0;
    if (length > s->rx_left) { s->rx_state = MUSTANG_RX_JUNK; return; }
    s->rx_state = length ? MUSTANG_RX_BODY : MUSTANG_RX_TAG;
}

static inline void mustang_rx_byte(mustang_t *s, uint8_t b)
{
    if (s->rx_state > MUSTANG_RX_SIZE) s->rx_left--;
    switch (s->rx_state) {
    case MUSTANG_RX_IDLE:
        s->rx_state = b == 0x12 ? MUSTANG_RX_SIZE : MUSTANG_RX_JUNK;
        s->rx_value = 0;
        s->rx_shift = 0;
        return;
    case MUSTANG_RX_SIZE:
        if (!mustang_rx_varint(s, b)) return;
        s->rx_left = s->rx_value;
        s->rx_state = MUSTANG_RX_TAG;
        break;
    case MUSTANG_RX_TAG:
        if (!mustang_rx_varint(s, b)) break;
        s->rx_kind = (uint8_t)((s->rx_value >> 3) > 255 ? 0 : s->rx_value >> 3);
        switch (s->rx_value & 7) {
        case 0: s->rx_state = MUSTANG_RX_SKIP; break;
        case 1: s->rx_kind = 0; mustang_rx_body(s, 8); break;
        case 2: s->rx_state = MUSTANG_RX_LENGTH; break;
        case 5: s->rx_kind = 0; mustang_rx_body(s, 4); break;
        default: s->rx_state = MUSTANG_RX_JUNK; break;
        }
        break;
    case MUSTANG_RX_SKIP:
        if (!(b & 0x80)) s->rx_state = MUSTANG_RX_TAG;
        break;
    case MUSTANG_RX_LENGTH:
        if (mustang_rx_varint(s, b)) mustang_rx_body(s, s->rx_value);
        break;
    case MUSTANG_RX_BODY:
        if (s->rx_kind == 12) mustang_name_byte(s, b);
        else if (s->rx_kind == 4) mustang_doc_byte(s, b);
        else if (s->rx_used < MUSTANG_BODY_MAX) s->rx_body[s->rx_used++] = b;
        else s->rx_kind = 0; /* other long replies are not needed */
        if (!--s->rx_body_left) {
            if (s->rx_kind == 12) s->names_rev++;
            if (s->rx_kind == 4 && s->doc_step == 5) s->models_seen = 1; /* LZ4 ends after text */
            mustang_reply(s);
            s->rx_state = MUSTANG_RX_TAG;
        }
        break;
    default:
        return;
    }
    if (s->rx_state == MUSTANG_RX_TAG && !s->rx_shift) s->rx_value = 0;
    if (s->rx_state == MUSTANG_RX_LENGTH && !s->rx_shift) s->rx_value = 0;
    if (s->rx_state > MUSTANG_RX_SIZE && !s->rx_left) s->rx_state = MUSTANG_RX_IDLE;
}

/* One notification: 0x33 starts a long message, 0x34 continues it, 0x35 ends it
 * or is a whole short one. The amp may mark a middle part as the last, so the
 * length inside the message decides when it is complete. */
static inline void mustang_notify(mustang_t *s, const uint8_t *p, uint16_t length, uint32_t now)
{
    uint16_t i;
    uint8_t go;
    MUSTANG_LOCK();
    if (length < 3 || p[0] < 0x33 || p[0] > 0x35 || p[1] || p[2] != length - 3) {
        s->rx_state = MUSTANG_RX_JUNK;
        MUSTANG_UNLOCK();
        return;
    }
    if (p[0] == 0x33 || now - s->rx_ms > MUSTANG_RX_GAP_MS) s->rx_state = MUSTANG_RX_IDLE;
    s->rx_ms = now;
    if (p[0] == 0x34 && s->rx_state == MUSTANG_RX_IDLE) s->rx_state = MUSTANG_RX_JUNK;
    go = s->rx_state != MUSTANG_RX_JUNK;
    MUSTANG_UNLOCK();
    for (i = 3; i < length && go; ++i) {
        MUSTANG_LOCK();
        mustang_rx_byte(s, p[i]);
        go = s->rx_state != MUSTANG_RX_JUNK && s->rx_state != MUSTANG_RX_IDLE;
        MUSTANG_UNLOCK();
        /* The other tasks may reset or change preset here, which also ends the copy. */
        while (s->doc_left) {
            MUSTANG_LOCK();
            mustang_doc_work(s);
            MUSTANG_UNLOCK();
        }
    }
    MUSTANG_LOCK();
    if (p[0] == 0x35 && s->rx_state == MUSTANG_RX_JUNK) s->rx_state = MUSTANG_RX_IDLE;
    MUSTANG_UNLOCK();
}

/* ---- to the lights ---- */

/* The switch lights can only be on or off, so faint is a flash of one call.
 * An effect that is on blinks with its tempo and is lit at least half the time;
 * one that is off gives a faint blink on the beat. */
typedef struct {
    uint8_t on, started;
    uint32_t touched_ms[MUSTANG_EFFECTS];
    uint32_t beat[MUSTANG_EFFECTS];
} mustang_lights_t;

/* Call every few ms. known, on: bit per effect. Returns the lights to switch on. */
static inline uint8_t mustang_lights(mustang_lights_t *l, uint8_t known, uint8_t on, uint16_t mod_ms,
                                     uint16_t delay_ms, uint16_t hall_ms, uint32_t beat_ms, uint32_t now)
{
    uint8_t i, lit = 0;
    on &= known;
    for (i = 0; i < MUSTANG_EFFECTS; ++i) {
        uint8_t bit = (uint8_t)(1u << i);
        uint32_t period = i == 1 ? mod_ms : i == 2 ? delay_ms : i == 3 ? hall_ms : 0, since = i == 2 ? now - beat_ms : now, beat;
        if (!(known & bit)) continue;
        if (on & bit) {
            uint32_t dark = period / 2 < MUSTANG_DARK_MS ? period / 2 : MUSTANG_DARK_MS;
            if (!(l->on & bit)) l->touched_ms[i] = now;
            if (!period || since % period < period - dark || now - l->touched_ms[i] < MUSTANG_TOUCH_MS) lit |= bit;
            continue;
        }
        if (!period || period > MUSTANG_FAINT_MS) period = MUSTANG_FAINT_MS;
        beat = since / period;
        if (l->started && beat != l->beat[i]) lit |= bit;
        l->beat[i] = beat;
    }
    l->on = on;
    l->started = 1;
    return lit;
}

/* ---- to the display ---- */

/* Bit per effect whose light has something to show. Places without an effect stay dark. */
static inline uint8_t mustang_present(const mustang_view_t *v)
{
    uint8_t i, present = v->known;
    for (i = 0; i < MUSTANG_EFFECTS; ++i)
        if (v->models[i] == MUSTANG_NONE) present &= (uint8_t)~(1u << i);
    return present;
}

static inline void mustang_view(const mustang_t *s, mustang_view_t *v)
{
    v->preset = mustang_shown(s);
    v->pending = s->wanted != MUSTANG_NONE || s->selecting != MUSTANG_NONE;
    v->known = s->effect_known;
    v->on = s->effect_on;
    memcpy(v->models, s->models, sizeof(v->models));
    v->previous = s->previous;
    v->dial = 0;
    v->dial_known = s->dial_known;
    v->dial_none = s->read_tries >= MUSTANG_READ_TRIES && !s->read_pending ?
                   (uint8_t)(~s->dial_known & ((1u << MUSTANG_DIALS) - 1)) : 0;
    v->reverb_db = s->reverb_db;
    memcpy(v->dials, s->dials, sizeof(v->dials));
    v->eq = s->eq;
    v->tap_lit = s->tap_lit;
    v->tap_none = s->tap_none;
    v->tap_at = s->tap_at;
    v->hall_ms = s->hall_ms;
    if (s->tap_open) { /* the knobs' own values aren't on screen now */
        uint8_t i;
        v->dials[4] = 0;
        for (i = 0; i < MUSTANG_EFFECTS; ++i) {
            v->dials[i] = (int16_t)s->tap_beat[i];
            v->dials[4] = (int16_t)(v->dials[4] | (i ? s->tap_div[i] << (4 * (i - 1)) : 0));
        }
        v->dial_known = s->tap_known;
    }
    v->delay_ms = s->delay_ms;
    v->mod_ms = s->mod_ms;
    v->swapped = s->swapped;
    v->leaving = 0;
    v->exp = s->exp;
    v->pedal = mustang_pedal(s);
    v->pedal_here = mustang_pedal_here(s, v->pedal);
    v->set_model = s->set_open ? s->set_model : 0;
    v->set_page = s->set_page;
    if (s->set_open) { /* in place of the tone knobs */
        uint8_t none = s->set_tries >= MUSTANG_READ_TRIES && !s->set_ask ? (uint8_t)(mustang_setting_bits(s) & ~s->set_known) : 0;
        v->dial_known = (uint8_t)(s->set_known << MUSTANG_DIAL_TONE);
        v->dial_none = (uint8_t)(none << MUSTANG_DIAL_TONE);
        v->reverb_db = 0;
        memcpy(v->dials + MUSTANG_DIAL_TONE, s->set_values, sizeof(s->set_values));
    }
    v->save = s->save;
    v->beat_ms = s->beat_ms;
    memset(v->favorites, MUSTANG_NONE, sizeof(v->favorites));
    v->favorite_edit = MUSTANG_NONE;
    v->favorite_note = v->favorite_failed = 0;
    v->names_rev = s->names_rev;
    v->quiet = s->quiet;
    v->boost = s->boost;
    v->boost_by = mustang_boost_by(s);
    v->muted = s->muted;
    v->tuner_on = s->tuner_on;
    v->amp_lock = v->amp[0] = v->amp[1] = 0;
    v->names = (const char (*)[MUSTANG_NAME_LEN])s->names;
    memset(v->name, 0, sizeof(v->name));
    if (s->names && v->preset < MUSTANG_PRESETS) memcpy(v->name, s->names[v->preset], MUSTANG_NAME_LEN);
}
#endif
