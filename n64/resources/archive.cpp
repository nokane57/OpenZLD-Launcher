#include "archive.hpp"
#include "hash.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace ozld::n64 {

Bytes yaz0_decompress(ByteView src) {
    auto fail = [](const char* why) { throw std::runtime_error(std::string("Yaz0 invalide : ") + why); };
    if (src.size() < 16 || std::memcmp(src.data(), "Yaz0", 4)) fail("en-tête");
    size_t size = be32(&src[4]), in = 16;
    if (size > 64u << 20) fail("taille annoncée excessive");
    Bytes out;
    out.reserve(size);
    auto next = [&]() -> uint8_t {
        if (in >= src.size()) fail("données tronquées");
        return src[in++];
    };
    while (out.size() < size) {
        uint8_t flags = next();
        for (int bit = 0; bit < 8 && out.size() < size; bit++, flags <<= 1) {
            if (flags & 0x80) {
                out.push_back(next());
                continue;
            }
            uint8_t a = next(), b = next();
            size_t distance = (size_t(a & 15) << 8 | b) + 1;
            size_t count = a >> 4 ? (a >> 4) + 2 : size_t(next()) + 18;
            if (distance > out.size()) fail("référence arrière hors limites");
            for (; count && out.size() < size; count--) out.push_back(out[out.size() - distance]);
        }
    }
    return out;
}

static std::vector<DmaEntry> read_dmadata(ByteView rom, uint32_t at) {
    std::vector<DmaEntry> files;
    for (;; at += 16) {
        if (at + 16 > rom.size()) throw std::runtime_error("table dmadata tronquée");
        DmaEntry e{be32(&rom[at]), be32(&rom[at + 4]), be32(&rom[at + 8]), be32(&rom[at + 12])};
        if (e.vrom_end == 0) return files;
        files.push_back(e);
    }
}

Bytes Rom::file(size_t index) const {
    const DmaEntry& e = files.at(index);
    if (!e.exists()) return {};
    size_t size = e.vrom_end - e.vrom_start, stored = e.compressed() ? size_t(e.rom_end) - e.rom_start : size;
    if ((e.compressed() && e.rom_end < e.rom_start) || e.rom_start > data.size() || stored > data.size() - e.rom_start)
        throw std::runtime_error("fichier DMA hors de la ROM");
    ByteView raw = ByteView(data).subspan(e.rom_start, stored);
    if (!e.compressed()) return Bytes(raw.begin(), raw.end());
    Bytes out = yaz0_decompress(raw);
    if (out.size() != size) throw std::runtime_error("taille décompressée différente de la table dmadata");
    return out;
}

Bytes Rom::decompressed_image() const {
    size_t end = 0;
    for (auto& e : files) end = std::max(end, size_t(e.vrom_end));
    Bytes image((end + 0xFFF) & ~size_t(0xFFF));
    for (size_t i = 0; i < files.size(); i++) {
        Bytes f = file(i);
        std::copy(f.begin(), f.end(), image.begin() + files[i].vrom_start);
    }
    uint32_t at = profile->dmadata;
    for (auto& e : files) {
        DmaEntry out = e.exists() ? DmaEntry{e.vrom_start, e.vrom_end, e.vrom_start, 0} : e;
        put_be32(&image[at], out.vrom_start);
        put_be32(&image[at + 4], out.vrom_end);
        put_be32(&image[at + 8], out.rom_start);
        put_be32(&image[at + 12], out.rom_end);
        at += 16;
    }
    Crc crc = *crc_6105(image);
    put_be32(&image[0x10], crc.crc1);
    put_be32(&image[0x14], crc.crc2);
    return image;
}

static const Profile& supported_profile(const std::string& id) {
    const Profile* profile = find_profile_by_id(id);
    if (!profile) throw std::runtime_error("profil inconnu : " + id);
    if (!profile->supported()) throw std::runtime_error("profil identifié mais non pris en charge : " + id);
    return *profile;
}

static std::optional<Rom> try_open(const fs::path& path, const Profile& profile) {
    std::error_code ec;
    if (fs::file_size(path, ec) != 0x2000000 || ec) return {};
    Bytes data = read_file(path);
    data = to_z64(std::move(data), detect_byte_order(data));
    if (sha1(data) != profile.sha1) return {};
    auto files = read_dmadata(data, profile.dmadata);
    return Rom{&profile, std::move(data), std::move(files)};
}

std::optional<Rom> open_rom_file(const fs::path& file, const std::string& id) { return try_open(file, supported_profile(id)); }

Rom open_rom(const fs::path& dir, const std::string& id) {
    const Profile& profile = supported_profile(id);
    if (!fs::is_directory(dir))
        throw std::runtime_error("répertoire des ROM inaccessible : " + utf8(dir) +
                                 "\nChoisissez la ROM dans le launcher, ou indiquez le dossier avec --rom-dir, OPENZLD_N64_ROM_DIR ou openzld.local.cfg.");
    for (auto& entry : fs::recursive_directory_iterator(dir))
        if (entry.is_regular_file()) if (auto rom = try_open(entry.path(), profile)) return std::move(*rom);
    throw std::runtime_error("aucune ROM valide pour " + id + " dans " + utf8(dir));
}

Rom open_rom(const Config& config, const std::string& id) {
    const Profile& profile = supported_profile(id);
    if (const fs::path chosen = config.rom_file(id); !chosen.empty()) if (auto rom = try_open(chosen, profile)) return std::move(*rom);
    return open_rom(config.n64_rom_dir(), id);
}

} // namespace ozld::n64
