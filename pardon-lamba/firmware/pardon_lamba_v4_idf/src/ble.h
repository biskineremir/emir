// Bluetooth (NimBLE) - telefon ayar sayfasıyla aynı protokol (v3 ile uyumlu)
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef struct { uint8_t tur; char veri[200]; } ble_mesaj_t;   // tur 1 = ayar, 2 = komut

extern QueueHandle_t ble_kuyruk;          // gelen yazmalar burada, ana döngü işler
extern volatile bool ble_hazir, ble_bagli, ble_yeni_baglanti, ble_kopma;
extern volatile uint32_t ble_son_etkilesim;

void ble_baslat(const char *isim);
void ble_isim_degistir(const char *isim);
void ble_reklam(bool acik);               // görünürlüğü aç/kapat
bool ble_reklamda(void);
void ble_baglantiyi_kes(void);
void ble_cevap(const char *s);            // komut karakteristiğinden bildirim
void ble_durum_ayarla(const char *s, bool bildir);
void ble_ayar_ayarla(const char *s);
