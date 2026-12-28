#pragma once
// Mods et packs de textures : des archives .zip ou .rtz posées dans un dossier et lues sur place, ou des dossiers.
// Ils ne contiennent que des données ; rien n'en est exécuté. Voir docs/MODDING.md.
#include "contents.hpp"
#include <cstdint>
#include <set>

namespace ozld::mods {

struct Textures { // ce que RT64 ouvre : un dossier, ou une archive et la place de rt64.json à l'intérieur
    fs::path path;
    std::string inside;
};

struct Mod {
    std::string id; // nom de son fichier ou de son dossier
    fs::path dir;   // ce fichier ou ce dossier
    std::string name, description, author, version, game; // game vide : non précisé, proposé pour tous
    std::vector<std::string> profiles, regions, needs; // vides : aucune restriction, aucune dépendance
    std::string picture;                               // nom de l'image dans le mod ; vide si absente
    std::vector<Textures> textures;                    // le premier l'emporte
    uint64_t bytes = 0;                                // taille des images
    std::set<uint64_t> replaced;                       // empreintes des textures fournies ; incomplet pour un pack « rice »
    bool countable = true;                             // `replaced` est complet
    std::vector<std::string> problems;                 // non vide : jamais chargé
    bool enabled = false;
};

// Version du jeu à laquelle un mod peut convenir.
struct Target {
    std::string game, profile, region;
};

Mod open(const fs::path& path);    // ne lève pas d'erreur : elle est dans `problems`
Bytes picture(const Mod& mod);     // image de présentation ; vide si absente

class Collection {
public:
    explicit Collection(fs::path dir, bool read = true); // un dossier absent est une collection vide ; sans `read`, refresh() reste à faire

    const fs::path& dir() const { return dir_; }
    std::vector<Mod> mods; // du plus prioritaire au moins prioritaire
    void refresh();
    const Mod* find(const std::string& id) const;

    // Contrôle puis copie une archive ou un dossier. Rien n'est gardé en cas d'erreur ; la source n'est jamais modifiée.
    // Renvoie l'identifiant ; le mod est activé.
    std::string install(const fs::path& source);
    void remove(const std::string& id);
    void enable(const std::string& id, bool on);
    void move(const std::string& id, int by); // vers le début si négatif, parmi les mods du même jeu

    // Pourquoi ce mod activé ne serait pas chargé ; vide s'il l'est.
    std::string refusal(const Mod& mod, const Target& target) const;
    std::vector<const Mod*> active(const Target& target) const; // du plus prioritaire au moins prioritaire
    // Textures de ce mod remplacées par un mod chargé plus prioritaire.
    size_t hidden(const Mod& mod, const Target& target) const;

private:
    struct Stamp {
        std::string name;
        uint64_t size;
        fs::file_time_type time;
        bool operator==(const Stamp&) const = default;
    };
    void save() const;
    const Mod* needed(const std::string& text) const; // dépendance, citée par son nom ou celui de son fichier
    fs::path dir_;
    std::vector<std::pair<Stamp, Mod>> known_; // archives déjà contrôlées
};

} // namespace ozld::mods
