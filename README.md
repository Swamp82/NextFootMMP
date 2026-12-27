# NextFootMMP

Unofficial firmware that lets a **LIVTRA Nexfoot** foot controller drive a
**Fender Mustang Micro Plus** headphone amp over Bluetooth, with no phone or computer.

**[Update page](https://swamp82.github.io/NextFootMMP/)**

> **Unofficial.** Confirmed working on one real Nexfoot and Mustang Micro Plus in December 2026
> (version mmp-0.1.3). You install it at your own risk.

![The pedal's screen: preset 42, Surf Twang, with the name of each effect above its switch](site/screen-effects.png)

## Use it

1. Close Fender Tone everywhere. The amp accepts one Bluetooth connection.
2. Turn on the amp, then the pedal. It shows a welcome screen for two seconds and looks for the amp;
   the preset number and name appear once it is connected.

![The welcome screen: the Swamp Guitar Gear logo beside a sound wave in the four switch colors](site/screen-welcome.png)

| Control | Effects layout | Presets layout | Favourites layout |
| --- | --- | --- | --- |
| Switches 1, 2, 3, 4 | stomp, mod, delay, reverb on/off | previous, next, last preset, +10 | load favourite 1, 2, 3, 4 |
| Switches 1+2 / 3+4 together | previous / next preset | previous / next preset | previous / next preset |
| Hold A (switch 1) | tuner and mute | tuner and mute | tuner and mute |
| Hold B (switch 2) | edit favourites | edit favourites | edit favourites |
| Hold C (switch 3) | tap tempo | tap tempo | tap tempo |
| Hold D (switch 4) | tone knobs, then change effects | tone knobs, then change effects | tone knobs, then change effects |
| Knob 1 | browse presets | browse presets | browse presets |
| Knobs 2, 3 | gain, volume | gain, volume | gain, volume |
| Knob 4 | EQ setting 1-9 | EQ setting 1-9 | EQ setting 1-9 |
| EDIT | go to presets | go to favourites | go to effects |
| Hold EDIT for 3 seconds | normal Nexfoot screens | normal Nexfoot screens | normal Nexfoot screens |

In Mustang mode the pedal looks only for the amp, so it connects quickly and phones cannot take
its place. The normal screens hold the pedal's settings and accept phones and other MIDI devices. Return to Mustang mode by switching the pedal
off and on, or by pressing EDIT twice until it comes round again.
Knob changes other than the EQ are live only. Volume rises at most 1 dB at a time and stops at -10 dB, because
these are headphones; a preset that is already louder keeps its level.
Knob 4 chooses the amp's own EQ, as its EQ buttons do, so it applies to every preset:
1 flat, 2-3 bright cut, 4-5 low cut, 6-7 bright boost, 8-9 bass boost.
The effects screen shows the name of each effect in the preset, or its general name (STOMP, MOD, DELAY, REVERB) until
the amp has reported it.
On the effects and tone screens each switch light is on when its effect is on, and dark when it's off or the preset has
no effect there. In tap tempo the lights blink, each with the tempo of its own effect.
Tuner and mute turns the volume down to -40 dB and asks the amp to start its own tuner. The amp doesn't report
the note, so read it on the amp. The one amp tested muted but ignored the tuner request; the pedal then says MUTED. Any switch, or EDIT, brings the volume back.
While editing favourites, each knob chooses the preset for its own place and loads it, so you hear it; a switch
plays that place's choice. EDIT, or holding B again, asks whether to save: A or B is yes, C or D is no, and EDIT
goes back to editing.
Favourites are preset numbers kept in the pedal, so they survive switching off. Nothing is written to the amp.
With the tone knobs open, knobs 1 to 4 set bass, middle, treble and reverb level, and the switches turn
effects on and off. Press EDIT to go back, or hold D again to change effects. `N/A` means the preset's amp or reverb
doesn't have that control. The modulated hall reverb keeps its level in dB, from -30 to 0.
When changing effects, each knob goes through the effects for its own place: 11 stomps, 6 modulations, 4 delays and
4 reverbs. The amp loads the one you stop at, with that effect's own settings.
EDIT, or holding D again, asks EXIT EDITING?; see below.
Choosing the preset again brings back its own effects.
While changing effects, press a switch for the settings of its effect, such as drive, rate, depth or feedback: up to four
at a time on the knobs, and 1/2 or 1/3 at the top when there are more. EDIT goes to the next page, then to the next effect.
A is SAVE, B and C ask EXIT EDITING? and D is BACK to choosing effects. SAVE replaces the preset in the amp
straight away, without asking. Holding A, B or C does nothing while editing effects. Delay feedback stops
at 9.0, so it can't run away. The compressor has no settings here.
In tap tempo each switch sets the tempo of its own effect, from the average of the last four gaps: B the mod's speed, C the
delay's time and D the speed of the modulated hall. Stomps and the other reverbs have none. The knob under each one
picks the division, from 2/1 to 1/16 with dotted and triplet values, as far as the amp can go: 30 to 1500 ms for delays and
0.1 to 10 turns a second for the rest. It closes five seconds after the last tap or turn, or with EDIT.
The pedal stays in effect editing until you answer EXIT EDITING?: A is SAVE and stay, B is SAVE+EXIT, C is EXIT without
saving and D, or EDIT, is STAY. With nothing to save, only EXIT and STAY are there. If the amp doesn't save, it stays in
editing. Holding EDIT for the MIDI screens doesn't work while editing effects. SAVE replaces the
preset stored in the amp with everything you hear now, including gain, volume, tone and delay time. The pedal can't undo it.
Nothing else is ever saved to your presets. The effect tiles show what the amp reports, or `--` if it doesn't.

On the normal screens, and with the amp connected, MIDI on any channel also controls it:
Program Change 0 to 99 selects preset 1 to 100, CC 102 and 103 step to the next and previous
preset, and CC 104 to 107 switch stomp, mod, delay and reverb (64 or more is on).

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
