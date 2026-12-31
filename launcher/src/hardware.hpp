#pragma once
// Ce que vaut ce PC pour le jeu, et les réglages d'image qui en découlent. La carte graphique n'est pas jugée sur son nom : sa vitesse est mesurée.
#include "settings.hpp"
#include <optional>
#include <string>
#include <vector>

namespace ozld::launcher {

struct Hardware {
    std::string graphics;       // vide : aucune carte utilisable trouvée
    int video_memory = 0;       // Mo, propres à la carte ; faible quand elle partage celle du PC
    double speed = 0;           // milliards de points dessinés par seconde, mesurés ; 0 : inconnue
    std::string processor;
    int threads = 0, memory = 0; // memory : Mo
    int width = 0, height = 0, rate = 0; // écran, en points et en images par seconde
    int rays = -1;                       // lancer de rayons dans les shaders (DXR 1.1) : 1 oui, 0 non, -1 inconnu

    bool known() const { return !graphics.empty() && speed > 0 && height > 0; }
    // Ce qui, en changeant, justifie de reproposer des réglages. La vitesse n'en fait pas partie : elle varie d'une mesure à l'autre.
    std::string signature() const;
};

// Carte, processeur et mémoire. Prend jusqu'à une seconde : à appeler hors du fil de l'interface. L'écran est à remplir par l'appelant.
Hardware detect();
// Pour les essais : « nom|Mo de la carte|vitesse|processeur|threads|Mo de mémoire|largeur|hauteur|images par seconde », puis « |1 » ou « |0 » pour le lancer de rayons. Lève une erreur si incomplet.
Hardware parse_hardware(const std::string& text);

// Réglages d'image conseillés ; tout le reste (son, commandes, glitchs, filtre) reste celui de `now`. Vide si le PC n'a pas pu être mesuré.
std::optional<Settings> advise(const Hardware& pc, const Settings& now);
double load(const Hardware& pc, const Settings& s); // part du temps de la carte prise par ces réglages, estimée : 1 = saturée

// Différences d'image entre deux réglages, une par ligne : « Échelle du rendu : 100 % → 150 % ».
std::vector<std::string> differences(const Settings& from, const Settings& to);

} // namespace ozld::launcher
