#pragma once
#include "platform.hpp"
#include "rom.hpp"
#include <filesystem>
#include <optional>
#include <vector>

namespace ozld::n64 {

// Décompresse un fichier Yaz0. Lève std::runtime_error si les données sont malformées ou tronquées.
Bytes yaz0_decompress(ByteView src);

struct DmaEntry {
    uint32_t vrom_start, vrom_end, rom_start, rom_end;
    bool compressed() const { return rom_end != 0; }
    bool exists() const { return rom_start != 0xFFFFFFFF && vrom_end > vrom_start; }
};

// ROM identifiée et chargée en mémoire, en lecture seule.
struct Rom {
    const Profile* profile;
    Bytes data; // z64
    std::vector<DmaEntry> files;

    Bytes file(size_t index) const;
    // Image décompressée canonique : son MD5 est comparable à celui publié par ZeldaRET.
    Bytes decompressed_image() const;
};

// ROM choisie par l'utilisateur dans le launcher, sinon recherche dans le dossier des ROM. Toujours validée par son SHA-1.
Rom open_rom(const Config& config, const std::string& profile_id);
// Un fichier précis ; vide si ce n'est pas la ROM de ce profil.
std::optional<Rom> open_rom_file(const std::filesystem::path& file, const std::string& profile_id);
// Cherche dans rom_dir la ROM correspondant au profil.
Rom open_rom(const std::filesystem::path& rom_dir, const std::string& profile_id);

} // namespace ozld::n64
