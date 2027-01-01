#pragma once
// Mise à jour du launcher lui-même, depuis les versions publiées sur GitHub.
//   1. Updater demande la liste, prend la plus récente version stable, vérifie taille et SHA-256, déballe à part et l'essaie. Rien n'est encore remplacé.
//   2. swap_in remplace les fichiers, au démarrage suivant ou sur demande. Les anciens sont mis de côté.
//   3. relaunch démarre la nouvelle version et attend son signe de vie. Si elle s'arrête avant, l'ancienne revient et cette version est écartée.
// Seuls les fichiers du programme changent : jamais les réglages, les sauvegardes, les jeux ni les ROM.
// Sous Linux, le programme appartient au système (.deb, Flatpak) : la nouvelle version est seulement annoncée.
#include "platform.hpp"
#include "process.hpp"
#include <atomic>
#include <future>
#include <optional>

namespace ozld::launcher {

const char* version(); // celle de ce launcher

// Vrai si `a` est plus récente que `b`. Tout ce qui n'est pas « 1.2.3 » n'est jamais plus récent.
bool newer(const std::string& a, const std::string& b);

struct Release {
    std::string version, url, sha256;
    uint64_t size = 0;
};
// Plus récente version stable au-dessus de `current`, dans la réponse de GitHub. Le fichier doit venir de `files`, avec sa taille et son empreinte.
// Lève std::runtime_error si la réponse n'est pas une liste de versions.
std::optional<Release> newest(const std::string& list, const std::string& files, const std::string& asset, const std::string& current);

struct Place {
    fs::path programs, data, root; // dossier du launcher, données, dossier d'openzld.cfg
    fs::path rom_dir;              // vide si aucun n'est choisi
    std::string server;            // essais : http://127.0.0.1:PORT à la place de GitHub ; toute autre adresse est ignorée
};

class Updater {
public:
    enum class State { Idle, Checking, Downloading, Preparing, Ready, Available }; // Available : à installer soi-même, voir by_hand

    explicit Updater(Place place);
    ~Updater();

    void update(double now, bool automatic, bool free); // à appeler souvent, ne bloque jamais ; `free` : ni jeu ni compilation en cours
    void rom_dir(const fs::path& dir) { place_.rom_dir = dir; } // il peut changer pendant que le launcher est ouvert
    void check();                                       // maintenant, même une version écartée
    State state() const { return state_; }
    bool busy() const { return state_ == State::Checking || state_ == State::Downloading || state_ == State::Preparing; }
    bool checked() const { return checked_; }                 // GitHub a répondu depuis l'ouverture
    const std::string& version() const { return release_.version; } // la nouvelle
    const std::string& notice() const { return notice_; }     // dernier incident
    const std::string& by_hand() const { return by_hand_; }   // pourquoi ce launcher ne peut pas se remplacer ; vide s'il le peut
    std::string page(const std::string& version) const;       // ses nouveautés, sur GitHub

private:
    struct Outcome {
        std::string problem;
        bool for_good = false; // cette version ne convient pas à ce PC : inutile de recommencer seul
    };
    void answered();
    void later(const std::string& why);
    void refuse(const std::string& why);
    std::vector<std::string> curl(const std::string& url, const fs::path& to, uint64_t most) const;
    static Outcome prepare(const Release& release, const Place& place, const std::atomic<bool>& stop);

    Place place_;
    std::string list_, files_, notice_, by_hand_, refused_;
    Release release_;
    State state_ = State::Idle;
    std::unique_ptr<Process> request_;
    std::future<Outcome> preparing_;
    std::shared_ptr<std::atomic<bool>> stop_ = std::make_shared<std::atomic<bool>>(false); // partagé : la préparation peut survivre à cet objet
    bool asked_ = false, checked_ = false;
    double now_ = 0, next_ = 0;
};

// Un seul launcher à la fois touche aux fichiers de mise à jour de `programs` : un autre attend ici qu'il ait fini.
class UpdateTurn {
public:
    explicit UpdateTurn(const fs::path& programs);
    ~UpdateTurn();
    UpdateTurn(const UpdateTurn&) = delete;
    UpdateTurn& operator=(const UpdateTurn&) = delete;
    bool waited() const { return waited_; }

private:
    void* lock_ = nullptr;
    bool held_ = false, waited_ = false;
};

// Refuse un launcher rangé parmi les ROM : rien n'y est jamais écrit. `rom_dir` peut être vide.
void require_replaceable(const fs::path& programs, const fs::path& rom_dir);
// Version prête à être mise en place, vide si aucune.
std::string prepared(const fs::path& programs);
// Remplace les fichiers. En cas d'échec tout est remis comme avant, puis std::runtime_error est levée.
void swap_in(const fs::path& programs);
// Démarre la version mise en place avec ces arguments. Rend faux si l'ancienne a dû être remise.
bool relaunch(const fs::path& programs, const fs::path& data, std::vector<std::string> args);
// Appelés par la nouvelle version : elle fonctionne.
void confirm(const fs::path& programs);
// Efface les restes d'une mise à jour finie.
void tidy(const fs::path& programs);
// Fiche de Windows (« Applications installées ») : l'installateur y a inscrit sa version. Sans effet sur une copie portable.
void record_version(const fs::path& programs, const std::string& key = {});

} // namespace ozld::launcher
