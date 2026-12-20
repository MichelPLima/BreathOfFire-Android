#pragma once
#include <stdint.h>
/* One 8-byte name record: the ROM address (24-bit, LoROM) and the bytes Definitive Edition puts there. */
typedef struct BofDeName { uint32_t pc24; uint8_t bytes[8]; } BofDeName;
extern const BofDeName kBofDeNames[];
extern const int kBofDeNameCount;
/* A type icon that starts a Definitive gear name: its character code and 16 rows of 8 2-bit pixels (colour index 3 is
 * the window behind; bits 15-14 are the leftmost pixel). */
typedef struct BofDeIcon { uint8_t code; uint16_t rows[16]; } BofDeIcon;
extern const BofDeIcon kBofDeIcons[];
extern const int kBofDeIconCount;
/* Gear slots only the Definitive Edition fills (names start with their type icon); used by the balance switch. */
extern const BofDeName kBofDeGearNames[];
extern const int kBofDeGearNameCount;
