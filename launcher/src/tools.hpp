#pragma once
// Ce qu'il faut pour jouer et que le launcher ne contient pas : le moteur des jeux et le compilateur Zig. Adresses, tailles et empreintes
// sont inscrites dans le launcher à sa construction (moteur.cfg).
#include "platform.hpp"

namespace ozld::launcher {

struct Tools {
    fs::path engine, zig; // dossier du moteur ; programme Zig
    std::string link;     // version des jeux traduits que ce moteur sait charger
    bool ready() const;
    bool available() const; // déjà là, ou téléchargeable
    uint64_t missing() const; // octets à télécharger
};
// `programs` : dossier du launcher. Un moteur construit à côté de lui passe avant celui téléchargé.
Tools find_tools(const fs::path& data, const fs::path& programs);

// Télécharge et déballe ce qui manque ; l'avancement s'écrit sur la sortie, « [37/100] ». Lancé dans un programme à part :
// OpenZLD-Launcher --installer [--garder]
// --garder : laisse les versions précédentes, encore utilisées par le launcher en place (voir update.hpp).
void install_tools(const fs::path& data, const fs::path& programs, bool keep = false);
void remove_old_tools(const fs::path& data, const fs::path& programs); // seulement si les bons sont là

std::string built_in(const std::string& key);   // valeur de moteur.cfg, vide si absente
fs::path system_program(const char* name);      // curl, tar : ceux du système

} // namespace ozld::launcher
