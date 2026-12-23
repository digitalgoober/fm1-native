# FM-1 Native for Windows (64-bit)

Inside: **FM-1 Native.vst3** (the plugin, every FM-1 feature, no tape recorder) and
**FM-1 Native App** (the standalone app: one or two FM-1s, the DAC and multi-FX, and the 4-track).

## Install

1. Right-click **install-windows.bat** and choose Run as administrator. It copies the plugin to
   `C:\Program Files\Common Files\VST3\` and the app to `C:\Program Files\FM-1 Native\`, with a Start menu
   shortcut.

   Or by hand: copy `FM-1 Native.vst3` to `C:\Program Files\Common Files\VST3\`, and run
   `FM-1 Native App\FM-1 Native.exe` from wherever you like (keep `fm1emu.dll` next to it).

2. The builds aren't signed, so Windows SmartScreen may warn the first time: choose More info, then
   Run anyway.

## Use

- In your DAW (Ableton Live, FL Studio, Reaper...): rescan VST3s; FM-1 Native is under ayvat.
- Open **Firmware Hub**, pick a firmware and press GET, then PLAY to load it.
- Every firmware on the Hub runs on the built-in FM-1 emulator (**EMULATED**, based on Joakim Eriksson's
  fm1-emu, MIT). Native Windows builds of firmwares are on the roadmap.
- For low latency in the app, pick an ASIO or WASAPI device in SETTINGS > Audio device.
- Firmwares and saves live in `%APPDATA%\FM-1 Native\`. Tapes go in the recordings folder you pick in
  SETTINGS (Tapes\<tape>\Tracks 1-4 and Misc. Project Recordings).
