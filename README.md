<img src="site/logo.png" width="120" alt="Swamp Guitar Gear logo">

# NEXFOOT MMP

By **Swamp Guitar Gear**.

Unofficial firmware that lets a **LIVTRA Nexfoot** foot controller drive a
**Fender Mustang Micro Plus** headphone amp over Bluetooth, with no phone or computer.

**[Update page](https://swampguitargear.github.io/NEXFOOT_MMP/)**

Also for the Nexfoot: [NEXFOOT 8-Step Controller](https://swampguitargear.github.io/NEXFOOT_8StepController/), a foot
controller for the Electro-Harmonix 8-Step Program.

> **Unofficial.** Confirmed working on one real Nexfoot and Mustang Micro Plus in December 2026
> (most recently version mmp-0.1.35). You install it at your own risk.

![The pedal's screen: preset 42, Surf Twang, with the name of each effect above its switch](site/screen-effects.png)

## Manual

The switches are A, B, C and D from left to right, and knobs 1 to 4 sit in the same order. A small line above the tiles
always says what the controls do on that screen.

### Start

1. Close Fender Tone everywhere. The amp accepts one Bluetooth connection.
2. Turn on the amp, then the pedal. After a welcome screen of about three and a half seconds the preset number and name appear.

### Playing

![Effects screen: each effect's name above its switch](site/screen-effects.png)
![Presets screen: previous, next, last preset and plus ten](site/screen-presets.png)
![Favourites screen: four presets](site/screen-favorites.png)

EDIT goes from effects to presets, then favourites, then back to effects.

| Control | Effects | Presets | Favourites |
| --- | --- | --- | --- |
| Switches A, B, C, D | stomp, mod, delay, reverb on/off | previous, next, last preset, +10 | load favourite 1, 2, 3, 4 |

These work on all three screens:

| Control | Does |
| --- | --- |
| A+B / C+D together | previous / next preset |
| B+C together | solo boost on / off |
| Hold A+B together | About: version, origin and where to get updates |
| Hold C+D together | Bluetooth: next amp, lock to one amp, on/off |
| Knob 1 | browse presets |
| Knob 2 / 3 | gain / volume |
| Knob 4 | the amp's EQ: 1 flat, 2-3 bright cut, 4-5 low cut, 6-7 bright boost, 8-9 bass boost |
| Expression pedal | volume, or an effect setting you choose; see below |
| Hold A | mute |
| Hold B | edit favourites |
| Hold C | tap tempo |
| Hold D | tone knobs; hold D again to change effects |
| Hold EDIT for 3 seconds | the normal Nexfoot screens |

- **Lights:** on when the effect is on, dark when it's off or the preset has none there. They blink only in tap tempo.
- **Volume** rises at most 1 dB at a time and stops at -10 dB, because these are headphones. A preset that is already
  louder keeps its level.
- **EQ** applies to every preset, like the amp's own EQ buttons. Other knob changes last until you choose a preset.
- **General names** (STOMP, MOD, DELAY, REVERB) show until the amp has reported the effects.

### About (hold A+B together)

![About screen: version, who made it and where to get updates](site/screen-about.png)

Shows the installed version, where the firmware comes from and the address for updates. It also works before the amp is
connected. Any switch, or EDIT, closes it. The welcome screen shows the version too.

### Bluetooth (hold C+D together)

![Bluetooth page: amp 3FA2, locked](site/screen-bluetooth.png)

It also opens before an amp is connected. The four characters after AMP are a short code to tell amps apart, not the
address other devices show.

| Switch | Does |
| --- | --- |
| A | NEXT AMP: disconnects and gives any other Mustang Micro Plus about 8 seconds to answer first. With the lock on, FIND AGAIN reconnects to the locked amp |
| B | LOCK: only connect to this amp, for rehearsals and shops with several. Saved in the pedal. Press again to allow any amp |
| C | Bluetooth on or off. Saved too |
| D, or EDIT | back |

If the pedal no longer finds a locked amp, turn the lock off here. Changing amp drops unsaved sound changes.

### Solo boost (B+C together)

![Solo boost on, 4 dB louder](site/screen-boost.png)

Press B and C at the same moment to play louder, and again to go back. The small line above the tiles stays orange while
it's on.

- **How much:** 4 dB until you change it. While the boost is on, knob 3 sets it from 1 to 10 dB. The pedal keeps that for
  every preset, also when it's switched off. With the boost off, knob 3 is the normal volume again.
- It stops at -10 dB, like the volume knob, so a preset close to that gets less, and one already there says ALREADY AT MAX.
- It ends when you choose another preset. SAVE stores the preset's normal volume, not the boosted one.
- It works on the effects, presets, favourites and tone knob screens, not while muted, tapping a tempo or editing.
- If you switch the foot controller off with the boost on, the amp stays louder: choose a preset to get its volume back.

### Expression pedal

An expression pedal in the EXP jack is a volume pedal until you give it something else to do. Toe down is the volume set by knob 3, plus the solo boost if it is on, and heel down is
-40 dB, almost silent. The screen shows PEDAL and its position. It starts working once you move it, and an empty jack
changes nothing. It also works while tapping a tempo or editing. SAVE stores the preset's own volume, not the pedal's
position, so the sound goes to full volume for a moment while saving. If you switch the foot controller off with the heel
down, the amp stays quiet: choose a preset to get its volume back.

**To control an effect instead,** choose the preset, hold D twice and press a switch to open that effect's settings. Then
hold the switch under a setting for a second: its name lights up, and the pedal controls it. Hold it again to give the pedal
its volume back.

![Tape delay settings with feedback given to the pedal](site/screen-pedal.png)

- Each preset has its own choice, one setting at a time. It's kept in the foot controller, so it survives switching off, and
  there's no need to SAVE to the amp. It belongs to the preset's number.
- Heel to toe goes through the setting's whole range, such as 0 to 10 for depth. Delay feedback stops at 9.0.
- Until you move the pedal after switching on, the preset plays as it is stored.
- Settings that only make the sound louder can't be chosen, to protect your ears: a stomp's level or output, and the EQ
  stomp. The pedal says NOT FOR PEDAL.
- If you change that effect for one without the setting, the pedal does nothing in that preset and says NOT HERE.
- SAVE stores the setting where your foot has it.

If the pedal doesn't reach silent or full volume, or works backwards, calibrate it on the normal Nexfoot screens:

1. Put the heel down, hold EDIT for 3 seconds, let go, then hold EDIT for a second to open the settings.
2. Check that knob 3 is set to EXP. SWT is for a footswitch, which Mustang mode ignores.
3. Turn knob 4 one click to the right. It shows MIN. With the heel still down, turn one more click. It shows MAX.
4. Put the toe down and turn one more click. It shows OK.
5. Switch the foot controller off and on.

### Mute (hold A)

Turns the volume down to -40 dB and asks the amp to start its tuner. The one amp tested muted but ignored the tuner
request; the pedal then says MUTED. Any switch, or EDIT, brings the volume back.

### Edit favourites (hold B)

Each knob chooses the preset for its own place, and you hear it as you turn. A switch plays that place's choice. EDIT
asks SAVE CHANGES?: A or B is yes, C or D is no, and EDIT goes back to editing. Favourites are preset numbers kept in the
pedal, so they survive switching off.

### Tap tempo (hold C)

![Tap tempo: a tempo and note division for each effect](site/screen-tap.png)

Each switch taps the tempo of its own effect: B the mod's speed, C the delay's time and D the speed of the modulated
hall. Stomps and the other reverbs have none and show `--`. The knob under each one picks the division, from 2/1 to 1/16
with dotted (`.`) and triplet (`T`) values, as far as the amp can go: 30 to 1500 ms for delays and 0.1 to 10 turns a
second for the rest. It closes five seconds after the last tap or turn, or with EDIT.

### Tone knobs (hold D)

![Tone knobs: bass, middle, treble and reverb level](site/screen-tone.png)

Knobs 1 to 4 set bass, middle, treble and reverb level, and the switches still turn effects on and off. EDIT goes back.
`N/A` means the preset's amp or reverb doesn't have that control. The modulated hall keeps its level in dB, from -30 to 0.

### Change effects (hold D again)

![Change effects: one knob for each effect](site/screen-change.png)

Each knob goes through the effects for its own place: 11 stomps, 6 modulations, 4 delays and 4 reverbs. The amp loads the
one you stop at, with that effect's own settings. Press a switch to adjust its effect:

![Tape delay settings, with what each switch does](site/screen-settings.png)

| Control | Does |
| --- | --- |
| Knobs | adjust up to four settings; 1/2 or 1/3 at the top means there are more |
| EDIT | next settings, then the next effect |
| A | SAVE to the amp straight away, and stay |
| B, C | ask before leaving |
| D | BACK to choosing effects |
| Hold a switch | give the setting above it to the expression pedal, or take it back |

Delay feedback stops at 9.0, so it can't run away. The compressor has no settings here.

### Leaving effect editing

![Exit editing? with save, save and exit, exit without saving, and stay](site/screen-exit.png)

The pedal stays in effect editing until you answer EXIT EDITING?: A saves and stays, B saves and exits, C exits without
saving, and D or EDIT stays. With nothing to save, only EXIT and STAY are there. If the amp doesn't save, the pedal says
NOT SAVED and stays.

### What is saved

**SAVE replaces the preset in the amp with everything you hear**, including gain, volume, tone and delay time, and the
pedal can't undo it. Nothing else changes your presets: choose the preset again and unsaved changes are gone.

### Normal Nexfoot screens (hold EDIT for 3 seconds)

They hold the pedal's settings and accept phones and other MIDI devices. Switch the pedal off and on to return. In
Mustang mode it looks only for the amp, so it connects quickly. The hold doesn't work while editing effects. The original
DAW view, controlled by music software, is left out to make room.

There, with the amp connected, MIDI on any channel also controls it: Program Change 0 to 99 selects preset 1 to 100,
CC 102 and 103 step to the next and previous preset, and CC 104 to 107 switch stomp, mod, delay and reverb (64 or more
is on).

## How it works

`apps/spp_and_le/examples/trans_data/md400_mustang.h` holds the amp protocol. It is
hooked into the Bluetooth client in `ble_trans_search.c` and the MIDI pump in `ble_trans.c`.
`md400_mustang_view.h` draws the screen, and
`tools/preview_mustang.py` renders that same code to PNG files. Test the protocol on a PC:

```sh
cc -Wall -Wextra -fsanitize=address,undefined tests/test_mustang.c -o test_mustang && ./test_mustang
```

GitHub Actions runs the tests, compiles the firmware with JieLi's official compiler, builds
the Windows updater and publishes the update page. To build it yourself, see
[docs/build.md](docs/build.md).

## Support

This firmware is free. If it's useful to you, a donation helps pay for the tools used to build it:
**[Donate with PayPal](https://paypal.me/dfesteves)**

## Credits

- [LIVTRA-Audio/Nexfoot](https://github.com/LIVTRA-Audio/Nexfoot): the firmware this is based on
  ([original readme](docs/upstream-readme.md)), Apache-2.0
- [Maneline](https://github.com/tim-littlefair/maneline) and
  [micro-plus-editor](https://github.com/jonasjancarik/micro-plus-editor): documentation of the
  amp's Bluetooth protocol. No code was copied from them.

Not affiliated with or endorsed by LIVTRA or Fender.
