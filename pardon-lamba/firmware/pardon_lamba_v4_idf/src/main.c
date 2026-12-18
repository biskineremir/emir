/*
  Pardon Lambası - v4 (ESP-IDF, Arduino yok)
  -------------------------------------------
  v2'nin davranışı aynen korunur:
    - Lamba dik  -> sıcak ışık
    - Lamba ters -> ONAY süresi sabit kalırsa kırmızı "nefes" + yükselen iki nota
    - Geri dik   -> sıcak ışık + inen iki nota
    - Çağrı GECIKME süresinden uzunsa nefes hızlanır
    - İstasyona konunca -> 2 kısa yeşil, ışık kapanır, şarj olur
    - Pil azalınca her 10 sn'de iki kısa göz kırpma; pil kritikse derin uyku
  Eklenenler:
    - Bluetooth (NimBLE) ile ayar; ayarlar NVS'te kalıcı
    - Uygulamadan KAPAT -> uyku: ışık, ses ve sensör kapalı, sadece Bluetooth açık.
      Açmak yalnızca uygulamadan (AC komutu) ya da pili söküp takarak.
    - Güncelleme: Bluetooth ile (yavaş, uygulamadan) veya Wi-Fi ile (hızlı, Safari'den)
    - Yeni yazılım açılamazsa bootloader eski yazılıma geri döner (rollback)
*/
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "esp_task_wdt.h"
#include "esp_random.h"
#include "donanim.h"
#include "ayarlar.h"
#include "ble.h"
#include "ota_wifi.h"
#include "surum.h"

static const char *TAG = "pardon";

// ---------------- SABİT AYARLAR (telefondan değişmez) ----------------
#define SIMETRIK_MOD   false   // true: her çevirme durumu değiştirir
#define DEBUG          true    // her 0,5 sn durum satırı (FT232 seri ekranı)

#define ISTASYON_ONAY_MS   500
#define ESIK_G             0.6f
#define HAREKET_G          0.25f
#define PIL_UYARI          3.45f
#define PIL_NORMAL         3.60f
#define PIL_KRITIK         3.25f
#define PIL_OLCUM_YOK      2.50f    // bunun altı "ölçüm yok" sayılır (Li-ion bu kadar düşükken kart zaten çalışmaz)
#define UYKU_KONTROL_SN    20       // pil bitince kaç sn'de bir istasyon kontrolü
#define ISTASYON_MV        1500     // GPIO1'de bu kadar mV varsa altta 5 V var

#define OTA_MIN_PIL        3.50f    // bunun altında (istasyonda değilse) güncelleme başlamaz
#define SAGLIK_SURE_MS     30000    // güncellemeden sonra bu sürede sağlıklı açılmazsa eski yazılıma dön

#define ACILIS_REKLAM_MS   (3UL * 60 * 1000)   // açılışta Bluetooth görünür
#define HAREKET_REKLAM_MS  (3UL * 60 * 1000)   // 3x çevirme sonrası görünür
#define KOPMA_SONRASI_MS   (60UL * 1000)
#define BOSTA_KES_MS       (10UL * 60 * 1000)
#define WIFI_BOSTA_MS      (5UL * 60 * 1000)
#define KOMB_SURE_MS       8000
#define KOMB_KARARLI_MS    150

typedef struct { float r, g, b; } renk_t;
static const renk_t YESIL = { 0, 80, 10 };
static const renk_t MAVI  = { 0, 30, 120 };
static const renk_t SIYAH = { 0, 0, 0 };

static renk_t sicak_renk(void) {
    float k = ayar.sariParlak / 255.0f;
    return (renk_t){ ayar.sariR * k, ayar.sariG * k, ayar.sariB * k };
}
static renk_t kirmizi_renk(void) { return (renk_t){ ayar.kirmiziParlak, 0, 0 }; }
static renk_t olcekle(renk_t c, float k) { return (renk_t){ c.r * k, c.g * k, c.b * k }; }

// ---------------- DURUM ----------------
typedef enum { DIK, TERS, BELIRSIZ } yon_t;
typedef enum { NORMAL, CAGRI, ISTASYON } mod_t;

static mod_t mod = NORMAL, yon_modu = NORMAL;
static yon_t onayli_yon = BELIRSIZ, aday_yon = BELIRSIZ;
static uint32_t aday_bas = 0, cagri_bas = 0, istasyon_giris = 0;
static bool istasyon_ham = false;
static uint32_t istasyon_degisim = 0;
static bool pil_zayif = false, mpu_yok = false;
static int kritik_sayac = 0;
static float son_pil_v = -1, son_z = 0;
static renk_t mevcut = { 0, 0, 0 };
static uint32_t son_sensor = 0, son_cizim = 0, son_pil = 0, son_debug = 0, son_istasyon = 0;

static uint32_t isaret_bas = 0, isaret_sure = 0;
static renk_t isaret_renk;
static void isaret_ver(renk_t r, uint32_t sure) { isaret_renk = r; isaret_bas = millis(); isaret_sure = sure; }
static bool isaret_suruyor(void) { return millis() - isaret_bas < isaret_sure; }

// Derin uykuda kaybolmayan değişkenler
RTC_DATA_ATTR static uint8_t uyku_nedeni = 0;       // 0 yok, 1 pil kritik

static bool kapali = false;                          // uygulamadan uykuya alındı (Bluetooth açık)
static const char *reset_adi = "?";

// ---------------- SES ----------------
typedef struct { int frekans; int sure; } nota_t;   // frekans 0 = sessizlik
static const nota_t CAGRI_SES[]    = { {1319, 90}, {0, 40}, {1760, 140} };
static const nota_t IPTAL_SES[]    = { {1760, 70}, {0, 30}, {1319, 90} };
static const nota_t ISTASYON_SES[] = { {1047, 60} };
static const nota_t BLE_SES[]      = { {2093, 40}, {0, 40}, {2093, 40}, {0, 40}, {2093, 40} };
static const nota_t BUL_SES[]      = { {1568, 80}, {0, 80}, {1568, 80} };
#define SES(x) x, (int)(sizeof(x) / sizeof(x[0]))

static const nota_t *calan = NULL;
static int ses_uzunluk = 0, ses_adim = 0;
static uint32_t ses_adim_bas = 0;

static void ses_cal(const nota_t *ses, int uzunluk) {
    if (!ayar.ses) return;
    calan = ses; ses_uzunluk = uzunluk; ses_adim = 0; ses_adim_bas = millis();
    buzzer_ton(ses[0].frekans);
}

static void ses_guncelle(void) {
    if (!calan) return;
    if (millis() - ses_adim_bas < (uint32_t)calan[ses_adim].sure) return;
    if (++ses_adim >= ses_uzunluk) { calan = NULL; buzzer_sustur(); return; }
    ses_adim_bas = millis();
    buzzer_ton(calan[ses_adim].frekans);
}

// ---------------- YÖN ----------------
static yon_t yon_hesapla(float ax, float ay, float az) {
    // Kalibrasyonda kaydedilen "dik" yönüne göre: +1 tam dik, -1 tam ters (sensör nasıl takılmış olursa olsun)
    float d = (ax * ayar.kalX + ay * ayar.kalY + az * ayar.kalZ) / 10000.0f;
    son_z = d;
    float b = sqrtf(ax * ax + ay * ay + az * az);
    if (fabsf(b - 1.0f) > HAREKET_G) return BELIRSIZ;
    if (d >  ESIK_G) return DIK;
    if (d < -ESIK_G) return TERS;
    return BELIRSIZ;
}

static yon_t yon_oku(void) {
    float ax, ay, az;
    if (!mpu_ivme(&ax, &ay, &az)) return BELIRSIZ;
    return yon_hesapla(ax, ay, az);
}

static void yon_modu_degistir(mod_t yeni) {
    if (yeni == yon_modu) return;
    yon_modu = yeni;
    if (mod == ISTASYON) return;              // istasyondayken sadece hatırla
    mod = yeni;
    if (mod == CAGRI) { cagri_bas = millis(); ses_cal(SES(CAGRI_SES)); }
    else ses_cal(SES(IPTAL_SES));
    ESP_LOGI(TAG, "%s", mod == CAGRI ? ">> CAGRI" : ">> NORMAL");
}

// 3 kısa ters çevirme -> Bluetooth 3 dk görünür (her biri ONAY süresinden kısa: çağrı başlamaz)
static uint32_t hareket_reklam_bitis = 0;
static yon_t komb_yon = BELIRSIZ, komb_aday = BELIRSIZ;
static uint32_t komb_aday_bas = 0, komb_ters_bas = 0, komb_zaman[3];
static int komb_say = 0;

static void kombinasyon_kontrol(yon_t y, uint32_t simdi) {
    if (y != komb_aday) { komb_aday = y; komb_aday_bas = simdi; return; }
    if (y == BELIRSIZ || y == komb_yon) return;
    if (simdi - komb_aday_bas < KOMB_KARARLI_MS) return;
    yon_t eski = komb_yon;
    komb_yon = y;
    if (y == TERS) { komb_ters_bas = komb_aday_bas; return; }
    if (eski != TERS || mod != NORMAL) return;
    if (komb_aday_bas - komb_ters_bas >= ayar.onayMs) { komb_say = 0; return; }

    if (komb_say < 3) komb_zaman[komb_say++] = simdi;
    else { komb_zaman[0] = komb_zaman[1]; komb_zaman[1] = komb_zaman[2]; komb_zaman[2] = simdi; }
    if (komb_say == 3 && komb_zaman[2] - komb_zaman[0] <= KOMB_SURE_MS) {
        komb_say = 0;
        hareket_reklam_bitis = simdi + HAREKET_REKLAM_MS;
        isaret_ver(MAVI, 1200);
        ses_cal(SES(BLE_SES));
        ESP_LOGI(TAG, ">> Bluetooth 3 dk gorunur (hareket)");
    }
}

static void yon_guncelle(void) {
    yon_t y = yon_oku();
    uint32_t simdi = millis();
    kombinasyon_kontrol(y, simdi);
    if (y != aday_yon) { aday_yon = y; aday_bas = simdi; return; }
    if (y == BELIRSIZ || y == onayli_yon) return;
    if (simdi - aday_bas < ayar.onayMs) return;
    yon_t eski = onayli_yon;
    onayli_yon = y;
    if (SIMETRIK_MOD) { if (eski != BELIRSIZ) yon_modu_degistir(yon_modu == NORMAL ? CAGRI : NORMAL); }
    else yon_modu_degistir(y == TERS ? CAGRI : NORMAL);
}

// ---------------- İSTASYON ----------------
static void istasyon_guncelle(void) {
    bool var = istasyon_mv() > ISTASYON_MV;
    uint32_t simdi = millis();
    if (var != istasyon_ham) { istasyon_ham = var; istasyon_degisim = simdi; return; }
    if (simdi - istasyon_degisim < ISTASYON_ONAY_MS) return;
    if (var && mod != ISTASYON) {
        mod = ISTASYON;
        istasyon_giris = simdi;
        ses_cal(SES(ISTASYON_SES));
        ESP_LOGI(TAG, ">> ISTASYON (sarj)");
    } else if (!var && mod == ISTASYON) {
        mod = yon_modu;
        if (mod == CAGRI) cagri_bas = simdi;
        ESP_LOGI(TAG, ">> istasyondan alindi");
    }
}

// ---------------- UYKU ----------------
static void uyu(uint8_t neden, uint32_t ms) {
    if (ble_hazir) ota_gecerli_isaretle();   // uykudan dönüşte "açılamadı" sanılmasın
    uyku_nedeni = neden;
    esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
    esp_deep_sleep_start();
}

static void led_sondur(void) { led_doldur(MAX_LED, 0, 0, 0); led_goster(ayar.ledSayisi); }

static void pil_kritik_uyku(void) {
    led_sondur();
    buzzer_sustur();
    mpu_uyut();
    ESP_LOGW(TAG, "Pil kritik, uyuyorum. Istasyona konunca uyanirim.");
    vTaskDelay(pdMS_TO_TICKS(100));
    uyu(1, UYKU_KONTROL_SN * 1000);
}

// Uygulamadan "uyku": ışık, ses ve sensör kapanır; Bluetooth görünür kalır ki uygulamadan açılabilsin.
static void kapali_moda_gec(void) {
    if (kapali) return;
    ESP_LOGI(TAG, ">> UYKU (kapali). Acmak icin uygulamadan 'Ac'.");
    for (int i = 20; i >= 0; i--) {               // yavaşça sön
        float k = i / 20.0f;
        led_doldur(ayar.ledSayisi, mevcut.r * k, mevcut.g * k, mevcut.b * k);
        led_goster(ayar.ledSayisi);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    led_sondur();
    mevcut = SIYAH;
    calan = NULL;
    buzzer_sustur();
    if (!mpu_yok) mpu_uyut();
    kapali = true;
}

static void kapali_moddan_cik(void) {
    if (!kapali) return;
    kapali = false;
    if (!mpu_yok) mpu_uyandir();
    // Yön takibini sıfırla: lamba o an nasıl duruyorsa oradan devam eder (ters duruyorsa çağrı başlar)
    onayli_yon = aday_yon = komb_yon = komb_aday = BELIRSIZ;
    yon_modu = NORMAL;
    if (mod != ISTASYON) mod = NORMAL;
    isaret_ver(YESIL, 600);
    ses_cal(SES(ISTASYON_SES));
    ESP_LOGI(TAG, ">> ACILDI");
}

// Uykudan uyandıysak LED/Bluetooth açmadan kısa kontrol; gerekmiyorsa hemen geri uyu (~birkaç ms)
static void erken_uyanma_kontrolu(void) {
    if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_TIMER) return;
    adc_baslat();
    bool istasyonda = istasyon_mv() >= ISTASYON_MV;
    if (uyku_nedeni == 1 && !istasyonda) uyu(1, UYKU_KONTROL_SN * 1000);
}

// ---------------- PİL ----------------
static float pil_oku(void) {
    int toplam = 0;
    for (int i = 0; i < 8; i++) toplam += pil_mv();
    return (toplam / 8.0f) * 2.0f / 1000.0f * (ayar.pilKal / 10000.0f);   // kalibrasyon çarpanı
}

static void pil_guncelle(void) {
    // Bölücü sökülmüşse (ya da okunan değer bir Li-ion için imkânsız derecede düşükse)
    // pil ölçülemiyor demektir: uyarı ve kritik uyku devre dışı, uygulamada pil "yok" görünür.
    // Uygulamadan kapatıldıysa da aynı yol: hiç ölçme (pull-down testi de yapılmaz)
    float v = (ayar.pilOlcum && pil_bolucu_var()) ? pil_oku() : 0;
    if (v < PIL_OLCUM_YOK) {
        if (son_pil_v != 0) ESP_LOGW(TAG, "Pil olcumu yok (%s) - pil korumasi kapali",
                                     ayar.pilOlcum ? "bolucu takili degil" : "uygulamadan kapatildi");
        son_pil_v = 0; kritik_sayac = 0; pil_zayif = false; ota_pil_yetersiz = false;
        return;
    }
    son_pil_v = v;
    ESP_LOGI(TAG, "Pil: %.2f V", v);
    ota_pil_yetersiz = (v < OTA_MIN_PIL && mod != ISTASYON);
    bool guncelleme = ota_aktif || wifi_acik();          // güncelleme sürerken asla uyuma
    if (v < PIL_KRITIK && mod != ISTASYON && !guncelleme) { if (++kritik_sayac >= 3) pil_kritik_uyku(); }
    else kritik_sayac = 0;
    if (v < PIL_UYARI)  pil_zayif = true;
    if (v > PIL_NORMAL) pil_zayif = false;
}

// ---------------- IŞIK ----------------
static renk_t hedef_renk(void) {
    uint32_t simdi = millis();
    if (isaret_suruyor()) return (((simdi - isaret_bas) / 200) % 2 == 0) ? isaret_renk : SIYAH;
    if (mod == ISTASYON) {
        uint32_t t = simdi - istasyon_giris;
        if (t < 150 || (t > 300 && t < 450)) return YESIL;
        return SIYAH;
    }
    if (mod == CAGRI) {
        uint32_t periyot = (simdi - cagri_bas > ayar.gecikmeMs) ? 1000 : 2500;
        float faz = (simdi % periyot) / (float)periyot;
        float nefes = 0.55f + 0.45f * (0.5f - 0.5f * cosf(2 * M_PI * faz));
        return olcekle(kirmizi_renk(), nefes);
    }
    renk_t s = sicak_renk();
    if (pil_zayif) {
        uint32_t t = simdi % 10000;
        if (t < 150 || (t > 300 && t < 450)) return olcekle(s, 0.25f);
    }
    return s;
}

// ---------------- IŞIK EFEKTLERİ (sadece normal sarı ışıkta) ----------------
#define CUBUK_LED 8                                  // her çubukta 8 LED
static float efekt_agirlik = 0;                      // 0 = düz, 1 = efekt tam; geçişler yumuşak olsun
static float mum_seviye[MAX_LED], mum_hedef[MAX_LED], parilti[MAX_LED];
static float mum_genel = 1, mum_genel_hedef = 1;
static uint32_t dizilim_test_bitis = 0;

static float rastgele(void) { return (esp_random() & 0xFFFF) / 65535.0f; }

// i. LED'in hangi çubukta (0..) ve hangi yükseklikte (0 = alt, 1 = üst) olduğu
static void led_konum(int i, int *cubuk, float *h) {
    int c = i / CUBUK_LED, k = i % CUBUK_LED;
    bool ters = (ayar.dizilim == 2) || (ayar.dizilim == 1 && (c % 2 == 1));
    if (ters) k = CUBUK_LED - 1 - k;
    *cubuk = c;
    *h = k / (float)(CUBUK_LED - 1);
}

static uint8_t sinirla255(float v) { return v <= 0 ? 0 : (v >= 255 ? 255 : (uint8_t)(v + 0.5f)); }

// Efekt: temel rengi (r,g,b) her LED için çarpan ve küçük renk kaymasıyla değiştirir
static void efekt_ciz(float r, float g, float b, float w) {
    int n = ayar.ledSayisi;
    int cubuk_sayisi = (n + CUBUK_LED - 1) / CUBUK_LED;
    uint32_t t = millis();
    float hiz = ayar.efektHiz / 5.0f;                // 1 = normal (5)
    float faz = t / 1000.0f * hiz;                    // saniye x hız

    if (ayar.efekt == 1) {                            // MUM: ortak alev titremesi + her LED'e küçük oynama
        if (rastgele() < 0.08f * hiz) mum_genel_hedef = 0.80f + 0.20f * rastgele();
        if (rastgele() < 0.004f * hiz) mum_genel_hedef = 0.60f;          // arada bir "nefes alan" alev
        mum_genel += (mum_genel_hedef - mum_genel) * 0.25f;
    }
    for (int i = 0; i < n; i++) {
        int c; float h; led_konum(i, &c, &h);
        float f = 1, rk = 1, gk = 1, bk = 1, beyaz = 0;
        switch (ayar.efekt) {
        case 1:   // mum
            if (mum_hedef[i] == 0) mum_hedef[i] = mum_seviye[i] = 1;
            if (rastgele() < 0.10f * hiz) mum_hedef[i] = 0.85f + 0.15f * rastgele();
            mum_seviye[i] += (mum_hedef[i] - mum_seviye[i]) * 0.3f;
            f = mum_genel * mum_seviye[i];
            gk = 0.85f + 0.15f * f;                   // sönükken daha kırmızımsı (gerçek alev gibi)
            bk = 0.6f + 0.4f * f;
            break;
        case 2:   // degrade: altta koyu turuncu, üstte açık sarı
            f  = 0.65f + 0.35f * h;
            gk = 0.55f + 0.55f * h;
            bk = 0.30f + 0.90f * h;
            break;
        case 3:   // nefes: 8 sn'de bir (hız 5) hafif parlayıp söner
            f = 0.65f + 0.35f * (0.5f - 0.5f * cosf(2 * M_PI * faz / 8.0f));
            break;
        case 4: { // dönen dalga: parlak bölge çubuklar arasında döner
            float a = cosf(2 * M_PI * ((float)c / cubuk_sayisi - faz / 6.0f));
            a = a > 0 ? a * a : 0;
            f = 0.35f + 0.65f * a;
            break; }
        case 5: { // yukarı akış: dalgalar alttan yukarı akar
            float a = 0.5f + 0.5f * sinf(2 * M_PI * (h * 0.8f - faz / 3.0f));
            f = 0.40f + 0.60f * a;
            break; }
        case 6:   // pırıltı: rastgele LED'ler kısa süre parlayıp beyazlaşır
            if (rastgele() < 0.004f * hiz) parilti[i] = 1;
            parilti[i] *= 0.90f;
            f = 0.65f + 0.35f * parilti[i];
            beyaz = parilti[i] * 0.5f;
            break;
        default: break;
        }
        // Ağırlıkla düz ışıkla karıştır (çağrıya geçişte efekt yumuşakça kaybolur)
        f  = 1 + (f  - 1) * w;
        rk = 1 + (rk - 1) * w; gk = 1 + (gk - 1) * w; bk = 1 + (bk - 1) * w;
        float tepe = (r > g ? (r > b ? r : b) : (g > b ? g : b));
        float bw = beyaz * w * tepe;
        led_piksel(i, sinirla255(r * f * rk + bw), sinirla255(g * f * gk + bw * 0.8f), sinirla255(b * f * bk + bw * 0.5f));
    }
    led_goster(n);
}

static void dizilim_testi_ciz(void) {             // her çubukta: en alt yeşil, en üst kırmızı
    for (int i = 0; i < ayar.ledSayisi; i++) {
        int c; float h; led_konum(i, &c, &h);
        if (h < 0.01f)      led_piksel(i, 0, 60, 0);
        else if (h > 0.99f) led_piksel(i, 60, 0, 0);
        else                led_piksel(i, 0, 0, 4);
    }
    led_goster(ayar.ledSayisi);
}

static void ciz(void) {
    if (ota_aktif && ota_toplam > 0) {                // güncelleme: mavi ilerleme çubuğu
        int dolu = (int)((uint64_t)ota_alinan * ayar.ledSayisi / ota_toplam);
        for (int i = 0; i < ayar.ledSayisi; i++) led_piksel(i, 0, i <= dolu ? 10 : 0, i <= dolu ? 40 : 0);
        led_goster(ayar.ledSayisi);
        return;
    }
    if ((int32_t)(dizilim_test_bitis - millis()) > 0) { dizilim_testi_ciz(); return; }
    renk_t h = hedef_renk();
    float hiz = (mod == ISTASYON || isaret_suruyor()) ? 0.6f : 0.15f;
    mevcut.r += (h.r - mevcut.r) * hiz;
    mevcut.g += (h.g - mevcut.g) * hiz;
    mevcut.b += (h.b - mevcut.b) * hiz;
    float hedef_w = (ayar.efekt != 0 && mod == NORMAL && !isaret_suruyor()) ? 1.0f : 0.0f;
    efekt_agirlik += (hedef_w - efekt_agirlik) * 0.05f;
    if (efekt_agirlik > 0.005f) { efekt_ciz(mevcut.r, mevcut.g, mevcut.b, efekt_agirlik); return; }
    led_doldur(ayar.ledSayisi, (uint8_t)mevcut.r, (uint8_t)mevcut.g, (uint8_t)mevcut.b);
    led_goster(ayar.ledSayisi);
}

// ---------------- BLUETOOTH KOMUTLARI ----------------
static bool yetkili = false;
static int yanlis_pin = 0;
static bool kayit_bekliyor = false;
static uint32_t kayit_zamani = 0, son_durum = 0, son_reklam_kontrol = 0;
static uint32_t yeniden_zamani = 0, kapat_zamani = 0;
static bool gecerli_isaretlendi = false;

static const char *mod_adi(void) {
    if (kapali) return "KAPALI";
    return mod == CAGRI ? "CAGRI" : (mod == ISTASYON ? "ISTASYON" : "NORMAL");
}

static void ble_isim_yap(char *b, size_t n) {
    snprintf(b, n, "Pardon %s", ayar.ad);
    b[29] = 0;                                         // reklam paketine sığsın
}

static void ayar_metnini_guncelle(void) {
    char b[200];
    ayar_metne(b, sizeof(b));
    ble_ayar_ayarla(b);
}

static void durum_gonder(bool bildir) {
    char b[160];
    snprintf(b, sizeof(b), "pil=%.2f;mod=%s;ist=%d;z=%.2f;ota=%lu/%lu;wifi=%d;rst=%s",
             son_pil_v, mod_adi(), mod == ISTASYON, son_z,
             (unsigned long)ota_alinan, (unsigned long)ota_toplam, wifi_acik(), reset_adi);
    ble_durum_ayarla(b, bildir);
}

static void ayar_uygula(char *metin) {
    ayarlar_t y = ayar;
    const char *hata = ayar_ayristir(metin, &y);
    if (hata) { char c[64]; snprintf(c, sizeof(c), "HATA:%s", hata); ble_cevap(c); return; }
    if (y.ledSayisi < ayar.ledSayisi) {                // fazla LED'leri söndür
        led_doldur(MAX_LED, 0, 0, 0);
        led_goster(ayar.ledSayisi);
    }
    bool ad_degisti = strcmp(y.ad, ayar.ad) != 0;
    bool pil_degisti = y.pilOlcum != ayar.pilOlcum;
    ayar = y;                                          // ana döngüde atanır -> animasyonla çakışmaz
    if (pil_degisti) { pil_guncelle(); durum_gonder(true); }
    if (ad_degisti) { char i[32]; ble_isim_yap(i, sizeof(i)); ble_isim_degistir(i); }
    ayar_metnini_guncelle();
    kayit_bekliyor = true;                             // flash'a yazmayı ertele (art arda değişimler)
    kayit_zamani = millis() + 1500;
    ble_cevap("OK:AYAR");
}

static void komut_isle(const char *k) {
    if (!strncmp(k, "PIN:", 4)) {
        if (!strcmp(k + 4, ayar.pin)) { yetkili = true; yanlis_pin = 0; ble_cevap("OK:PIN"); }
        else { ble_cevap("HATA:PIN"); if (++yanlis_pin >= 5) ble_baglantiyi_kes(); }
        return;
    }
    if (!yetkili) { ble_cevap("HATA:ONCE PIN"); return; }

    if (!strcmp(k, "BUL")) {
        isaret_ver(MAVI, 3000);
        ses_cal(SES(BUL_SES));
        ble_cevap("OK:BUL");
    } else if (!strcmp(k, "KAPAT")) {
        ble_cevap("OK:KAPAT");
        kapat_zamani = millis() + 600;                 // cevap telefona ulaşsın
    } else if (!strcmp(k, "AC")) {
        kapat_zamani = 0;
        kapali_moddan_cik();
        ble_cevap("OK:AC");
        durum_gonder(true);
    } else if (!strcmp(k, "DIZILIM_TEST")) {           // 4 sn: her çubuğun altı yeşil, üstü kırmızı
        if (kapali) { ble_cevap("HATA:LAMBA UYKUDA - once uyandir"); return; }
        dizilim_test_bitis = millis() + 4000;
        ble_cevap("OK:DIZILIM_TEST");
    } else if (!strcmp(k, "KALIBRE")) {                // lamba dik ve hareketsizken: bu yön "dik" olsun
        if (mpu_yok) { ble_cevap("HATA:SENSOR YOK"); return; }
        if (kapali)  { ble_cevap("HATA:LAMBA UYKUDA - once uyandir"); return; }
        float sx = 0, sy = 0, sz = 0, mn = 9, mx = 0, ax, ay, az;
        int n = 0;
        for (int i = 0; i < 25; i++) {                 // ~0,5 sn ortalama
            if (mpu_ivme(&ax, &ay, &az)) {
                float b = sqrtf(ax * ax + ay * ay + az * az);
                if (b < mn) mn = b;
                if (b > mx) mx = b;
                sx += ax; sy += ay; sz += az; n++;
            }
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        float u = sqrtf(sx * sx + sy * sy + sz * sz) / (n ? n : 1);
        if (n < 20 || mx - mn > 0.08f || u < 0.85f || u > 1.15f) { ble_cevap("HATA:KIPIRDADI - lamba dururken tekrar dene"); return; }
        float l = sqrtf(sx * sx + sy * sy + sz * sz);
        ayar.kalX = (int16_t)lroundf(sx / l * 10000.0f);
        ayar.kalY = (int16_t)lroundf(sy / l * 10000.0f);
        ayar.kalZ = (int16_t)lroundf(sz / l * 10000.0f);
        ayar_kaydet();
        // Yön takibini sıfırla: şu anki duruş "dik" -> sarı devam eder
        onayli_yon = aday_yon = komb_yon = komb_aday = BELIRSIZ;
        if (mod == CAGRI) { mod = NORMAL; yon_modu = NORMAL; }
        isaret_ver(YESIL, 800);
        ses_cal(SES(ISTASYON_SES));
        ESP_LOGI(TAG, "Kalibrasyon: dik = (%d, %d, %d)", ayar.kalX, ayar.kalY, ayar.kalZ);
        ble_cevap("OK:KALIBRE");
    } else if (!strncmp(k, "PILKAL:", 7)) {            // multimetrede ölçülen gerçek pil voltajı (V); 0 = sıfırla
        float gercek = strtof(k + 7, NULL);
        if (gercek == 0) { ayar.pilKal = 10000; }
        else {
            if (son_pil_v <= 0) { ble_cevap("HATA:PIL OLCULMUYOR (bolucu takili degil)"); return; }
            float ham = son_pil_v / (ayar.pilKal / 10000.0f);
            float c = gercek / ham;
            if (c < 0.85f || c > 1.15f) { ble_cevap("HATA:FARK COK BUYUK - kablolamayi kontrol et"); return; }
            ayar.pilKal = (uint16_t)(c * 10000.0f + 0.5f);
        }
        kayit_bekliyor = true; kayit_zamani = millis() + 300;
        pil_guncelle();
        char c[48]; snprintf(c, sizeof(c), "OK:PILKAL %.2f V", son_pil_v); ble_cevap(c);
        durum_gonder(true);
    } else if (!strcmp(k, "YENIDEN")) {
        ble_cevap("OK:YENIDEN");
        yeniden_zamani = millis() + 600;
    } else if (!strcmp(k, "VARSAYILAN")) {
        char m[160];
        snprintf(m, sizeof(m), "sr=%u;sg=%u;sb=%u;sp=%u;kp=%u;ses=%u;onay=%u;gec=%lu;led=%u",
                 VARSAYILAN.sariR, VARSAYILAN.sariG, VARSAYILAN.sariB, VARSAYILAN.sariParlak,
                 VARSAYILAN.kirmiziParlak, VARSAYILAN.ses, VARSAYILAN.onayMs,
                 (unsigned long)(VARSAYILAN.gecikmeMs / 1000), VARSAYILAN.ledSayisi);
        snprintf(m + strlen(m), sizeof(m) - strlen(m), ";ef=%u;eh=%u", VARSAYILAN.efekt, VARSAYILAN.efektHiz);
        ayar_uygula(m);
    } else if (!strncmp(k, "OTA:", 4)) {
        ota_iptal();
        if (ota_baslat(strtoul(k + 4, NULL, 10))) ble_cevap("OTA_HAZIR");
        else { char c[80]; snprintf(c, sizeof(c), "HATA:%s", ota_hata); ble_cevap(c); }
    } else if (!strcmp(k, "OTA_BITIR")) {
        esp_err_t e = ota_bitir();
        if (e == ESP_OK) { ble_cevap("OTA_TAMAM"); yeniden_zamani = millis() + 1500; }
        else { char c[64]; snprintf(c, sizeof(c), "HATA:OTA_BITIR %s", esp_err_to_name(e)); ble_cevap(c); }
    } else if (!strcmp(k, "OTA_IPTAL")) {
        ota_iptal();
        char c[80]; snprintf(c, sizeof(c), "OK:OTA_IPTAL %s", ota_hata); ble_cevap(c);
    } else if (!strcmp(k, "WIFI")) {                   // hızlı güncelleme için Wi-Fi aç
        char ssid[32], sifre[20], c[120];
        snprintf(ssid, sizeof(ssid), "Pardon-%s", ayar.ad);
        snprintf(sifre, sizeof(sifre), "pardon%s", ayar.pin);   // WPA2 için en az 8 karakter
        esp_err_t we = wifi_ap_baslat(ssid, sifre);
        if (we == ESP_OK) {
            snprintf(c, sizeof(c), "WIFI:%s|%s|http://192.168.4.1", ssid, sifre);
            ble_cevap(c);
        } else { snprintf(c, sizeof(c), "HATA:WIFI %s", esp_err_to_name(we)); ble_cevap(c); }
    } else if (!strcmp(k, "WIFI_KAPAT")) {
        wifi_ap_durdur();
        ble_cevap("OK:WIFI_KAPAT");
    } else {
        ble_cevap("HATA:BILINMEYEN KOMUT");
    }
}

static bool reklam_gerekli(uint32_t simdi) {
    if (mpu_yok) return true;                                      // arıza: güncelleme yapılabilsin
    if (kapali) return true;                                       // uykuda: uygulamadan açılabilsin
    if (simdi < ACILIS_REKLAM_MS) return true;                     // açılıştan sonra 3 dk
    if (mod == ISTASYON) return true;                              // şarj olurken
    if ((int32_t)(hareket_reklam_bitis - simdi) > 0) return true;  // 3x çevirme
    return false;
}

static void iletisim_gorevi(uint32_t simdi) {
    if (ble_yeni_baglanti) {
        ble_yeni_baglanti = false;
        yetkili = false; yanlis_pin = 0;
        ble_son_etkilesim = simdi;
        ESP_LOGI(TAG, "BLE baglandi");
        durum_gonder(true);
    }
    if (ble_kopma) {
        ble_kopma = false;
        yetkili = false;
        if (ota_aktif && !wifi_acik()) ota_iptal();
        if ((int32_t)(hareket_reklam_bitis - simdi) < (int32_t)KOPMA_SONRASI_MS)
            hareket_reklam_bitis = simdi + KOPMA_SONRASI_MS;
        ESP_LOGI(TAG, "BLE baglanti koptu");
    }

    ble_mesaj_t m;
    while (xQueueReceive(ble_kuyruk, &m, 0) == pdTRUE) {
        if (m.tur == 2) komut_isle(m.veri);
        else if (!yetkili) ble_cevap("HATA:ONCE PIN");
        else ayar_uygula(m.veri);
    }

    if (simdi - son_reklam_kontrol >= 250) {
        son_reklam_kontrol = simdi;
        bool istenen = reklam_gerekli(simdi) && !ble_bagli;
        if (istenen != ble_reklamda()) {
            ble_reklam(istenen);
            ESP_LOGI(TAG, "BLE reklam %s", istenen ? "acik" : "kapali");
        }
    }

    if (ble_bagli && !ota_aktif && simdi - ble_son_etkilesim > BOSTA_KES_MS) ble_baglantiyi_kes();
    if (ble_bagli && simdi - son_durum >= (ota_aktif ? 1000 : 2000)) { son_durum = simdi; durum_gonder(true); }
    if (wifi_acik() && !ota_aktif && simdi - wifi_son_islem() > WIFI_BOSTA_MS) wifi_ap_durdur();

    // Yeni yazılım: Bluetooth hazır ve 5 sn sorunsuz çalıştıysa kalıcı yap
    // Güncellemeden sonra 30 sn içinde Bluetooth hazır olmadıysa yeni yazılım sağlıksız: eskisine dön
    if (!gecerli_isaretlendi && ble_hazir && simdi > 5000) { ota_gecerli_isaretle(); gecerli_isaretlendi = true; }
    if (!gecerli_isaretlendi && simdi > SAGLIK_SURE_MS && ota_dogrulama_bekliyor()) ota_geri_don();

    if (kayit_bekliyor && (int32_t)(simdi - kayit_zamani) >= 0) { kayit_bekliyor = false; ayar_kaydet(); }
    if (ota_tamam_yeniden_baslat && !yeniden_zamani) yeniden_zamani = simdi + 1500;
    if (kapat_zamani && (int32_t)(simdi - kapat_zamani) >= 0) {
        kapat_zamani = 0;
        if (kayit_bekliyor) { kayit_bekliyor = false; ayar_kaydet(); }
        kapali_moda_gec();
    }
    if (yeniden_zamani && (int32_t)(simdi - yeniden_zamani) >= 0) {
        if (kayit_bekliyor) ayar_kaydet();
        esp_restart();
    }
}

static void hata_goster(void) {   // sensör yoksa turuncu yanıp söner; Bluetooth açık kalır
    while (true) {
        led_doldur(ayar.ledSayisi, 60, 20, 0); led_goster(ayar.ledSayisi);
        for (int i = 0; i < 30; i++) { iletisim_gorevi(millis()); esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(10)); }
        led_sondur();
        for (int i = 0; i < 70; i++) { iletisim_gorevi(millis()); esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(10)); }
    }
}

static const char *reset_nedeni_adi(esp_reset_reason_t r) {
    switch (r) {
    case ESP_RST_POWERON:   return "guc verildi";
    case ESP_RST_SW:        return "yazilimla";
    case ESP_RST_PANIC:     return "COKME";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "TAKILMA (bekci)";
    case ESP_RST_DEEPSLEEP: return "uykudan";
    case ESP_RST_BROWNOUT:  return "VOLTAJ DUSTU";
    case ESP_RST_EXT:       return "reset pini";
    default:                return "diger";
    }
}

// ---------------- ANA ----------------
void app_main(void) {
    erken_uyanma_kontrolu();                 // gerekmiyorsa burada geri uyur
    uyku_nedeni = 0;
    reset_adi = reset_nedeni_adi(esp_reset_reason());

    adc_baslat();
    buzzer_sustur();
    ayar_nvs_baslat();
    ayar_yukle();
    ESP_LOGI(TAG, "Pardon Lambasi v%s - %s (acilis nedeni: %s)", FW_SURUM, ayar.ad, reset_adi);

    led_baslat();
    led_sondur();

    char isim[32];
    ble_isim_yap(isim, sizeof(isim));
    ble_baslat(isim);
    ayar_metnini_guncelle();
    durum_gonder(false);

    esp_task_wdt_add(NULL);                  // ana döngü 5 sn takılırsa kart kendini yeniden başlatır
    if (!mpu_baslat()) {
        ESP_LOGE(TAG, "MPU6050 bulunamadi! Kablolari kontrol et.");
        mpu_yok = true;
        hata_goster();
    }
    pil_guncelle();
    ESP_LOGI(TAG, "Lamba hazir.");

    while (true) {
        uint32_t simdi = millis();
        if (!kapali) {
            if (simdi - son_sensor   >= 50) { son_sensor   = simdi; yon_guncelle(); }
            if (simdi - son_istasyon >= 50) { son_istasyon = simdi; istasyon_guncelle(); }
        }
        if (simdi - son_cizim >= 20) {
            son_cizim = simdi;
            static bool ota_cizildi = false;
            if (!kapali) ciz();
            else if (ota_aktif) { ciz(); ota_cizildi = true; }        // uykudayken de ilerleme görünsün
            else if (ota_cizildi) { led_sondur(); ota_cizildi = false; }
        }
        if (simdi - son_pil      >= 30000) { son_pil      = simdi; pil_guncelle(); }
        ses_guncelle();
        iletisim_gorevi(simdi);

        if (DEBUG && simdi - son_debug >= 500) {
            son_debug = simdi;
            printf("Dik: %.2f  istasyon mV: %d  mod: %s  BLE: %s%s\n", son_z, istasyon_mv(), mod_adi(),
                   ble_bagli ? "bagli" : (ble_reklamda() ? "gorunur" : "kapali"),
                   wifi_acik() ? "  WIFI: acik" : "");
        }
        esp_task_wdt_reset();
        vTaskDelay(kapali && !ota_aktif ? pdMS_TO_TICKS(20) : 1);   // uykuda daha seyrek dön: daha az akım
    }
}
