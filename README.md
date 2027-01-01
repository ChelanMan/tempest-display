# Tempest display

A standalone 7" weather display for a WeatherFlow Tempest station. It runs on a Waveshare ESP32-S3-Touch-LCD-7B (1024x600) and needs no server.

![The main, forecast, tonight and lightning screens](docs/screens.png)

*Simulated screens. This is a personal project, not made or endorsed by WeatherFlow or Waveshare.*

## What it does

- **Live readings** come straight from the Tempest hub over the home network (UDP port 50222). They keep working when the internet is down.
- **Forecast** comes from the Tempest service (`better_forecast`), and cloud cover for the Tonight page from Open-Meteo. If the hub isn't heard for 3 minutes, the readings come from the internet too.
- **Lightning within 20 miles** fills the screen, and the distance and time stay current. After OK it stays quiet unless a strike lands at least 5 miles closer, or 30 minutes pass without one. It closes by itself 30 minutes after the last strike.
- **Old readings say so**, for example "From 14 min ago".
- **Night dimming** follows the sun: it fades down after sunset and back up before sunrise. A touch brings the light back for a minute, and lightning alerts are always bright.
- **Settings** (tap the clock or the date) holds day and night brightness, Wi-Fi, the station, colors, connection status and the running version.
- **Automatic updates** install new releases of this project at 2 a.m. See below.

## What you need

- A WeatherFlow Tempest station and its hub
- A Waveshare ESP32-S3-Touch-LCD-7B. The "B" matters: it is the 1024x600 board, and other 7" boards use different wiring.
- A USB-C cable, and a computer with Chrome or Edge for the first install

## Installing

1. Build the firmware (below), or download `tempest-display.bin` from Releases once one is published.
2. Set the board's UART switch to UART1 and connect the computer to the UART1 USB-C port.
3. Open the [ESP web flasher](https://espressif.github.io/esptool-js/), connect at 460800 baud, and flash the file at address `0x0`.
4. Press RESET on the board.

## Setting it up

1. Create an access token at tempestwx.com: Settings, Data Authorizations, Create Token. Use a separate token for each display, so one can be revoked alone.
2. Power the display. The first time, it shows a QR code. Scan it, join the network it offers, and fill in the page that opens.
3. The display must be on the same network as the hub. It uses 2.4 GHz only.

If your Tempest account has more than one station, the display asks which one to show. Later, change the Wi-Fi network or the station on the display itself, in Settings. "Phone setup" is there for changing the token.

## Automatic updates

Displays running this firmware follow **this repository's** releases. Between 1:00 and 1:45 a.m. they look for a newer one, download it, and restart into it at 2 a.m. A new version that can't start and get online within 10 minutes is undone, and it's skipped after three failed nights.

To opt out, turn off "Automatic updates" in Settings. The display then never checks. If you build your own version, replace the two public keys in `main/` and the address in `main/update.c`, or updates from here will replace it.

## Security

- The Wi-Fi password and token are stored only on the device, unencrypted: anyone holding it could read them from its memory. Revoke the token if it's lost.
- The setup network exists only while the QR screen is showing and has a new random password each time. Otherwise the display only listens for the hub's broadcasts.
- Updates are accepted only if they are signed with this project's key, match the signed checksum, and have a higher version number.
- Tokens and web addresses are never written to the log. Open-Meteo gets the location rounded to two decimals.

## Building

ESP-IDF v5.5.1 and LVGL v9.4.0:

```sh
git clone --depth 1 -b v9.4.0 https://github.com/lvgl/lvgl components/lvgl
idf.py set-target esp32s3
idf.py build
```

Then make the single file for a first install, from the `build` folder:

```sh
python -m esptool --chip esp32s3 merge_bin -o tempest-display.bin @flash_args
```

Flash it at `0x0`, which erases saved settings. To update by cable and keep them, run `scripts/package.sh build out` and flash `cable-update-1-at-0x0.bin` and `cable-update-2-at-0xf000.bin` at the addresses in their names. Both are also attached to each release.

## Releasing

1. Set `PROJECT_VER` in `CMakeLists.txt` and merge to `main`.
2. Publish a release with the tag `vX.Y.Z` on `main`. GitHub builds the firmware from the tag, signs it and attaches the files.
3. Mark it as a pre-release to try it by cable first: displays ignore those.

The signing key is the secret `UPDATE_SIGNING_KEY` in the `release` environment, which is limited to `v*` tags. `main/update_key.pem` is its public half. `main/update_key_spare.pem` belongs to a spare key kept offline, for replacing a lost or leaked one.

## Tests

`IDF_PATH=... tests/run.sh` checks the weather logic and form handling, taps through every screen, and writes pictures of them to `tests/out`.

`tests/live.sh` runs the update code in an emulator and downloads the latest real release from GitHub. To try an update on a display by day, build an older version number with `UPDATE_LOOK_NOW=1` set: it looks right away and restarts at 2 a.m. as usual.

## Code

| File | Job |
| --- | --- |
| `main/main.c` | Board: panel, touch, backlight |
| `main/net.c`, `portal.html` | Wi-Fi, phone setup, hub broadcasts, internet |
| `main/model.c` | Weather logic and lightning rules, no hardware |
| `main/wx.c` | Wording |
| `main/ui.c`, `icons.c` | Screens |
| `main/update.c`, `manifest.c` | Finding, checking and installing updates |
| `main/dim.h` | Night dimming |
| `main/store.c` | Saved settings |
| `.github/workflows/`, `scripts/` | Tests, release builds and signing |

## License

[MIT](LICENSE). The font is separate: Barlow Semi Condensed, under the SIL Open Font License (`main/fonts/OFL-Barlow.txt`).

Weather data: WeatherFlow Tempest and [Open-Meteo](https://open-meteo.com/) (CC BY 4.0).
