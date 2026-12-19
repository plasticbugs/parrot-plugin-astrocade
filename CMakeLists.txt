# Astrocade: The Bally Astrocade (Bally Professional Arcade) on the ColecoVision: its cartridges and its four built-in games.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/ASTRO.CVP
#
# and copy the .CVP into the card's /PLUGINS folder (docs/getting-started.md).
# Made by tools/new-plugin.py.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(astrocade C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-12-19).
set(BUILD_EPOCH 1797638400)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(astrocade src/main.c src/astro.c src/astropic.c src/astrosnd.c)
parrotcart_frames(astrocade CONTROLLER2)   # a whole picture every TV frame: the frame kernel,
                                  # reading the console's controller 2 too (cvf_input2)

# The picture encoder (lib/nescv, LGPL 2.1) and the SDK's zip reader. The
# machine (astro.c, with lib/z80 in it) and the encoder run every frame: -O3,
# and in RAM on the cart (their .time_critical sections).
target_sources(astrocade PRIVATE ${PARROTCART_DIR}/lib/nescv/nescv.c ${PARROTCART_SDK}/sdk/swzip.c)
set_source_files_properties(src/astro.c src/astropic.c ${PARROTCART_DIR}/lib/nescv/nescv.c
    PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections")
target_compile_definitions(astrocade PRIVATE NESCV_FAST_KEYS Z80_NO_TRACE)

# The features (docs/features.md). Each one links its code, sets up the
# USB port with only what it needs, and puts its flag in the .CVP's USES:
#   PADS KEYBOARD MOUSE MIDI_IN   the USB port as a host, through a powered hub
#   MIDI_OUT                      the USB port as a MIDI device, on a computer
#   MIDI_TIMED                    with MIDI_IN or MIDI_OUT: MIDI sent on time
#   PSRAM                         the 8 MB PSRAM
#   CARD                          the card: files and saves (a plugin with
#                                 OPENS needs it to read its file)
# To add one later, add its word here and its code to src/main.c.
cvcart_features(astrocade PADS KEYBOARD MOUSE CARD)

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v.
cvcart_plugin(astrocade ID parrotcart.astrocade NAME "Astrocade" VERSION 0.1.0 BY "Parrot Cart"
              ICON src/icon.txt README CART-README.md FILE ASTRO.CVP
              HOME /Astrocade OPENS .bin .zip FILE_ICON src/file_icon.txt
              USES standalone NEEDS /BIOS/astro.bin)
set_property(TARGET astrocade APPEND PROPERTY LINK_DEPENDS
             ${CMAKE_CURRENT_SOURCE_DIR}/src/icon.txt ${CMAKE_CURRENT_SOURCE_DIR}/src/file_icon.txt)
