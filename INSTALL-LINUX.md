# FM-1 Native for Linux (64-bit Intel/AMD)

Inside: **FM-1 Native.vst3** (the plugin, every FM-1 feature, no tape recorder) and
**FM-1 Native App** (the standalone app: one or two FM-1s, the DAC and multi-FX, and the 4-track).

## Install

Run `./install-linux.sh`. It copies the plugin to `~/.vst3/` and the app to `~/.local/share/fm1-native/`,
adds a menu entry, and links `fm1-native` into `~/.local/bin`.

Or by hand: copy `FM-1 Native.vst3` to `~/.vst3/`, and run `FM-1 Native App/FM-1 Native` from wherever
you put the folder (keep `libfm1emu.so` next to it).

You need ALSA (every desktop has it). JACK works too: pick it in the app's SETTINGS > Audio device.
For downloads from the Firmware Hub the app uses libcurl (`libcurl4` on Debian and Ubuntu).

## Use

- In a DAW (Bitwig, Reaper, Ardour...): rescan VST3s; FM-1 Native is under ayvat.
- Open **Firmware Hub**, pick a firmware and press GET, then PLAY to load it.
- Every firmware on the Hub runs on the built-in FM-1 emulator (**EMULATED**, based on Joakim Eriksson's
  fm1-emu, MIT). Native Linux builds of firmwares are on the roadmap.
- Firmwares and saves live in `~/.config/FM-1 Native/`. Tapes go in the recordings folder you pick in
  SETTINGS (Tapes/<tape>/Tracks 1-4 and Misc. Project Recordings).
