**English** · [Türkçe](README.tr.md)

# Phevy Battery

A small Windows app that shows the battery level, the **predicted remaining use** and the **battery health**
of your wireless mice and headsets (2.4 GHz dongle and Bluetooth) on the taskbar and in the system tray.

![panel](docs/panel_en.png)

## Features

- **Taskbar widget:** an icon, the percentage and a thin level bar per device, left of the clock (amber at
  40%, red at 20%, blue with ⚡ while charging). Click for the panel, right-click for the menu. On
  Windows 10 the task list is narrowed so app buttons never slide under the widget, and restored on exit.
  If BatteryHub's own widget is there too, it sits to its left.
- **Four widget styles**, chosen in Settings > Appearance with a live preview: Classic (percentage with a
  level bar), Compact (colored percentage), Ring (a ring that fills up) and Battery (a small battery). An
  optional badge on each icon shows how the device is connected (Bluetooth or USB receiver).

  ![widget styles](docs/styles.png)
- **Hover card:** rest the mouse on a device in the widget and a card fades in: a big percentage with a
  status chip, a gradient level bar, **Remaining / Battery health / Full charge** tiles, how long it lasts
  at your pace, charge cycles and a **last 24 hours** chart with a grid (charging in blue).
- **Remaining-use prediction with a confidence range:** "5–6 h of use · runs out Thu 15:00". The drain rate
  combines the current charge and the device's history, each weighted by how well it is known, and the
  range (~80%) comes from how much your days differ from one another. It narrows as the app learns.
- **Usage habits:** the app learns when you use each device, hour by hour across the week, and spreads the
  remaining use over that calendar to tell **when** it will run out, not just how many hours are left. In
  backtests on simulated histories (office weeks, ±10–30% day-to-day variation) the end time was 5–15×
  closer than a plain weekly average (median error 0.8–2.6 h instead of 12–13 h), and the range held the
  real end about 80% of the time. Low-battery alerts use the early end of the range.
- **Time to full:** "Full in ≈ 40 min".
- **Battery health:** how many hours of use a full charge gives today, compared with when the device was
  first learned ("Battery health 89% · full charge ≈ 41 h · 15 cycles"). Needs 4 full discharges.
- **Smart notifications:** "Mouse battery is low · about 50 min of use left", "Headset is fully charged",
  and optional **battery care** (a reminder at 80%).
- **Panel:** level, prediction, health and a 48-hour chart for every device.
- **Settings** (tray menu > Settings… or ⚙ in the panel): language, start with Windows, notifications,
  taskbar widget, percent style (`50%` / `%50`), which devices appear on the taskbar, low battery
  threshold, remaining-time alert, battery care and the read interval for dongle devices. Changes apply
  right away; settings live under `HKCU\Software\PhevyBattery`.
- **Automatic updates:** once a day the app asks GitHub Releases for the latest version and offers to
  update; the installer is downloaded, checked against the SHA-256 GitHub publishes for it, and installs
  quietly, keeping your settings. Can be turned off in the settings.
- **English and Turkish interface:** follows the Windows display language by default; can be changed in
  the settings.
- Light/dark theme and high DPI support.

## How the predictions work

Everything below runs on the history the app already keeps, in about 0.1 ms per device even with half a
year of history; there is no model file and no network. The code is in `src/analytics.cpp` and is covered by unit tests and backtests.

1. **Active time, not clock time.** Only time when the device is connected, awake and the PC is on counts
   as use. Nights with the PC off, sleep and gaps in the history are left out, so a mouse that rests over
   the weekend does not look like it drains slowly.
2. **Drain rate between level changes.** Many devices report their level in steps (1% or 10%). The rate is
   measured from the moment one level first appears to the moment the next one does, so the half-used
   step at either end never skews it, for fine and coarse devices alike.
3. **Blending what is known, weighted by how well it is known.** The rate of the current charge and the
   rate of the last 30 days are combined by inverse variance (the idea behind a Kalman filter): right after
   charging the history dominates; as the battery drains, the current charge takes over. The history also
   allows for real change over weeks (wear, a new game).
4. **Variation measured per day.** Sessions of one day tend to drain alike (a day of gaming, a day of office
   work), so the app learns how much your *days* differ, not your hours. That variation, how well the rate
   is known and the level's reporting step together give an **~80% range**: "5–6 h of use". It is wide
   while there is little data and narrows as the app learns.
5. **Usage habits.** For each of the 168 hours of the week the app learns how much of that hour the device
   is in use (recent weeks count more; while weeks are few, the hour-of-day profile fills in). Spreading the
   remaining use over that calendar gives **when** it runs out: "runs out Thu 15:00" with its range
   ("Thu 13:00–17:00"). Low-battery alerts use the early end of the range.
6. **Battery health.** How many active hours a full charge gives now, compared with the first full
   discharges the app saw, over discharges that used at least 15% (4 are needed).

**Measured, not assumed.** The simulator in `src/simulate.cpp` produces device histories exactly as the
app records them, with weekly schedules and day-to-day variation. A backtest asks "what would we have
predicted?" every 3 hours and compares with when the device really ran out:

| Scenario (several random weeks each) | Plain weekly average | Phevy Battery | Range holds the real end |
|---|---|---|---|
| 1% steps, days differ by ±30% | 12.7 h off | **2.6 h** | 75% |
| 10% steps, days differ by ±30% | 12.5 h off | **2.1 h** | 84% |
| 1% steps, days differ by ±10% | 12.3 h off | **0.8 h** | 72% |

(Median error of the predicted end time. Simulations, not real devices: real weeks are messier, so expect
somewhat wider ranges at first.)

## Performance

Staying out of the way is a core goal:

| | |
|---|---|
| Size | ~390 KB (without the engine) |
| Memory | ~2–4 MB |
| Bluetooth headsets | Read from Windows: ~2 ms, no radio traffic; every minute and right when they connect |
| Dongle devices | The engine runs for a few seconds every 5 minutes (configurable): ~0.1 s of CPU, the rest is waiting |
| When a device connects | Read ~4 s after Windows' device notification; a burst of notifications becomes one read |
| Taskbar | The widget is redrawn only when a value changes and follows the taskbar layout through events (0 events when idle) |
| Other | Windows efficiency mode (EcoQoS), no work at all while the PC sleeps, first read 60 s after sign-in |

## Architecture (hybrid)

```
PhevyBattery.exe   interface, history, predictions, health (our code, MIT)
   ├── Bluetooth reader (src/bluetooth.*)           Windows device properties, no engine needed
   ├── %LOCALAPPDATA%\WirelessBattery\status.json  when BatteryHub is running (JSON only)
   └── engine\BatteryHub.exe --json                unmodified GPL-3.0 engine, separate process (dongles)
```

**Our own Bluetooth reader:** classic Bluetooth headsets report their battery over the Hands-Free Profile,
and Windows keeps the last value as a device property (the percentage shown in Settings > Bluetooth). The
reader gets it, with the connection state, through Windows' configuration manager API (cfgmgr32). For these
devices our reading replaces the engine's. Bluetooth LE (GATT Battery Service) is not supported yet.

**The engine:** the part that talks to dongle devices is
[BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor), which supports more than 190
brands and models. It is shipped **unmodified** as a separate program in `engine\`, with its license and a
link to its source. Phevy Battery talks to it only through its documented `--json` output and contains no
BatteryHub code.

**Rule:** no code is copied, translated or adapted from BatteryHub's source into this repository. Our own
drivers are written only from standards (Bluetooth, HID) and manufacturers' official documentation.

### Source files

| File | Purpose |
|---|---|
| `src/analytics.*` | Predictions and health (plain C++, unit tested) |
| `src/history.*` | Per-device CSV history (`%LOCALAPPDATA%\PhevyBattery\history`) |
| `src/source.*` | Running the engine and reading BatteryHub's status file |
| `src/bluetooth.*` | Our Bluetooth battery reader (Hands-Free headsets) |
| `src/settings.*` | Settings storage and the settings window |
| `src/panel.*` | Pop-up panel (GDI+) |
| `src/taskbar.*` | Taskbar widget (placement on the taskbar) |
| `src/widget.*` | How devices are drawn: the four styles and the badge (shared by the taskbar and the preview) |
| `src/hovercard.*` | Device card shown when hovering the widget |
| `src/draw.*` | Shared theme and drawing helpers |
| `src/text.*` | Language (English/Turkish), durations and number formats |
| `src/main.cpp` | Tray icon, read scheduling, sleep/wake, notifications |
| `src/simulate.*` | Simulated device histories (tests and `--demo`) |

## Building

Requirements: MinGW-w64 (`scoop install mingw`) and PowerShell.

```bat
powershell -ExecutionPolicy Bypass -File scripts\fetch-engine.ps1   :: downloads the engine, checks its SHA-256
build.bat test                                                        :: unit tests
build.bat                                                             :: PhevyBattery.exe
powershell -ExecutionPolicy Bypass -File scripts\package.ps1         :: dist\PhevyBattery-<version>.zip (portable)
powershell -ExecutionPolicy Bypass -File scripts\build-installer.ps1 :: dist\PhevyBattery-Setup-<version>.exe
```

The `VERSION` file (`1.2.3` format) is the only place that holds the version: `build.bat` turns it into
`build\version.h`, which feeds the exe's version info, the settings window, the zip and the installer.

Source files are UTF-8 (MSVC needs `/utf-8`).

### Installer

`installer\PhevyBattery.iss` ([Inno Setup](https://jrsoftware.org/isinfo.php): `scoop install extras/inno-setup`):

- No administrator rights: installs for the current user into `%LOCALAPPDATA%\Programs\Phevy Battery`.
- English / Turkish; Start menu shortcut; optional "Start with Windows".
- Closes a running copy cleanly before updating and on uninstall (the taskbar gets its space back).
- The uninstaller removes the startup entry and asks whether to delete the battery history too (default: no).
- Silent install: `PhevyBattery-Setup-<version>.exe /VERYSILENT /TASKS="autostart"`

The installer is not code-signed, so Windows SmartScreen warns on first run ("More info" > "Run anyway").

### Updates

Once a day (and from the tray menu's "Check for updates") the app sends one HTTPS request to
`api.github.com/repos/phevyy/phevy_battery/releases/latest`, with only the app's name and version as its
user agent; nothing about you or your devices is sent. If a newer release exists you get one notification
and an "Update to version …" menu entry. Updating downloads `PhevyBattery-Setup-<version>.exe`, refuses it
unless its SHA-256 matches the digest GitHub publishes for the file, and runs it with `/SILENT`: the
installer closes the app cleanly, keeps "Start with Windows" and the language, and starts the new version.
A copy that was not installed by the installer (portable zip, a build folder) opens the release page
instead. Turn the daily check off in Settings > General.

## Command line

```
PhevyBattery.exe            runs in the tray
PhevyBattery.exe --show     opens the panel at start
PhevyBattery.exe --demo     simulated devices (screenshots, design work)
PhevyBattery.exe --log      diagnostics log: %LOCALAPPDATA%\PhevyBattery\debug.log
```

## License

Phevy Battery's own code is licensed under the [MIT License](LICENSE).

BatteryHub, shipped in `engine\`, is not covered by it and keeps its own license,
[GPL-3.0](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/main/LICENSE)
(details in [NOTICE.txt](NOTICE.txt)).

## Roadmap

- [x] Our own Bluetooth reader: Hands-Free headsets
- [x] Settings window
- [x] Installer
- [x] English interface
- [ ] GATT Battery Service for Bluetooth LE devices
- [ ] Our own drivers for popular dongle mice (from official/independent documentation)
- [ ] Battery health report: monthly capacity chart
