# NextFootMMP

Unofficial firmware that lets a **LIVTRA Nexfoot** foot controller drive a
**Fender Mustang Micro Plus** headphone amp over Bluetooth, with no phone or computer.

**[Update page](https://swamp82.github.io/NextFootMMP/)**

> **Experimental.** The amp messages are tested on a PC against documented bytes.
> The firmware has not been confirmed on a real pedal and amp yet.

## Use it

1. Close Fender Tone everywhere. The amp accepts one Bluetooth connection.
2. Turn on the amp, then the pedal, with Bluetooth enabled on the pedal.
3. The pedal alternates between waiting for a phone (5 s) and looking for an amp (3 s).
   The BT icon turns solid once it is connected.

Assign these to your footswitches on the pedal or in your usual Nexfoot editor.
Any MIDI channel works.

| Pedal sends | Amp does |
| --- | --- |
| Program Change 0 to 99 | selects preset 1 to 100 |
| CC 102, value 64 or more | next preset |
| CC 103, value 64 or more | previous preset |
| CC 104 | stomp on (64 or more) / off |
| CC 105 | modulation on / off |
| CC 106 | delay on / off |
| CC 107 | reverb on / off |

Use a **toggle** for CC 104 to 107, and a **momentary** or **pulse** press for CC 102 and 103.
Effect changes are live only; nothing is saved to the amp. After a preset change the
toggle on the pedal may not match the new preset until you press it.

All other Nexfoot features, including USB and Bluetooth MIDI, are unchanged.

## How it works

`apps/spp_and_le/examples/trans_data/md400_mustang.h` holds the amp protocol. It is
hooked into the Bluetooth client in `ble_trans_search.c` and the MIDI pump in `ble_trans.c`.
Test it on a PC:

```sh
cc -Wall -Wextra -fsanitize=address,undefined tests/test_mustang.c -o test_mustang && ./test_mustang
```

GitHub Actions runs the tests, compiles the firmware with JieLi's official compiler, builds
the Windows updater and publishes the update page. To build it yourself, see
[docs/build.md](docs/build.md).

## Credits

- [LIVTRA-Audio/Nexfoot](https://github.com/LIVTRA-Audio/Nexfoot): the firmware this is based on
  ([original readme](docs/upstream-readme.md)), Apache-2.0
- [Maneline](https://github.com/tim-littlefair/maneline) and
  [micro-plus-editor](https://github.com/jonasjancarik/micro-plus-editor): documentation of the
  amp's Bluetooth protocol. No code was copied from them.

Not affiliated with or endorsed by LIVTRA or Fender.
