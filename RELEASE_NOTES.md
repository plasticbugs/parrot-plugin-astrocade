The first release. Astrocade plays Bally Astrocade cartridges on the ColecoVision, and the four games built into the Astrocade when no cartridge is picked: Gunfight, Checkmate, Calculator and Scribbling.

- It needs the Astrocade's BIOS as `/BIOS/astro.bin` (8K). No ROMs or games come with it.
- Put cartridges in `/Astrocade` as .bin files of up to 8K, or a .zip with one in it, and press A on one to play it.
- Two players, on the controllers or USB pads, with the knob, the trigger and all 24 keys. Keypad \* then a key gives the keys the controller doesn't have.
- A USB keyboard is the keypad, and a USB mouse turns player 1's knob. Pads, a keyboard and a mouse need a powered USB hub.
- The Astrocade's 256 colours become the console's 15, and two pixels across become three on the TV.

It's made from MAME 0.288's Astrocade and Z80 (BSD 3-Clause), with the NES plugin's picture encoder (LGPL-2.1), TinyUSB (MIT) and OGX-Mini's Xbox pad drivers (MIT). The plugin is under the MIT license, with the MAME parts under BSD 3-Clause and the encoder under LGPL-2.1. The README and THIRD-PARTY.md have the full credits.

Source: https://github.com/plasticbugs/parrot-plugin-astrocade/tree/v0.1.0
