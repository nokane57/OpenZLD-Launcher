#pragma once
#include "account.hpp"
#include "bindings.hpp"
#include "hardware.hpp"
#include "library.hpp"
#include "microphone.hpp"
#include "mods.hpp"
#include "music.hpp"
#include "tray.hpp"
#include "trophies.hpp"
#include "packs.hpp"
#include "update.hpp"
#include <SDL.h>
#include <functional>
#include <future>
#include <imgui.h>
#include <memory>
#include <set>
#include <span>
#include <utility>

namespace ozld::launcher {

// Apparence et mémoire du launcher : data/launcher.cfg.
struct Preferences {
    std::string version;           // dernière version choisie
    Values versions;               // jeu -> version imposée ; vide ou absente : choix automatique
    fs::path background, cover;    // images de l'utilisateur
    uint32_t accent = 0;           // RVB ; 0 : celle du jeu
    int music = 50;                // volume, 0 à 100
    bool playing = true;           // musique en marche
    bool updates = true;           // le launcher se met à jour tout seul
    bool game_views = false;       // en fond, les images du jeu plutôt que l'illustration du launcher
    bool game_font = true;         // écriture du jeu, sinon celle du système
    Values last_played;            // version -> date
    std::string hardware;          // PC pour lequel des réglages ont été proposés (Hardware::signature)

    static Preferences load(const fs::path& path);
    void save(const fs::path& path) const;
};

// Couleurs d'un jeu.
struct Theme {
    uint32_t accent, dim, night, panel, line, button, hover, active, glow;
};

class Ui {
public:
    Ui(SDL_Window* window, SDL_Renderer* renderer, Library& library);
    ~Ui();

    void event(const SDL_Event& e); // avant ImGui ; peut capturer la touche
    bool swallows(const SDL_Event& e) const;
    void frame();
    void finished(int code); // opération de la bibliothèque terminée
    // Fenêtre fermée : poursuit les préparations, en silence.
    void idle();
    // Mesure le PC en arrière-plan ; `simulated` : un PC décrit pour un essai, à la place du vrai.
    void examine(const std::string& simulated = {});
    void start_with(const std::string& id) { start_ = id; } // lancer ce jeu dès que sa ROM est trouvée
    std::string take_ready() { return std::exchange(ready_, {}); } // nom d'un jeu qui vient d'être compilé et essayé
    bool needs_window() const { return !dialog_.title.empty(); }
    Tray::Games playable() const;
    void update(); // compte du site ; à chaque tour, même pendant une partie
    void no_browser() { browser_ = false; } // pour les essais
    const Account& account() const { return account_; }
    // Cherche les nouvelles versions. `from` : version que celle-ci vient de remplacer, vide sinon.
    void watch_updates(const Place& place, const std::string& from) { programs_ = place.programs, updated_from_ = from, updater_ = std::make_unique<Updater>(place); }
    const Updater* updater() const { return updater_.get(); }
    void restart_updated(); // met en place la version prête
    bool must_restart() const { return restart_; }
    bool installing() const { return installing_.valid() || reading_.valid(); }
    bool game_running() const { return library_.busy() && library_.job() == Job::Play; }

private:
    enum class Page { Home, Settings, Trophies, Mods, Manage };
    enum class Tab { Image, Textures, Sound, Controls, Look, Account, Updates };
    struct Picture {
        fs::path path;
        SDL_Texture* texture = nullptr;
        float width = 0, height = 0;
        double since = 0; // affichée depuis
    };
    struct Capture { // en attente d'une touche ou d'un bouton
        bool active = false, pad = false, release = false;
        size_t action = 0, slot = 0;
    };
    struct Dialog {
        std::string title, text, button;
        std::function<void()> action; // vide : simple message
        bool open = false;
        std::string refuse = "Annuler";
    };

    float s(float v) const { return v * scale_; }
    ImU32 color(uint32_t rgb, float alpha = 1) const;
    ImU32 accent(float alpha = 1) const { return color(preferences_.accent ? preferences_.accent : theme_->accent, alpha); }
    void text(ImFont* font, float size, ImU32 color, const std::string& text);
    bool button(const std::string& label, bool primary = false, float width = 0, bool enabled = true);
    void row(const char* label, const char* help = nullptr); // libellé à gauche, réglage à droite
    bool combo(const char* id, const std::vector<std::string>& names, int& index);

    const Picture& decor_picture(const char* file); // image inscrite dans le programme ; sans texture si elle n'y est pas
    bool image(const char* file, ImVec2 center, ImVec2 box, ImU32 tint, bool stretch = false); // au plus grand dans `box` ; faux : rien dessiné
    void end_panel(); // ferme une page et la borde d'or

    void fonts(); // l'écriture du jeu affiché
    void background();
    void navigation();
    void home();
    void player(); // commandes de la musique, en haut à droite
    void music(); // choisit ce qui s'entend
    void start_pending();
    bool chosen(const std::string& game) const; // le joueur a sélectionné la ROM de ce jeu, et elle est toujours là
    const Install* pick(const std::string& game) const; // version à lancer ; nul sans ROM
    void games(const std::string& now); // la liste des jeux, en bas de l'accueil
    void choose_version(const Install& i);
    void prepare_quietly(); // essai, fonds et musique des versions prêtes
    void settings();
    void examined(); // le PC est connu : propose ses réglages, ou les met au premier lancement
    void advise_now();
    std::string advice_text(const Settings& best); // ce qui changerait, une ligne chacun
    void computer(); // le PC et ses réglages conseillés, en haut des réglages d'image
    void image_settings();
    void ray_settings();
    void texture_settings();
    void sound_settings();
    void microphone_settings();
    void microphone_test();
    void controls_settings();
    void look_settings();
    void account_settings();
    void update_settings();
    void update_banner();
    bool restartable() const { return (!library_.busy() || quiet_) && !installing(); }
    void open_page(const std::string& url);
    void mods();
    void mod_row(const mods::Mod& mod, const mods::Target& target, bool first, bool last);
    void trophies();
    void manage();
    void progress_bar(float width);
    void dialogs();

    Install* selected();
    void run(Job job, const std::string& id);
    void play(const std::string& id);
    void choose_rom();
    void rom_added();
    bool can_choose(); // faux, avec un message, si le système n'a pas de fenêtre de choix
    bool dialogs_ = false;
    void prepare(const std::string& id); // compile si besoin, puis essaie
    void compile(const std::string& id); // installe d'abord ce qui manque
    void choose_rom_dir();
    void read_mods();                                     // relit les dossiers des mods et des packs, en arrière-plan
    void choose_mod(bool folder, bool pack = false);
    void install_mod(const fs::path& source, bool pack);  // en arrière-plan
    void mods_ready();                                    // reprend le résultat des deux
    bool mods_free() const { return !reading_.valid() && !installing_.valid() && !library_.busy(); }
    void open_folder(const fs::path& dir);
    void mod_pictures_clear() { forget_pictures_ = true; } // au début de l'image suivante
    void choose_image(fs::path& target);
    void message(std::string title, std::string text);
    void bind(const std::string& name);
    void load(Picture& picture, const fs::path& path, int widest = 0); // widest : réduit l'image, pour une vignette
    void draw(Picture& picture, std::span<const uint8_t> file, int widest = 0);
    void save_settings();
    void save_preferences() { preferences_.save(library_.data() / "launcher.cfg"); }

    SDL_Window* window_;
    SDL_Renderer* renderer_;
    Library& library_;
    launcher::Account account_;
    std::unique_ptr<Updater> updater_;
    fs::path programs_;
    std::string updated_from_;
    bool restart_ = false, hide_banner_ = false;
    bool browser_ = true, opened_ = true; // opened_ : la page du code a été montrée
    Settings settings_, saved_;
    Preferences preferences_;
    mods::Collection mods_, packs_;
    struct Lists { mods::Collection mods, packs; };
    struct Installed { mods::Collection all; std::string id; bool pack; };
    std::future<Lists> reading_;
    std::future<Installed> installing_;
    std::map<std::string, Picture> mod_pictures_, game_pictures_, decors_;
    bool forget_pictures_ = false;
    Music music_;
    // Essai du micro : ouvert à la demande du joueur, fermé dès que l'onglet Son n'est plus à l'écran.
    struct {
        std::unique_ptr<melody::Microphone> ear;
        std::string device, last; // micro essayé ; dernier air entendu
        melody::Heard heard;
        uint64_t drawn = 0;       // dernier affichage, en ms
    } hearing_;
    const Theme* theme_;
    std::vector<fs::path> tracks_; // liste d'écoute du jeu affiché
    std::map<std::string, size_t> track_; // jeu -> place dans sa liste
    std::string ready_, start_;
    bool compiled_now_ = false; // l'essai en cours suit une compilation demandée
    std::optional<trophies::Book> book_; // relu quand la page est affichée : le jeu peut tourner
    double book_time_ = 0;
    Page page_ = Page::Home;
    Tab tab_ = Tab::Image;
    Capture capture_;
    Dialog dialog_;
    Picture background_, former_, cover_; // former_ : le fond qui s'efface
    std::vector<fs::path> views_;         // fonds de la version choisie
    std::string views_id_;
    size_t view_ = 0;
    std::future<Hardware> examining_;
    Hardware pc_;
    bool simulated_ = false, asked_ = false; // asked_ : une mesure a été demandée
    std::optional<Settings> before_; // réglages remplacés par les conseillés
    SDL_GameController* pad_ = nullptr;
    struct Fonts { ImFont *ui = nullptr, *bold = nullptr, *title = nullptr, *italic = nullptr; };
    ImFont *ui_ = nullptr, *bold_ = nullptr, *title_ = nullptr, *italic_ = nullptr; // en service
    Fonts system_;
    std::string system_file_;
    std::map<std::string, ImFont*> game_fonts_;                       // jeu -> son écriture ; nul : impossible à lire
    std::map<std::string, std::future<Bytes>> reading_fonts_;         // en cours de lecture dans la ROM
    float scale_ = 1;
    bool styled_ = false, quiet_ = false; // quiet_ : opération lancée par le launcher lui-même
    bool no_quiet_ = false;                // l'utilisateur a annulé : plus rien de lancé sans lui jusqu'à la fermeture
    std::set<std::string> tried_;
    uint32_t log_time_ = 0;
    std::string log_text_;
    fs::path log_path_;
};

} // namespace ozld::launcher
