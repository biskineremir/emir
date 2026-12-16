// Yazılım güncelleme (Bluetooth veya Wi-Fi) + istek üzerine açılan Wi-Fi erişim noktası
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

extern volatile bool     ota_aktif;
extern volatile uint32_t ota_alinan, ota_toplam;
extern volatile bool     ota_tamam_yeniden_baslat;   // Wi-Fi ile yükleme bitti -> ana döngü yeniden başlatır

bool      ota_baslat(uint32_t boyut);
bool      ota_yaz(const void *veri, size_t n);
esp_err_t ota_bitir(void);
void      ota_iptal(void);
void      ota_gecerli_isaretle(void);   // yeni yazılım sağlıklı açıldı: geri dönüşü iptal et

// Wi-Fi: sadece hızlı güncelleme için. ~80-100 mA çeker, 5 dk işlem yoksa kendiliğinden kapanır.
esp_err_t wifi_ap_baslat(const char *ssid, const char *sifre);
void      wifi_ap_durdur(void);
bool      wifi_acik(void);
uint32_t  wifi_son_islem(void);
