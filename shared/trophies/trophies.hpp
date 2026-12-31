#pragma once
// Trophées de chaque jeu : leur liste, et le carnet de ceux qui sont gagnés. Le jeu y écrit, le launcher le lit.
#include "difficulty.hpp"
#include "platform.hpp"
#include <span>
#include <string>
#include <vector>

namespace ozld::trophies {

enum class Grade { Bronze, Silver, Gold, Platinum };
struct Trophy {
    const char* id;
    const char* name;
    const char* text; // ce qu'il faut faire
    Grade grade;
    bool side; // quête secondaire
};
constexpr const char* kPlatinum = "platine"; // tous les autres
constexpr const char* kFast = "rapide";
constexpr double kFastHours = 7;

struct Set {
    const char* game; // contenu dans le nom affiché du jeu
    const char* file; // nom du carnet
    std::span<const Trophy> list; // le platine est le premier
};
const Set* find(const std::string& game); // nom affiché du jeu ; nul : pas de trophées
const char* name(Grade grade);

// Un seul carnet par jeu, commun à toutes ses versions : data/trophees/ocarina.cfg, data/trophees/majora.cfg
class Book {
public:
    Book(fs::path path, const Set& set);
    static fs::path file(const fs::path& data, const Set& set) { return data / "trophees" / set.file; }
    std::span<const Trophy> list() const { return set_.list; }
    bool has(const std::string& id) const { return values_.contains("trophee." + id); }
    std::string date(const std::string& id) const; // AAAA-MM-JJ
    size_t won() const;
    // Vrai s'il est nouveau. Le platine suit tout seul le dernier des autres : voir `won`.
    bool unlock(const std::string& id);
    // Temps de jeu d'une partie, pauses exclues, en secondes ; négatif : inconnu (partie commencée avant les trophées).
    double time(const std::string& game) const;
    void set_time(const std::string& game, double seconds);
    // Parties créées avec une difficulté : « partie.<numéro> » garde celle choisie, « emplacement.<version>.<rang> » le numéro qui s'y joue.
    std::string note(const std::string& key) const;
    void set_note(const std::string& key, const std::string& value);
    // La fin du jeu dans une difficulté donne aussi les trophées des moins dures. Renvoie ceux qui sont nouveaux.
    std::vector<std::string> finished(Level level);
    bool hardcore() const { return has(trophy_of(Level::Hard)); } // ouvert par la fin en Difficile
    void save(); // sans effet si rien n'a changé
private:
    fs::path path_;
    const Set& set_;
    Values values_;
    bool changed_ = false;
};

} // namespace ozld::trophies
