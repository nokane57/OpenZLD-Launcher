#pragma once
#include "bytes.hpp"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace ozld {

namespace fs = std::filesystem;

std::string utf8(const fs::path& p);
fs::path from_utf8(const std::string& s);

// Lève std::runtime_error en cas d'échec : aucune lecture partielle silencieuse.
Bytes read_file(const fs::path& path);
// Écriture atomique (fichier temporaire puis renommage).
void write_file(const fs::path& path, ByteView data);
void write_file(const fs::path& path, const std::string& text);
// N'écrit que si le contenu change, pour préserver la compilation incrémentale.
bool write_if_changed(const fs::path& path, const std::string& text);

// Vrai si child est parent lui-même ou se trouve dessous (chemins résolus).
bool is_inside(const fs::path& child, const fs::path& parent);

// Fichiers « clé = valeur ». Un fichier absent se lit comme un fichier vide.
using Values = std::map<std::string, std::string>;
Values read_values(const fs::path& path);
Values parse_values(const std::string& text);
// Change ou ajoute ces clés ; commentaires, ordre et autres clés du fichier sont conservés.
void update_values(const fs::path& path, const Values& values);

struct Config {
    Values values;
    fs::path root; // dossier contenant openzld.cfg
    bool found = false; // faux : aucun openzld.cfg accepté, `root` est alors le dossier de départ

    // Cherche openzld.cfg depuis `start` en remontant. Un fichier posé par un autre compte du PC est ignoré : il choisirait les programmes à lancer.
    // `here` : celui de `start` même est accepté sans cette question.
    static Config load(const fs::path& start = fs::current_path(), bool here = true);
    // Dossier des ROM d'une console, « n64 » ou « 3ds ». Lève une erreur s'il n'est pas configuré.
    fs::path rom_dir(const std::string& console) const;
    fs::path n64_rom_dir() const { return rom_dir("n64"); }
    void set_n64_rom_dir(const fs::path& dir); // écrit dans openzld.local.cfg
    // ROM choisie une à une par l'utilisateur ; vide si aucune ne l'a été pour cette version.
    fs::path rom_file(const std::string& profile) const;
    void set_rom_file(const std::string& profile, const fs::path& path); // idem ; un chemin vide l'oublie
    fs::path data_dir() const;
};

// Vrai si ce fichier appartient à ce compte ou à l'administration du PC.
bool owned_here(const fs::path& path);

// Dossier où l'utilisateur garde les données de ses programmes.
fs::path user_data_dir();

// Refuse tout chemin de sortie situé dans le répertoire des ROM originales.
void require_outside_rom_dir(const fs::path& output, const fs::path& rom_dir);
// Même refus si `output` contient le dossier des ROM : à utiliser pour tout dossier qui sera effacé ou remplacé.
void require_apart_from_rom_dir(const fs::path& output, const fs::path& rom_dir);

// Implémenté par chaque outil ; les arguments sont en UTF-8 sur toutes les plateformes.
int tool_main(std::vector<std::string> args);

} // namespace ozld
