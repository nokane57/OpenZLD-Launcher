#pragma once
#include "archive.hpp"

namespace ozld::n64 {

enum class RelocType : uint8_t { Word32 = 2, Jump26 = 4, Hi16 = 5, Lo16 = 6 };
struct Relocation {
    RelocType type;
    uint8_t section;  // 1 = text, 2 = data, 3 = rodata
    uint32_t offset;  // depuis le début de l'overlay
};

// Module chargé à la demande : lié à l'adresse vram, puis relogé là où le jeu a alloué de la mémoire.
struct Overlay {
    size_t file; // index DMA
    uint32_t vrom, vrom_end, vram, vram_end;
    uint32_t text_size, data_size, rodata_size, bss_size;
    std::vector<Relocation> relocations;
    Bytes data;  // fichier complet, table de relocation comprise
};

// Retrouve les overlays grâce aux tables du segment code, triés par adresse vram.
// Lève une erreur si un overlay est incohérent ou si deux plages se chevauchent.
std::vector<Overlay> find_overlays(const Rom& rom);

} // namespace ozld::n64
