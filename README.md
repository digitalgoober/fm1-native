# FM-1 Native

A VST3 / AU instrument that runs M-VAVE FM-1 firmwares from the Firmware Hub natively on a computer,
inside Ableton Live or any other host. It grew out of ayvatOS's fm1-native, which runs the same
firmwares on the RG40XXV handheld.

- **Play**: the FM-1, drawn to the real unit's proportions, with the firmware's 240 x 240 screen shown
  pixel for pixel at whole-number sizes. Host MIDI, the on-screen keys and the computer keyboard play
  it; KNOB1-4 are host parameters; the host's tempo and transport reach it as MIDI clock.
- **Firmware Hub**: the Hub's catalogue (thefirmwarehub.com/catalog.json) and this repo's builds of
  it for the computer you're on; GET downloads one, checks its SHA-256 and installs it.

## How it works

`porter-src/` is fm1-native's porter. With `PORT_LIB=1` it links a firmware's browser-emulator build
and the generic adapter into a shared library that exports only fw.h's `fw_*` functions. The plugin
loads a private copy of that library per instance (firmwares keep their state in globals) and calls
it only from the audio thread, resampling from the firmware's rate to the host's.

The `ports-macos` workflow ports every Hub firmware nightly on GitHub's Apple Silicon runners, checks
each one loads and plays (`porter/fw-check.c`), and publishes them as the `ports-macos-arm64`
release. The `plugin-macos` workflow builds the plugin and publishes the `plugin-macos` release.

## Build

    cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES=arm64      # or -G Ninja on Linux
    cmake --build build --config Release

`test/host.cpp` (`-DFM1_BUILD_TEST=ON`) is a headless check with the stand-in firmware in
`test-firmware/`.

the firmwares and fm1-native's adapter are GPL-3.0, so FM-1 Native is too.
