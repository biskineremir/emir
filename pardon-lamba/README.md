# Pardon Lambası – v4.1 (ESP-IDF) · Bluetooth ayar · uyku · Bluetooth/Wi-Fi güncelleme

> Durum: v4 **derleniyor** (PlatformIO + ESP-IDF 5.5, Arduino yok) ama **gerçek lambada henüz
> denenmedi**. İlk denemeyi tek lambada, aşağıdaki "Test listesi"yle yap.

## Klasörler

| Yol | Ne |
|---|---|
| `firmware/pardon_lamba_v2/` | Çalışan v2 (Arduino, dokunulmadı, yedek) |
| `firmware/pardon_lamba_v3/` | v3: aynı özellikler, Arduino çekirdeğiyle. Yedek olarak duruyor |
| `firmware/pardon_lamba_v4_idf/` | **v4 – önerilen.** Saf ESP-IDF, PlatformIO projesi |
| `firmware/bin/pardon_v4_ilk_yukleme_0x0.bin` | v4 **ilk yükleme** (FT232 ile, adres 0x0). Ayarları sıfırlar |
| `firmware/bin/pardon_v4_guncelleme.bin` | v4 güncelleme dosyası (Bluetooth veya Wi-Fi ile) |
| `telefon/pardon_ayar.html` | Telefon ayar sayfası (v3 ve v4 ile çalışır) |

Donanımda **değişiklik yok**. Kablolama v2 ile aynı.

## v4'te ESP-IDF ne kazandırdı

| Konu | Nasıl yapıldı |
|---|---|
| Bluetooth | ESP-IDF içindeki **NimBLE** (sadece çevre birimi rolü, tek bağlantı) |
| Wi-Fi | Sadece **istenince** açılan erişim noktası + küçük web sunucusu (`esp_http_server`). Güncelleme ~20 sn sürer, Bluetooth'ta 2–4 dk. 5 dk kullanılmazsa kendiliğinden kapanır |
| Güncelleme güvenliği | Bootloader **rollback**: yeni yazılım açılıp 5 sn içinde Bluetooth'u başlatamazsa lamba eski yazılıma geri döner. Kötü bir güncelleme lambayı kilitlemez; kablo gerekmez |
| Derin uyku | `esp_sleep` + RTC bellek. Bootloader uykudan uyanırken yazılım kontrolünü atlar, kapalı moddaki her uyanış kısalır ve pil daha az harcanır |
| LED | RMT sürücüsü (2 bellek bloğu: Bluetooth/Wi-Fi sırasında titremeye karşı) |
| Buzzer | LEDC (PWM) |
| Sensör | Yeni I2C master sürücüsü |
| Pil/istasyon | ADC oneshot + fabrika kalibrasyonu (eğri uydurma) |
| Ayarlar | NVS |
| Bölümler | `partitions.csv`: 2 × 1,875 MB uygulama alanı (OTA için) |
| Seri ekran | UART0 = GPIO20/21 → FT232 |

Kaynak dosyalar (`src/`):
- `main.c`: lamba davranışı, uyku, komutlar
- `donanim.c`: LED, buzzer, ADC, MPU6050
- `ble.c`: Bluetooth
- `ota_wifi.c`: güncelleme ve Wi-Fi
- `ayarlar.c`: NVS

ESP-IDF ayarları `sdkconfig.defaults` içinde; menuconfig gerekmez.

---

## 1. Derleme (PlatformIO + ESP-IDF)

1. VS Code kur → Eklentiler → **PlatformIO IDE** kur.
2. *File → Open Folder* → `firmware/pardon_lamba_v4_idf`. İlk açılışta ESP-IDF iner; 10–20 dk sürebilir.
3. `platformio.ini` içindeki `; upload_port = COM5` satırının başındaki `;` işaretini sil ve FT232'nin port adını yaz.
4. Alttaki mavi çubukta ✓ (**Build**) = derle, → (**Upload**) = yükle, 🔌 (**Monitor**) = seri ekran.
   - Menuconfig istersen: PlatformIO sekmesi → *Platform → Run Menuconfig*.
   - Kalıcı ayarlar için `sdkconfig.defaults` dosyasını düzenle, `sdkconfig.pardon` dosyasını sil ve yeniden derle.

Kullanılan sürümler: pioarduino platform **55.03.313** (ESP-IDF 5.5). Ek kütüphane yok; her şey ESP-IDF'in içinden.

## 2. İlk yükleme (bir kez, FT232 ile)

v4'ün bölüm tablosu v2/v3'ten farklı olduğu için ilk yükleme **mutlaka kabloyla** ve **0x0 adresine** yapılmalı.
Bu yükleme kayıtlı ayarları sıfırlar.

**Yol A – Hiçbir şey kurmadan (önerilen):** bilgisayarda Chrome veya Edge ile
`https://espressif.github.io/esptool-js/` sayfasını aç.
1. FT232'yi `PROJE_BAGLAMI.md` §5'teki gibi bağla. Kartı yükleme moduna al: BOOT basılıyken RST'ye bas-bırak, sonra BOOT'u bırak.
2. Baudrate **115200** → **Connect** → FT232 portunu seç.
3. Flash Address **0x0**, dosya: `pardon_v4_ilk_yukleme_0x0.bin` → **Program**.
4. Bitince RST'ye bas.

**Yol B – PlatformIO:** kartı yükleme moduna al, → (Upload).

> USB-C'den "failed to connect" hatası alıyordun. Bu kartta sık görülen sebepler: kablonun sadece
> şarj etmesi; kartın yükleme moduna alınmaması (USB'yi takarken BOOT'u basılı tut).
> Artık buna gerek yok: v4'ten sonra güncellemeler kablosuz yapılıyor.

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

- **Uyku moduna al** düğmesi (v4.1+): lamba yavaşça söner. Işık, ses ve hareket sensörü kapanır; lamba çevrilse
  ya da istasyona konsa da tepki vermez. **Bluetooth açık kalır** (her zaman görünür).
- **Uyandırmak için:** sayfadan bağlan → PIN → **Uykudan uyandır**. Lamba kısa yeşil yanar ve normal çalışır.
  Pili söküp takmak da uyandırır (uyku durumu kalıcı kaydedilmez).
- Uyku derin uyku değildir (derin uykuda Bluetooth çalışmaz); bu yüzden pil yine yavaşça biter, aşağıdaki tabloya bak.
- Tam kapanmıyor: LED'ler sönükken de az akım çeker. Hesap aşağıda.

## 6. Güncelleme (kablosuz)

**Wi-Fi ile (hızlı, ~20 sn, sadece v4) – önerilen:**
1. Bluefy'da lambaya bağlan, PIN'i gir → **Wi-Fi ile hızlı güncelle**.
2. Sayfada ağ adı ve şifre görünür (`Pardon-Masa 1` / `pardon` + PIN).
3. iPhone *Ayarlar → Wi-Fi* bölümünden bu ağa bağlan. "İnternet bağlantısı yok" uyarısı normaldir.
4. **Safari**'de `http://192.168.4.1` adresini aç → `pardon_v4_guncelleme.bin` dosyasını seç → **Yükle**.
5. Lamba yeniden başlar ve Wi-Fi kapanır. Wi-Fi açıkken ~80–100 mA çeker; 5 dk işlem olmazsa kendiliğinden kapanır.

**Bluetooth ile (yavaş, 2–4 dk):** Bluefy'da "Yazılım güncelleme" bölümünden dosyayı seç → **Güncellemeyi yükle**.
Lamba mavi bir çubukla ilerlemeyi gösterir.

Dosyayı iPhone'a almak için AirDrop, iCloud Drive ya da GitHub'dan indirme kullanabilirsin.

Güvenlik:
- Yükleme yarıda kalırsa ya da dosya bozuksa lamba eski yazılımla açılır.
- v4'te ek olarak rollback var: yeni yazılım açılıp Bluetooth'u başlatamazsa bir sonraki
  açılışta eski yazılım geri gelir. Bunu tetiklemek için pili çıkarıp takman yeterli.
- **İlk yükleme** dosyasını (`_0x0`) kablosuz yükleme. Sayfa bu dosyayı reddeder.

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
| Wi-Fi açık (sadece güncelleme sırasında, v4) | +80–100 mA | aynı | 5 dk açık kalsa ≈ 8 mAh (pilin %0,3'ü) |
| Uygulamadan **uykuya alındı** (v4.1: Bluetooth açık) | ~30–45 mA (tahmini, ölçülmedi) | ~40–55 mA | ~3–4 gün / ~2,5–3 gün |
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
2. **İşlemciyi 80 MHz'e düşür:** v4'te `sdkconfig.defaults` içindeki `CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_80=y` satırının başındaki `#` işaretini kaldır (v3'te `setup()` içine `setCpuFrequencyMhz(80);`). ~5 mA kazanç, yani %4–5 daha uzun ışık. Varsayılan olarak açmadım, çünkü önce denemek gerekiyor.
3. **Uykuda haftalar–aylar için:** LED beslemesini kesen P-MOSFET (AO3401). Uyku akımı ~11–36 mA'dan ~0,5–2 mA'ya iner. İstersen sonra adım adım kablo tablosuyla eklerim.


> **Pil bölücüsü sökülürse (v4.0.1+):** Lamba açılışta ve her 30 sn'de GPIO3'ün iç pull-down'ını kısa süre açıp
> bölücünün takılı olup olmadığına bakar. Takılı değilse pil uyarısı ve "pil kritik" uykusu kapanır, uygulamada pil
> "ölçülmüyor" görünür. Bölücüyü geri takınca koruma kendiliğinden geri gelir. Güncelleme (OTA) sürerken lamba
> hiçbir koşulda pil yüzünden uyumaz.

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
- [ ] `Pardon Lambasi v4.0.0-idf - Masa 1`, `Bluetooth hazir`, `BLE reklam acik`, `Lamba hazir.` yazıyor.
- [ ] v2 davranışları aynı: dik sarı, ters 1,5 sn → kırmızı nefes + ding-dong, düzelt → sarı + iki nota, istasyon → 2 yeşil + ışık kapalı, pil uyarısı.
- [ ] Bluefy'da "Pardon Masa 1" görünüyor, PIN 1234 kabul ediliyor, pil değeri geliyor.
- [ ] Sarı parlaklık kaydırıcısı lambayı anında değiştiriyor, animasyon takılmıyor.
- [ ] Kırmızı parlaklığı değiştir → lambayı ters çevir → yeni parlaklıkta nefes.
- [ ] LED sayısını 16 ↔ 32 yap → doğru sayıda LED yanıyor.
- [ ] Ses kapalı → ters çevirince ses yok.
- [ ] Lambayı kapatıp açınca (pili çıkar-tak) ayarlar duruyor.
- [ ] 3 dk sonra `BLE reklam kapali`; 3 hızlı çevirme → mavi yanıp sönme + `gorunur`.
- [ ] Uyku moduna al → lamba söner, çevirince tepki yok; Uykudan uyandır → kısa yeşil, normal çalışıyor.
- [ ] Bluetooth ile "ilk_yukleme" dosyasını seç → sayfa daha göndermeden reddediyor.
- [ ] Lamba dik + sarı → Sensörü kalibre et → yeşil + bip; ters çevir → kırmızı; düzelt → sarı.
- [ ] Pil ölçümünü düzelt: multimetre değerini yaz → uygulamadaki pil bu değere geliyor.
- [ ] Wi-Fi güncellemesi: aynı `pardon_v4_guncelleme.bin` dosyasını Safari'den yükle → lamba yeniden başlıyor, ayarlar duruyor.
- [ ] Bluetooth güncellemesi: aynı dosyayla tekrarla.

## Teknik notlar (geliştirici için)

- Bluetooth servisi `7a6b0001-5c1e-4b8e-9f3a-2d1c0e7f9a10`. Karakteristikler:
  - `…0002` ayar: oku/yaz, `sr=;sg=;sb=;sp=;kp=;ses=;onay=;gec=(sn);led=;ad=;pin=`
  - `…0003` durum: bildirim
  - `…0004` komut: `PIN:x`, `BUL`, `KAPAT`, `YENIDEN`, `VARSAYILAN`, `OTA:<boyut>`, `OTA_BITIR`, `OTA_IPTAL`, `WIFI`, `WIFI_KAPAT` (son ikisi v4), `AC`, `PILKAL:<volt>` (v4.1), `KALIBRE` (v4.2), `DIZILIM_TEST` (v4.3)
  - `…0005` OTA verisi
- Bluetooth'tan gelen yazmalar kuyruğa alınır ve `loop()` içinde uygulanır. Böylece animasyonla çakışmaz.
  NVS kaydı 1,5 sn ertelenir.
- PIN basit bir uygulama katmanı koruması. 5 yanlış denemede bağlantı kesilir.
- Uyku modu (v4.1) derin uyku değildir: ana döngü 20 ms'de bir döner, LED/ses/MPU kapalı, BLE reklamı 500 ms aralıkla açık.
  Derin uyku yalnızca "pil kritik" durumunda kullanılır (istasyona konunca uyanır).

### v4.1 güvenilirlik eklemeleri (ESP32-C3 IDF rehberinden uyarlandı)
- **Bekçi (Task WDT):** ana döngü 5 sn takılırsa kart kendini yeniden başlatır (`CONFIG_ESP_TASK_WDT_PANIC=y`).
- **Açılış nedeni** durumda görünür (`rst=`): güç verildi / yazılımla / COKME / TAKILMA (bekci) / VOLTAJ DUSTU / uykudan.
- **Güncelleme dosyası ilk pakette kontrol edilir:** 0xE9, çip kimliği (C3 = 5), uygulama açıklaması (0xABCD5432) ve
  proje adı (`pardon_lamba`). Yanlış dosya ("ilk_yukleme" ya da başka ürünün yazılımı) hemen reddedilir; telefon sayfası da göndermeden önce bakar.
- **Pil < 3,50 V iken** (istasyonda değilse) güncelleme başlamaz ("PIL DUSUK"). Pil ölçülemiyorsa (bölücü yok) engel yok.
- **Sağlık kontrolü:** güncellemeden sonra 30 sn içinde Bluetooth hazır olmazsa eski yazılıma dönülür.
- **Wi-Fi güncelleme iPhone uyumu (v4.3.1):** Lamba Wi-Fi açıkken küçük bir DNS sunucusu çalıştırır (her ad → 192.168.4.1) ve telefonların internet kontrollerine (Apple `hotspot-detect`, Android `generate_204`, Windows `connecttest`) "internet var" cevabı verir; böylece iPhone "İnternet yok" deyip ağdan çıkmaz. Web sunucusu her adreste güncelleme sayfasını açar (`/*`), `lru_purge` açık, `LWIP_MAX_SOCKETS=16`. Telefon sayfasında adım adım "Wi-Fi ile güncelleme nasıl yapılır" bölümü ve şifre/adres kopyalama düğmeleri var.
- **Işık efektleri (v4.3):** `ef` 0 düz, 1 mum, 2 degrade, 3 nefes, 4 dönen dalga, 5 yukarı akış, 6 pırıltı; `eh` hız 1–10; `dz` LED dizilimi (0 alttan üste, 1 zikzak, 2 üstten alta, çubuk başına 8 LED). Efekt yalnız NORMAL modda, çağrı/şarja geçerken yumuşakça söner. `DIZILIM_TEST` komutu 4 sn her çubuğun altını yeşil, üstünü kırmızı yakar.
- **Sensör kalibrasyonu (v4.2):** `KALIBRE` komutu. Lamba dik ve hareketsizken 25 örneğin ortalaması alınır, yerçekimi yönü birim vektör olarak NVS'e (`kx`,`ky`,`kz`) yazılır. Yön bu vektörle iç çarpımdan hesaplanır (+0,6 üstü dik, -0,6 altı ters); sensör hangi eksende takılı olursa olsun çalışır. Varsayılan (0,0,1) = eski Z-yukarı davranışı.
- **Pil ölçümü aç/kapat (v4.1.1):** Davranış bölümündeki "Pil voltajını ölç" anahtarı (`po=0/1`, NVS `po`). Kapalıyken uyarı, kritik uyku ve OTA pil kontrolü yok.
- **Pil kalibrasyonu:** `PILKAL:<volt>` ile multimetre değerine göre çarpan (0,85–1,15) NVS'e (`pk`) yazılır.
- Bilerek eklenmeyenler: imzalı OTA (sonra), coredump bölümü (bölüm tablosu değişir, kablo gerekir), light sleep/DFS (WS2812 zamanlaması).
- GPIO 2/8/9/20/21 kullanılmadı.
