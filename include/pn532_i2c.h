#pragma once

#include <stddef.h>
#include <stdint.h>

enum class PnDurum : uint8_t { Yok, Kart, Hata };

// I2C katmani tabby-tecrit cursor/kart-nfc-v120-574d surucusudur.
// Arduino Wire yok. core 3.x: i2c_master, scl_wait_us = 12000.
// core 2.0.17: i2c_set_timeout(I2C_NUM_0, 960000) (80 MHz APB, 12 ms).
// IRQ ve RST bagli degil. Cagri adlari main.cpp ile ayni.
bool pn532Baslat();
bool pn532Hazir();
void pn532Birak();
PnDurum pn532KartOku(char *uidHex, size_t n);
