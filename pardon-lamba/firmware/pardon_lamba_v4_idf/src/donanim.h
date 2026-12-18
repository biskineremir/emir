// Donanım katmanı: WS2812 LED (RMT), buzzer (LEDC), pil/istasyon ölçümü (ADC), MPU6050 (I2C)
#pragma once
#include <stdbool.h>
#include <stdint.h>

// ---------------- PİNLER (v2 ile aynı) ----------------
#define PIN_SDA       6
#define PIN_SCL       7
#define PIN_LED       10
#define PIN_PIL       3    // ADC1 kanal 3
#define PIN_ISTASYON  1    // ADC1 kanal 1
#define PIN_BUZZER    4
// GPIO20/21 = FT232 (konsol). 2, 8, 9 kullanılmaz.

#define MAX_LED 64

uint32_t millis(void);

// LED
void led_baslat(void);
void led_piksel(int i, uint8_t r, uint8_t g, uint8_t b);
void led_doldur(int n, uint8_t r, uint8_t g, uint8_t b);
void led_goster(int n);

// Buzzer
void buzzer_ton(int frekans);   // 0 = sus (pin sürülmeye devam eder)
void buzzer_sustur(void);       // tamamen sustur, pini serbest bırak

// ADC
void adc_baslat(void);
int  istasyon_mv(void);
int  pil_mv(void);              // bölücü sonrası (pil = 2 x bu değer)
bool pil_bolucu_var(void);      // false: bölücü sökülmüş, pil ölçülemiyor

// MPU6050
bool mpu_bus_baslat(void);      // I2C hattını kur ve sensörü ara
bool mpu_baslat(void);          // normal çalışma moduna al
void mpu_dusuk_guc(void);       // sadece ivmeölçer, 1,25 Hz (kapalı mod)
void mpu_uyut(void);
void mpu_uyandir(void);           // mpu_uyut / mpu_dusuk_guc sonrası tekrar tam çalışma
bool mpu_ivme(float *ax, float *ay, float *az);
