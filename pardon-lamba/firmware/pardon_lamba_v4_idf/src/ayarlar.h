// Telefondan değişen ayarlar + kalıcı kayıt (NVS)
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint8_t  sariR, sariG, sariB;   // sarının tonu (tam parlaklıktaki rengi)
    uint8_t  sariParlak;            // 0-255
    uint8_t  kirmiziParlak;         // 0-255
    bool     ses;
    uint16_t onayMs;                // ONAY_MS
    uint32_t gecikmeMs;             // GECIKME_MS
    uint8_t  ledSayisi;
    char     ad[21];
    char     pin[9];
    bool     pilOlcum;              // false: pil hiç ölçülmez (uyarı, kritik uyku, OTA pil kontrolü yok)
    uint16_t pilKal;                // pil ölçüm çarpanı x10000 (10000 = 1,0); multimetreye göre düzeltme
    int16_t  kalX, kalY, kalZ;      // sensör kalibrasyonu: lamba dikken yerçekimi yönü (birim vektör x10000)
} ayarlar_t;

extern ayarlar_t ayar;
extern const ayarlar_t VARSAYILAN;

void ayar_nvs_baslat(void);
void ayar_yukle(void);
void ayar_kaydet(void);
void ayar_dogrula(ayarlar_t *a);
// "sr=255;sg=98;ad=Masa 5" -> y (sadece gelen alanlar). Hata varsa mesajı döner, yoksa NULL.
const char *ayar_ayristir(char *metin, ayarlar_t *y);
int  ayar_metne(char *b, size_t n);   // telefona okunacak metin (PIN hariç)
