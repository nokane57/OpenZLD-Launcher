#pragma once
// DDS non compressé avec toutes ses réductions, sans lesquelles une texture HD scintille au loin.
#include "platform.hpp"

namespace ozld::mods {
struct Pixels {
    uint32_t w = 0, h = 0;
    Bytes rgba; // 4 octets par point
};
Pixels halve(const Pixels& image); // moyenne pondérée par l'opacité : pas de liseré autour des découpes
void write_dds(const fs::path& path, Pixels image);
// Même fichier en BC7, quatre fois plus petit ; non compressé si les côtés ne sont pas des multiples de 4.
void write_bc7(const fs::path& path, Pixels image);
} // namespace ozld::mods
