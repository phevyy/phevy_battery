# Phevy Battery

Kablosuz mouse ve kulaklıkların (2.4 GHz dongle ve Bluetooth) pil seviyesini, **kalan süre tahminini** ve
**pil sağlığını** Windows sistem tepsisinden gösteren küçük bir uygulama.

![panel](docs/panel.png)

## Özellikler

- **Görev çubuğu widget'ı:** saatin solunda her cihaz için ikon, yüzde ve altında ince bir pil çubuğu
  (düşük pilde kırmızı, şarjda mavi ve ⚡). Üzerine gelince tahminler görünür, tıklayınca panel açılır,
  sağ tıklayınca menü gelir. Windows 10'da uygulama düğmeleri widget'ın altına girmesin diye görev listesi
  daraltılır, çıkışta eski hâline döner. BatteryHub'ın widget'ı da açıksa onun soluna yerleşir.
  Menüden kapatılabilir ("Görev çubuğunda göster").
- **Hover kartı:** widget'ta bir cihazın üzerine gelince yumuşak geçişle bir kart açılır. Kartta şunlar
  var: büyük yüzde ve durum etiketi ("İyi durumda", "Şarj oluyor", "Düşük pil"), gradyanlı pil çubuğu,
  **Kalan / Pil sağlığı / Tam şarj** kutucukları, bu tempoyla kaç gün yeteceği ve şarj döngüsü sayısı,
  ızgaralı ve eksen etiketli **son 24 saat** grafiği (şarj anları mavi, "şimdi" noktası vurgulu).
- **Kalan süre tahmini:** "≈ 5 sa 20 dk kullanım · ≈ 2 gün yeter". Uygulama, cihazın gerçek kullanımından
  öğrenir. Önce o cihazın geçmiş ortalamasını kullanır, pil boşaldıkça mevcut şarja daha çok güvenir.
- **Şarj süresi:** "Dolmasına ≈ 40 dk".
- **Pil sağlığı:** Tam bir şarjın bugün kaç saat kullanım verdiği, cihazı ilk tanıdığımız döneme göre
  karşılaştırılır ("Pil sağlığı %89 · tam şarj ≈ 41 sa · 15 döngü"). Sağlığın hesaplanması için 4 tam
  boşalma gerekir.
- **Akıllı bildirimler:** "Mouse'un pili azalıyor, tahminen ≈ 50 dk kaldı" ve "Kulaklık doldu, şarjdan çıkarabilirsin".
  İsteğe bağlı **pil koruma** modu %80'de hatırlatır.
- **48 saatlik grafik:** Her cihazın son iki günü, şarj anları mavi renkte.
- **Ayarlar penceresi** (tepsi menüsü > Ayarlar… ya da paneldeki ⚙): Windows ile başlatma, bildirimler,
  görev çubuğu widget'ı, yüzde biçimi (`%50` / `50%`), **hangi cihazların görev çubuğunda görüneceği**,
  düşük pil eşiği (%5–50), kalan süre uyarısı (15 dk – 3 sa), pil koruma (%80) ve dongle'lı cihazlar için
  okuma aralığı (2–15 dk). Değişiklikler anında uygulanır; ayarlar `HKCU\Software\PhevyBattery` altında.
- Açık/koyu tema ve yüksek DPI desteği.

## Performans

Uygulamanın bilgisayarı yavaşlatmaması temel hedef:

| | |
|---|---|
| Dosya boyutu | ~320 KB (motor hariç) |
| Bellek | ~1–3 MB (panel kapalıyken) |
| İşlemci | Kendi döngüsü yok. 5 dakikada bir motor **en düşük öncelikte** birkaç saniye çalışır (~0,1 sn CPU) |
| BatteryHub açıksa | Aradaki güncellemeler için dakikada bir BatteryHub'ın `status.json` dosyası okunur (~1 ms). Motor yine 5 dakikada bir çalışır, çünkü o dosya yalnızca BatteryHub widget'ında görünen cihazları içerir |
| Cihaz bağlanınca | Bluetooth kulaklık bağlandığında ya da dongle takıldığında ~6 sn sonra hemen okunur (Windows cihaz bildirimi, art arda gelen bildirimler tek okumaya iner) |
| Görev çubuğu | Widget yalnızca değer değişince yeniden çizilir; yerleşim kontrolü saniyede bir birkaç pencere ölçümüdür (20 sn'de 0 ms CPU ölçüldü) |
| Diğer | Windows "verimlilik modu" (EcoQoS) açık, uyku sırasında hiçbir iş yapılmaz, oturum açılışında ilk okuma 60 sn ertelenir |

## Mimari (hibrit)

```
PhevyBattery.exe  (bizim kodumuz: arayüz, geçmiş, tahmin, sağlık, Bluetooth okuyucu)
   ├── Bluetooth okuyucu (src/bluetooth.*)           Windows cihaz özellikleri, ~2 ms, motor gerekmez
   │  yalnızca JSON okur
   ├── %LOCALAPPDATA%\WirelessBattery\status.json   (BatteryHub açıksa)
   └── engine\BatteryHub.exe --json                 (değiştirilmemiş GPL-3 motor, ayrı süreç: dongle'lar vb.)
```

**Kendi Bluetooth okuyucumuz:** Klasik Bluetooth kulaklıklar pillerini Hands-Free profiliyle bildirir; Windows
son değeri kulaklığın Hands-Free düğümünde bir cihaz özelliği olarak saklar (Ayarlar > Bluetooth'ta görünen
yüzde). Okuyucu bunu ve cihazın bağlı olup olmadığını Windows'un yapılandırma API'siyle (cfgmgr32) okur:
radyo trafiği yok, birkaç milisaniye. Bu cihazlar için motorun değeri yerine bizimki kullanılır.
Bluetooth LE (GATT Battery Service) desteği henüz yok.

Cihazlarla konuşan kısım [BatteryHub](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor) motoru.
190'dan fazla marka ve modeli destekliyor. Motor **hiç değiştirilmeden**, ayrı bir program olarak
`engine\` klasöründe, lisansı ve kaynak kodu bağlantısıyla birlikte dağıtılır (`engine\ENGINE_SOURCE.txt`).
Phevy Battery motorla yalnızca belgelenmiş `--json` çıktısı üzerinden konuşur ve içinde BatteryHub kodu
bulunmaz. Bu sayede kendi kodumuzun lisansını kendimiz seçebiliriz.

**Kural:** BatteryHub kaynak kodundan bu depoya kod kopyalanmaz, çevrilmez, uyarlanmaz. Kendi
sürücülerimizi yazarken yalnızca standartlar (Bluetooth Battery Service, HID) ve üreticilerin resmi
dokümanları gibi bağımsız kaynaklar kullanılır.

### Kaynak dosyaları

| Dosya | Görev |
|---|---|
| `src/analytics.*` | Tahmin ve sağlık hesapları (saf C++, test edilebilir) |
| `src/history.*` | Cihaz başına CSV geçmişi (`%LOCALAPPDATA%\PhevyBattery\history`) |
| `src/source.*` | status.json okuma / motoru düşük öncelikte çalıştırma |
| `src/bluetooth.*` | Kendi Bluetooth pil okuyucumuz (Hands-Free kulaklıklar) |
| `src/settings.*` | Ayarların saklanması ve ayarlar penceresi |
| `src/panel.*` | Açılır panel (GDI+) |
| `src/taskbar.*` | Görev çubuğu widget'ı (şeffaf, görev çubuğunun alt penceresi) |
| `src/hovercard.*` | Widget üzerine gelince açılan cihaz kartı |
| `src/draw.*` | Ortak tema ve çizim yardımcıları |
| `src/main.cpp` | Tepsi ikonu, zamanlayıcı, uyku/uyanma, bildirimler, ayarlar |
| `src/simulate.*` | Sentetik cihaz geçmişi (testler ve `--demo`) |

## Derleme

Gerekenler: MinGW-w64 (`scoop install mingw`) ve PowerShell.

```bat
powershell -ExecutionPolicy Bypass -File scripts\fetch-engine.ps1   :: motoru indirir ve SHA-256 ile doğrular
build.bat test                                                        :: birim testleri
build.bat                                                             :: PhevyBattery.exe
powershell -ExecutionPolicy Bypass -File scripts\package.ps1         :: dist\PhevyBattery-<sürüm>.zip (taşınabilir)
powershell -ExecutionPolicy Bypass -File scripts\build-installer.ps1 :: dist\PhevyBattery-Setup-<sürüm>.exe (kurulum)
```

Sürüm numarasının tek kaynağı `VERSION` dosyasıdır (`1.2.3` biçiminde). `build.bat` ondan `build\version.h` üretir; exe'nin sürüm bilgisi, ayarlar penceresi, zip ve kurulum dosyası buradan beslenir. Yeni sürüm için yalnızca `VERSION` değiştirilir.

### Kurulum programı

`installer\PhevyBattery.iss` ([Inno Setup](https://jrsoftware.org/isinfo.php): `scoop install extras/inno-setup`):

- Yönetici izni istemez; `%LOCALAPPDATA%\Programs\Phevy Battery` klasörüne, yalnızca o kullanıcıya kurulur.
- Türkçe / İngilizce; Başlat menüsü kısayolu; isteğe bağlı "Windows açılınca başlat".
- Bilgi sayfası BatteryHub motorunun GPL lisansını ve kaynak kodu bağlantısını belirtir.
- Güncellemede ve kaldırmada çalışan uygulamayı düzgünce kapatır (görev çubuğu eski hâline döner).
- Kaldırıcı başlangıç kaydını siler ve pil geçmişinin de silinip silinmeyeceğini sorar (varsayılan: hayır).
- Sessiz kurulum: `PhevyBattery-Setup-<sürüm>.exe /VERYSILENT /TASKS="autostart"`

Kurulum dosyası imzalı değildir: ilk çalıştırmada Windows SmartScreen "Bilinmeyen yayımcı" uyarısı gösterir
("Ek bilgi" > "Yine de çalıştır"). Uyarının kalkması için bir kod imzalama sertifikası gerekir.

Kaynak dosyalar UTF-8'dir (MSVC ile derlenecekse `/utf-8` gerekir).

## Komut satırı

```
PhevyBattery.exe            tepside çalışır
PhevyBattery.exe --show     açılışta paneli gösterir
PhevyBattery.exe --demo     sentetik verilerle demo (ekran görüntüsü, tasarım)
PhevyBattery.exe --log      tanılama günlüğü: %LOCALAPPDATA%\PhevyBattery\debug.log
```

## Lisans

Phevy Battery'nin kendi kodu [MIT Lisansı](LICENSE) ile lisanslanmıştır.

`engine\` klasöründe dağıtılan BatteryHub bu lisansın kapsamında değildir: kendi lisansı olan
[GPL-3.0](https://github.com/krisgfx9/Wireless-Device-Battery-Monitor/blob/main/LICENSE) geçerlidir
(ayrıntılar: [NOTICE.txt](NOTICE.txt)).

## Yol haritası

- [x] Kendi Bluetooth okuyucumuz: Hands-Free kulaklıklar (motor gerekmez)
- [ ] Bluetooth LE cihazlar için GATT Battery Service (test edecek bir BLE cihaz gerekiyor)
- [ ] Popüler dongle'lı mouse'lar için kendi sürücülerimiz (resmi/bağımsız dokümanlardan).
- [ ] Pil sağlığı raporu: aylık kapasite grafiği.
- [x] Ayarlar penceresi
- [ ] İngilizce arayüz.
- [x] Kurulum programı
