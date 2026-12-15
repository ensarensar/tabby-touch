#pragma once

#include <stdint.h>

// SPEAK soketi, kart uzerindeki amfi, IO26. LEDC, bloklamaz.
// Bitince pin LOW (amfi pop yapmasin). TX'e dokunmaz.

enum class Bip : uint8_t { Kisa, Cift, Uzun };

void buzzerKur();
// Calan deseni keser.
void buzzerCal(Bip tur);
// Desen bitince calar. Bosta ise hemen baslar.
void buzzerEkle(Bip tur);
// Ana donguden cagrilir. Ayrica sunucu beklerken de.
void buzzerDongu();
