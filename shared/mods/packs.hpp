#pragma once
// Packs de textures : des archives que le joueur pose dans data/packs et choisit dans le launcher, un pack par jeu. Aucun n'est fourni.
#include "platform.hpp"
#include <span>

namespace ozld::mods {

// Pack choisi pour ce jeu ; vide : textures d'origine.
fs::path chosen_pack(const fs::path& packs, const std::string& game);
void choose_pack(const fs::path& packs, const std::string& game, const fs::path& pack); // un chemin vide revient aux textures d'origine

// Agrandissement qui convient à une définition d'écran, la console affichant 240 lignes.
struct PackLevel {
    const char* name;
    int lines, factor, detail; // hauteur d'image visée ; agrandissement ; agrandissement des matières du décor
};
std::span<const PackLevel> pack_levels();
const PackLevel* find_level(const std::string& name);

} // namespace ozld::mods
