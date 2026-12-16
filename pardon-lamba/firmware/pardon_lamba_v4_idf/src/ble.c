#include "ble.h"
#include <string.h>
#include "esp_log.h"
#include "freertos/semphr.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "donanim.h"
#include "ota_wifi.h"

static const char *TAG = "ble";

// UUID'ler: 7a6b000X-5c1e-4b8e-9f3a-2d1c0e7f9a10 (NimBLE'da bayt sırası ters yazılır)
#define PARDON_UUID(x) BLE_UUID128_INIT(0x10, 0x9a, 0x7f, 0x0e, 0x1c, 0x2d, 0x3a, 0x9f, \
                                        0x8e, 0x4b, 0x1e, 0x5c, x, 0x00, 0x6b, 0x7a)
static const ble_uuid128_t U_SERVIS = PARDON_UUID(0x01);
static const ble_uuid128_t U_AYAR   = PARDON_UUID(0x02);   // oku/yaz
static const ble_uuid128_t U_DURUM  = PARDON_UUID(0x03);   // oku/bildirim
static const ble_uuid128_t U_KOMUT  = PARDON_UUID(0x04);   // yaz/bildirim
static const ble_uuid128_t U_OTA    = PARDON_UUID(0x05);   // yaz

QueueHandle_t ble_kuyruk;
volatile bool ble_hazir = false, ble_bagli = false, ble_yeni_baglanti = false, ble_kopma = false;
volatile uint32_t ble_son_etkilesim = 0;

static uint16_t h_ayar, h_durum, h_komut, h_ota;
static uint16_t baglanti = BLE_HS_CONN_HANDLE_NONE;
static uint8_t  adres_turu;
static char     isim[32] = "Pardon";
static char     ayar_metni[200] = "", durum_metni[128] = "";
static SemaphoreHandle_t kilit;

static int erisim(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        xSemaphoreTake(kilit, portMAX_DELAY);
        const char *s = (attr == h_ayar) ? ayar_metni : durum_metni;
        int rc = os_mbuf_append(ctxt->om, s, strlen(s));
        xSemaphoreGive(kilit);
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;

    ble_son_etkilesim = millis();
    uint16_t n = OS_MBUF_PKTLEN(ctxt->om);
    if (attr == h_ota) {                       // güncelleme verisi doğrudan flash'a
        static uint8_t tampon[512];
        if (n > sizeof(tampon)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        ble_hs_mbuf_to_flat(ctxt->om, tampon, sizeof(tampon), &n);
        return ota_yaz(tampon, n) ? 0 : BLE_ATT_ERR_UNLIKELY;
    }
    ble_mesaj_t m;
    m.tur = (attr == h_ayar) ? 1 : 2;
    ble_hs_mbuf_to_flat(ctxt->om, m.veri, sizeof(m.veri) - 1, &n);
    m.veri[n] = 0;
    xQueueSend(ble_kuyruk, &m, 0);             // işlem ana döngüde -> animasyon takılmaz
    return 0;
}

static const struct ble_gatt_svc_def servisler[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &U_SERVIS.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            { .uuid = &U_AYAR.u,  .access_cb = erisim, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE,  .val_handle = &h_ayar },
            { .uuid = &U_DURUM.u, .access_cb = erisim, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &h_durum },
            { .uuid = &U_KOMUT.u, .access_cb = erisim, .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_NOTIFY, .val_handle = &h_komut },
            { .uuid = &U_OTA.u,   .access_cb = erisim, .flags = BLE_GATT_CHR_F_WRITE,  .val_handle = &h_ota },
            { 0 },
        },
    },
    { 0 },
};

static int gap_olay(struct ble_gap_event *e, void *arg) {
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status == 0) {
            baglanti = e->connect.conn_handle;
            ble_bagli = true;
            ble_yeni_baglanti = true;
            struct ble_gap_upd_params p = {           // 15-30 ms (iOS uyumlu)
                .itvl_min = 12, .itvl_max = 24, .latency = 0, .supervision_timeout = 400 };
            ble_gap_update_params(baglanti, &p);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        baglanti = BLE_HS_CONN_HANDLE_NONE;
        ble_bagli = false;
        ble_kopma = true;
        break;
    default:
        break;
    }
    return 0;
}

static void senkron(void) {
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &adres_turu);
    ble_hazir = true;
    ESP_LOGI(TAG, "Bluetooth hazir");
}

static void sifirlandi(int sebep) { ble_hazir = false; ESP_LOGW(TAG, "Bluetooth sifirlandi: %d", sebep); }

static void host_gorevi(void *arg) {
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_baslat(const char *ad) {
    kilit = xSemaphoreCreateMutex();
    ble_kuyruk = xQueueCreate(8, sizeof(ble_mesaj_t));
    strlcpy(isim, ad, sizeof(isim));
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = senkron;
    ble_hs_cfg.reset_cb = sifirlandi;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_svc_gap_device_name_set(isim);
    ble_gatts_count_cfg(servisler);
    ble_gatts_add_svcs(servisler);
    nimble_port_freertos_init(host_gorevi);
}

void ble_isim_degistir(const char *ad) {
    strlcpy(isim, ad, sizeof(isim));
    ble_svc_gap_device_name_set(isim);
    if (ble_gap_adv_active()) { ble_gap_adv_stop(); ble_reklam(true); }   // yeni adla tekrar başlat
}

void ble_reklam(bool acik) {
    if (!ble_hazir) return;
    bool aktif = ble_gap_adv_active();
    if (!acik) { if (aktif) ble_gap_adv_stop(); return; }
    if (aktif || ble_bagli) return;

    struct ble_hs_adv_fields f = { 0 };
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids128 = &U_SERVIS;
    f.num_uuids128 = 1;
    f.uuids128_is_complete = 1;
    ble_gap_adv_set_fields(&f);

    struct ble_hs_adv_fields t = { 0 };          // isim tarama cevabında (31 bayta sığsın)
    t.name = (uint8_t *)isim;
    t.name_len = strlen(isim);
    t.name_is_complete = 1;
    ble_gap_adv_rsp_set_fields(&t);

    struct ble_gap_adv_params p = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = 800,                         // x0,625 ms = 500 ms
        .itvl_max = 960,
    };
    int rc = ble_gap_adv_start(adres_turu, NULL, BLE_HS_FOREVER, &p, gap_olay, NULL);
    if (rc) ESP_LOGW(TAG, "Reklam baslamadi: %d", rc);
}

bool ble_reklamda(void) { return ble_hazir && ble_gap_adv_active(); }

void ble_baglantiyi_kes(void) {
    if (baglanti != BLE_HS_CONN_HANDLE_NONE) ble_gap_terminate(baglanti, BLE_ERR_REM_USER_CONN_TERM);
}

static void bildir(uint16_t h, const char *s) {
    if (baglanti == BLE_HS_CONN_HANDLE_NONE) return;
    struct os_mbuf *om = ble_hs_mbuf_from_flat(s, strlen(s));
    if (om) ble_gatts_notify_custom(baglanti, h, om);
}

void ble_cevap(const char *s) {
    ESP_LOGI(TAG, "> %s", s);
    bildir(h_komut, s);
}

void ble_durum_ayarla(const char *s, bool bildirim) {
    xSemaphoreTake(kilit, portMAX_DELAY);
    strlcpy(durum_metni, s, sizeof(durum_metni));
    xSemaphoreGive(kilit);
    if (bildirim) bildir(h_durum, s);
}

void ble_ayar_ayarla(const char *s) {
    xSemaphoreTake(kilit, portMAX_DELAY);
    strlcpy(ayar_metni, s, sizeof(ayar_metni));
    xSemaphoreGive(kilit);
}
