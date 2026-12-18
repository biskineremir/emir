#include "donanim.h"
#include <string.h>
#include "esp_timer.h"
#include "esp_log.h"
#include "driver/rmt_tx.h"
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "driver/i2c_master.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

static const char *TAG = "donanim";

uint32_t millis(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

// ================= WS2812 (RMT) =================
// 10 MHz çözünürlük: 1 tık = 0,1 µs.  0 biti: 0,3 µs yüksek + 0,9 µs düşük;  1 biti: 0,9 + 0,3
static rmt_channel_handle_t led_kanal;
static rmt_encoder_handle_t led_kodlayici;
static uint8_t led_tampon[MAX_LED * 3];   // GRB sırası

void led_baslat(void) {
    rmt_tx_channel_config_t kanal = {
        .gpio_num = PIN_LED,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .mem_block_symbols = 96,      // 2 blok: Bluetooth/Wi-Fi kesmelerinde titremeyi azaltır
        .trans_queue_depth = 2,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&kanal, &led_kanal));
    rmt_bytes_encoder_config_t kod = {
        .bit0 = { .level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9 },
        .bit1 = { .level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3 },
        .flags.msb_first = 1,
    };
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&kod, &led_kodlayici));
    ESP_ERROR_CHECK(rmt_enable(led_kanal));
    memset(led_tampon, 0, sizeof(led_tampon));
}

void led_piksel(int i, uint8_t r, uint8_t g, uint8_t b) {
    if (i < 0 || i >= MAX_LED) return;
    led_tampon[i * 3 + 0] = g;
    led_tampon[i * 3 + 1] = r;
    led_tampon[i * 3 + 2] = b;
}

void led_doldur(int n, uint8_t r, uint8_t g, uint8_t b) {
    for (int i = 0; i < n && i < MAX_LED; i++) led_piksel(i, r, g, b);
}

void led_goster(int n) {
    if (n > MAX_LED) n = MAX_LED;
    if (n < 1) return;
    rmt_transmit_config_t t = { .loop_count = 0 };
    rmt_transmit(led_kanal, led_kodlayici, led_tampon, n * 3, &t);
    rmt_tx_wait_all_done(led_kanal, 100);   // 32 LED ≈ 1 ms; çerçeveler arası ≥ 20 ms = reset
}

// ================= BUZZER (LEDC) =================
static bool buzzer_bagli = false;

void buzzer_ton(int frekans) {
    if (frekans <= 0) {
        if (buzzer_bagli) ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
        return;
    }
    ledc_timer_config_t zaman = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = frekans,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ledc_timer_config(&zaman);
    ledc_channel_config_t kanal = {
        .gpio_num = PIN_BUZZER,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 512,                  // %50
        .hpoint = 0,
    };
    ledc_channel_config(&kanal);
    buzzer_bagli = true;
}

void buzzer_sustur(void) {
    if (buzzer_bagli) ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    buzzer_bagli = false;
    gpio_config_t g = {   // pini serbest bırak (dirençsiz giriş): modül akım çekmez
        .pin_bit_mask = 1ULL << PIN_BUZZER,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&g);
}

// ================= ADC =================
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t adc_kal = NULL;

void adc_baslat(void) {
    if (adc) return;
    adc_oneshot_unit_init_cfg_t birim = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&birim, &adc));
    adc_oneshot_chan_cfg_t k = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    adc_oneshot_config_channel(adc, ADC_CHANNEL_1, &k);
    adc_oneshot_config_channel(adc, ADC_CHANNEL_3, &k);
    adc_cali_curve_fitting_config_t kal = {
        .unit_id = ADC_UNIT_1, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
    if (adc_cali_create_scheme_curve_fitting(&kal, &adc_kal) != ESP_OK) {
        adc_kal = NULL;
        ESP_LOGW(TAG, "ADC kalibrasyonu yok, yaklasik deger kullanilacak");
    }
}

static int adc_mv(adc_channel_t kanal) {
    int ham = 0, mv = 0;
    if (adc_oneshot_read(adc, kanal, &ham) != ESP_OK) return 0;
    if (adc_kal && adc_cali_raw_to_voltage(adc_kal, ham, &mv) == ESP_OK) return mv;
    return ham * 3100 / 4095;
}

int istasyon_mv(void) { return adc_mv(ADC_CHANNEL_1); }
int pil_mv(void)      { return adc_mv(ADC_CHANNEL_3); }

// Pil bölücüsü (100k/100k) takılı mı? GPIO3'ün iç pull-down'ını (~45k) kısa süre açıp ölçeriz:
// bölücü varsa pin hâlâ ~0,8-1 V görür; bölücü sökülmüşse pin boşta kalır ve ~0 V'a çekilir.
bool pil_bolucu_var(void) {
    gpio_pulldown_en(PIN_PIL);
    esp_rom_delay_us(200);
    int toplam = 0;
    for (int i = 0; i < 4; i++) toplam += adc_mv(ADC_CHANNEL_3);
    gpio_pulldown_dis(PIN_PIL);
    esp_rom_delay_us(200);
    return (toplam / 4) > 250;
}

// ================= MPU6050 (I2C) =================
#define MPU_ADRES 0x68
static i2c_master_bus_handle_t i2c_hat = NULL;
static i2c_master_dev_handle_t mpu = NULL;

bool mpu_bus_baslat(void) {
    if (!i2c_hat) {
        i2c_master_bus_config_t hat = {
            .i2c_port = -1,
            .sda_io_num = PIN_SDA,
            .scl_io_num = PIN_SCL,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .flags.enable_internal_pullup = true,   // GY-521'de zaten 4,7k var
        };
        if (i2c_new_master_bus(&hat, &i2c_hat) != ESP_OK) return false;
    }
    if (!mpu) {
        if (i2c_master_probe(i2c_hat, MPU_ADRES, 50) != ESP_OK) return false;
        i2c_device_config_t cihaz = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = MPU_ADRES,
            .scl_speed_hz = 100000,
        };
        if (i2c_master_bus_add_device(i2c_hat, &cihaz, &mpu) != ESP_OK) return false;
    }
    return true;
}

static void mpu_yaz(uint8_t reg, uint8_t deger) {
    if (!mpu) return;
    uint8_t b[2] = { reg, deger };
    i2c_master_transmit(mpu, b, 2, 50);
}

bool mpu_baslat(void) {
    if (!mpu_bus_baslat()) return false;
    mpu_yaz(0x6B, 0x00);   // uykudan / düşük güçten çıkar
    mpu_yaz(0x6C, 0x00);   // tüm eksenler açık
    mpu_yaz(0x1A, 0x03);   // alçak geçiren filtre
    mpu_yaz(0x1C, 0x00);   // ±2g
    return true;
}

void mpu_dusuk_guc(void) {
    mpu_yaz(0x6C, 0x07);   // LP_WAKE 1,25 Hz, jiroskoplar beklemede
    mpu_yaz(0x6B, 0x28);   // CYCLE + sıcaklık kapalı
}

void mpu_uyut(void) { mpu_yaz(0x6B, 0x40); }
void mpu_uyandir(void) { mpu_yaz(0x6C, 0x00); mpu_yaz(0x6B, 0x00); }

bool mpu_ivme(float *ax, float *ay, float *az) {
    if (!mpu) return false;
    uint8_t reg = 0x3B, v[6];
    if (i2c_master_transmit_receive(mpu, &reg, 1, v, 6, 50) != ESP_OK) return false;
    *ax = (int16_t)((v[0] << 8) | v[1]) / 16384.0f;
    *ay = (int16_t)((v[2] << 8) | v[3]) / 16384.0f;
    *az = (int16_t)((v[4] << 8) | v[5]) / 16384.0f;
    return true;
}
