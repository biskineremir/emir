#include "ota_wifi.h"
#include <string.h>
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "donanim.h"

static const char *TAG = "ota";

volatile bool     ota_aktif = false;
volatile uint32_t ota_alinan = 0, ota_toplam = 0;
volatile bool     ota_tamam_yeniden_baslat = false;

static esp_ota_handle_t       ota_h;
static const esp_partition_t *ota_bolum;

// ================= ORTAK OTA =================
bool ota_baslat(uint32_t boyut) {
    if (ota_aktif) return false;
    ota_bolum = esp_ota_get_next_update_partition(NULL);
    if (!ota_bolum || boyut == 0 || boyut > ota_bolum->size) return false;
    // Sıralı yazma: bölüm baştan silinmez, parça parça silinir -> uzun takılma olmaz
    if (esp_ota_begin(ota_bolum, OTA_WITH_SEQUENTIAL_WRITES, &ota_h) != ESP_OK) return false;
    ota_toplam = boyut;
    ota_alinan = 0;
    ota_aktif = true;
    ESP_LOGI(TAG, "Guncelleme basladi: %lu bayt -> %s", (unsigned long)boyut, ota_bolum->label);
    return true;
}

bool ota_yaz(const void *veri, size_t n) {
    if (!ota_aktif) return false;
    if (ota_alinan + n > ota_toplam || esp_ota_write(ota_h, veri, n) != ESP_OK) {
        ota_iptal();
        return false;
    }
    ota_alinan += n;
    return true;
}

esp_err_t ota_bitir(void) {
    if (!ota_aktif) return ESP_ERR_INVALID_STATE;
    if (ota_alinan != ota_toplam) { ota_iptal(); return ESP_ERR_INVALID_SIZE; }
    ota_aktif = false;
    esp_err_t e = esp_ota_end(ota_h);                 // imzayı / bütünlüğü kontrol eder
    if (e == ESP_OK) e = esp_ota_set_boot_partition(ota_bolum);
    ESP_LOGI(TAG, "Guncelleme bitti: %s", esp_err_to_name(e));
    return e;
}

void ota_iptal(void) {
    if (ota_aktif) esp_ota_abort(ota_h);
    ota_aktif = false;
}

void ota_gecerli_isaretle(void) {
    esp_ota_img_states_t d;
    const esp_partition_t *calisan = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(calisan, &d) == ESP_OK && d == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI(TAG, "Yeni yazilim saglam, kalici yapildi");
    }
}

// ================= WI-FI ERİŞİM NOKTASI + WEB SAYFASI =================
static bool          acik = false;
static httpd_handle_t sunucu = NULL;
static volatile uint32_t son_islem = 0;

bool     wifi_acik(void)      { return acik; }
uint32_t wifi_son_islem(void) { return son_islem; }

static const char SAYFA[] =
"<!DOCTYPE html><html lang=tr><head><meta charset=utf-8>"
"<meta name=viewport content='width=device-width,initial-scale=1'><title>Pardon guncelleme</title>"
"<style>body{font:17px -apple-system,system-ui,sans-serif;max-width:480px;margin:24px auto;padding:0 16px}"
"button{font:inherit;font-weight:600;width:100%;padding:14px;border:0;border-radius:12px;background:#c2410c;color:#fff;margin-top:14px}"
"progress{width:100%;height:16px;margin-top:14px}</style></head><body>"
"<h2>Pardon Lambasi &ndash; yazilim guncelleme</h2>"
"<p>.bin dosyasini sec (<b>pardon_v4_guncelleme.bin</b>).</p>"
"<input id=f type=file accept=.bin><button id=b>Yukle</button><progress id=p value=0 max=1></progress><p id=y></p>"
"<script>"
"b.onclick=async()=>{const d=f.files[0];if(!d)return;"
"const ilk=new Uint8Array(await d.slice(0,1).arrayBuffer());"
"if(ilk[0]!=0xE9){y.textContent='Bu dosya uygulama dosyasi degil.';return}"
"b.disabled=true;const x=new XMLHttpRequest();x.open('POST','/guncelle');"
"x.upload.onprogress=e=>{p.value=e.loaded/e.total;y.textContent='%'+(100*e.loaded/e.total|0)};"
"x.onload=()=>{y.textContent=x.status==200?'Tamam! Lamba yeniden basliyor.':'Hata: '+x.responseText;b.disabled=false};"
"x.onerror=()=>{y.textContent='Baglanti hatasi';b.disabled=false};x.send(d)}"
"</script></body></html>";

static esp_err_t sayfa_get(httpd_req_t *r) {
    son_islem = millis();
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    return httpd_resp_send(r, SAYFA, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t guncelle_post(httpd_req_t *r) {
    son_islem = millis();
    if (!ota_baslat(r->content_len)) {
        httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Baslatilamadi (dosya cok buyuk ya da baska guncelleme suruyor)");
        return ESP_FAIL;
    }
    static char tampon[2048];
    int kalan = r->content_len;
    while (kalan > 0) {
        int n = httpd_req_recv(r, tampon, kalan < (int)sizeof(tampon) ? kalan : (int)sizeof(tampon));
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0 || !ota_yaz(tampon, n)) {
            ota_iptal();
            httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, "Yazma hatasi");
            return ESP_FAIL;
        }
        kalan -= n;
        son_islem = millis();
    }
    esp_err_t e = ota_bitir();
    if (e != ESP_OK) {
        httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, esp_err_to_name(e));
        return ESP_FAIL;
    }
    httpd_resp_sendstr(r, "OK");
    ota_tamam_yeniden_baslat = true;
    return ESP_OK;
}

esp_err_t wifi_ap_baslat(const char *ssid, const char *sifre) {
    if (acik) return ESP_OK;
    static bool ilk = true;
    if (ilk) {
        ESP_ERROR_CHECK(esp_netif_init());
        ESP_ERROR_CHECK(esp_event_loop_create_default());
        esp_netif_create_default_wifi_ap();
        ilk = false;
    }
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t e = esp_wifi_init(&ic);
    if (e != ESP_OK) return e;
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    wifi_config_t w = { 0 };
    strlcpy((char *)w.ap.ssid, ssid, sizeof(w.ap.ssid));
    w.ap.ssid_len = strlen((char *)w.ap.ssid);
    strlcpy((char *)w.ap.password, sifre, sizeof(w.ap.password));
    w.ap.channel = 6;
    w.ap.max_connection = 2;
    w.ap.authmode = WIFI_AUTH_WPA2_PSK;
    esp_wifi_set_mode(WIFI_MODE_AP);
    esp_wifi_set_config(WIFI_IF_AP, &w);
    e = esp_wifi_start();
    if (e != ESP_OK) { esp_wifi_deinit(); return e; }

    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.stack_size = 6144;
    hc.recv_wait_timeout = 10;
    if (httpd_start(&sunucu, &hc) == ESP_OK) {
        httpd_uri_t a = { .uri = "/", .method = HTTP_GET, .handler = sayfa_get };
        httpd_uri_t b = { .uri = "/guncelle", .method = HTTP_POST, .handler = guncelle_post };
        httpd_register_uri_handler(sunucu, &a);
        httpd_register_uri_handler(sunucu, &b);
    }
    acik = true;
    son_islem = millis();
    ESP_LOGI(TAG, "Wi-Fi acik: %s  ->  http://192.168.4.1", ssid);
    return ESP_OK;
}

void wifi_ap_durdur(void) {
    if (!acik) return;
    if (sunucu) { httpd_stop(sunucu); sunucu = NULL; }
    esp_wifi_stop();
    esp_wifi_deinit();
    acik = false;
    ESP_LOGI(TAG, "Wi-Fi kapandi");
}
