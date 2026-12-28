#include "packs.hpp"

namespace ozld::mods {

fs::path chosen_pack(const fs::path& packs, const std::string& game) {
    const Values v = read_values(packs / "packs.cfg");
    const auto i = v.find(game);
    if (i == v.end() || i->second.empty()) return {};
    const fs::path name = from_utf8(i->second);
    return name.has_parent_path() || !name.has_filename() || i->second == "." || i->second == ".." ? fs::path() : packs / name; // toujours dans ce dossier
}
void choose_pack(const fs::path& packs, const std::string& game, const fs::path& pack) {
    fs::create_directories(packs);
    update_values(packs / "packs.cfg", {{game, utf8(pack.filename())}});
}

std::span<const PackLevel> pack_levels() {
    static constexpr PackLevel levels[] = {{"720p", 720, 3, 12}, {"1080p", 1080, 4, 16}, {"1440p", 1440, 6, 24}, {"4K", 2160, 8, 32}, {"8K", 4320, 16, 48}};
    return levels;
}
const PackLevel* find_level(const std::string& name) {
    for (auto& l : pack_levels()) if (name == l.name) return &l;
    return nullptr;
}

} // namespace ozld::mods
