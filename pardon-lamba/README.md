# Pardon Lambası – v3 (Bluetooth ayar + Bluetooth güncelleme)

> Durum: kod **derleniyor** (PlatformIO, arduino-esp32 3.3.13, NimBLE-Arduino 2.6.0) ama
> **gerçek lambada henüz denenmedi**. İlk denemede aşağıdaki "Test listesi"ni sırayla uygula.

## Klasörler

| Yol | Ne |
|---|---|
| `firmware/pardon_lamba_v2/` | Çalışan v2 (dokunulmadı, yedek) |
| `firmware/pardon_lamba_v3/` | Yeni sürüm. PlatformIO projesi: `platformio.ini` + `src/main.cpp` |
| `firmware/bin/pardon_v3_ilk_yukleme_0x0.bin` | **İlk yükleme** (FT232 ile, adres 0x0). Ayarları sıfırlar. |
| `firmware/bin/pardon_v3_bluetooth_guncelleme.bin` | Sonraki güncellemeler (telefondan, Bluetooth ile) |
| `telefon/pardon_ayar.html` | Telefon ayar sayfası (tek dosya) |

Donanımda **değişiklik yok**. Kablolama v2 ile aynı.

---

## 1. Derleme: `.ino` yerine PlatformIO

Arkadaşının kastettiği büyük ihtimalle **PlatformIO**: VS Code içine kurulan bir eklenti.
`.ino` yerine `platformio.ini` (ayarlar) + `src/main.cpp` (kod) kullanır. Kütüphaneleri ve kart
ayarlarını kendisi indirir; Arduino IDE'deki "Tools" menüsü ayarlarının hepsi `platformio.ini` içinde.

1. VS Code kur → Eklentiler → **PlatformIO IDE** kur.
2. *File → Open Folder* → `firmware/pardon_lamba_v3` klasörünü aç (ilk açılışta 5–10 dk indirme yapar).
3. `platformio.ini` içindeki `; upload_port = COM5` satırının başındaki `;` işaretini sil ve
   FT232'nin port adını yaz.
4. Alttaki mavi çubukta ✓ (**Build**) = derle, → (**Upload**) = yükle, 🔌 (**Monitor**) = seri ekran.

`platformio.ini` içindekiler (Arduino IDE karşılıkları):

| Ayar | Değer | Arduino IDE'de |
|---|---|---|
| Platform | pioarduino 55.03.313 → arduino-esp32 **3.3.x** | Boards Manager: esp32 3.x |
| Kart | `esp32-c3-devkitm-1` | ESP32C3 Dev Module |
| Bölüm tablosu | `default.csv` (2 × 1,25 MB uygulama) | Partition Scheme: **Default 4MB with spiffs** – OTA için şart |
| USB CDC On Boot | 0 | **Disabled** → seri ekran FT232'den görünür |
| Kütüphaneler | Adafruit NeoPixel ^1.15.2, NimBLE-Arduino **^2.6.0** | Library Manager. NimBLE 3.x'in yazımı farklı; 2.x kullan |

Arduino IDE ile derlemek istersen: `pardon_lamba_v3` adlı bir klasör aç, `src/main.cpp`
dosyasını içine `pardon_lamba_v3.ino` adıyla kopyala. Tabloda gösterilen ayarları seç.

## 2. İlk yükleme (bir kez, FT232 ile)

v2'de Bluetooth olmadığı için v3'ü **bir kez** FT232 ile yüklemen gerekiyor. Sonraki güncellemeler telefondan yapılır.

**Yol A – Hiçbir şey kurmadan (önerilen):** bilgisayarda Chrome veya Edge ile
`https://espressif.github.io/esptool-js/` sayfasını aç.
1. FT232'yi `PROJE_BAGLAMI.md` §5'teki gibi bağla. Kartı yükleme moduna al: BOOT basılıyken RST'ye bas-bırak, sonra BOOT'u bırak.
2. Baudrate **115200** seç → **Connect** → listeden FT232'nin portunu seç.
3. Flash Address **0x0**, dosya: `pardon_v3_ilk_yukleme_0x0.bin` → **Program**.
4. Bitince RST'ye bas. Bu dosya ayarları sıfırlar; ilk yüklemede zaten istediğimiz bu.

**Yol B – PlatformIO:** projeyi aç, kartı yükleme moduna al, → (Upload).

> USB-C'den "failed to connect" hatası alıyordun. Bu kartta sık görülen sebepler: kablonun sadece
> şarj etmesi; kartın yükleme moduna alınmaması (USB'yi takarken BOOT'u basılı tut); Arduino IDE'de
> **USB CDC On Boot** ayarının yanlış olması. Artık buna gerek yok: v3'ten sonra kod Bluetooth'tan gider.

## 3. Telefon (iPhone 14 Pro Max)

iPhone'daki Safari ve Chrome Bluetooth'a erişemez (Apple izin vermiyor). Bunun yerine:

1. App Store'dan ücretsiz **Bluefy – Web BLE Browser** uygulamasını kur.
2. Sayfanın internette **https** bir adresi olmalı. Bunun iki yolu var:
   - Ayrı, **herkese açık** küçük bir GitHub reposu aç (içinde sadece `pardon_ayar.html` olsun,
     adını `index.html` yap). Ardından *Settings → Pages* bölümünden yayına al. Adres:
     `https://<kullanıcı>.github.io/<repo>/` olur. Sayfada şifre veya kişisel bilgi yok;
     lambaya erişim PIN ile korunuyor.
   - Ya da `pardon_ayar.html` dosyasını Netlify Drop gibi bir sürükle-bırak hizmetine yükle.
3. Bluefy'da bu adresi aç ve sık kullanılanlara ekle.
4. Lambayı görünür yap (aşağıdaki 4. bölüme bak) → **Lambaya bağlan** → listeden "Pardon Masa 1" → PIN **1234**.
   - İlk iş PIN'i değiştir. PIN telefonda hatırlanır.

Android'de aynı sayfa Chrome'da doğrudan çalışır.

**Sayfada neler var:** sarı ton (renk seçici) + parlaklık, kırmızı parlaklık, LED sayısı, ses,
onay süresi (`ONAY_MS`), hızlanma süresi (`GECIKME_MS`), masa adı, PIN. Kaydırdığın anda lambaya
yansır; 1,5 sn sonra kalıcı olarak kaydedilir. Ayrıca şu düğmeler var:
- **Lambayı bul:** lamba 3 sn mavi yanıp söner.
- **Kapat (uyku)**
- **Yeniden başlat**
- **Varsayılana dön:** v2 değerlerine döner. Masa adı ve PIN değişmez.

Ekranda pil gerilimi ve lambanın modu da görünür.

## 4. Bluetooth ne zaman açık?

Lamba Bluetooth'ta sürekli **görünmez**. Sadece şu üç durumda görünür:

| Durum | Süre |
|---|---|
| Lamba açıldıktan / yeniden başladıktan sonra | ilk 3 dk |
| İstasyonda (şarj olurken) | istasyonda kaldığı sürece |
| Hızlıca **3 kez ters çevir–düzelt** (her seferinde ~0,5 sn ters tut, toplam 8 sn içinde) | 3 dk. Lamba mavi yanıp söner ve 3 kısa bip çalar |

- Her ters tutma 1,5 sn'den (onay süresi) kısa olduğu için bu hareket **çağrı başlatmaz**.
- Bağlantı kurulunca görünürlük kapanır. 10 dk işlem yapılmazsa bağlantı kendiliğinden kesilir.
- Bağlantı koparsa yeniden bağlanabilmen için lamba 1 dk daha görünür kalır.

## 5. Uygulamadan kapatma (uyku)

- **Kapat** düğmesi: lamba yavaşça söner ve uykuya geçer. Bluetooth kapanır.
- **Açmak için:** lambayı ters çevir, ~3 sn bekle, düzelt. Lamba 2 sn içinde yanar. Ya da istasyona koy.
- İstasyondayken kapatırsan lamba şarj moduna geri döner. İstasyondan alınca yanar.
- Tam kapanmıyor: LED'ler sönükken de az akım çeker. Hesap aşağıda.

## 6. Bluetooth ile güncelleme (OTA)

1. Yeni `.bin` dosyasını (`pardon_v3_bluetooth_guncelleme.bin` veya PlatformIO'nun ürettiği
   `.pio/build/pardon/firmware.bin`) iPhone'a al: AirDrop, iCloud Drive veya GitHub'dan indirerek.
2. Bluefy'da bağlan, PIN'i gir → **Yazılım güncelleme** → dosyayı seç → **Güncellemeyi yükle**.
3. Lamba mavi bir çubukla ilerlemeyi gösterir. 700 KB'lık dosya **2–4 dakika** sürer.
   Telefonu lambanın yanında tut, ekranı kilitleme.
4. Bitince lamba kendini yeniden başlatır.

Güvenlik:
- Yükleme yarıda kalırsa ya da dosya bozuksa lamba **eski yazılımla** açılmaya devam eder (ESP32 iki uygulama alanı kullanır).
- Yeni yazılımda Bluetooth hiç çalışmazsa bir sonraki güncelleme yine FT232 ile yapılmalı. Bu yüzden önce masadaki tek bir lambada dene.
- **İlk yükleme** dosyasını (`_0x0`) telefondan yükleme. Sayfa bu dosyayı reddeder.

## 7. Pil hesabı

Bu hesap tahmindir. Gerçek değeri multimetreyi pil hattına seri bağlayıp ölçerek doğrula.

Kabuller:
- Kullanılabilir kapasite ≈ 3200 mAh × 0,9 ≈ **2900 mAh**.
- WS2812: kanal başına tam parlaklıkta ~13 mA (3,7 V'ta), karanlıkta LED başına 0,5–1 mA.
- ESP32-C3 çalışırken ~20–25 mA, MPU6050 ~4 mA, GY-521 güç LED'i ~1–2 mA.

| Durum | Akım (16 LED) | Akım (32 LED) | Süre (16 / 32 LED) |
|---|---|---|---|
| Normal sarı ışık (60/23/4) | ~105–120 mA | ~185–205 mA | ~24–28 sa / ~14–16 sa |
| + Bluetooth görünür (500 ms aralık) | +0,3–3 mA | aynı | %1–3 kısalma (sürekli açık olsa bile) |
| + Bluetooth bağlı | +2–5 mA | aynı | bağlıyken |
| Uygulamadan **kapatıldı** (uyku) | ~11–20 mA | ~19–36 mA | ~6–11 gün / ~3,5–6 gün |
| Pil kritik uykusu (v2 ile aynı, MPU artık uyutuluyor) | yukarıdakine yakın | | |

Pencerelerin pile etkisi:
- Açılış penceresi: 3 dk × ~3 mA ≈ 0,15 mAh → **önemsiz**.
- 3x çevirme penceresi: her seferinde ≈ 0,15 mAh → önemsiz.
- İstasyon: pil o sırada şarj olduğu için **sıfır**.
- Karşılaştırma için: Bluetooth 24 saat görünür kalsaydı ≈ 7–70 mAh/gün harcardı. Bu, pilin %0,3–2,5'i; dolu bir pilde yaklaşık 3–40 dakikalık ışık demek.

**Sonuç:** pil ömrünü belirleyen şey LED'ler ve uykudaki LED kaçak akımı, Bluetooth değil. Senin
fikrin (Wi-Fi değil BLE, reklam sadece pencerelerde) doğru. Wi-Fi bağlıyken tek başına 80–100 mA
çekerdi. Pencerelerin asıl faydası güvenlik: lambaya yabancılar bağlanamaz, restorandaki
20 lamba telefon listesini doldurmaz.

Daha iyi pil için, kolaydan zora:
1. **GY-521'in güç LED'ini sök** (veya yanındaki direnci kes): her modda 1–2 mA kazanç.
2. **İşlemciyi 80 MHz'e düşür:** `setup()` içine `setCpuFrequencyMhz(80);` ekle. ~5 mA kazanç, yani %4–5 daha uzun ışık. Varsayılan olarak açmadım, çünkü önce denemek gerekiyor.
3. **Uykuda haftalar–aylar için:** LED beslemesini kesen P-MOSFET (AO3401). Uyku akımı ~11–36 mA'dan ~0,5–2 mA'ya iner. İstersen sonra adım adım kablo tablosuyla eklerim.

## 8. LED kolonundaki gölge sorunu

Sebep: LED'ler doğrudan beyaz borunun iç yüzeyine yapışınca boru ışığı **dağıtamıyor**. Her LED bir
parlak nokta yapıyor, çubuklar arasında koyu şeritler kalıyor. Pil yuvası ve kablolar da ışığın önüne
girip gölge yapıyor. Bir dağıtıcı (difüzör), ancak LED'ler ondan **uzakta** durursa düzgün parlar.
Kabaca kural: LED ile duvar arasındaki boşluk ≥ LED'ler arası mesafe (çubuklarda ~7–10 mm).

Kolaydan zora:
1. **İç dağıtıcı katman (hemen denenebilir):** borunun içine aydınger kağıdı, buzlu asetat ya da
   0,3–0,5 mm beyaz PP levha sar. Noktalar belirgin şekilde yumuşar.
2. **Orta çekirdek (önerilen):** 3D baskı kare kesitli bir çekirdek. 18650 pil yuvası içinde,
   4 LED çubuğu dış yüzlerinde **dışarı bakacak**, kablolar çekirdeğin içinden geçer. Böylece:
   - LED'ler duvardan ~8 mm uzakta olur.
   - Pil ve kablolar LED'lerin **arkasında** kalır, gölge yapmaz.
   - Çubuklar 90°'de dört yöne bakar, koyu şerit kalmaz.
3. **Dolaylı ışık (en düzgün, biraz daha sönük):** LED'ler içeri, beyaz bir çekirdeğe baksın.
   Işık çekirdekten yansıyıp duvara gelir; hiç nokta görünmez. Kaybı telefondan parlaklığı artırarak
   kapatırsın.

Çekirdeği (2. seçenek) STL olarak hazırlamam için şu ölçüler gerekiyor: beyaz borunun **iç çapı**,
LED çubuğunun en × boy × kalınlığı ve pil yuvasının ölçüleri.

## 9. Test listesi (ilk yüklemeden sonra)

FT232 seri ekranı (115200) açıkken:
- [ ] `Pardon Lambasi v3.0.0 - Masa 1`, `BLE reklam acik`, `Lamba hazir.` yazıyor.
- [ ] v2 davranışları aynı: dik sarı, ters 1,5 sn → kırmızı nefes + ding-dong, düzelt → sarı + iki nota, istasyon → 2 yeşil + ışık kapalı, pil uyarısı.
- [ ] Bluefy'da "Pardon Masa 1" görünüyor, PIN 1234 kabul ediliyor, pil değeri geliyor.
- [ ] Sarı parlaklık kaydırıcısı lambayı anında değiştiriyor, animasyon takılmıyor.
- [ ] Kırmızı parlaklığı değiştir → lambayı ters çevir → yeni parlaklıkta nefes.
- [ ] LED sayısını 16 ↔ 32 yap → doğru sayıda LED yanıyor.
- [ ] Ses kapalı → ters çevirince ses yok.
- [ ] Lambayı kapatıp açınca (pili çıkar-tak) ayarlar duruyor.
- [ ] 3 dk sonra `BLE reklam kapali`; 3 hızlı çevirme → mavi yanıp sönme + `gorunur`.
- [ ] Kapat → lamba söner; ters çevir, 3 sn bekle, düzelt → yanıyor.
- [ ] Güncelleme: aynı `bluetooth_guncelleme.bin` dosyasını telefondan yükle → lamba yeniden başlıyor ve ayarlar duruyor.

## Teknik notlar (geliştirici için)

- Bluetooth servisi `7a6b0001-5c1e-4b8e-9f3a-2d1c0e7f9a10`. Karakteristikler:
  - `…0002` ayar: oku/yaz, `sr=;sg=;sb=;sp=;kp=;ses=;onay=;gec=(sn);led=;ad=;pin=`
  - `…0003` durum: bildirim
  - `…0004` komut: `PIN:x`, `BUL`, `KAPAT`, `YENIDEN`, `VARSAYILAN`, `OTA:<boyut>`, `OTA_BITIR`, `OTA_IPTAL`
  - `…0005` OTA verisi
- Bluetooth'tan gelen yazmalar kuyruğa alınır ve `loop()` içinde uygulanır. Böylece animasyonla çakışmaz.
  NVS kaydı 1,5 sn ertelenir.
- PIN basit bir uygulama katmanı koruması. 5 yanlış denemede bağlantı kesilir.
- Kapalı mod derin uykudur. Kart 2 sn'de bir uyanır, MPU6050 düşük güç modunda (1,25 Hz) kalır.
- GPIO 2/8/9/20/21 kullanılmadı.
