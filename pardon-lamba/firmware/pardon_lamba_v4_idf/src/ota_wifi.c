#include "ota_wifi.h"
#include <string.h>
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_app_desc.h"
#include "esp_app_format.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "donanim.h"

static const char *TAG = "ota";

volatile bool     ota_aktif = false;
volatile uint32_t ota_alinan = 0, ota_toplam = 0;
volatile bool     ota_tamam_yeniden_baslat = false;
volatile bool     ota_pil_yetersiz = false;
const char       *ota_hata = "";

static esp_ota_handle_t       ota_h;
static const esp_partition_t *ota_bolum;

// ================= ORTAK OTA =================
bool ota_baslat(uint32_t boyut) {
    if (ota_aktif) { ota_hata = "baska guncelleme suruyor"; return false; }
    if (ota_pil_yetersiz) { ota_hata = "PIL DUSUK - once sarj et"; return false; }
    ota_bolum = esp_ota_get_next_update_partition(NULL);
    if (!ota_bolum || boyut == 0 || boyut > ota_bolum->size) { ota_hata = "dosya boyutu uygun degil"; return false; }
    // Sıralı yazma: bölüm baştan silinmez, parça parça silinir -> uzun takılma olmaz
    if (esp_ota_begin(ota_bolum, OTA_WITH_SEQUENTIAL_WRITES, &ota_h) != ESP_OK) { ota_hata = "flash hazirlanamadi"; return false; }
    ota_toplam = boyut;
    ota_alinan = 0;
    ota_aktif = true;
    ota_hata = "";
    ESP_LOGI(TAG, "Guncelleme basladi: %lu bayt -> %s", (unsigned long)boyut, ota_bolum->label);
    return true;
}

// İlk parçadaki imaj başlığına bakıp yanlış dosyayı hemen reddet (2 dk yükledikten sonra değil).
//  0: 0xE9 | 12-13: çip kimliği | 32: uygulama açıklaması sihirli sayısı | 48: sürüm | 80: proje adı
static bool baslik_uygun(const uint8_t *d, size_t n) {
    if (n < 112) return true;                          // parça çok küçük: kontrolü esp_ota_end'e bırak
    if (d[0] != ESP_IMAGE_HEADER_MAGIC) { ota_hata = "bu bir yazilim dosyasi degil"; return false; }
    uint16_t cip = d[12] | (d[13] << 8);
    if (cip != CONFIG_IDF_FIRMWARE_CHIP_ID) { ota_hata = "baska bir cip icin derlenmis"; return false; }
    uint32_t sihir; memcpy(&sihir, d + 32, 4);
    if (sihir != ESP_APP_DESC_MAGIC_WORD) { ota_hata = "ilk_yukleme dosyasi secilmis, guncelleme dosyasini sec"; return false; }
    char proje[33] = {0}, surum[33] = {0};
    memcpy(proje, d + 80, 32); memcpy(surum, d + 48, 32);
    if (strcmp(proje, esp_app_get_description()->project_name) != 0) { ota_hata = "baska bir urunun yazilimi"; return false; }
    ESP_LOGI(TAG, "Gelen yazilim: %s %s", proje, surum);
    return true;
}

bool ota_yaz(const void *veri, size_t n) {
    if (!ota_aktif) return false;
    if (ota_alinan == 0 && !baslik_uygun(veri, n)) { ESP_LOGW(TAG, "Reddedildi: %s", ota_hata); ota_iptal(); return false; }
    if (ota_alinan + n > ota_toplam || esp_ota_write(ota_h, veri, n) != ESP_OK) {
        ota_hata = "yazma hatasi";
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

bool ota_dogrulama_bekliyor(void) {
    esp_ota_img_states_t d;
    return esp_ota_get_state_partition(esp_ota_get_running_partition(), &d) == ESP_OK && d == ESP_OTA_IMG_PENDING_VERIFY;
}

void ota_geri_don(void) {
    ESP_LOGE(TAG, "Yeni yazilim saglikli acilmadi, eski yazilima donuluyor");
    esp_ota_mark_app_invalid_rollback_and_reboot();   // dönmez (geri dönülecek yazılım varsa)
}

// ================= WI-FI ERİŞİM NOKTASI + WEB SAYFASI =================
static bool          acik = false;
static httpd_handle_t sunucu = NULL;
static esp_netif_t  *ap_netif = NULL;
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
"<p>1) <b>Dosya sec</b> &rarr; Dosyalar'dan <b>pardon_v4_guncelleme.bin</b><br>2) <b>Yukle</b>'ye bas, %100 olana kadar bekle.</p>"
"<input id=f type=file><button id=b>Yukle</button><progress id=p value=0 max=1></progress><p id=y></p>"
"<script>"
"b.onclick=async()=>{const d=f.files[0];if(!d)return;"
"const ilk=new Uint8Array(await d.slice(0,36).arrayBuffer());"
"if(ilk[0]!=0xE9){y.textContent='Bu dosya yazilim dosyasi degil.';return}"
"if(ilk[32]!=0x32||ilk[33]!=0x54||ilk[34]!=0xCD||ilk[35]!=0xAB){y.textContent='Bu ilk_yukleme dosyasi. guncelleme dosyasini sec.';return}"
"b.disabled=true;const x=new XMLHttpRequest();x.open('POST','/guncelle');"
"x.upload.onprogress=e=>{p.value=e.loaded/e.total;y.textContent='%'+(100*e.loaded/e.total|0)};"
"x.onload=()=>{y.textContent=x.status==200?'Tamam! Lamba yeniden basliyor.':'Hata: '+x.responseText;b.disabled=false};"
"x.onerror=()=>{y.textContent='Baglanti hatasi';b.disabled=false};x.send(d)}"
"</script></body></html>";

// Telefonların "bu Wi-Fi'de internet var mı" kontrolleri. "Var" cevabı verirsek iPhone ağda kalır,
// "İnternet yok" deyip ağdan çıkmaz ve açılır pencere göstermez.
static esp_err_t sayfa_get(httpd_req_t *r) {
    son_islem = millis();
    const char *u = r->uri;
    if (strstr(u, "hotspot-detect") || strstr(u, "/library/test/success")) {   // Apple
        httpd_resp_set_type(r, "text/html");
        return httpd_resp_sendstr(r, "<HTML><HEAD><TITLE>Success</TITLE></HEAD><BODY>Success</BODY></HTML>");
    }
    if (strstr(u, "generate_204") || strstr(u, "gen_204")) {                     // Android
        httpd_resp_set_status(r, "204 No Content");
        return httpd_resp_send(r, NULL, 0);
    }
    if (strstr(u, "connecttest.txt")) return httpd_resp_sendstr(r, "Microsoft Connect Test");   // Windows
    if (strstr(u, "ncsi.txt"))        return httpd_resp_sendstr(r, "Microsoft NCSI");
    if (strstr(u, "favicon"))         { httpd_resp_set_status(r, "204 No Content"); return httpd_resp_send(r, NULL, 0); }
    httpd_resp_set_type(r, "text/html; charset=utf-8");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_send(r, SAYFA, HTTPD_RESP_USE_STRLEN);
}

// ---- Küçük DNS sunucusu: her ada lambanın adresini (192.168.4.1) söyler ----
static volatile bool dns_calisiyor = false;
static TaskHandle_t  dns_gorev = NULL;

static void dns_dongu(void *arg) {
    int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY) };
    if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
        ESP_LOGW(TAG, "DNS baslatilamadi");
        if (s >= 0) close(s);
        dns_gorev = NULL; vTaskDelete(NULL); return;
    }
    struct timeval to = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof(to));
    esp_netif_ip_info_t ip = { 0 };
    esp_netif_get_ip_info(ap_netif, &ip);
    uint8_t b[512];
    while (dns_calisiyor) {
        struct sockaddr_in kim; socklen_t kl = sizeof(kim);
        int n = recvfrom(s, b, sizeof(b) - 16, 0, (struct sockaddr *)&kim, &kl);
        if (n < 12) continue;
        if (b[2] & 0x80) continue;                          // cevap paketi: yok say
        if (((b[4] << 8) | b[5]) != 1) continue;            // tek soru bekliyoruz
        int i = 12;
        while (i < n && b[i]) i += b[i] + 1;               // soru adını atla
        if (i + 5 > n) continue;
        uint16_t tur = (b[i + 1] << 8) | b[i + 2];
        int son = i + 5;                                    // sorunun sonu (tür + sınıf dahil)
        b[2] = 0x81; b[3] = 0x80;                           // cevap, özyinelemeli, hata yok
        b[6] = 0; b[7] = (tur == 1) ? 1 : 0;                // A sorusuna 1 cevap, diğerlerine 0
        b[8] = b[9] = b[10] = b[11] = 0;
        int m = son;
        if (tur == 1) {
            const uint8_t cevap[] = { 0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4 };
            memcpy(b + m, cevap, sizeof(cevap)); m += sizeof(cevap);
            memcpy(b + m, &ip.ip.addr, 4); m += 4;
        }
        sendto(s, b, m, 0, (struct sockaddr *)&kim, kl);
    }
    close(s);
    dns_gorev = NULL;
    vTaskDelete(NULL);
}

static esp_err_t guncelle_post(httpd_req_t *r) {
    son_islem = millis();
    if (!ota_baslat(r->content_len)) {
        httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, ota_hata);
        return ESP_FAIL;
    }
    static char tampon[2048];
    int kalan = r->content_len;
    while (kalan > 0) {
        int n = httpd_req_recv(r, tampon, kalan < (int)sizeof(tampon) ? kalan : (int)sizeof(tampon));
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0 || !ota_yaz(tampon, n)) {
            ota_iptal();
            httpd_resp_send_err(r, HTTPD_500_INTERNAL_SERVER_ERROR, *ota_hata ? ota_hata : "Baglanti hatasi");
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
        ap_netif = esp_netif_create_default_wifi_ap();
        ilk = false;
    }
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t e = esp_wifi_init(&ic);
    if (e != ESP_OK) { ESP_LOGE(TAG, "Wi-Fi init hatasi: %s", esp_err_to_name(e)); return e; }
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
    if (e != ESP_OK) { ESP_LOGE(TAG, "Wi-Fi baslatilamadi: %s", esp_err_to_name(e)); esp_wifi_deinit(); return e; }
    // ESP32-C3 SuperMini kartlarında yüksek verici gücünde Wi-Fi ağı çoğu zaman hiç görünmez (kart/anten
    // tasarımı); bilinen çözüm gücü ~8,5 dBm'ye indirmek. Telefon lambanın yanında olduğu için yeter,
    // ayrıca pilde anlık akımı da düşürür. 34 x 0,25 dBm = 8,5 dBm.
    esp_wifi_set_max_tx_power(34);

    esp_log_level_set("httpd_uri", ESP_LOG_ERROR);     // yönlendirilen istekler log'u doldurmasın
    esp_log_level_set("httpd_txrx", ESP_LOG_ERROR);
    esp_log_level_set("httpd_parse", ESP_LOG_ERROR);
    httpd_config_t hc = HTTPD_DEFAULT_CONFIG();
    hc.stack_size = 6144;
    hc.recv_wait_timeout = 10;
    hc.max_open_sockets = 5;                       // + DNS soketi: lwIP soket sınırına sığsın
    hc.lru_purge_enable = true;                    // iPhone çok bağlantı açar: eskisini kapat, yenisini kabul et
    hc.uri_match_fn = httpd_uri_match_wildcard;    // her adres güncelleme sayfasını açsın
    if (httpd_start(&sunucu, &hc) == ESP_OK) {
        httpd_uri_t b = { .uri = "/guncelle", .method = HTTP_POST, .handler = guncelle_post };
        httpd_uri_t a = { .uri = "/*", .method = HTTP_GET, .handler = sayfa_get };
        httpd_register_uri_handler(sunucu, &b);
        httpd_register_uri_handler(sunucu, &a);
    } else ESP_LOGE(TAG, "Web sunucusu baslatilamadi");
    dns_calisiyor = true;
    if (!dns_gorev) xTaskCreate(dns_dongu, "dns", 3072, NULL, 4, &dns_gorev);
    acik = true;
    son_islem = millis();
    ESP_LOGI(TAG, "Wi-Fi acik: %s  ->  http://192.168.4.1", ssid);
    return ESP_OK;
}

void wifi_ap_durdur(void) {
    if (!acik) return;
    dns_calisiyor = false;                         // DNS görevi en geç 1 sn'de kendini kapatır
    if (sunucu) { httpd_stop(sunucu); sunucu = NULL; }
    esp_wifi_stop();
    esp_wifi_deinit();
    acik = false;
    ESP_LOGI(TAG, "Wi-Fi kapandi");
}
