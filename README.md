# Astrocade

The Bally Astrocade (the Bally Professional Arcade) on your ColecoVision. It plays the Astrocade's cartridges, and with no cartridge its four built-in games: Gunfight, Checkmate, Calculator and Scribbling.

## Controls

Player 1 is controller 1 or USB pad 1, and player 2 is controller 2 or USB pad 2.

- Stick: the hand controller's stick
- Left fire: the trigger
- Right fire and the stick left or right: turns the knob
- Right fire and the stick up or down: the keypad's up and down arrows
- Keypad 0 to 9: the Astrocade's digits
- Keypad #: =
- Keypad \* then a key: the Astrocade's other keys, as below. \* again takes it back
  - 1 +, 2 -, 3 x, 4 divide
  - 5 %, 6 the point
  - 7 C, 8 CE, 9 CH
  - 0 MR, # MS
- RESET, or both fire buttons and \* for 2 seconds: back to the cart's menu

A USB pad:

- D-pad or left stick: the stick
- B or A: the trigger
- L and R, or the right stick: turn the knob
- Start: =
- ZL and ZR: the down and up arrows
- Select and Start for 2 seconds: back to the menu
- Select and R: this pad is player 2. Select and L: player 1

A USB mouse turns player 1's knob, and its left button is the trigger.

A USB keyboard is the keypad: the digits, + - \* / % . and =. Enter is =, C or Esc is C, E or Backspace is CE, H is CH, R is MR, S or M is MS, and the up and down arrows are the keypad's arrows.

## Playing

Pick a game with its number. Most games then ask how many players, a time or a score, the same way: type the number, and press = (# on the keypad) if it waits.

## What it needs

- The Astrocade's BIOS, astro.bin (8K), in /BIOS on the card. The menu asks for it if it can't find it.
- Cartridges go in /Astrocade: .bin files of up to 8K, or a .zip with one in it.
- With no file it starts the built-in games: pick it in the SYSTEMS row on Home.
- For pads, a keyboard or a mouse, a powered USB hub between them and the cart.

## How it differs

- The picture's 160 pixels across are 240 on the TV: two pixels become three.
- The console has 2 colours in each 8 pixels of a line, where the Astrocade has 4 colours on a line, so busy places can lose a colour.
- The Astrocade's 256 colours become the console's 15. Colours that would look the same are kept apart.
- A picture taller than 192 lines, which few games have, shows some rows a line high instead of two.
- The sound is the console's: the noise is slower, and the vibrato moves once a frame.
- It runs 0.2% slower than the Astrocade, at the console's frame rate.
- The keyboard doesn't type BASIC's letters. The keypad's shift keys do, as on the Astrocade.

## Credits

- The Astrocade, from MAME 0.288's astrocde driver, by Nicola Salmoria, Mike Coates, Frank Palazzolo, Aaron Giles and Dirk Best, its sound by Aaron Giles and Frank Palazzolo, its controllers by Ryan Holtz, BSD 3-Clause: <https://github.com/mamedev/mame>
- The Z80, from MAME 0.288, by Juergen Buchmueller and Andrei I. Holub, BSD 3-Clause: <https://github.com/mamedev/mame>
- The picture's encoder, from the Parrot Cart NES plugin, LGPL 2.1: <https://github.com/plasticbugs/parrot-plugin-nes>
- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

The Bally Astrocade and the Bally Professional Arcade are trademarks of their owners. This plugin isn't made or approved by them.

## License

MIT, with the MAME parts under BSD 3-Clause and the encoder under LGPL 2.1. Source: <https://github.com/plasticbugs/parrot-plugin-astrocade>

## Building

To build `build/ASTRO.CVP`:

```sh
cmake -B build -G Ninja \
  -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

| File | What |
|---|---|
| `src/astro.c`, `astro.h` | the Astrocade: MAME 0.288's astrocde driver in C, on the kit's `lib/z80` (BSD 3-Clause, `src/LICENSE-astro`) |
| `src/astropic.c` | its picture laid out on the console's 256 x 192, for `lib/nescv` |
| `src/astrosnd.c` | its sound as SN76489 bytes |
| `src/colours.h` | each Astrocade colour's nearest console colours, made by `tools/astro/mkcolours.py` |
| `src/main.c` | the plugin: the files, the controls, the loop |
| `test/astro/` | the machine against MAME (below) |
| `test/bench.c` | the plugin's work for each list, for `tools/armcount` |

## Tests

The Astrocade's BIOS and games aren't in this repository. Name your own
with `ASTRO_BIOS` (`astro.bin`, or MAME's `astrocde.zip`) and
`ASTRO_GAME` (a cartridge's `.bin`):

```sh
ASTRO_BIOS=~/roms/astrocde.zip ASTRO_GAME=~/roms/seawolf.bin \
  test/run.sh --plugin
ASTRO_BIOS=~/roms/astrocde.zip sim/test.sh --plugin
```

Without them, only the run with no BIOS (the page that says so) runs.

`test/astro/compare.sh GAME FRAMES [SCRIPT]` runs the machine beside
MAME 0.288 (headless) and compares, every frame, the screen RAM, the
data chip's registers and the Z80's, every I/O write and the cycle it
came on, and a picture every 60 frames. `test/astro/play.py` makes a
script of play for it. Against 134 cartridges, 3,600 frames each of
menu keys and made-up play, and the built-in games, every frame, picture
and write was MAME's.

- docs/getting-started.md: installing the tools, and using the card
- docs/features.md: the features and how to use them
- docs/testing.md: `test/run.sh --plugin` tries it on a model of the console
- docs/simulator.md: `sim/run.sh src` plays it in a window, with sound and controls
- docs/release-checklist.md: what to check before you tag a release
