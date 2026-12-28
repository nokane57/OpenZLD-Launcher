#pragma once
// Icône près de l'horloge : lancer un jeu ou rouvrir le launcher quand sa fenêtre est fermée. Sans effet ailleurs que sous Windows.
#include "platform.hpp"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ozld::launcher {

class Tray {
public:
    struct Game {
        std::string id, name; // version à lancer, nom du jeu
        fs::path program;     // son icône illustre la liste
        bool operator==(const Game&) const = default;
    };
    using Games = std::vector<Game>;
    struct Order {
        enum Kind { Show, Play, Quit } kind = Show;
        std::string id; // version, pour Play ; vide si l'ordre ne vient que d'une seconde ouverture
    };
    static bool supported(); // faux : la fenêtre reste alors le seul accès au launcher
    Tray();
    ~Tray();
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;

    void games(const Games& list); // menu de l'icône, et liste du clic droit sur le bouton de la barre des tâches
    void notify(const std::string& title, const std::string& text);
    std::optional<Order> take(); // à appeler souvent

    // À appeler avant la première fenêtre : la barre des tâches montre alors l'icône de la fenêtre, pas celle gardée en mémoire pour ce fichier.
    static void identify();
    // Si un launcher est déjà ouvert, lui passe l'ordre et renvoie vrai.
    static bool hand_over(const std::string& play);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ozld::launcher
