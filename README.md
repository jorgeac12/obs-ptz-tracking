# PTZ Tracking Control for OBS Studio

An OBS Studio dock plugin to control the **AI auto-tracking** of ValueHD-platform
PTZ cameras (sold as **RUNPU**, **SMTAV**, and others; firmware `X8.02.xx`)
directly from OBS — turn tracking on/off, pick the tracking mode, framing, and
target position without leaving OBS or opening the camera's web page.

It complements [`glikely/obs-ptz`](https://github.com/glikely/obs-ptz) (which
handles pan/tilt/zoom and presets): this plugin owns **tracking only**, in a
separate dock, so the two can be docked side by side.

> Ships with two example cameras. Point it at your own cameras by editing
> `cameras.json` (see **Configuring cameras** below).

## Features

- **Track ON/OFF** per camera, reflecting the camera's real state (polled).
- **Mode**: Presenter / Zone / Auto Frame.
- **Figure size**: Full / Upper / Close / Custom.
- **Auto Zoom** and **Auto Tilt** toggles.
- **Character position**: Left / Center / Right.
- **Target retention time**.
- **Hotkeys** per camera (Toggle / On / Off) — bindable to a Stream Deck.
- Resilient: all camera I/O is async with short timeouts; a camera going offline
  never freezes OBS, and the panel shows it as offline.

## How it works

The camera exposes a CGI HTTP API (lighttpd, HTTP Digest auth). The plugin uses
Qt's `QNetworkAccessManager` to read and write the tracking configuration. The
protocol was reverse-engineered from the camera's own web UI and validated
against real hardware — see [`docs/PROTOCOL.md`](docs/PROTOCOL.md).

Compatible camera identity: `device_model="F3. V"`, `versioninfo="X8.02.xx"`
(ValueHD V63XS platform).

## Building

This uses the standard [OBS plugin template](https://github.com/obsproject/obs-plugintemplate)
build system. Windows x64 binaries are produced by GitHub Actions on every push —
no local Windows machine needed. Download the artifact from the Actions run.

Local build (macOS/Linux) for development:

```bash
cmake --preset macos          # or: ubuntu-x86_64 / windows-x64
cmake --build --preset macos
```

The plugin builds against **OBS 31.1.1** deps (see `buildspec.json`), so the
binary loads on OBS 31.x and 32.x.

## Installing on Windows

The release `.zip` uses the per-user portable layout
(`obs-ptz-tracking/bin/64bit/…` + `obs-ptz-tracking/data/…`), so install it
per-user — **no admin required**:

1. Open Explorer and go to `%AppData%\obs-studio\plugins\` (create the
   `plugins` folder if it does not exist).
2. Copy the whole `obs-ptz-tracking` folder from the zip into it, so you end up
   with:
   ```
   %AppData%\obs-studio\plugins\obs-ptz-tracking\bin\64bit\obs-ptz-tracking.dll
   %AppData%\obs-studio\plugins\obs-ptz-tracking\data\locale\...
   ```
3. Fully quit and reopen OBS, then enable the dock from **Docks → PTZ Tracking**.

> Do **not** extract into `C:\Program Files\obs-studio\`: that tree uses a
> different layout (`obs-plugins\64bit\` + `data\obs-plugins\`), and the zip's
> `bin\64bit\` structure will not be found there.

## Configuring cameras

On first run the two default cameras are used. To change them, edit:

```
%AppData%\obs-studio\plugins\obs-ptz-tracking\config\cameras.json
```

(or the equivalent module config path on your OS). Each entry has
`id`, `name`, `host`, `user`, `pw`.

## License

GPL-2.0 — same as OBS Studio and `obs-ptz`. See [`LICENSE`](LICENSE).
