# FM-1 Native on the Raspberry Pi 400 (ayvatOS)

The `app-linux-arm64` workflow builds `FM-1-Native-Pi400.zip`: a folder for the ROMS partition.

1. Put the ayvatOS card (or SSD) in a computer and open the ROMS drive.
2. Copy the `fm1-native` folder into `apps` (so you have `ROMS/apps/fm1-native/app.ini`).
3. Back on the Pi it shows up in the launcher under **Make**.

Firmwares, saves, settings and tapes are kept in `ROMS/fm1-native`. It starts with one FM-1 so the
Pi's CPU keeps up; the top bar's TWO / THREE add more.
