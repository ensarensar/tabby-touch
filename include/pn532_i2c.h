#pragma once

#include <stddef.h>
#include <stdint.h>

enum class PnDurum : uint8_t { Yok, Kart, Hata };

// CN1 I2C. Adres ve hiz pins.h icinde. IRQ/RST yok, yoklama ile okunur.
bool pn532Baslat();
bool pn532Hazir();
void pn532Birak();
PnDurum pn532KartOku(char *uidHex, size_t n);
