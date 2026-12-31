#pragma once
// Les quatre difficultés : ce qu'elles changent, et ce qu'on en dit au joueur. Toute la balance du jeu se règle ici.
#include <array>
#include <optional>
#include <string>

namespace ozld {

enum class Level { Easy, Normal, Hard, Hardcore };
constexpr size_t kLevels = 4;

// Pourcentages des valeurs d'origine. Ils ne s'appliquent qu'à elles : jamais à une valeur déjà ajustée.
struct Scales {
    int boss_life, monster_life, boss_hits, monster_hits, drops;
};
struct Difficulty {
    const char* id;     // dans le carnet ; « trophee.difficulte_<id> » récompense la fin du jeu
    const char* name;
    const char* text;
    std::array<const char*, 4> effects; // boss, monstres, dégâts reçus, butin
    Scales scales;
};
constexpr std::array<Difficulty, kLevels> kDifficulties{{
    {"facile", "Facile", "Pour découvrir l'aventure sans se presser.",
     {"Boss : 40 % de vie en moins", "Monstres : 20 % de vie en moins", "Dégâts reçus : réduits de moitié environ", "Butin : un peu plus fréquent"}, {60, 80, 50, 60, 125}},
    {"normal", "Normal", "Le jeu d'origine, sans aucun changement.",
     {"Boss : valeurs d'origine", "Monstres : valeurs d'origine", "Dégâts reçus : ceux d'origine", "Butin : celui d'origine"}, {100, 100, 100, 100, 100}},
    {"difficile", "Difficile", "Les ennemis résistent et frappent plus fort.",
     {"Boss : 60 % de vie en plus", "Monstres : 35 % de vie en plus", "Dégâts reçus : x2 des boss, x1,5 des monstres", "Butin : un quart en moins"}, {160, 135, 200, 150, 75}},
    {"hardcore", "Hardcore", "Un boss tue en un seul coup. Aucune erreur permise.",
     {"Boss : 10 fois leur vie, un coup est mortel", "Monstres : moitié plus de vie", "Dégâts reçus : la moitié de la vie, ou tout sauf un cœur", "Butin : trois fois plus rare"}, {1000, 150, 0, 0, 30}},
}};
constexpr const Difficulty& about(Level l) { return kDifficulties[size_t(l)]; }
inline std::optional<Level> level_of(const std::string& id) {
    for (size_t i = 0; i < kLevels; i++) if (id == kDifficulties[i].id) return Level(i);
    return {};
}
inline std::string trophy_of(Level l) { return std::string("difficulte_") + about(l).id; }

} // namespace ozld
