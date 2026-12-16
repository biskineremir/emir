/*
  Pardon Lambası - v3
  -------------------
  v2'nin bütün davranışı aynen korunur; üstüne eklenenler:
    - Bluetooth (BLE, NimBLE) ile telefondan ayar: sarı ton + parlaklık, kırmızı parlaklık,
      ses aç/kapa, onay süresi, hızlanma süresi, masa adı, LED sayısı, PIN
    - Ayarlar kalıcı (NVS / Preferences). İlk açılışta v2'nin değerleri kullanılır.
    - Uygulamadan "KAPAT" -> uyku (çok az akım). Açmak için: ters çevir, ~3 sn bekle, düzelt
      ya da istasyona koy.
    - Bluetooth ile yazılım güncelleme (OTA): bir kez FT232 ile yükledikten sonra kablo gerekmez.
    - "BUL" komutu: hangi lambaya bağlı olduğunu görmek için mavi yanıp söner.

  Bluetooth reklamı (telefonun lambayı görmesi) sadece şu durumlarda açıktır:
    1) Açılıştan sonraki ilk 3 dakika
    2) İstasyondayken (şarj olurken)
    3) Hızlıca 3 kez ters çevir-düzelt (her seferinde ~0,5 sn ters tut) -> 3 dakika
  Bağlantı kurulunca reklam kapanır; bağlantı 10 dk işlem olmazsa kesilir.

  Derleme: PlatformIO (platformio.ini bu klasörde). Arduino IDE'de kullanmak istersen
  bu dosyayı pardon_lamba_v3/pardon_lamba_v3.ino olarak kopyalaman yeterli.

  Bağlantı (v2 ile aynı, donanım değişikliği yok):
  GPIO1  <- İstasyon algılama (TP4056 IN+ -> 100k -> GPIO1 -> 100k -> GND)
  GPIO3  <- Pil gerilimi     (BAT+     -> 100k -> GPIO3 -> 100k -> GND)
  GPIO4  -> Buzzer I/O
  GPIO6  <> MPU6050 SDA
  GPIO7  -> MPU6050 SCL
  GPIO10 -> 330 ohm -> 1. LED çubuğunun DIN'i
  GPIO20/21 = FT232 (yükleme + seri ekran). 2, 8, 9 kullanılmaz.
*/

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Update.h>
#include <Adafruit_NeoPixel.h>
#include <NimBLEDevice.h>
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#define FW_SURUM "3.0.0"

// ---------------- PİNLER ----------------
const int PIN_SDA      = 6;
const int PIN_SCL      = 7;
const int PIN_LED      = 10;
const int PIN_PIL      = 3;
const int PIN_ISTASYON = 1;   // derin uykudan uyandırabilen pin (GPIO0-5)
const int PIN_BUZZER   = 4;

// ---------------- SABİT AYARLAR (telefondan değişmez) ----------------
const bool  SIMETRIK_MOD = false;  // true: her çevirme durumu değiştirir
const bool  Z_TERS       = false;  // dikken Z eksi çıkıyorsa true yap
const bool  DEBUG        = true;   // loglar FT232 üzerinden seri ekrana gider

const unsigned long ISTASYON_ONAY_MS = 500;     // 5 V bu kadar sürerse istasyonda say
const float ESIK_G    = 0.6;
const float HAREKET_G = 0.25;

const float PIL_UYARI  = 3.45;
const float PIL_NORMAL = 3.60;
const float PIL_KRITIK = 3.25;
const int   UYKU_KONTROL_SN = 20;  // pil bitince kaç saniyede bir istasyon kontrolü
const int   ISTASYON_MV = 1500;    // GPIO1'de bu kadar mV varsa altta 5 V var

const int   KAPALI_KONTROL_MS = 2000;   // kapalıyken kaç ms'de bir "açılma hareketi" kontrolü
const int   KAPALI_TERS_PENCERE = 5;    // ters görüldükten sonra bu kadar kontrol içinde düzeltilmeli

const unsigned long ACILIS_REKLAM_MS  = 3UL * 60 * 1000;   // açılışta BLE görünür kalma süresi
const unsigned long HAREKET_REKLAM_MS = 3UL * 60 * 1000;   // 3x çevirme sonrası görünür kalma
const unsigned long KOPMA_SONRASI_MS  = 60UL * 1000;       // bağlantı kopunca tekrar bağlanmak için
const unsigned long BOSTA_KES_MS      = 10UL * 60 * 1000;  // işlem yoksa bağlantıyı kes
const uint16_t      REKLAM_ARALIK     = 800;               // x0,625 ms = 500 ms
const unsigned long KOMB_SURE_MS      = 8000;              // 3 çevirme bu süre içinde olmalı
const unsigned long KOMB_KARARLI_MS   = 150;               // her yön en az bu kadar sabit kalmalı

const int MAX_LED = 64;

// ---------------- TELEFONDAN DEĞİŞEN AYARLAR ----------------
struct Ayarlar {
  uint8_t  sariR, sariG, sariB;  // sarının tonu (tam parlaklıktaki rengi)
  uint8_t  sariParlak;           // 0-255
  uint8_t  kirmiziParlak;        // 0-255
  bool     ses;
  uint16_t onayMs;               // ONAY_MS
  uint32_t gecikmeMs;            // GECIKME_MS
  uint8_t  ledSayisi;
  char     ad[21];
  char     pin[9];
};

// v2 ile aynı sonuç: (255,98,17) x 60/255 = (60, 23, 4)
const Ayarlar VARSAYILAN = { 255, 98, 17, 60, 255, true, 1500, 180000, 16, "Masa 1", "1234" };
Ayarlar ayar = VARSAYILAN;

struct Renk { float r, g, b; };
const Renk YESIL = { 0, 80, 10 };
const Renk MAVI  = { 0, 30, 120 };
const Renk SIYAH = { 0, 0, 0 };

Renk sicakRenk()   { float k = ayar.sariParlak / 255.0f; return { ayar.sariR * k, ayar.sariG * k, ayar.sariB * k }; }
Renk kirmiziRenk() { return { (float)ayar.kirmiziParlak, 0, 0 }; }

// ---------------- DURUM ----------------
enum Yon { DIK, TERS, BELIRSIZ };
enum Mod { NORMAL, CAGRI, ISTASYON };

Adafruit_NeoPixel serit(VARSAYILAN.ledSayisi, PIN_LED, NEO_GRB + NEO_KHZ800);

Mod  mod        = NORMAL;
Mod  yonModu    = NORMAL;     // istasyondan çıkınca dönülecek mod
Yon  onayliYon  = BELIRSIZ;
Yon  adayYon    = BELIRSIZ;
unsigned long adayBaslangic  = 0;
unsigned long cagriBaslangic = 0;
unsigned long istasyonGiris  = 0;

bool istasyonHam      = false;
unsigned long istasyonDegisim = 0;

bool pilZayif = false;
int  kritikSayac = 0;
float sonPilV = 0;
Renk mevcut = { 0, 0, 0 };
bool mpuYok = false;

unsigned long sonSensor = 0, sonCizim = 0, sonPil = 0, sonDebug = 0, sonIstasyon = 0;
float sonZ = 0;

// Kısa işaret (mavi yanıp sönme): BLE açıldı, BUL komutu vb.
unsigned long isaretBas = 0, isaretSure = 0;
Renk isaretRenk = MAVI;
void isaretVer(Renk r, unsigned long sure) { isaretRenk = r; isaretBas = millis(); isaretSure = sure; }

// Derin uykuda kaybolmayan değişkenler
RTC_DATA_ATTR uint8_t uykuNedeni = 0;      // 0 yok, 1 pil kritik, 2 uygulamadan kapatıldı
RTC_DATA_ATTR uint8_t kapaliTersAdim = 0;  // kapalıyken ters görüldükten sonra geçen kontrol sayısı

// ---------------- SES ----------------
struct Nota { int frekans; int sure; };   // frekans 0 = sessizlik
const Nota CAGRI_SES[]    = { {1319, 90}, {0, 40}, {1760, 140} };
const Nota IPTAL_SES[]    = { {1760, 70}, {0, 30}, {1319, 90} };
const Nota ISTASYON_SES[] = { {1047, 60} };
const Nota BLE_SES[]      = { {2093, 40}, {0, 40}, {2093, 40}, {0, 40}, {2093, 40} };
const Nota BUL_SES[]      = { {1568, 80}, {0, 80}, {1568, 80} };

const Nota* calanSes = nullptr;
int  sesUzunluk = 0, sesAdim = 0;
unsigned long sesAdimBaslangic = 0;

void buzzerSustur() {
  noTone(PIN_BUZZER);
  pinMode(PIN_BUZZER, INPUT);   // boşta pini serbest bırak: modül akım çekmez
}

void sesCal(const Nota* ses, int uzunluk) {
  if (!ayar.ses) return;
  calanSes = ses;
  sesUzunluk = uzunluk;
  sesAdim = 0;
  sesAdimBaslangic = millis();
  if (ses[0].frekans > 0) tone(PIN_BUZZER, ses[0].frekans);
}

void sesGuncelle() {
  if (!calanSes) return;
  if (millis() - sesAdimBaslangic < (unsigned long)calanSes[sesAdim].sure) return;
  sesAdim++;
  if (sesAdim >= sesUzunluk) {
    calanSes = nullptr;
    buzzerSustur();
    return;
  }
  sesAdimBaslangic = millis();
  if (calanSes[sesAdim].frekans > 0) tone(PIN_BUZZER, calanSes[sesAdim].frekans);
  else noTone(PIN_BUZZER);
}

// ---------------- MPU6050 ----------------
const uint8_t MPU = 0x68;

void mpuYaz(uint8_t reg, uint8_t deger) {
  Wire.beginTransmission(MPU);
  Wire.write(reg);
  Wire.write(deger);
  Wire.endTransmission();
}

bool mpuBaslat() {
  Wire.beginTransmission(MPU);
  if (Wire.endTransmission() != 0) return false;
  mpuYaz(0x6B, 0x00);   // uykudan / düşük güç modundan çıkar
  mpuYaz(0x6C, 0x00);   // tüm eksenler açık
  mpuYaz(0x1A, 0x03);   // alçak geçiren filtre
  mpuYaz(0x1C, 0x00);   // ±2g
  return true;
}

// Kapalı modda: sadece ivmeölçer, 1,25 Hz döngü (birkaç on µA). Jiroskop ve sıcaklık kapalı.
void mpuDusukGuc() {
  mpuYaz(0x6C, 0x07);   // LP_WAKE 1,25 Hz + jiroskoplar bekleme
  mpuYaz(0x6B, 0x28);   // CYCLE + TEMP_DIS
}

void mpuUyut() { mpuYaz(0x6B, 0x40); }

int16_t oku16() {
  uint8_t yuksek = Wire.read();
  uint8_t dusuk  = Wire.read();
  return (int16_t)((yuksek << 8) | dusuk);
}

bool ivmeOku(float &ax, float &ay, float &az) {
  Wire.beginTransmission(MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)MPU, 6) != 6) return false;
  ax = oku16() / 16384.0;
  ay = oku16() / 16384.0;
  az = oku16() / 16384.0;
  return true;
}

// ---------------- YÖN ----------------
Yon yonOku() {
  float ax, ay, az;
  if (!ivmeOku(ax, ay, az)) return BELIRSIZ;
  if (Z_TERS) az = -az;
  sonZ = az;
  float buyukluk = sqrt(ax * ax + ay * ay + az * az);
  if (fabs(buyukluk - 1.0) > HAREKET_G) return BELIRSIZ;
  if (az >  ESIK_G) return DIK;
  if (az < -ESIK_G) return TERS;
  return BELIRSIZ;
}

void yonModuDegistir(Mod yeni) {
  if (yeni == yonModu) return;
  yonModu = yeni;
  if (mod == ISTASYON) return;        // istasyondayken sadece hatırla
  mod = yeni;
  if (mod == CAGRI) {
    cagriBaslangic = millis();
    sesCal(CAGRI_SES, 3);
  } else {
    sesCal(IPTAL_SES, 3);
  }
  if (DEBUG) Serial.println(mod == CAGRI ? ">> CAGRI" : ">> NORMAL");
}

// --- Hareket kombinasyonu: 3 kısa ters çevirme -> Bluetooth görünür olur ---
// Her ters tutma ONAY süresinden kısa olduğu için çağrı başlamaz.
unsigned long hareketReklamBitis = 0;
Yon kombYon = BELIRSIZ, kombAday = BELIRSIZ;
unsigned long kombAdayBas = 0, kombTersBas = 0;
unsigned long kombZaman[3] = { 0, 0, 0 };
int kombSay = 0;

void kombinasyonKontrol(Yon y, unsigned long simdi) {
  if (y != kombAday) { kombAday = y; kombAdayBas = simdi; return; }
  if (y == BELIRSIZ || y == kombYon) return;
  if (simdi - kombAdayBas < KOMB_KARARLI_MS) return;

  Yon eski = kombYon;
  kombYon = y;
  if (y == TERS) { kombTersBas = kombAdayBas; return; }
  if (eski != TERS || mod != NORMAL) return;
  if (kombAdayBas - kombTersBas >= ayar.onayMs) { kombSay = 0; return; }   // uzun ters = çağrıydı

  if (kombSay < 3) kombZaman[kombSay++] = simdi;
  else { kombZaman[0] = kombZaman[1]; kombZaman[1] = kombZaman[2]; kombZaman[2] = simdi; }
  if (kombSay == 3 && kombZaman[2] - kombZaman[0] <= KOMB_SURE_MS) {
    kombSay = 0;
    hareketReklamBitis = simdi + HAREKET_REKLAM_MS;
    isaretVer(MAVI, 1200);
    sesCal(BLE_SES, 5);
    if (DEBUG) Serial.println(">> Bluetooth 3 dk gorunur (hareket)");
  }
}

void yonGuncelle() {
  Yon y = yonOku();
  unsigned long simdi = millis();
  kombinasyonKontrol(y, simdi);
  if (y != adayYon) { adayYon = y; adayBaslangic = simdi; return; }
  if (y == BELIRSIZ || y == onayliYon) return;
  if (simdi - adayBaslangic < ayar.onayMs) return;

  Yon eski = onayliYon;
  onayliYon = y;
  if (SIMETRIK_MOD) {
    if (eski != BELIRSIZ) yonModuDegistir(yonModu == NORMAL ? CAGRI : NORMAL);
  } else {
    yonModuDegistir(y == TERS ? CAGRI : NORMAL);
  }
}

// ---------------- İSTASYON ----------------
void istasyonGuncelle() {
  bool var = analogReadMilliVolts(PIN_ISTASYON) > ISTASYON_MV;
  unsigned long simdi = millis();
  if (var != istasyonHam) { istasyonHam = var; istasyonDegisim = simdi; return; }
  if (simdi - istasyonDegisim < ISTASYON_ONAY_MS) return;

  if (var && mod != ISTASYON) {
    mod = ISTASYON;
    istasyonGiris = simdi;
    sesCal(ISTASYON_SES, 1);
    if (DEBUG) Serial.println(">> ISTASYON (sarj)");
  } else if (!var && mod == ISTASYON) {
    mod = yonModu;
    if (mod == CAGRI) cagriBaslangic = simdi;
    if (DEBUG) Serial.println(">> istasyondan alindi");
  }
}

// ---------------- PİL ----------------
float pilOku() {
  uint32_t toplam = 0;
  for (int i = 0; i < 8; i++) toplam += analogReadMilliVolts(PIN_PIL);
  return (toplam / 8.0) * 2.0 / 1000.0;
}

void kapatVeUyu() {
  serit.clear();
  serit.show();
  buzzerSustur();
  mpuUyut();
  if (DEBUG) Serial.println("Pil kritik, uyuyorum. Istasyona konunca uyanirim.");
  delay(100);
  uykuNedeni = 1;
  // 20 saniyede bir uyanıp istasyonda mı diye bakar (her kartta çalışır)
  esp_sleep_enable_timer_wakeup(UYKU_KONTROL_SN * 1000000ULL);
  esp_deep_sleep_start();
}

void pilGuncelle() {
  float v = pilOku();
  sonPilV = v;
  if (DEBUG) { Serial.print("Pil: "); Serial.print(v, 2); Serial.println(" V"); }
  bool sarjda = (mod == ISTASYON);
  if (v < PIL_KRITIK && !sarjda) {
    if (++kritikSayac >= 3) kapatVeUyu();
  } else {
    kritikSayac = 0;
  }
  if (v < PIL_UYARI)  pilZayif = true;
  if (v > PIL_NORMAL) pilZayif = false;
}

// Uygulamadan "KAPAT": LED'ler söner, kart uyur. 2 sn'de bir uyanıp
// "ters çevir + düzelt" hareketine ya da istasyona bakar.
void kapaliModaGec() {
  if (DEBUG) Serial.println(">> KAPALI (uyku). Acmak icin: ters cevir, 3 sn bekle, duzelt.");
  for (int i = 20; i >= 0; i--) {             // yavaşça sön
    float k = i / 20.0f;
    serit.fill(serit.Color(mevcut.r * k, mevcut.g * k, mevcut.b * k), 0, ayar.ledSayisi);
    serit.show();
    delay(20);
  }
  serit.clear();
  serit.show();
  buzzerSustur();
  mpuDusukGuc();
  if (DEBUG) Serial.flush();
  uykuNedeni = 2;
  kapaliTersAdim = 0;
  esp_sleep_enable_timer_wakeup(KAPALI_KONTROL_MS * 1000ULL);
  esp_deep_sleep_start();
}

// Kapalıyken her uyanışta çağrılır. true dönerse lamba tamamen açılır.
bool kapaliAcilmaKontrolu() {
  Wire.begin(PIN_SDA, PIN_SCL);
  float ax, ay, az;
  Yon y = BELIRSIZ;
  if (ivmeOku(ax, ay, az)) {
    if (Z_TERS) az = -az;
    float b = sqrt(ax * ax + ay * ay + az * az);
    if (fabs(b - 1.0) <= HAREKET_G) {
      if (az >  ESIK_G) y = DIK;
      if (az < -ESIK_G) y = TERS;
    }
  }
  if (y == TERS) { kapaliTersAdim = 1; return false; }
  if (kapaliTersAdim == 0) return false;
  if (y == DIK) return true;                       // ters gördük, şimdi dik: aç
  if (++kapaliTersAdim > KAPALI_TERS_PENCERE) kapaliTersAdim = 0;
  return false;
}

// ---------------- IŞIK ----------------
Renk olcekle(Renk c, float k) { return { c.r * k, c.g * k, c.b * k }; }

volatile bool     otaAktif = false;
volatile uint32_t otaAlinan = 0;
uint32_t          otaToplam = 0;

Renk hedefRenk() {
  unsigned long simdi = millis();

  if (simdi - isaretBas < isaretSure) {               // kısa mavi işaret
    return (((simdi - isaretBas) / 200) % 2 == 0) ? isaretRenk : SIYAH;
  }

  if (mod == ISTASYON) {
    unsigned long t = simdi - istasyonGiris;           // istasyona konunca 2 kısa yeşil
    if (t < 150 || (t > 300 && t < 450)) return YESIL;
    return SIYAH;
  }

  if (mod == CAGRI) {
    unsigned long periyot = (simdi - cagriBaslangic > ayar.gecikmeMs) ? 1000 : 2500;
    float faz   = (simdi % periyot) / (float)periyot;
    float nefes = 0.55 + 0.45 * (0.5 - 0.5 * cos(2 * PI * faz));
    return olcekle(kirmiziRenk(), nefes);
  }

  Renk sicak = sicakRenk();
  if (pilZayif) {
    unsigned long t = simdi % 10000;
    if (t < 150 || (t > 300 && t < 450)) return olcekle(sicak, 0.25);
  }
  return sicak;
}

void ciz() {
  if (otaAktif && otaToplam > 0) {                    // güncelleme: mavi ilerleme çubuğu
    int dolu = (int)((uint64_t)otaAlinan * ayar.ledSayisi / otaToplam);
    for (int i = 0; i < ayar.ledSayisi; i++)
      serit.setPixelColor(i, i <= dolu ? serit.Color(0, 10, 40) : 0);
    serit.show();
    return;
  }
  Renk h = hedefRenk();
  bool hizli = (mod == ISTASYON) || (millis() - isaretBas < isaretSure);
  float hiz = hizli ? 0.6 : 0.15;
  mevcut.r += (h.r - mevcut.r) * hiz;
  mevcut.g += (h.g - mevcut.g) * hiz;
  mevcut.b += (h.b - mevcut.b) * hiz;
  uint32_t c = serit.Color((uint8_t)mevcut.r, (uint8_t)mevcut.g, (uint8_t)mevcut.b);
  for (int i = 0; i < ayar.ledSayisi; i++) serit.setPixelColor(i, c);
  serit.show();
}

// ---------------- AYAR KAYDI (NVS) ----------------
Preferences prefs;
bool kayitBekliyor = false;
unsigned long kayitZamani = 0;

void ayarDogrula(Ayarlar& a) {
  a.ledSayisi  = constrain(a.ledSayisi, 1, MAX_LED);
  a.onayMs     = constrain(a.onayMs, 300, 10000);
  a.gecikmeMs  = constrain(a.gecikmeMs, 10000UL, 3600000UL);
  a.ad[sizeof(a.ad) - 1] = 0;
  a.pin[sizeof(a.pin) - 1] = 0;
  if (strlen(a.pin) < 4) strcpy(a.pin, VARSAYILAN.pin);
  if (strlen(a.ad) == 0) strcpy(a.ad, VARSAYILAN.ad);
}

void ayarYukle() {
  prefs.begin("pardon", true);
  ayar.sariR         = prefs.getUChar("sr",   VARSAYILAN.sariR);
  ayar.sariG         = prefs.getUChar("sg",   VARSAYILAN.sariG);
  ayar.sariB         = prefs.getUChar("sb",   VARSAYILAN.sariB);
  ayar.sariParlak    = prefs.getUChar("sp",   VARSAYILAN.sariParlak);
  ayar.kirmiziParlak = prefs.getUChar("kp",   VARSAYILAN.kirmiziParlak);
  ayar.ses           = prefs.getBool ("ses",  VARSAYILAN.ses);
  ayar.onayMs        = prefs.getUShort("onay", VARSAYILAN.onayMs);
  ayar.gecikmeMs     = prefs.getULong("gec",  VARSAYILAN.gecikmeMs);
  ayar.ledSayisi     = prefs.getUChar("led",  VARSAYILAN.ledSayisi);
  String ad  = prefs.getString("ad",  VARSAYILAN.ad);
  String pin = prefs.getString("pin", VARSAYILAN.pin);
  prefs.end();
  strlcpy(ayar.ad,  ad.c_str(),  sizeof(ayar.ad));
  strlcpy(ayar.pin, pin.c_str(), sizeof(ayar.pin));
  ayarDogrula(ayar);
}

void ayarKaydet() {
  prefs.begin("pardon", false);
  prefs.putUChar("sr", ayar.sariR);
  prefs.putUChar("sg", ayar.sariG);
  prefs.putUChar("sb", ayar.sariB);
  prefs.putUChar("sp", ayar.sariParlak);
  prefs.putUChar("kp", ayar.kirmiziParlak);
  prefs.putBool ("ses", ayar.ses);
  prefs.putUShort("onay", ayar.onayMs);
  prefs.putULong("gec", ayar.gecikmeMs);
  prefs.putUChar("led", ayar.ledSayisi);
  prefs.putString("ad", ayar.ad);
  prefs.putString("pin", ayar.pin);
  prefs.end();
  if (DEBUG) Serial.println("Ayarlar kaydedildi.");
}

// ---------------- BLUETOOTH ----------------
#define SERVIS_UUID "7a6b0001-5c1e-4b8e-9f3a-2d1c0e7f9a10"
#define AYAR_UUID   "7a6b0002-5c1e-4b8e-9f3a-2d1c0e7f9a10"   // oku/yaz: "sr=255;sg=98;..."
#define DURUM_UUID  "7a6b0003-5c1e-4b8e-9f3a-2d1c0e7f9a10"   // oku/bildirim: pil, mod...
#define KOMUT_UUID  "7a6b0004-5c1e-4b8e-9f3a-2d1c0e7f9a10"   // yaz/bildirim: PIN:, BUL, KAPAT...
#define OTA_UUID    "7a6b0005-5c1e-4b8e-9f3a-2d1c0e7f9a10"   // yaz: güncelleme verisi

NimBLEServer*         sunucu   = nullptr;
NimBLECharacteristic* ayarChr  = nullptr;
NimBLECharacteristic* durumChr = nullptr;
NimBLECharacteristic* komutChr = nullptr;
NimBLECharacteristic* otaChr   = nullptr;

volatile bool     bagli = false, yeniBaglanti = false, kopma = false, otaYazmaHatasi = false;
volatile uint16_t bagliHandle = 0;
volatile unsigned long sonEtkilesim = 0;
bool yetkili = false;
int  yanlisPin = 0;
unsigned long sonDurum = 0, sonReklamKontrol = 0, yenidenBaslatZamani = 0, kapatZamani = 0;

struct BleMesaj { uint8_t tur; char veri[200]; };   // tur 1 = ayar, 2 = komut
QueueHandle_t bleKuyruk;

class SunucuCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& ci) override {
    bagliHandle = ci.getConnHandle();
    bagli = true;
    yeniBaglanti = true;
    s->updateConnParams(ci.getConnHandle(), 12, 24, 0, 400);   // 15-30 ms (iOS uyumlu)
  }
  void onDisconnect(NimBLEServer* s, NimBLEConnInfo& ci, int sebep) override {
    bagli = false;
    kopma = true;
  }
};

class YazmaCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& ci) override {
    sonEtkilesim = millis();
    NimBLEAttValue v = c->getValue();
    if (c == otaChr) {                       // güncelleme verisi doğrudan flash'a
      if (!otaAktif || otaYazmaHatasi) return;
      size_t n = Update.write((uint8_t*)v.data(), v.length());
      if (n != v.length()) otaYazmaHatasi = true;
      else otaAlinan += n;
      return;
    }
    BleMesaj m;
    m.tur = (c == ayarChr) ? 1 : 2;
    size_t n = min((size_t)v.length(), sizeof(m.veri) - 1);
    memcpy(m.veri, v.data(), n);
    m.veri[n] = 0;
    xQueueSend(bleKuyruk, &m, 0);            // işlem loop()'ta yapılır -> animasyon takılmaz
  }
};

SunucuCB sunucuCB;
YazmaCB  yazmaCB;

String bleIsim() {
  String s = String("Pardon ") + ayar.ad;
  while (s.length() > 29) s.remove(s.length() - 1);   // reklam paketine sığsın
  return s;
}

const char* modAdi() { return mod == CAGRI ? "CAGRI" : (mod == ISTASYON ? "ISTASYON" : "NORMAL"); }

void ayarChrGuncelle() {
  char b[200];
  snprintf(b, sizeof(b), "sr=%u;sg=%u;sb=%u;sp=%u;kp=%u;ses=%u;onay=%u;gec=%lu;led=%u;ad=%s;fw=%s",
           ayar.sariR, ayar.sariG, ayar.sariB, ayar.sariParlak, ayar.kirmiziParlak, ayar.ses ? 1 : 0,
           ayar.onayMs, (unsigned long)(ayar.gecikmeMs / 1000), ayar.ledSayisi, ayar.ad, FW_SURUM);
  ayarChr->setValue((uint8_t*)b, strlen(b));
}

void durumGonder() {
  char b[120];
  snprintf(b, sizeof(b), "pil=%.2f;mod=%s;ist=%d;z=%.2f;ota=%lu/%lu",
           sonPilV, modAdi(), mod == ISTASYON ? 1 : 0, sonZ,
           (unsigned long)otaAlinan, (unsigned long)otaToplam);
  durumChr->setValue((uint8_t*)b, strlen(b));
  if (bagli) durumChr->notify();
}

void cevap(const String& s) {
  if (DEBUG) { Serial.print("BLE> "); Serial.println(s); }
  komutChr->setValue((uint8_t*)s.c_str(), s.length());
  if (bagli) komutChr->notify();
}

void reklamVerisiHazirla() {
  NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData reklam, tarama;
  reklam.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  reklam.addServiceUUID(NimBLEUUID(SERVIS_UUID));
  tarama.setName(bleIsim().c_str());
  a->setAdvertisementData(reklam);
  a->setScanResponseData(tarama);
  a->setMinInterval(REKLAM_ARALIK);
  a->setMaxInterval(REKLAM_ARALIK + 160);
}

void bleBaslat() {
  bleKuyruk = xQueueCreate(8, sizeof(BleMesaj));
  NimBLEDevice::init(bleIsim().c_str());
  NimBLEDevice::setMTU(517);
  sunucu = NimBLEDevice::createServer();
  sunucu->setCallbacks(&sunucuCB, false);
  sunucu->advertiseOnDisconnect(false);

  NimBLEService* s = sunucu->createService(SERVIS_UUID);
  ayarChr  = s->createCharacteristic(AYAR_UUID,  NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE, 256);
  durumChr = s->createCharacteristic(DURUM_UUID, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY, 128);
  komutChr = s->createCharacteristic(KOMUT_UUID, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY, 128);
  otaChr   = s->createCharacteristic(OTA_UUID,   NIMBLE_PROPERTY::WRITE, 512);
  ayarChr->setCallbacks(&yazmaCB);
  komutChr->setCallbacks(&yazmaCB);
  otaChr->setCallbacks(&yazmaCB);
  sunucu->start();
  ayarChrGuncelle();
  durumGonder();
  reklamVerisiHazirla();
}

void otaIptal() {
  if (otaAktif) Update.abort();
  otaAktif = false;
  otaYazmaHatasi = false;
}

// "sr=255;sg=98;ad=Masa 5" gibi metni ayarlara uygular (sadece gelen alanlar değişir)
void ayarIsle(char* metin) {
  Ayarlar y = ayar;
  for (char* parca = strtok(metin, ";"); parca; parca = strtok(nullptr, ";")) {
    char* esit = strchr(parca, '=');
    if (!esit) continue;
    *esit = 0;
    const char* k = parca;
    const char* v = esit + 1;
    long n = atol(v);
    if      (!strcmp(k, "sr"))   y.sariR = constrain(n, 0, 255);
    else if (!strcmp(k, "sg"))   y.sariG = constrain(n, 0, 255);
    else if (!strcmp(k, "sb"))   y.sariB = constrain(n, 0, 255);
    else if (!strcmp(k, "sp"))   y.sariParlak = constrain(n, 0, 255);
    else if (!strcmp(k, "kp"))   y.kirmiziParlak = constrain(n, 0, 255);
    else if (!strcmp(k, "ses"))  y.ses = (n != 0);
    else if (!strcmp(k, "onay")) y.onayMs = constrain(n, 300, 10000);
    else if (!strcmp(k, "gec"))  y.gecikmeMs = (uint32_t)constrain(n, 10, 3600) * 1000UL;
    else if (!strcmp(k, "led"))  y.ledSayisi = constrain(n, 1, MAX_LED);
    else if (!strcmp(k, "ad"))   strlcpy(y.ad, v, sizeof(y.ad));
    else if (!strcmp(k, "pin")) {
      bool rakam = strlen(v) >= 4 && strlen(v) <= 8;
      for (const char* p = v; *p; p++) if (*p < '0' || *p > '9') rakam = false;
      if (rakam) strlcpy(y.pin, v, sizeof(y.pin));
      else { cevap("HATA:PIN 4-8 rakam olmali"); return; }
    }
  }
  ayarDogrula(y);

  if (y.ledSayisi != ayar.ledSayisi) {       // önce eski uzunlukta söndür, sonra boyutu değiştir
    serit.clear();
    serit.show();
    serit.updateLength(y.ledSayisi);
  }
  bool adDegisti = strcmp(y.ad, ayar.ad) != 0;
  ayar = y;                                   // loop içinde atandığı için animasyonla çakışmaz
  if (adDegisti) {
    NimBLEDevice::setDeviceName(bleIsim().c_str());
    reklamVerisiHazirla();
  }
  ayarChrGuncelle();
  kayitBekliyor = true;                       // flash'a yazmayı biraz ertele (art arda değişimler)
  kayitZamani = millis() + 1500;
  cevap("OK:AYAR");
}

void komutIsle(const char* k) {
  if (!strncmp(k, "PIN:", 4)) {
    if (!strcmp(k + 4, ayar.pin)) { yetkili = true; yanlisPin = 0; cevap("OK:PIN"); }
    else {
      cevap("HATA:PIN");
      if (++yanlisPin >= 5) sunucu->disconnect(bagliHandle);
    }
    return;
  }
  if (!yetkili) { cevap("HATA:ONCE PIN"); return; }

  if (!strcmp(k, "BUL")) {
    isaretVer(MAVI, 3000);
    sesCal(BUL_SES, 3);
    cevap("OK:BUL");
  } else if (!strcmp(k, "KAPAT")) {
    cevap("OK:KAPAT");
    kapatZamani = millis() + 600;             // cevap telefona ulaşsın
  } else if (!strcmp(k, "YENIDEN")) {
    cevap("OK:YENIDEN");
    yenidenBaslatZamani = millis() + 600;
  } else if (!strcmp(k, "VARSAYILAN")) {
    char m[160];
    snprintf(m, sizeof(m), "sr=%u;sg=%u;sb=%u;sp=%u;kp=%u;ses=%u;onay=%u;gec=%lu;led=%u",
             VARSAYILAN.sariR, VARSAYILAN.sariG, VARSAYILAN.sariB, VARSAYILAN.sariParlak,
             VARSAYILAN.kirmiziParlak, VARSAYILAN.ses ? 1 : 0, VARSAYILAN.onayMs,
             (unsigned long)(VARSAYILAN.gecikmeMs / 1000), VARSAYILAN.ledSayisi);
    ayarIsle(m);
  } else if (!strncmp(k, "OTA:", 4)) {
    uint32_t boyut = strtoul(k + 4, nullptr, 10);
    otaIptal();
    if (boyut > 0 && Update.begin(boyut, U_FLASH)) {
      otaToplam = boyut;
      otaAlinan = 0;
      otaAktif = true;
      cevap("OTA_HAZIR");
    } else {
      cevap(String("HATA:OTA_BASLAT ") + Update.errorString());
    }
  } else if (!strcmp(k, "OTA_BITIR")) {
    if (otaAktif && otaAlinan == otaToplam && Update.end(true)) {
      otaAktif = false;
      cevap("OTA_TAMAM");
      yenidenBaslatZamani = millis() + 1500;
    } else {
      cevap(String("HATA:OTA_BITIR ") + Update.errorString());
      otaIptal();
    }
  } else if (!strcmp(k, "OTA_IPTAL")) {
    otaIptal();
    cevap("OK:OTA_IPTAL");
  } else {
    cevap("HATA:BILINMEYEN KOMUT");
  }
}

bool reklamGerekli(unsigned long simdi) {
  if (mpuYok) return true;                              // arıza: güncelleme yapılabilsin
  if (simdi < ACILIS_REKLAM_MS) return true;           // açılıştan sonraki ilk 3 dk
  if (mod == ISTASYON) return true;                    // şarj olurken
  if ((long)(hareketReklamBitis - simdi) > 0) return true;   // 3x çevirme
  return false;
}

void bleGorev(unsigned long simdi) {
  if (yeniBaglanti) {
    yeniBaglanti = false;
    yetkili = false;
    yanlisPin = 0;
    sonEtkilesim = simdi;
    if (DEBUG) Serial.println("BLE baglandi");
    durumGonder();
  }
  if (kopma) {
    kopma = false;
    yetkili = false;
    otaIptal();
    if ((long)(hareketReklamBitis - simdi) < (long)KOPMA_SONRASI_MS)
      hareketReklamBitis = simdi + KOPMA_SONRASI_MS;
    if (DEBUG) Serial.println("BLE baglanti koptu");
  }

  BleMesaj m;
  while (xQueueReceive(bleKuyruk, &m, 0) == pdTRUE) {
    if (m.tur == 2) komutIsle(m.veri);
    else if (!yetkili) cevap("HATA:ONCE PIN");
    else ayarIsle(m.veri);
  }

  if (otaYazmaHatasi) { cevap("HATA:OTA_YAZMA"); otaIptal(); }

  if (simdi - sonReklamKontrol >= 250) {
    sonReklamKontrol = simdi;
    NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
    bool istenen = reklamGerekli(simdi) && !bagli;
    if (istenen && !a->isAdvertising()) { a->start(); if (DEBUG) Serial.println("BLE reklam acik"); }
    if (!istenen && a->isAdvertising()) { a->stop();  if (DEBUG) Serial.println("BLE reklam kapali"); }
  }

  if (bagli && !otaAktif && simdi - sonEtkilesim > BOSTA_KES_MS) sunucu->disconnect(bagliHandle);
  if (bagli && simdi - sonDurum >= (otaAktif ? 1000 : 2000)) { sonDurum = simdi; durumGonder(); }

  if (kayitBekliyor && (long)(simdi - kayitZamani) >= 0) { kayitBekliyor = false; ayarKaydet(); }
  if (kapatZamani && (long)(simdi - kapatZamani) >= 0) {
    kapatZamani = 0;
    if (kayitBekliyor) { kayitBekliyor = false; ayarKaydet(); }
    kapaliModaGec();
  }
  if (yenidenBaslatZamani && (long)(simdi - yenidenBaslatZamani) >= 0) {
    if (kayitBekliyor) ayarKaydet();
    ESP.restart();
  }
}

void hataGoster() {   // sensör yoksa turuncu yanıp söner (Bluetooth açık kalır: güncelleme yapılabilir)
  while (true) {
    serit.fill(serit.Color(60, 20, 0)); serit.show();
    for (int i = 0; i < 30; i++) { bleGorev(millis()); delay(10); }
    serit.clear();                      serit.show();
    for (int i = 0; i < 70; i++) { bleGorev(millis()); delay(10); }
  }
}

// ---------------- ANA ----------------
void setup() {
  // Zamanlayıcıyla uyandıysak: LED yakmadan kısa kontrol yapıp gerekirse geri uyu
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
    bool istasyonda = analogReadMilliVolts(PIN_ISTASYON) >= ISTASYON_MV;
    if (uykuNedeni == 1 && !istasyonda) {           // pil bitti (v2 davranışı)
      esp_sleep_enable_timer_wakeup(UYKU_KONTROL_SN * 1000000ULL);
      esp_deep_sleep_start();
    }
    if (uykuNedeni == 2 && !istasyonda && !kapaliAcilmaKontrolu()) {   // uygulamadan kapatıldı
      esp_sleep_enable_timer_wakeup(KAPALI_KONTROL_MS * 1000ULL);
      esp_deep_sleep_start();
    }
  }
  uykuNedeni = 0;
  kapaliTersAdim = 0;

  if (DEBUG) { Serial.begin(115200); delay(500); }
  buzzerSustur();
  ayarYukle();
  if (DEBUG) { Serial.print("Pardon Lambasi v"); Serial.print(FW_SURUM); Serial.print(" - "); Serial.println(ayar.ad); }

  serit.updateLength(ayar.ledSayisi);
  serit.begin();
  serit.setBrightness(255);
  serit.clear();
  serit.show();

  bleBaslat();

  Wire.begin(PIN_SDA, PIN_SCL);
  if (!mpuBaslat()) {
    if (DEBUG) Serial.println("MPU6050 bulunamadi! Kablolari kontrol et.");
    mpuYok = true;
    hataGoster();
  }
  pilGuncelle();
  if (DEBUG) Serial.println("Lamba hazir.");
}

void loop() {
  unsigned long simdi = millis();
  if (simdi - sonSensor   >= 50)    { sonSensor   = simdi; yonGuncelle(); }
  if (simdi - sonIstasyon >= 50)    { sonIstasyon = simdi; istasyonGuncelle(); }
  if (simdi - sonCizim    >= 20)    { sonCizim    = simdi; ciz(); }
  if (simdi - sonPil      >= 30000) { sonPil      = simdi; pilGuncelle(); }
  sesGuncelle();
  bleGorev(simdi);

  if (DEBUG && simdi - sonDebug >= 500) {
    sonDebug = simdi;
    Serial.print("Z: "); Serial.print(sonZ, 2);
    Serial.print("  istasyon mV: "); Serial.print(analogReadMilliVolts(PIN_ISTASYON));
    Serial.print("  mod: "); Serial.print(modAdi());
    Serial.print("  BLE: "); Serial.println(bagli ? "bagli" : (NimBLEDevice::getAdvertising()->isAdvertising() ? "gorunur" : "kapali"));
  }
}
