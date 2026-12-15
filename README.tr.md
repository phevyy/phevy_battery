[English](README.md) · **Türkçe**

# Phevy Battery

Kablosuz mouse ve kulaklıkların (2.4 GHz dongle ve Bluetooth) pil seviyesini, **kalan süre tahminini** ve
**pil sağlığını** Windows görev çubuğunda ve sistem tepsisinde gösteren küçük bir uygulama.

![panel](docs/panel.png)

## Özellikler

- **Görev çubuğu widget'ı:** saatin solunda her cihaz için ikon, yüzde ve altında ince bir pil çubuğu
  (%40'ta turuncu, %20'de kırmızı, şarjda mavi ve ⚡). Tıklayınca panel açılır, sağ tıklayınca menü gelir.
  Windows 10'da uygulama düğmeleri widget'ın altına girmesin diye görev listesi daraltılır, çıkışta eski
  hâline döner. BatteryHub'ın widget'ı da açıksa onun soluna yerleşir.
- **Dört widget stili**, Ayarlar > Görünüm'de canlı önizlemeyle seçilir: Klasik (yüzde ve altında çubuk),
  Kompakt (renkli yüzde), Halka (dolan halka) ve Pil (dolan küçük pil). İsteğe bağlı rozet, her ikonun
  köşesinde cihazın nasıl bağlı olduğunu gösterir (Bluetooth ya da USB alıcı).

  ![widget stilleri](docs/styles.png)
- **Hover kartı:** widget'ta bir cihazın üzerine gelince yumuşak geçişle bir kart açılır: büyük yüzde ve
  durum etiketi, gradyanlı pil çubuğu, **Kalan / Pil sağlığı / Tam şarj** kutucukları, bu tempoyla kaç gün
  yeteceği, şarj döngüsü sayısı ve ızgaralı **son 24 saat** grafiği (şarj anları mavi).
- **Güven aralıklı kalan süre tahmini:** "5–6 sa kullanım · bitiş Perşembe 15:00". Tüketim hızı, mevcut
  şarj ile cihazın geçmişinin, her birinin ne kadar güvenilir olduğuna göre ağırlıklandırılmasıyla bulunur;
  aralık (~%80) günlerinin birbirinden ne kadar farklı olduğundan hesaplanır ve öğrendikçe daralır.
- **Kullanım alışkanlığı:** uygulama her cihazı haftanın hangi saatlerinde kullandığını öğrenir ve kalan
  kullanımı bu takvime yayarak yalnızca kaç saat kaldığını değil, **ne zaman biteceğini** söyler. Simüle
  edilmiş geçmişler üzerindeki geriye dönük testlerde (mesai haftaları, günden güne ±%10–30 fark) bitiş anı,
  haftalık ortalamaya göre 5–15 kat daha isabetli çıktı (medyan hata 12–13 sa yerine 0,8–2,6 sa) ve aralık
  gerçek bitişi yaklaşık %80 oranında kapsadı. Düşük pil uyarıları aralığın erken ucunu kullanır.
- **Şarj süresi:** "Dolmasına ≈ 40 dk".
- **Pil sağlığı:** tam bir şarjın bugün kaç saat kullanım verdiği, cihazı ilk tanıdığımız döneme göre
  karşılaştırılır ("Pil sağlığı %89 · tam şarj ≈ 41 sa · 15 döngü"). Hesap için 4 tam boşalma gerekir.
- **Akıllı bildirimler:** "Mouse'un pili azalıyor, tahminen ≈ 50 dk kaldı", "Kulaklık doldu" ve isteğe
  bağlı **pil koruma** (%80'de hatırlatma).
- **Panel:** her cihaz için seviye, tahmin, sağlık ve 48 saatlik grafik.
- **Ayarlar** (tepsi menüsü > Ayarlar… ya da paneldeki ⚙): dil, Windows ile başlatma, bildirimler,
  görev çubuğu widget'ı, yüzde biçimi (`%50` / `50%`), görev çubuğunda hangi cihazların görüneceği,
  düşük pil eşiği, kalan süre uyarısı, pil koruma ve dongle'lı cihazlar için okuma aralığı. Değişiklikler
  anında uygulanır; ayarlar `HKCU\Software\PhevyBattery` altında tutulur.
- **Otomatik güncelleme:** uygulama günde bir kez GitHub Releases'a son sürümü sorar ve güncellemeyi
  önerir; kurulum dosyası indirilir, GitHub'ın yayımladığı SHA-256 özetiyle doğrulanır ve ayarlar korunarak
  sessizce kurulur. Ayarlardan kapatılabilir.
- **Türkçe ve İngilizce arayüz:** varsayılan olarak Windows'un diline uyar; ayarlardan değiştirilebilir.
- Açık/koyu tema ve yüksek DPI desteği.

## Tahminler nasıl çalışıyor

Aşağıdakilerin hepsi uygulamanın zaten tuttuğu geçmiş üzerinde çalışır; yarım yıllık geçmişle bile cihaz
başına yaklaşık 0,1 ms sürer. Model dosyası ya da internet bağlantısı yoktur. Kod `src/analytics.cpp` içindedir; birim testleri ve geriye dönük testlerle
denetlenir.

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

## Performans

Uygulamanın bilgisayarı yavaşlatmaması temel hedef:

| | |
|---|---|
| Dosya boyutu | ~390 KB (motor hariç) |
| Bellek | ~2–4 MB |
| Bluetooth kulaklıklar | Windows'tan okunur: ~2 ms, radyo trafiği yok; dakikada bir ve bağlanınca hemen |
| Dongle'lı cihazlar | Motor 5 dakikada bir (ayarlanabilir) birkaç saniye çalışır; ~0,1 sn CPU, gerisi bekleme |
| Cihaz bağlanınca | Windows cihaz bildirimiyle ~4 sn sonra okunur; art arda gelen bildirimler tek okumaya iner |
| Görev çubuğu | Widget yalnızca değer değişince çizilir ve görev çubuğundaki konum değişikliklerini olaylarla izler (boşta 0 olay) |
| Diğer | Windows verimlilik modu (EcoQoS), uyku sırasında hiçbir iş yapılmaz, oturum açılışında ilk okuma 60 sn ertelenir |

## Mimari (hibrit)

```
PhevyBattery.exe   arayüz, geçmiş, tahmin, sağlık (bizim kodumuz, MIT)
   ├── Bluetooth okuyucu (src/bluetooth.*)          Windows cihaz özellikleri, motor gerekmez
   ├── %LOCALAPPDATA%\WirelessBattery\status.json  BatteryHub açıksa (yalnızca JSON okunur)
   └── engine\BatteryHub.exe --json                değiştirilmemiş GPL-3.0 motor, ayrı süreç (dongle'lar)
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

### Kaynak dosyaları

| Dosya | Görev |
|---|---|
| `src/analytics.*` | Tahmin ve sağlık hesapları (saf C++, test edilebilir) |
| `src/history.*` | Cihaz başına CSV geçmişi (`%LOCALAPPDATA%\PhevyBattery\history`) |
| `src/source.*` | Motoru çalıştırma ve BatteryHub'ın durum dosyasını okuma |
| `src/bluetooth.*` | Kendi Bluetooth pil okuyucumuz (Hands-Free kulaklıklar) |
| `src/settings.*` | Ayarların saklanması ve ayarlar penceresi |
| `src/panel.*` | Açılır panel (GDI+) |
| `src/taskbar.*` | Görev çubuğu widget'ı (görev çubuğuna yerleşim) |
| `src/widget.*` | Cihazların çizimi: dört stil ve rozet (görev çubuğu ve önizleme aynı kodu kullanır) |
| `src/hovercard.*` | Widget üzerine gelince açılan cihaz kartı |
| `src/draw.*` | Ortak tema ve çizim yardımcıları |
| `src/text.*` | Dil (Türkçe/İngilizce), süre ve sayı biçimleri |
| `src/main.cpp` | Tepsi ikonu, okuma zamanlaması, uyku/uyanma, bildirimler |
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

Sürüm numarasının tek kaynağı `VERSION` dosyasıdır (`1.2.3` biçiminde). `build.bat` ondan
`build\version.h` üretir; exe'nin sürüm bilgisi, ayarlar penceresi, zip ve kurulum dosyası buradan beslenir.

Kaynak dosyalar UTF-8'dir (MSVC ile derlenecekse `/utf-8` gerekir).

### Kurulum programı

`installer\PhevyBattery.iss` ([Inno Setup](https://jrsoftware.org/isinfo.php): `scoop install extras/inno-setup`):

- Yönetici izni istemez; `%LOCALAPPDATA%\Programs\Phevy Battery` klasörüne, yalnızca o kullanıcıya kurulur.
- Türkçe / İngilizce; Başlat menüsü kısayolu; isteğe bağlı "Windows açılınca başlat".
- Güncellemede ve kaldırmada çalışan uygulamayı düzgünce kapatır (görev çubuğu eski hâline döner).
- Kaldırıcı başlangıç kaydını siler ve pil geçmişinin de silinip silinmeyeceğini sorar (varsayılan: hayır).
- Sessiz kurulum: `PhevyBattery-Setup-<sürüm>.exe /VERYSILENT /TASKS="autostart"`

Kurulum dosyası imzalı değildir: ilk çalıştırmada Windows SmartScreen uyarı gösterir
("Ek bilgi" > "Yine de çalıştır").

### Güncellemeler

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
- [ ] Bluetooth LE cihazlar için GATT Battery Service
- [ ] Popüler dongle'lı mouse'lar için kendi sürücülerimiz (resmi/bağımsız dokümanlardan)
- [ ] Pil sağlığı raporu: aylık kapasite grafiği
