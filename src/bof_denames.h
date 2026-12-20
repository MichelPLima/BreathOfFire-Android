#pragma once
#include <stdint.h>
/* One 8-byte name record: the ROM address (24-bit, LoROM) and the bytes Definitive Edition puts there. */
typedef struct BofDeName { uint32_t pc24; uint8_t bytes[8]; } BofDeName;
extern const BofDeName kBofDeNames[];
extern const int kBofDeNameCount;
