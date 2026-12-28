#include "overlay.hpp"
#include <algorithm>
#include <format>
#include <map>
#include <stdexcept>
#include <utility>

namespace ozld::n64 {

static Overlay parse(const Rom& rom, size_t file, uint32_t vram, uint32_t vram_end) {
    const DmaEntry& e = rom.files[file];
    Overlay o{file, e.vrom_start, e.vrom_end, vram, vram_end, 0, 0, 0, 0, {}, rom.file(file)};
    const Bytes& d = o.data;
    auto fail = [&](const char* why) { throw std::runtime_error(std::format("overlay {:08X} invalide : {}", vram, why)); };
    if (d.size() < 24 || d.size() % 4) fail("taille");
    // Le dernier mot donne la distance entre la fin du fichier et la table de relocation.
    uint32_t back = be32(&d[d.size() - 4]);
    if (back > d.size() || back < 24 || back % 4) fail("position de la table de relocation");
    size_t at = d.size() - back;
    o.text_size = be32(&d[at]), o.data_size = be32(&d[at + 4]), o.rodata_size = be32(&d[at + 8]), o.bss_size = be32(&d[at + 12]);
    uint32_t count = be32(&d[at + 16]);
    if (uint64_t(o.text_size) + o.data_size + o.rodata_size != at) fail("tailles de sections");
    if (vram_end - vram != d.size() + o.bss_size) fail("taille en mémoire");
    if (count > (back - 20) / 4) fail("nombre de relocations");
    const uint32_t start[] = {0, 0, o.text_size, o.text_size + o.data_size}, size[] = {0, o.text_size, o.data_size, o.rodata_size};
    for (uint32_t i = 0; i < count; i++) {
        uint32_t w = be32(&d[at + 20 + 4 * i]), section = w >> 30, offset = w & 0xFFFFFF, type = w >> 24 & 63;
        if (section == 0 || offset % 4 || offset >= size[section]) fail("relocation hors section");
        if (type != 2 && type != 4 && type != 5 && type != 6) fail("type de relocation inconnu");
        o.relocations.push_back({RelocType(type), uint8_t(section), start[section] + offset});
    }
    return o;
}

std::vector<Overlay> find_overlays(const Rom& rom) {
    std::map<uint32_t, size_t> by_start;
    for (size_t i = 0; i < rom.files.size(); i++) if (rom.files[i].exists()) by_start[rom.files[i].vrom_start] = i;
    Bytes code = rom.file(size_t(rom.profile->code.dma_index));
    // Toutes les tables (acteurs, effets, états, pause) contiennent la suite vrom début, vrom fin, vram début, vram fin ; celle des
    // transitions d'écran de Majora's Mask range les deux paires dans l'autre ordre.
    std::map<size_t, Overlay> found;
    for (size_t i = 0; i + 16 <= code.size(); i += 4) {
        uint32_t start = be32(&code[i]), end = be32(&code[i + 4]), vram = be32(&code[i + 8]), vram_end = be32(&code[i + 12]);
        if (start >= 0x80800000) std::swap(start, vram), std::swap(end, vram_end);
        if (!start || vram < 0x80800000 || vram_end <= vram || vram_end > 0x81000000) continue;
        auto f = by_start.find(start);
        if (f == by_start.end() || rom.files[f->second].vrom_end != end || found.contains(f->second)) continue;
        found.emplace(f->second, parse(rom, f->second, vram, vram_end));
    }
    std::vector<Overlay> list;
    for (auto& [file, o] : found) list.push_back(std::move(o));
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.vram < b.vram; });
    for (size_t i = 1; i < list.size(); i++)
        if (list[i].vram < list[i - 1].vram_end) throw std::runtime_error("plages d'overlays superposées");
    return list;
}

} // namespace ozld::n64
