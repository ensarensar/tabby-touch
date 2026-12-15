#pragma once

#include <stdint.h>

/*
 * ESP32-2432S028 (CYD) — tabby-touch 1.3.2
 * Genisletici yok.
 *
 * CN1: GND, IO22 (SDA), IO27 (SCL), 3.3V.
 * PN532 ayni 4 telde, I2C adres 0x24, 50 kHz. IRQ ve RST bagli degil.
 * SCL esnetme: core 3.x scl_wait_us = 12000 (Wire'in ~100 us'i yetmez).
 * DIP anahtari: 1 ON, 2 OFF.
 *
 * Role 3.3V, aktif HIGH. IN = P1 TX = IO1 (GPIO1).
 * Role 3.3V ve GND, PN532 beslemesiyle ortak.
 * IO1 USB-UART TX pinidir. Serial.begin cagrilmaz: her log bayti
 * roleyi surer. ROM bootloader programlama ve reset sirasinda TX
 * kullandigi icin role bir kez tik edebilir. Role TX'ten alinmaz.
 * IO21 ekran isigi, IO22 I2C SDA. Ikisi de role cikisi degildir.
 * IO26 SPEAK soketi, kart uzerindeki hoparlor yukselteci. LEDC ton.
 * Baska is icin kullanilmaz.
 * IO35 yalniz giristir, ic pull-up yoktur.
 * Buton: IO35 — GND. 10k cekme: IO35 — 10k — IO21.
 * IO21 backlight HIGH iken bu cekme 3.3V'tur.
 *
 * Sicil, buton, sunucu komutu ve cevrimdisi kart ayni role darbesini kullanir.
 */

static const int TOUCH_MOSI = 32;
static const int TOUCH_MISO = 39;
static const int TOUCH_CLK = 25;
static const int TOUCH_CS = 33;
static const int TOUCH_IRQ = 36;

static const int I2C_SDA = 22;
static const int I2C_SCL = 27;
static const uint8_t PN532_ADRES = 0x24;
static const uint32_t PN532_I2C_HZ = 50000;

static const int RELAY_PIN = 1;
static const uint32_t RELAY_ON_MS = 10000;
static const bool RELAY_ACTIVE_HIGH = true;

static const int HOPARLOR_PIN = 26;

static const int BUTTON_PIN = 35;
static const uint32_t BUTTON_DEBOUNCE_MS = 40;
static const uint32_t BUTTON_COOLDOWN_MS = 800;
