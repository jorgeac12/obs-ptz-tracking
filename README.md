# PTZ Tracking Control for OBS Studio

An OBS Studio dock plugin to control the **AI auto-tracking** of ValueHD-platform
PTZ cameras (sold as **RUNPU**, **SMTAV**, and others; firmware `X8.02.xx`)
directly from OBS — turn tracking on/off, pick the tracking mode, framing, and
target position without leaving OBS or opening the camera's web page.

It complements [`glikely/obs-ptz`](https://github.com/glikely/obs-ptz) (which
handles pan/tilt/zoom and presets): this plugin owns **tracking only**, in a
separate dock, so the two can be docked side by side.

> Project page, install guide and community:
> https://jorgeac12.github.io/obs-ptz-tracking/ (em português:
> https://jorgeac12.github.io/obs-ptz-tracking/pt/)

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

Two zips are published for each release — pick one:

### A) `…-windows-x64-obs-root.zip` — drop into the OBS folder (like most plugins)

Its top level is `obs-plugins\` + `data\`, matching the OBS install tree:

1. Extract the zip **into** `C:\Program Files\obs-studio\` (merge/replace when
   asked). You end up with:
   ```
   C:\Program Files\obs-studio\obs-plugins\64bit\obs-ptz-tracking.dll
   C:\Program Files\obs-studio\data\obs-plugins\obs-ptz-tracking\locale\...
   ```
2. Fully quit and reopen OBS → **Docks → PTZ Tracking**.

(Writing into `Program Files` may prompt for admin once.)

### B) `…-windows-x64.zip` — per-user, no admin

Its top level is `obs-ptz-tracking\bin\64bit\` + `…\data\`:

1. Copy the whole `obs-ptz-tracking` folder into `%AppData%\obs-studio\plugins\`
   (create `plugins` if missing), giving:
   ```
   %AppData%\obs-studio\plugins\obs-ptz-tracking\bin\64bit\obs-ptz-tracking.dll
   %AppData%\obs-studio\plugins\obs-ptz-tracking\data\locale\...
   ```
2. Fully quit and reopen OBS → **Docks → PTZ Tracking**.

> The two layouts are not interchangeable: the OBS-root zip must go in
> `Program Files\obs-studio\`, the per-user zip in `%AppData%\...\plugins\`.

## Configuring cameras

On first run the two default cameras are used. To change them, edit:

```
%AppData%\obs-studio\plugins\obs-ptz-tracking\config\cameras.json
```

(or the equivalent module config path on your OS). Each entry has
`id`, `name`, `host`, `user`, `pw`.

## License

GPL-2.0 — same as OBS Studio and `obs-ptz`. See [`LICENSE`](LICENSE).
