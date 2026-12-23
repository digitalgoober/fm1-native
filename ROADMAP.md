# Roadmap

## Next up: FM-1 Native as a native ayvatOS app (Pi cyberdeck)

Asked by em on 2026-12-19: make the FM-1 Native standalone app a working
native app in ayvatOS for the Raspberry Pi cyberdeck build
(see `bibble/cyberdeck/BUILD.md` and `bibble/pi400/SETUP.md`).

Steps:
1. Linux aarch64 build of the standalone app (JUCE already builds on Linux; drop
   VST3/AU, keep Standalone). Add a CI job to fm1-native that cross-builds or runs on
   an arm64 runner and publishes to digitalgoober/fm1-native-builds.
2. Emulator engine (`emu/`, libfm1emu) for aarch64 Linux. Check that the fm1-soc JIT
   works on ARM; if it does not, fall back to the interpreter and measure speed on a Pi.
3. Native firmware ports for Linux arm64 (`.so`) in the ports workflow, so most
   firmwares skip the emulator on the Pi.
4. ayvatOS integration: package the app into the image, add a launcher entry, start it
   fullscreen at the deck's screen size, use ALSA/JACK with the deck's audio interface,
   and keep BeatStep Pro plug-and-go over USB MIDI.
5. Touch and small-screen layout: fixed scale for the deck display, larger hit areas,
   4-track panel collapsible.
6. Pi mode idea (em): one FM-1 only, and the 4-track works like a tape portastudio:
   record a part, then overdub the next track over the playback. Keeps CPU low on the Pi.
7. Test on hardware: audio latency, CPU load with two FM-1s plus the 4-track, saves to SD.

## In progress (macOS app)
- 4-track recorder (app only): portastudio console with trim, input and mode switches (stereo, mono,
  L/R pairs), 3-band EQ, pan, faders, mute, solo, bounce-down, takes library, saved tapes as folders,
  wow / flutter / pitch / saturation / hiss, per-FM-1 DAC and multi-FX in the deck, master limiter.
- Skins: per-FM-1 colour options modelled on M-VAVE's stock colourways.

## Next for the macOS app
- BeatStep Pro knobs as the 4-track's mixer (em, 2026-12-19): once the hardware FM-1s (VIBE FM Link)
  play the knobs of FM-1 A and B, the BeatStep Pro's 16 knobs go to the recorder instead, for example
  VOL and PAN for the four tracks, plus the EQ of the selected track. The pads or transport would run
  REC / PLAY / STOP. A "BeatStep knobs: FM-1s / 4-track" switch keeps the current behaviour available.
- Hardware FM-1 stats screen (on hold while em tries VIBE FM Link): a per-FM-1 setting to send a stats
  page (firmware name, A/B, tempo, 4-track state, DAC and FX) to the unit's screen instead of the mirror.

## A family of programs sharing one 4-track (em, 2026-12-22)
- Every program we build together (FM-1 Native now; later ideas such as a Mellotron-style tape
  keyboard) gets the same built-in 4-track: cassette deck, portastudio console, tape knobs, master limiter.
- Tapes are interchangeable. A .fm1tape folder (Tracks 1-4 WAVs plus Misc. Project Recordings) saved in
  one program opens in any other with its recorded audio intact, so you can start a tape on FM-1 Native
  and overdub the Mellotron-style program onto the free tracks.
- How: pull the recorder (FourTrack, TapePanel, cassette art, tape format) out into a shared module that
  every program links. Keep the tape format versioned and program-neutral. A tape notes which program
  recorded each track, and a program ignores settings it doesn't know (such as another program's FX).
- All programs share one Tapes folder by default, so a tape shows up in every program's Open tape list.

## Later
- Native app ports (em, 2026-12-22, after screenshots are approved): Windows and Linux apps, an Android
  app, and Windows and Linux VST3s (all FM-1 features, no tape recorder) built in CI next to the Mac one.
- Windows build.
- BeatStep Pro touch slider mapping.
