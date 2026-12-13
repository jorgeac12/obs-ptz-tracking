# Rascunho: recurso no fórum do OBS

Para publicar em https://obsproject.com/forum/plugins/ (botão "Add resource", categoria
Plugins). Quem publica é o Jorge, com a conta dele. Os campos abaixo seguem o formulário
do fórum; o texto do post vai em inglês, que é a língua do fórum.

- **Title:** PTZ Tracking Control
- **Version string:** 0.1.3
- **Tag line:** Turn AI auto-tracking on and off for RUNPU, SMTAV and other ValueHD PTZ cameras from an OBS dock
- **Download URL (external):** https://github.com/jorgeac12/obs-ptz-tracking/releases/latest
- **Source code URL:** https://github.com/jorgeac12/obs-ptz-tracking
- **Supported platforms:** Windows (64-bit). macOS and Linux: build from source.
- **Minimum OBS version:** 31.0
- **Icon:** a green tally dot on a dark square (to be made)

## Description

PTZ Tracking Control adds a dock to OBS Studio that controls the built-in AI
auto-tracking of PTZ cameras on the ValueHD platform, sold as RUNPU, SMTAV and other
brands (firmware X8.02.xx). It was made for volunteers running live church services,
so nobody has to open a camera's web page in the middle of a sermon.

**What you can do from the dock**
- Turn tracking on or off per camera with one click
- Mode: Presenter, Zone or Auto Frame
- Figure size: full body, upper body, close-up or custom
- Auto Zoom and Auto Tilt
- Target position: left, center or right
- Retention time for a lost target
- Hotkeys per camera (toggle, on, off), ready for a Stream Deck

**Made to be used live**
- Camera calls run in the background with short timeouts: a camera dropping off the
  network never freezes OBS.
- The camera's tracking command is a toggle, so the dock ignores a press while the
  previous command is still running, while the camera is offline or before its state
  is known. No accidental "tracking off" on air.
- Scrolling the dock never changes a setting, and the layout fits narrow docks.

It only handles tracking. For pan, tilt, zoom and presets, use it next to
[obs-ptz](https://github.com/glikely/obs-ptz); the two docks sit side by side.

**Install (Windows)**
1. Download `obs-ptz-tracking-0.1.3-windows-x64-obs-root.zip` from the release page.
2. Close OBS.
3. Extract it into `C:\Program Files\obs-studio\`.
4. Open OBS and enable Docks > PTZ Tracking.

Then point it at your cameras with `cameras.json`, as explained on the project page:
https://jorgeac12.github.io/obs-ptz-tracking/

**Questions, camera reports and ideas:** https://github.com/jorgeac12/obs-ptz-tracking/discussions

Free and open source (GPL-2.0). Started by the worship production volunteers at
Lagoinha Hortolândia, Brazil. Not affiliated with ValueHD, RUNPU or SMTAV.

## Version update text (para as próximas versões)

Use a primeira linha das notas da Release no GitHub e o link
https://github.com/jorgeac12/obs-ptz-tracking/releases/latest
