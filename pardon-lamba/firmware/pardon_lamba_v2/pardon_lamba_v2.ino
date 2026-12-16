/*
  Pardon Lambası - Prototip v2
  ----------------------------
  Kart   : ESP32-C3 SuperMini
  Sensör : MPU6050 (GY-521), I2C
  LED    : 4 adet WS2812 8'li çubuk = 32 LED (RGB)
  Ses    : Pasif buzzer modülü
  Şarj   : TP4056 korumalı modül, alttaki temaslardan (istasyon)
  Kütüphane: Adafruit NeoPixel (Kütüphane Yöneticisi'nden kur)

  Davranış:
  - Lamba dik  -> sıcak loş ışık
  - Lamba ters -> 1,5 sn sabit kalırsa kırmızı "nefes" + yükselen iki nota
  - Geri dik   -> sıcak ışık + inen iki nota
  - Çağrı 3 dakikadan uzun sürerse nefes hızlanır
  - İstasyona konunca (altta 5 V) -> kısa yeşil yanıp söner, ışık kapanır, şarj olur
  - Pil azalınca her 10 sn'de iki kısa göz kırpma
  - Pil kritikse LED'ler kapanır, kart uyur; istasyona konunca uyanır

  Bağlantı:
  GPIO1  <- İstasyon algılama (TP4056 IN+ -> 100k -> GPIO1 -> 100k -> GND)
  GPIO3  <- Pil gerilimi     (BAT+     -> 100k -> GPIO3 -> 100k -> GND)
  GPIO4  -> Buzzer I/O
  GPIO6  <> MPU6050 SDA
  GPIO7  -> MPU6050 SCL
  GPIO10 -> 330 ohm -> 1. LED çubuğunun DIN'i
*/

#include <Wire.h>
#include <Adafruit_NeoPixel.h>
#include "esp_sleep.h"

// ---------------- PİNLER ----------------
const int PIN_SDA      = 6;
const int PIN_SCL      = 7;
const int PIN_LED      = 10;
const int PIN_PIL      = 3;
const int PIN_ISTASYON = 1;   // derin uykudan uyandırabilen pin (GPIO0-5)
const int PIN_BUZZER   = 4;

// ---------------- AYARLAR ----------------
const int   LED_SAYISI   = 16;     // 2 çubuk x 8 LED (4 çubuk takınca 32 yap)
const bool  SES_ACIK     = true;   // sessiz istiyorsan false yap
const bool  SIMETRIK_MOD = false;  // true: her çevirme durumu değiştirir
const bool  Z_TERS       = false;  // dikken Z eksi çıkıyorsa true yap
const bool  DEBUG        = true;

const unsigned long ONAY_MS          = 1500;    // yön bu kadar sabit kalmalı
const unsigned long GECIKME_MS       = 180000;  // bundan uzun çağrı -> hızlı nefes
const unsigned long ISTASYON_ONAY_MS = 500;     // 5 V bu kadar sürerse istasyonda say
const float ESIK_G    = 0.6;
const float HAREKET_G = 0.25;

const float PIL_UYARI  = 3.45;
const float PIL_NORMAL = 3.60;
const float PIL_KRITIK = 3.25;
const int   UYKU_KONTROL_SN = 20; // pil bitince kac saniyede bir istasyon kontrolu
const int   ISTASYON_MV = 1500;   // GPIO1'de bu kadar mV varsa altta 5 V var

struct Renk { float r, g, b; };
const Renk SICAK   = { 60, 23, 4 };    // sıcak sarı; loş gelirse oranı koruyarak artır
const Renk KIRMIZI = { 255, 0, 0 };
const Renk YESIL   = { 0, 80, 10 };
const Renk SIYAH   = { 0, 0, 0 };

// ---------------- DURUM ----------------
enum Yon { DIK, TERS, BELIRSIZ };
enum Mod { NORMAL, CAGRI, ISTASYON };

Adafruit_NeoPixel serit(LED_SAYISI, PIN_LED, NEO_GRB + NEO_KHZ800);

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
Renk mevcut = { 0, 0, 0 };

unsigned long sonSensor = 0, sonCizim = 0, sonPil = 0, sonDebug = 0, sonIstasyon = 0;
float sonZ = 0;

// ---------------- SES ----------------
struct Nota { int frekans; int sure; };   // frekans 0 = sessizlik
const Nota CAGRI_SES[]  = { {1319, 90}, {0, 40}, {1760, 140} };
const Nota IPTAL_SES[]  = { {1760, 70}, {0, 30}, {1319, 90} };
const Nota ISTASYON_SES[] = { {1047, 60} };

const Nota* calanSes = nullptr;
int  sesUzunluk = 0, sesAdim = 0;
unsigned long sesAdimBaslangic = 0;

void buzzerSustur() {
  noTone(PIN_BUZZER);
  pinMode(PIN_BUZZER, INPUT);   // boşta pini serbest bırak: modül akım çekmez
}

void sesCal(const Nota* ses, int uzunluk) {
  if (!SES_ACIK) return;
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
  mpuYaz(0x6B, 0x00);   // uykudan çıkar
  mpuYaz(0x1A, 0x03);   // alçak geçiren filtre
  mpuYaz(0x1C, 0x00);   // ±2g
  return true;
}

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

void yonGuncelle() {
  Yon y = yonOku();
  unsigned long simdi = millis();
  if (y != adayYon) { adayYon = y; adayBaslangic = simdi; return; }
  if (y == BELIRSIZ || y == onayliYon) return;
  if (simdi - adayBaslangic < ONAY_MS) return;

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
  if (DEBUG) Serial.println("Pil kritik, uyuyorum. Istasyona konunca uyanirim.");
  delay(100);
  // 20 saniyede bir uyanip istasyonda mi diye bakar (her kartta calisir)
  esp_sleep_enable_timer_wakeup(UYKU_KONTROL_SN * 1000000ULL);
  esp_deep_sleep_start();
}

void pilGuncelle() {
  float v = pilOku();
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

// ---------------- IŞIK ----------------
Renk olcekle(Renk c, float k) { return { c.r * k, c.g * k, c.b * k }; }

Renk hedefRenk() {
  unsigned long simdi = millis();

  if (mod == ISTASYON) {
    unsigned long t = simdi - istasyonGiris;           // istasyona konunca 2 kısa yeşil
    if (t < 150 || (t > 300 && t < 450)) return YESIL;
    return SIYAH;
  }

  if (mod == CAGRI) {
    unsigned long periyot = (simdi - cagriBaslangic > GECIKME_MS) ? 1000 : 2500;
    float faz   = (simdi % periyot) / (float)periyot;
    float nefes = 0.55 + 0.45 * (0.5 - 0.5 * cos(2 * PI * faz));
    return olcekle(KIRMIZI, nefes);
  }

  if (pilZayif) {
    unsigned long t = simdi % 10000;
    if (t < 150 || (t > 300 && t < 450)) return olcekle(SICAK, 0.25);
  }
  return SICAK;
}

void ciz() {
  Renk h = hedefRenk();
  float hiz = (mod == ISTASYON) ? 0.6 : 0.15;   // istasyonda hızlı geçiş
  mevcut.r += (h.r - mevcut.r) * hiz;
  mevcut.g += (h.g - mevcut.g) * hiz;
  mevcut.b += (h.b - mevcut.b) * hiz;
  uint32_t c = serit.Color((uint8_t)mevcut.r, (uint8_t)mevcut.g, (uint8_t)mevcut.b);
  for (int i = 0; i < LED_SAYISI; i++) serit.setPixelColor(i, c);
  serit.show();
}

void hataGoster() {   // sensör yoksa turuncu yanıp söner
  while (true) {
    serit.fill(serit.Color(60, 20, 0)); serit.show(); delay(300);
    serit.clear();                      serit.show(); delay(700);
  }
}

// ---------------- ANA ----------------
void setup() {
  // Pil bittigi icin uyuyorduk: istasyonda degilse LED yakmadan geri uyu
  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER &&
      analogReadMilliVolts(PIN_ISTASYON) < ISTASYON_MV) {
    esp_sleep_enable_timer_wakeup(UYKU_KONTROL_SN * 1000000ULL);
    esp_deep_sleep_start();
  }
  if (DEBUG) { Serial.begin(115200); delay(500); }
  buzzerSustur();

  serit.begin();
  serit.setBrightness(255);
  serit.clear();
  serit.show();

  Wire.begin(PIN_SDA, PIN_SCL);
  if (!mpuBaslat()) {
    if (DEBUG) Serial.println("MPU6050 bulunamadi! Kablolari kontrol et.");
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

  if (DEBUG && simdi - sonDebug >= 500) {
    sonDebug = simdi;
    Serial.print("Z: "); Serial.print(sonZ, 2);
    Serial.print("  istasyon mV: "); Serial.print(analogReadMilliVolts(PIN_ISTASYON));
    Serial.print("  mod: ");
    Serial.println(mod == CAGRI ? "CAGRI" : (mod == ISTASYON ? "ISTASYON" : "NORMAL"));
  }
}
