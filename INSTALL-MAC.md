# FM-1 Native for Mac (Apple Silicon)

## Install

1. Double-click **install-mac.command**. It copies the plugins into your Library and clears the
   download flag macOS puts on them (they are not notarised by Apple). If macOS refuses to open it,
   right-click it, choose Open, then Open again.

   Or by hand: copy `FM-1 Native.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and
   `FM-1 Native.component` to `~/Library/Audio/Plug-Ins/Components/`, then in Terminal run

       xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"FM-1 Native.vst3" ~/Library/Audio/Plug-Ins/Components/"FM-1 Native.component"

2. In Ableton Live: Settings > Plug-Ins, turn on "Use VST3 Plug-In System Folders" (and Audio Units
   if you like), then Rescan. FM-1 Native appears under Plug-Ins > ayvat.

## Use

- Drop it on a MIDI track. Open **Firmware Hub**, pick a firmware and press GET. It installs straight
  into the plugin; press PLAY to load it.
- Play it from Live's MIDI, the on-screen keys, or your computer keyboard (A W S E D F T G Y H U J K O L P).
- KNOB1-4 are also the plugin's Knob 1-4 parameters, so you can map them to Live's macros or automate them.
- SYNC sends Live's tempo and transport to the firmware as MIDI clock.
- The x button in the top bar sets the screen size. Every size shows the FM-1's 240 x 240 screen at a
  whole number of pixels, so it is never blurred or stretched.
- Each firmware's saves (presets, patterns) are kept with your Live set, and on this Mac in
  `~/Library/Application Support/FM-1 Native/saves`.

Firmwares live in `~/Library/Application Support/FM-1 Native/firmwares`.

## Native or emulated

Every firmware on the Hub runs. One with its own build for this Mac runs **NATIVE** (lightest on the
CPU); any other runs its original FM-1 package on the built-in FM-1 emulator (**EMULATED**, based on
Joakim Eriksson's fm1-emu, MIT). When a native build appears for a firmware you run emulated, the Hub
offers GET NATIVE and the library marks it NATIVE.

## BeatStep Pro

Plug it in; there's nothing to set up. Sequencer 1 plays FM-1 A, sequencer 2 plays FM-1 B. In Control
mode the top row of knobs is A's (1-4 = KNOB1-4, 5 = SELECT, 6 = ALGORITHM, 7 = PRESETS, 8 = MASTER)
and the bottom row is B's. Its clock and PLAY/STOP drive both while Live's transport is stopped. The
box beside MIDI LEARN says which FM-1 an instance is; click it to swap. Leave the tracks unarmed in
Live so its notes don't arrive twice.

## Two FM-1s in the app

FM-1 Native.app has ONE / TWO FM-1s at the top, and A, B or A + B side by side. AUDIO SETTINGS picks
the output.
