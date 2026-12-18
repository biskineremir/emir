#include "ayarlar.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "surum.h"

static const char *TAG = "ayar";

// v2 ile aynı sonuç: (255,98,17) x 60/255 = (60, 23, 4)
const ayarlar_t VARSAYILAN = { 255, 98, 17, 60, 255, true, 1500, 180000, 16, "Masa 1", "1234", true, 10000, 0, 0, 10000, 0, 5, 0 };
ayarlar_t ayar;

#define SINIRLA(x, a, b) ((x) < (a) ? (a) : ((x) > (b) ? (b) : (x)))

void ayar_nvs_baslat(void) {
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
}

void ayar_dogrula(ayarlar_t *a) {
    a->ledSayisi = SINIRLA(a->ledSayisi, 1, 64);
    a->onayMs    = SINIRLA(a->onayMs, 300, 10000);
    a->gecikmeMs = SINIRLA(a->gecikmeMs, 10000UL, 3600000UL);
    a->pilKal    = SINIRLA(a->pilKal, 8500, 11500);
    a->efekt     = SINIRLA(a->efekt, 0, 6);
    a->efektHiz  = SINIRLA(a->efektHiz, 1, 10);
    a->dizilim   = SINIRLA(a->dizilim, 0, 2);
    {   // kalibrasyon vektörü birim uzunlukta olmalı; değilse varsayılana (Z yukarı) dön
        float u = sqrtf((float)a->kalX * a->kalX + (float)a->kalY * a->kalY + (float)a->kalZ * a->kalZ) / 10000.0f;
        if (u < 0.9f || u > 1.1f) { a->kalX = 0; a->kalY = 0; a->kalZ = 10000; }
    }
    a->ad[sizeof(a->ad) - 1] = 0;
    a->pin[sizeof(a->pin) - 1] = 0;
    if (strlen(a->pin) < 4) strcpy(a->pin, VARSAYILAN.pin);
    if (strlen(a->ad) == 0) strcpy(a->ad, VARSAYILAN.ad);
}

void ayar_yukle(void) {
    ayar = VARSAYILAN;
    nvs_handle_t h;
    if (nvs_open("pardon", NVS_READONLY, &h) != ESP_OK) {   // ilk açılış: varsayılanlar
        ESP_LOGI(TAG, "Kayitli ayar yok, varsayilanlar kullaniliyor");
        return;
    }
    uint8_t b;
    nvs_get_u8(h, "sr", &ayar.sariR);
    nvs_get_u8(h, "sg", &ayar.sariG);
    nvs_get_u8(h, "sb", &ayar.sariB);
    nvs_get_u8(h, "sp", &ayar.sariParlak);
    nvs_get_u8(h, "kp", &ayar.kirmiziParlak);
    if (nvs_get_u8(h, "ses", &b) == ESP_OK) ayar.ses = b;
    nvs_get_u16(h, "onay", &ayar.onayMs);
    nvs_get_u32(h, "gec", &ayar.gecikmeMs);
    nvs_get_u8(h, "led", &ayar.ledSayisi);
    nvs_get_u16(h, "pk", &ayar.pilKal);
    nvs_get_i16(h, "kx", &ayar.kalX);
    nvs_get_i16(h, "ky", &ayar.kalY);
    nvs_get_i16(h, "kz", &ayar.kalZ);
    nvs_get_u8(h, "ef", &ayar.efekt);
    nvs_get_u8(h, "eh", &ayar.efektHiz);
    nvs_get_u8(h, "dz", &ayar.dizilim);
    if (nvs_get_u8(h, "po", &b) == ESP_OK) ayar.pilOlcum = b;
    size_t n = sizeof(ayar.ad);
    if (nvs_get_str(h, "ad", ayar.ad, &n) != ESP_OK) strcpy(ayar.ad, VARSAYILAN.ad);
    n = sizeof(ayar.pin);
    if (nvs_get_str(h, "pin", ayar.pin, &n) != ESP_OK) strcpy(ayar.pin, VARSAYILAN.pin);
    nvs_close(h);
    ayar_dogrula(&ayar);
}

void ayar_kaydet(void) {
    nvs_handle_t h;
    if (nvs_open("pardon", NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, "sr", ayar.sariR);
    nvs_set_u8(h, "sg", ayar.sariG);
    nvs_set_u8(h, "sb", ayar.sariB);
    nvs_set_u8(h, "sp", ayar.sariParlak);
    nvs_set_u8(h, "kp", ayar.kirmiziParlak);
    nvs_set_u8(h, "ses", ayar.ses ? 1 : 0);
    nvs_set_u16(h, "onay", ayar.onayMs);
    nvs_set_u32(h, "gec", ayar.gecikmeMs);
    nvs_set_u8(h, "led", ayar.ledSayisi);
    nvs_set_u16(h, "pk", ayar.pilKal);
    nvs_set_i16(h, "kx", ayar.kalX);
    nvs_set_i16(h, "ky", ayar.kalY);
    nvs_set_i16(h, "kz", ayar.kalZ);
    nvs_set_u8(h, "ef", ayar.efekt);
    nvs_set_u8(h, "eh", ayar.efektHiz);
    nvs_set_u8(h, "dz", ayar.dizilim);
    nvs_set_u8(h, "po", ayar.pilOlcum ? 1 : 0);
    nvs_set_str(h, "ad", ayar.ad);
    nvs_set_str(h, "pin", ayar.pin);
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "Ayarlar kaydedildi");
}

const char *ayar_ayristir(char *metin, ayarlar_t *y) {
    char *kalan = NULL;
    for (char *parca = strtok_r(metin, ";", &kalan); parca; parca = strtok_r(NULL, ";", &kalan)) {
        char *esit = strchr(parca, '=');
        if (!esit) continue;
        *esit = 0;
        const char *k = parca, *v = esit + 1;
        long n = atol(v);
        if      (!strcmp(k, "sr"))   y->sariR = SINIRLA(n, 0, 255);
        else if (!strcmp(k, "sg"))   y->sariG = SINIRLA(n, 0, 255);
        else if (!strcmp(k, "sb"))   y->sariB = SINIRLA(n, 0, 255);
        else if (!strcmp(k, "sp"))   y->sariParlak = SINIRLA(n, 0, 255);
        else if (!strcmp(k, "kp"))   y->kirmiziParlak = SINIRLA(n, 0, 255);
        else if (!strcmp(k, "ses"))  y->ses = (n != 0);
        else if (!strcmp(k, "po"))   y->pilOlcum = (n != 0);
        else if (!strcmp(k, "ef"))   y->efekt = SINIRLA(n, 0, 6);
        else if (!strcmp(k, "eh"))   y->efektHiz = SINIRLA(n, 1, 10);
        else if (!strcmp(k, "dz"))   y->dizilim = SINIRLA(n, 0, 2);
        else if (!strcmp(k, "onay")) y->onayMs = SINIRLA(n, 300, 10000);
        else if (!strcmp(k, "gec"))  y->gecikmeMs = (uint32_t)SINIRLA(n, 10, 3600) * 1000UL;
        else if (!strcmp(k, "led"))  y->ledSayisi = SINIRLA(n, 1, 64);
        else if (!strcmp(k, "ad"))   strlcpy(y->ad, v, sizeof(y->ad));
        else if (!strcmp(k, "pin")) {
            size_t l = strlen(v);
            bool rakam = l >= 4 && l <= 8;
            for (const char *p = v; *p; p++) if (*p < '0' || *p > '9') rakam = false;
            if (!rakam) return "PIN 4-8 rakam olmali";
            strlcpy(y->pin, v, sizeof(y->pin));
        }
    }
    ayar_dogrula(y);
    return NULL;
}

int ayar_metne(char *b, size_t n) {
    return snprintf(b, n, "sr=%u;sg=%u;sb=%u;sp=%u;kp=%u;ses=%u;onay=%u;gec=%lu;led=%u;po=%u;ef=%u;eh=%u;dz=%u;ad=%s;fw=%s",
                    ayar.sariR, ayar.sariG, ayar.sariB, ayar.sariParlak, ayar.kirmiziParlak,
                    ayar.ses ? 1 : 0, ayar.onayMs, (unsigned long)(ayar.gecikmeMs / 1000),
                    ayar.ledSayisi, ayar.pilOlcum ? 1 : 0, ayar.efekt, ayar.efektHiz, ayar.dizilim, ayar.ad, FW_SURUM);
}
