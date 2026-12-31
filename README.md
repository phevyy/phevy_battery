<a id="english"></a>

<div align="center">

<h1>Phevy Battery: wireless mouse and headset battery level on the Windows taskbar</h1>

<img src="docs/banner_en.png" alt="Phevy Battery: battery level, remaining time and health of your wireless mouse and headset on the Windows taskbar" width="800">

<a href="#english"><img src="https://img.shields.io/badge/English-3DD68C?style=for-the-badge" alt="English"></a>
<a href="#turkce"><img src="https://img.shields.io/badge/T%C3%BCrk%C3%A7e-3DD68C?style=for-the-badge" alt="Türkçe"></a>

<a href="https://github.com/phevyy/phevy_battery/releases/latest"><img src="https://img.shields.io/badge/Download_for_Windows-1E1F23?style=for-the-badge&logo=windows&logoColor=3DD68C" alt="Download" height="40"></a>

<img src="https://img.shields.io/github/v/release/phevyy/phevy_battery?label=release&color=3DD68C" alt="release">
<img src="https://img.shields.io/github/downloads/phevyy/phevy_battery/total?label=downloads&color=4DA6FF" alt="downloads">
<img src="https://img.shields.io/badge/Windows-10%20%7C%2011-0078D4" alt="Windows">
<img src="https://img.shields.io/badge/C%2B%2B-Win32-00599C?logo=cplusplus" alt="C++">
<img src="https://img.shields.io/badge/license-MIT-lightgrey" alt="MIT">

<table>
<tr>
<td width="33%" align="center" valign="top">
<h3>⏳<br>Remaining time</h3>
Not only a percentage: <b>when</b> it will run out, with a confidence range.
</td>
<td width="33%" align="center" valign="top">
<h3>💚<br>Battery health</h3>
How many hours a full charge gives today, compared with the first days.
</td>
<td width="33%" align="center" valign="top">
<h3>🍃<br>Light</h3>
~540 KB, ~2–4 MB of memory, no work while the PC sleeps.
</td>
</tr>
</table>

</div>

## Screenshots

<div align="center">
<table>
<tr>
<td align="center" valign="top"><img src="docs/panel_en.png" alt="panel" width="330"><br><sub>The panel: every device at a glance</sub></td>
<td align="center" valign="top"><img src="docs/card_en.png" alt="hover card" width="300"><br><sub>The card: rest the mouse on a device</sub></td>
<td align="center" valign="top"><img src="docs/menu_en.png" alt="menu" width="260"><br><sub>The menu: levels and commands</sub></td>
</tr>
</table>
<img src="docs/devices_en.png" alt="settings: devices" width="720"><br><sub>Settings: your own name, alerts and level for each device</sub>
</div>

## Features

- 📌 **Taskbar widget:** an icon, the percentage and a thin level bar per device, left of the clock (amber at
  40%, red at 20%, blue with ⚡ while charging). Click for the panel, right-click for the menu. On
  Windows 10 the task list is narrowed so app buttons never slide under the widget, and restored on exit.
  With several monitors it is on every screen's taskbar (Settings > Appearance can keep it on the main one); this has not been tried on a real second monitor yet. If BatteryHub's own widget is there too, it sits to its left. Tested on Windows 10; a first check on Windows 11 found it sitting correctly.
- 🎨 **Four widget styles**, chosen in Settings > Appearance with a live preview: Classic (percentage with a
  level bar), Compact (colored percentage), Ring (a ring that fills up) and Battery (a small battery). An
  optional badge on each icon shows how the device is connected (Bluetooth or USB receiver).

  ![widget styles](docs/styles.png)
- 🃏 **Hover card:** rest the mouse on a device in the widget and a card floats in: the level in a ring with a
  status chip, **time remaining** with when it runs out, **battery health** and **full charge** tiles, charge
  cycles and the **last 24 hours** as one bar per hour (charging in blue).
- ⚡ **Connections at once:** switching Bluetooth or a headset off, or pulling a USB receiver, takes the device
  off the taskbar right away, and plugging it back brings it back. A sleeping receiver mouse lights up again
  on its first movement. (A mouse switched off while its receiver stays plugged in is noticed at the next
  read.)
- 📍 **Pinned devices:** a device you pin stays on the taskbar while it is away, as a faded, crossed-out icon.
- ⏳ **Remaining-use prediction with a confidence range:** "5–6 h of use · runs out Thu 15:00". The drain rate
  combines the current charge and the device's history, each weighted by how well it is known, and the
  range (~80%) comes from how much your days differ from one another. It narrows as the app learns.
- 📅 **Usage habits:** the app learns when you use each device, hour by hour across the week, and spreads the
  remaining use over that calendar to tell **when** it will run out, not just how many hours are left. In
  backtests on simulated histories (office weeks, ±10–30% day-to-day variation) the end time was 5–15×
  closer than a plain weekly average (median error 0.8–2.6 h instead of 12–13 h), and the range held the
  real end about 80% of the time. Low-battery alerts use the early end of the range.
- ⚡ **Time to full:** "Full in ≈ 40 min".
- 💚 **Battery health:** how many hours of use a full charge gives today, compared with when the device was
  first learned ("Battery health 89% · full charge ≈ 41 h · 15 cycles"). Needs 4 full discharges.
- 🔔 **Smart notifications:** "Mouse battery is low · about 50 min of use left", "Headset is fully charged",
  and optional **battery care** (a reminder at 80%).
- 📋 **Menu:** a right-click on the tray icon or the widget shows the connected devices' levels above the
  commands.
- 📊 **Panel:** for every device the level in a ring, the time left and when it runs out, health, full charge,
  cycles and the last 48 hours as hourly bars.
- ⚙️ **Settings** (tray menu > Settings or ⚙ in the panel), in five pages with keyboard support:
  *General* (language, start with Windows, updates, read interval), *Appearance* (widget style with a live
  preview, tray icon as a ring or a number, light/dark theme, percent style), *Devices* (your own name per
  device, show on the taskbar, keep when disconnected, mute, own
  low-battery level), *Notifications* (each kind, sound, repeat, a
  test button) and *About* (help and reset). Changes apply right away; settings live under
  `HKCU\Software\PhevyBattery`.

  <p align="center"><img src="docs/appearance_en.png" alt="settings: appearance" width="640"></p>
- 🔄 **Automatic updates:** once a day the app asks GitHub Releases for the latest version and offers to
  update; the installer is downloaded, checked against the SHA-256 GitHub publishes for it, and installs
  quietly, keeping your settings. Can be turned off in the settings.
- 🌍 **English and Turkish interface:** follows the Windows display language by default; can be changed in
  the settings.
- 🛡️ **Steady readings:** a sudden jump of the level without charging is shown only after a second read
  confirms it.
- 🔍 **Device missing?** The tray menu writes a report (USB and HID ids, no serial numbers or Bluetooth
  addresses) to attach to a GitHub issue. Nothing is sent automatically.
- 🌓 Light/dark theme and high DPI support.

## Supported devices

Wireless **mice, headsets, keyboards and game controllers**, on a 2.4 GHz USB dongle or Bluetooth,
including models from **Logitech** (Lightspeed, Unifying, Bolt), **Razer**, **SteelSeries** (Arctis,
Aerox), **Corsair** and **HyperX**. Not every model of a brand works: check the
[supported device list](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/v1.1.5/README.md#supported-devices)
of the bundled engine.

## FAQ

**How do I see my wireless mouse battery percentage on Windows?**
Install Phevy Battery. The percentage appears on the taskbar, next to the clock.

**Do I need Logitech G HUB, Razer Synapse or SteelSeries GG?**
No. The bundled engine reads supported devices itself.

**How do I check my Bluetooth headset battery on Windows 10?**
Pair it as usual. Phevy Battery shows the level that the headset reports to Windows (Hands-Free profile).

**Is it free?**
Yes, and open source.

## How the predictions work

Everything below runs on the history the app already keeps, in about 0.1 ms per device even with half a
year of history; there is no model file and no network. The code is in `src/analytics.cpp` and is covered by unit tests and backtests.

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

<details>
<summary><b>The six steps of a prediction</b></summary>
<br>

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

</details>

## Performance

Staying out of the way is a core goal:

| | |
|---|---|
| Size | ~540 KB (without the engine) |
| Memory | ~2–4 MB |
| Bluetooth headsets | Read from Windows: ~2 ms, no radio traffic; every minute and right when they connect |
| Dongle devices | The engine runs for a few seconds every 5 minutes (configurable), every minute while such a device is charging or low: ~0.1 s of CPU, the rest is waiting |
| When a device connects or leaves | Bluetooth and USB receivers: shown about 0.5 s after Windows' device notification; levels follow with the next read |
| Waiting for a sleeping device | Mouse input is listened to only while a receiver mouse is shown asleep; a pinned receiver device that is away is read every minute |
| Taskbar | The widget is redrawn only when a value changes and follows the taskbar layout through events (0 events when idle) |
| Other | Windows efficiency mode (EcoQoS), no work at all while the PC sleeps, first read 60 s after sign-in |

## Architecture (hybrid)

```mermaid
flowchart LR
    BT["Bluetooth<br>Hands-Free"] -->|"Windows device properties"| R["src/bluetooth.*"] --> APP
    WB["%LOCALAPPDATA%\WirelessBattery<br>status.json<br>when BatteryHub is running"] -->|JSON| APP
    DG["2.4 GHz<br>dongle devices"] --> EN["engine\BatteryHub.exe --json<br>unmodified GPL-3.0, separate process"] -->|JSON| APP
    APP["<b>PhevyBattery.exe</b><br>interface, history, predictions, health<br>our code, MIT"]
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

<details>
<summary><b>Source files</b></summary>
<br>

| File | Purpose |
|---|---|
| `src/analytics.*` | Predictions and health (plain C++, unit tested) |
| `src/history.*` | Per-device CSV history (`%LOCALAPPDATA%\PhevyBattery\history`) |
| `src/source.*` | Running the engine and reading BatteryHub's status file |
| `src/bluetooth.*` | Our Bluetooth battery reader (Hands-Free headsets) |
| `src/settings.*` | Settings storage and the settings window |
| `src/panel.*` | Pop-up panel (GDI+) |
| `src/menu.*` | Tray and widget menu |
| `src/report.*` | "My device is missing" report |
| `src/taskbar.*` | Taskbar widget (placement on the taskbar) |
| `src/widget.*` | How devices are drawn: the four styles and the badge (shared by the taskbar and the preview) |
| `src/hovercard.*` | Device card shown when hovering the widget |
| `src/draw.*` | Shared theme and drawing helpers |
| `src/text.*` | Language (English/Turkish), durations and number formats |
| `src/main.cpp` | Tray icon, read scheduling, sleep/wake, notifications |
| `src/simulate.*` | Simulated device histories (tests and `--demo`) |

</details>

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

#### Installer

`installer\PhevyBattery.iss` ([Inno Setup](https://jrsoftware.org/isinfo.php): `scoop install extras/inno-setup`):

- No administrator rights: installs for the current user into `%LOCALAPPDATA%\Programs\Phevy Battery`.
- English / Turkish; Start menu shortcut; optional "Start with Windows".
- Closes a running copy cleanly before updating and on uninstall (the taskbar gets its space back).
- The uninstaller removes the startup entry and asks whether to delete the battery history too (default: no).
- Silent install: `PhevyBattery-Setup-<version>.exe /VERYSILENT /TASKS="autostart"`

The installer is not code-signed, so Windows SmartScreen warns on first run ("More info" > "Run anyway").

#### Updates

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
PhevyBattery.exe --report   writes the missing-device report and exits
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
- [ ] Test the taskbar widget on Windows 11 more (full taskbar, several monitors)
- [ ] winget package and code signing
- [ ] GATT Battery Service for Bluetooth LE devices
- [ ] Our own drivers for popular dongle mice (from official/independent documentation)
- [ ] Battery health report: monthly capacity chart

---

<a id="turkce"></a>

<div align="center">

<h1>Phevy Battery: kablosuz mouse ve kulaklık pil seviyesi Windows görev çubuğunda</h1>

<img src="docs/banner_tr.png" alt="Phevy Battery: kablosuz mouse ve kulaklığının pili, kalan süresi ve sağlığı Windows görev çubuğunda" width="800">

<a href="#english"><img src="https://img.shields.io/badge/English-3DD68C?style=for-the-badge" alt="English"></a>
<a href="#turkce"><img src="https://img.shields.io/badge/T%C3%BCrk%C3%A7e-3DD68C?style=for-the-badge" alt="Türkçe"></a>

<a href="https://github.com/phevyy/phevy_battery/releases/latest"><img src="https://img.shields.io/badge/Windows_i%C3%A7in_indir-1E1F23?style=for-the-badge&logo=windows&logoColor=3DD68C" alt="İndir" height="40"></a>

<table>
<tr>
<td width="33%" align="center" valign="top">
<h3>⏳<br>Kalan süre</h3>
Yalnızca yüzde değil: pilin <b>ne zaman</b> biteceği, güven aralığıyla.
</td>
<td width="33%" align="center" valign="top">
<h3>💚<br>Pil sağlığı</h3>
Tam şarj bugün kaç saat yetiyor, ilk günlere göre ne durumda.
</td>
<td width="33%" align="center" valign="top">
<h3>🍃<br>Hafif</h3>
~540 KB, ~2–4 MB bellek, PC uyurken hiç çalışmaz.
</td>
</tr>
</table>

</div>

## Ekran görüntüleri

<div align="center">
<table>
<tr>
<td align="center" valign="top"><img src="docs/panel.png" alt="panel" width="330"><br><sub>Panel: bütün cihazlar tek bakışta</sub></td>
<td align="center" valign="top"><img src="docs/card.png" alt="cihaz kartı" width="300"><br><sub>Kart: cihazın üzerine gel</sub></td>
<td align="center" valign="top"><img src="docs/menu.png" alt="menü" width="260"><br><sub>Menü: pil seviyeleri ve komutlar</sub></td>
</tr>
</table>
<img src="docs/devices.png" alt="ayarlar: cihazlar" width="720"><br><sub>Ayarlar: her cihaza kendi adı, bildirimi ve eşiği</sub>
</div>

## Özellikler

- 📌 **Görev çubuğu widget'ı:** saatin solunda her cihaz için ikon, yüzde ve altında ince bir pil çubuğu
  (%40'ta turuncu, %20'de kırmızı, şarjda mavi ve ⚡). Tıklayınca panel açılır, sağ tıklayınca menü gelir.
  Windows 10'da uygulama düğmeleri widget'ın altına girmesin diye görev listesi daraltılır, çıkışta eski
  hâline döner. Birden çok monitörde her ekranın görev çubuğunda görünür (Ayarlar > Görünüm'den yalnızca ana ekrana alınabilir); bu henüz gerçek bir ikinci monitörde denenmedi. BatteryHub'ın widget'ı da açıksa onun soluna yerleşir. Windows 10'da denendi; Windows 11'deki ilk kontrolde de düzgün oturdu.
- 🎨 **Dört widget stili**, Ayarlar > Görünüm'de canlı önizlemeyle seçilir: Klasik (yüzde ve altında çubuk),
  Kompakt (renkli yüzde), Halka (dolan halka) ve Pil (dolan küçük pil). İsteğe bağlı rozet, her ikonun
  köşesinde cihazın nasıl bağlı olduğunu gösterir (Bluetooth ya da USB alıcı).

  ![widget stilleri](docs/styles.png)
- 🃏 **Hover kartı:** widget'ta bir cihazın üzerine gelince bir kart süzülerek açılır: halka içinde yüzde ve
  durum etiketi, ne zaman biteceğiyle birlikte **kalan süre**, **Pil sağlığı** ve **Tam şarj** kutucukları,
  şarj döngüsü sayısı ve **son 24 saat**, saat başına bir çubukla (şarj mavi).
- ⚡ **Anlık bağlantı:** Bluetooth'u ya da kulaklığı kapatınca, USB alıcıyı çıkarınca cihaz görev çubuğundan
  hemen kalkar; geri takınca hemen döner. Uykudaki alıcılı mouse ilk harekette yeniden canlanır. (Alıcı
  takılıyken kapatılan mouse bir sonraki okumada fark edilir.)
- 📍 **Sabitlenen cihazlar:** sabitlediğin cihaz bağlı değilken de görev çubuğunda soluk ve üstü çizili ikon
  olarak durur.
- ⏳ **Güven aralıklı kalan süre tahmini:** "5–6 sa kullanım · bitiş Perşembe 15:00". Tüketim hızı, mevcut
  şarj ile cihazın geçmişinin, her birinin ne kadar güvenilir olduğuna göre ağırlıklandırılmasıyla bulunur;
  aralık (~%80) günlerinin birbirinden ne kadar farklı olduğundan hesaplanır ve öğrendikçe daralır.
- 📅 **Kullanım alışkanlığı:** uygulama her cihazı haftanın hangi saatlerinde kullandığını öğrenir ve kalan
  kullanımı bu takvime yayarak yalnızca kaç saat kaldığını değil, **ne zaman biteceğini** söyler. Simüle
  edilmiş geçmişler üzerindeki geriye dönük testlerde (mesai haftaları, günden güne ±%10–30 fark) bitiş anı,
  haftalık ortalamaya göre 5–15 kat daha isabetli çıktı (medyan hata 12–13 sa yerine 0,8–2,6 sa) ve aralık
  gerçek bitişi yaklaşık %80 oranında kapsadı. Düşük pil uyarıları aralığın erken ucunu kullanır.
- ⚡ **Şarj süresi:** "Dolmasına ≈ 40 dk".
- 💚 **Pil sağlığı:** tam bir şarjın bugün kaç saat kullanım verdiği, cihazı ilk tanıdığımız döneme göre
  karşılaştırılır ("Pil sağlığı %89 · tam şarj ≈ 41 sa · 15 döngü"). Hesap için 4 tam boşalma gerekir.
- 🔔 **Akıllı bildirimler:** "Mouse'un pili azalıyor, tahminen ≈ 50 dk kaldı", "Kulaklık doldu" ve isteğe
  bağlı **pil koruma** (%80'de hatırlatma).
- 📋 **Menü:** tepsi simgesine ya da widget'a sağ tıklayınca komutların üstünde bağlı cihazların pil
  seviyeleri görünür.
- 📊 **Panel:** her cihaz için halka içinde seviye, kalan süre ve biteceği an, sağlık, tam şarj, döngü ve saatlik
  çubuklarla son 48 saat.
- ⚙️ **Ayarlar** (tepsi menüsü > Ayarlar ya da paneldeki ⚙), klavyeyle de kullanılabilen beş sayfa:
  *Genel* (dil, Windows ile başlatma, güncellemeler, okuma aralığı), *Görünüm* (canlı önizlemeli widget
  stili, halka ya da sayı olarak tepsi simgesi, açık/koyu tema, yüzde biçimi), *Cihazlar* (her cihaza kendi
  adın, görev çubuğunda gösterme, bağlı değilken de gösterme, susturma, cihaza özel düşük pil eşiği), *Bildirimler* (her tür ayrı, ses,
  tekrar, deneme düğmesi) ve *Hakkında* (yardım ve sıfırlama). Değişiklikler anında uygulanır; ayarlar
  `HKCU\Software\PhevyBattery` altında tutulur.

  <p align="center"><img src="docs/appearance.png" alt="ayarlar: görünüm" width="640"></p>
- 🔄 **Otomatik güncelleme:** uygulama günde bir kez GitHub Releases'a son sürümü sorar ve güncellemeyi
  önerir; kurulum dosyası indirilir, GitHub'ın yayımladığı SHA-256 özetiyle doğrulanır ve ayarlar korunarak
  sessizce kurulur. Ayarlardan kapatılabilir.
- 🌍 **Türkçe ve İngilizce arayüz:** varsayılan olarak Windows'un diline uyar; ayarlardan değiştirilebilir.
- 🛡️ **Kararlı okuma:** şarj olmadan seviyede ani bir sıçrama olursa, ikinci bir okuma doğrulamadan
  gösterilmez.
- 🔍 **Cihazın görünmüyor mu?** Tepsi menüsü, GitHub'daki kayda eklenebilecek bir rapor yazar (USB ve HID
  kimlikleri; seri numarası ya da Bluetooth adresi yok). Hiçbir şey kendiliğinden gönderilmez.
- 🌓 Açık/koyu tema ve yüksek DPI desteği.

## Desteklenen cihazlar

2.4 GHz USB alıcıyla ya da Bluetooth ile bağlanan kablosuz **mouse, kulaklık, klavye ve oyun kolları**;
**Logitech** (Lightspeed, Unifying, Bolt), **Razer**, **SteelSeries** (Arctis, Aerox), **Corsair** ve
**HyperX** modelleri dahil. Bir markanın her modeli çalışmaz: birlikte gelen motorun
[desteklenen cihaz listesine](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/v1.1.5/README.md#supported-devices)
bakın.

## Sık sorulan sorular

**Kablosuz mouse'umun şarjı yüzde kaç, Windows'ta nasıl görürüm?**
Phevy Battery'yi kurun. Pil yüzdesi görev çubuğunda, saatin yanında görünür.

**Logitech G HUB, Razer Synapse ya da SteelSeries GG gerekli mi?**
Hayır. Birlikte gelen motor desteklenen cihazları kendisi okur.

**Windows 10'da Bluetooth kulaklık şarjı nasıl görülür?**
Kulaklığı her zamanki gibi eşleştirin. Phevy Battery, kulaklığın Windows'a bildirdiği seviyeyi
(Hands-Free profili) gösterir.

**Ücretsiz mi?**
Evet, açık kaynak.

## Tahminler nasıl çalışıyor

Aşağıdakilerin hepsi uygulamanın zaten tuttuğu geçmiş üzerinde çalışır; yarım yıllık geçmişle bile cihaz
başına yaklaşık 0,1 ms sürer. Model dosyası ya da internet bağlantısı yoktur. Kod `src/analytics.cpp` içindedir; birim testleri ve geriye dönük testlerle
denetlenir.

**Varsayılmadı, ölçüldü.** `src/simulate.cpp` içindeki simülatör, cihaz geçmişlerini uygulamanın
kaydettiği biçimde, haftalık programlar ve günden güne farklarla üretir. Geriye dönük test her 3 saatte bir
"o an ne tahmin ederdik?" diye sorar ve cihazın gerçekte ne zaman bittiğiyle karşılaştırır:

| Senaryo (her biri birkaç rastgele hafta) | Düz haftalık ortalama | Phevy Battery | Aralık gerçek bitişi kapsıyor |
|---|---|---|---|
| %1 adım, günler ±%30 farklı | 12,7 sa sapma | **2,6 sa** | %75 |
| %10 adım, günler ±%30 farklı | 12,5 sa sapma | **2,1 sa** | %84 |
| %1 adım, günler ±%10 farklı | 12,3 sa sapma | **0,8 sa** | %72 |

(Tahmin edilen bitiş anının medyan hatası. Gerçek cihaz değil simülasyon: gerçek haftalar daha düzensiz
olduğundan başlangıçta aralıklar biraz daha geniş olabilir.)

<details>
<summary><b>Tahminin altı adımı</b></summary>
<br>

1. **Saat değil, kullanım süresi.** Yalnızca cihazın bağlı ve uyanık olduğu, bilgisayarın açık olduğu süre
   kullanım sayılır. PC'nin kapalı olduğu geceler, uyku ve kayıttaki boşluklar dışarıda kalır; hafta sonu
   dinlenen bir mouse yavaş boşalıyormuş gibi görünmez.
2. **Seviye değişimleri arasında tüketim hızı.** Birçok cihaz pilini adım adım bildirir (%1 ya da %10).
   Hız, bir seviyenin ilk görüldüğü andan bir sonrakinin ilk görüldüğü ana kadar ölçülür; böylece uçlardaki
   yarım kullanılmış adımlar sonucu bozmaz.
3. **Bilineni, ne kadar iyi bilindiğine göre harmanlamak.** Mevcut şarjın hızı ile son 30 günün hızı,
   belirsizliklerinin tersiyle ağırlıklandırılarak birleştirilir (Kalman filtresinin mantığı): şarjdan
   hemen sonra geçmiş ağır basar, pil boşaldıkça mevcut şarj öne geçer. Geçmiş, haftalar içindeki gerçek
   değişime de (yıpranma, yeni bir oyun) pay bırakır.
4. **Değişkenlik gün gün ölçülür.** Aynı günün oturumları birbirine benzer (oyun günü, mesai günü); bu
   yüzden uygulama saatlerinin değil, *günlerinin* ne kadar farklı olduğunu öğrenir. Bu değişkenlik, hızın
   ne kadar iyi bilindiği ve seviyenin bildirim adımı birlikte **~%80'lik bir aralık** verir:
   "5–6 sa kullanım". Veri azken geniştir, öğrendikçe daralır.
5. **Kullanım alışkanlığı.** Uygulama haftanın 168 saatinin her birinde cihazın ne kadar kullanıldığını
   öğrenir (yakın haftalar daha ağır basar; hafta sayısı azken günün saati profili tamamlar). Kalan kullanım
   bu takvime yayılarak **ne zaman** biteceği bulunur: "bitiş Perşembe 15:00", aralığıyla birlikte
   ("Perşembe 13:00–17:00"). Düşük pil uyarıları aralığın erken ucunu kullanır.
6. **Pil sağlığı.** Tam bir şarjın bugün kaç aktif saat verdiği, uygulamanın gördüğü ilk tam boşalmalarla
   karşılaştırılır; en az %15 kullanılan boşalmalar sayılır (4 tane gerekir).

</details>

## Performans

Uygulamanın bilgisayarı yavaşlatmaması temel hedef:

| | |
|---|---|
| Dosya boyutu | ~540 KB (motor hariç) |
| Bellek | ~2–4 MB |
| Bluetooth kulaklıklar | Windows'tan okunur: ~2 ms, radyo trafiği yok; dakikada bir ve bağlanınca hemen |
| Dongle'lı cihazlar | Motor 5 dakikada bir (ayarlanabilir), böyle bir cihaz şarj olurken ya da pili azken dakikada bir, birkaç saniye çalışır; ~0,1 sn CPU, gerisi bekleme |
| Cihaz bağlanınca ya da ayrılınca | Bluetooth ve USB alıcılar: Windows cihaz bildiriminden ~0,5 sn sonra görünür; yüzde bir sonraki okumayla gelir |
| Uyuyan cihazı beklerken | Mouse girişi yalnızca alıcılı bir mouse uykuda görünürken dinlenir; bağlı olmayan sabitlenmiş alıcılı cihaz dakikada bir okunur |
| Görev çubuğu | Widget yalnızca değer değişince çizilir ve görev çubuğundaki konum değişikliklerini olaylarla izler (boşta 0 olay) |
| Diğer | Windows verimlilik modu (EcoQoS), uyku sırasında hiçbir iş yapılmaz, oturum açılışında ilk okuma 60 sn ertelenir |

## Mimari (hibrit)

```mermaid
flowchart LR
    BT["Bluetooth<br>Hands-Free"] -->|"Windows cihaz özellikleri"| R["src/bluetooth.*"] --> APP
    WB["%LOCALAPPDATA%\WirelessBattery<br>status.json<br>BatteryHub açıksa"] -->|JSON| APP
    DG["2.4 GHz<br>dongle'lı cihazlar"] --> EN["engine\BatteryHub.exe --json<br>değiştirilmemiş GPL-3.0, ayrı süreç"] -->|JSON| APP
    APP["<b>PhevyBattery.exe</b><br>arayüz, geçmiş, tahmin, sağlık<br>bizim kodumuz, MIT"]
```

**Kendi Bluetooth okuyucumuz:** klasik Bluetooth kulaklıklar pillerini Hands-Free profiliyle bildirir;
Windows son değeri bir cihaz özelliği olarak saklar (Ayarlar > Bluetooth'ta görünen yüzde). Okuyucu bunu ve
cihazın bağlı olup olmadığını Windows'un yapılandırma API'siyle (cfgmgr32) okur. Bu cihazlar için motorun
değeri yerine bizimki kullanılır. Bluetooth LE (GATT Battery Service) desteği henüz yok.

**Motor:** dongle'lı cihazlarla konuşan kısım [BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor).
190'dan fazla marka ve modeli destekler. **Hiç değiştirilmeden**, ayrı bir program olarak `engine\`
klasöründe, lisansı ve kaynak kodu bağlantısıyla dağıtılır. Phevy Battery onunla yalnızca belgelenmiş
`--json` çıktısı üzerinden konuşur ve içinde BatteryHub kodu bulunmaz.

**Kural:** BatteryHub kaynak kodundan bu depoya kod kopyalanmaz, çevrilmez, uyarlanmaz. Kendi
sürücülerimiz yalnızca standartlardan (Bluetooth, HID) ve üreticilerin resmi dokümanlarından yazılır.

<details>
<summary><b>Kaynak dosyaları</b></summary>
<br>

| Dosya | Görev |
|---|---|
| `src/analytics.*` | Tahmin ve sağlık hesapları (saf C++, test edilebilir) |
| `src/history.*` | Cihaz başına CSV geçmişi (`%LOCALAPPDATA%\PhevyBattery\history`) |
| `src/source.*` | Motoru çalıştırma ve BatteryHub'ın durum dosyasını okuma |
| `src/bluetooth.*` | Kendi Bluetooth pil okuyucumuz (Hands-Free kulaklıklar) |
| `src/settings.*` | Ayarların saklanması ve ayarlar penceresi |
| `src/panel.*` | Açılır panel (GDI+) |
| `src/menu.*` | Tepsi ve widget menüsü |
| `src/report.*` | "Cihazım görünmüyor" raporu |
| `src/taskbar.*` | Görev çubuğu widget'ı (görev çubuğuna yerleşim) |
| `src/widget.*` | Cihazların çizimi: dört stil ve rozet (görev çubuğu ve önizleme aynı kodu kullanır) |
| `src/hovercard.*` | Widget üzerine gelince açılan cihaz kartı |
| `src/draw.*` | Ortak tema ve çizim yardımcıları |
| `src/text.*` | Dil (Türkçe/İngilizce), süre ve sayı biçimleri |
| `src/main.cpp` | Tepsi ikonu, okuma zamanlaması, uyku/uyanma, bildirimler |
| `src/simulate.*` | Sentetik cihaz geçmişi (testler ve `--demo`) |

</details>

## Derleme

Gerekenler: MinGW-w64 (`scoop install mingw`) ve PowerShell.

```bat
powershell -ExecutionPolicy Bypass -File scripts\fetch-engine.ps1   :: motoru indirir ve SHA-256 ile doğrular
build.bat test                                                        :: birim testleri
build.bat                                                             :: PhevyBattery.exe
powershell -ExecutionPolicy Bypass -File scripts\package.ps1         :: dist\PhevyBattery-<sürüm>.zip (taşınabilir)
powershell -ExecutionPolicy Bypass -File scripts\build-installer.ps1 :: dist\PhevyBattery-Setup-<sürüm>.exe (kurulum)
```

Sürüm numarasının tek kaynağı `VERSION` dosyasıdır (`1.2.3` biçiminde). `build.bat` ondan
`build\version.h` üretir; exe'nin sürüm bilgisi, ayarlar penceresi, zip ve kurulum dosyası buradan beslenir.

Kaynak dosyalar UTF-8'dir (MSVC ile derlenecekse `/utf-8` gerekir).

#### Kurulum programı

`installer\PhevyBattery.iss` ([Inno Setup](https://jrsoftware.org/isinfo.php): `scoop install extras/inno-setup`):

- Yönetici izni istemez; `%LOCALAPPDATA%\Programs\Phevy Battery` klasörüne, yalnızca o kullanıcıya kurulur.
- Türkçe / İngilizce; Başlat menüsü kısayolu; isteğe bağlı "Windows açılınca başlat".
- Güncellemede ve kaldırmada çalışan uygulamayı düzgünce kapatır (görev çubuğu eski hâline döner).
- Kaldırıcı başlangıç kaydını siler ve pil geçmişinin de silinip silinmeyeceğini sorar (varsayılan: hayır).
- Sessiz kurulum: `PhevyBattery-Setup-<sürüm>.exe /VERYSILENT /TASKS="autostart"`

Kurulum dosyası imzalı değildir: ilk çalıştırmada Windows SmartScreen uyarı gösterir
("Ek bilgi" > "Yine de çalıştır").

#### Güncellemeler

Uygulama günde bir kez (ve tepsi menüsündeki "Güncellemeleri denetle" ile) tek bir HTTPS isteği gönderir:
`api.github.com/repos/phevyy/phevy_battery/releases/latest`. İstekte yalnızca uygulamanın adı ve sürümü
bulunur; sana ya da cihazlarına dair hiçbir bilgi gönderilmez. Daha yeni bir sürüm varsa bir kez bildirim
gelir ve menüde "Güncelle: sürüm …" seçeneği çıkar. Güncelleme `PhevyBattery-Setup-<sürüm>.exe` dosyasını
indirir, SHA-256 özeti GitHub'ın o dosya için yayımladığı özetle tutmazsa kurmaz ve dosyayı `/SILENT` ile
çalıştırır: kurulum uygulamayı düzgünce kapatır, "Windows ile başlat" ve dil tercihini korur ve yeni sürümü
başlatır. Kurulum programıyla kurulmamış kopyalar (taşınabilir zip, derleme klasörü) bunun yerine sürüm
sayfasını açar. Günlük kontrol Ayarlar > Genel'den kapatılabilir.

## Komut satırı

```
PhevyBattery.exe            tepside çalışır
PhevyBattery.exe --show     açılışta paneli gösterir
PhevyBattery.exe --demo     sentetik verilerle demo (ekran görüntüsü, tasarım)
PhevyBattery.exe --report   eksik cihaz raporunu yazar ve çıkar
PhevyBattery.exe --log      tanılama günlüğü: %LOCALAPPDATA%\PhevyBattery\debug.log
```

## Lisans

Phevy Battery'nin kendi kodu [MIT Lisansı](LICENSE) ile lisanslanmıştır.

`engine\` klasöründe dağıtılan BatteryHub bu lisansın kapsamında değildir: kendi lisansı olan
[GPL-3.0](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/main/LICENSE) geçerlidir
(ayrıntılar: [NOTICE.txt](NOTICE.txt)).

## Yol haritası

- [x] Kendi Bluetooth okuyucumuz: Hands-Free kulaklıklar
- [x] Ayarlar penceresi
- [x] Kurulum programı
- [x] İngilizce arayüz
- [ ] Görev çubuğu widget'ını Windows 11'de daha ayrıntılı denemek (dolu görev çubuğu, birden çok ekran)
- [ ] winget paketi ve kod imzalama
- [ ] Bluetooth LE cihazlar için GATT Battery Service
- [ ] Popüler dongle'lı mouse'lar için kendi sürücülerimiz (resmi/bağımsız dokümanlardan)
- [ ] Pil sağlığı raporu: aylık kapasite grafiği
