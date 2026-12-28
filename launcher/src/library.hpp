#pragma once
// Versions du jeu : ROM trouvées, programmes compilés, opérations longues. Aucune interface ici.
#include "platform.hpp"
#include "process.hpp"
#include "tools.hpp"
#include <future>
#include <optional>

namespace ozld::launcher {

struct Install {
    std::string id, game, region, revision;
    fs::path rom;          // vide : aucune ROM valide trouvée
    bool compiled = false; // le programme natif existe
    bool ready() const { return compiled && !rom.empty(); }
    std::string label() const;
};

// Fichier N64 du dossier des ROM.
struct RomFile {
    fs::path path;
    std::string sha1;       // vide : ce n'est pas une ROM N64
    std::string profile;    // vide si le jeu ne peut pas être joué ici
    std::string name;       // jeu, région et révision ; vide si le SHA-1 est inconnu
    std::string title;      // inscrit dans l'en-tête
};

enum class Job { Play, Check, Compile, Install, Ambience };

class Library {
public:
    // `programs` : dossier des exécutables, celui du launcher.
    Library(Config config, fs::path programs);

    const Config& config() const { return config_; }
    fs::path data() const { return config_.data_dir(); }
    fs::path log(const std::string& id, Job job) const;
    fs::path picture(const std::string& id) const; // image du jeu relevée par la vérification

    // Version à lancer pour ce jeu : `chosen` si sa ROM est là, sinon celle dont la partie est la plus récente, sinon la première prête,
    // sinon la première dont la ROM est là. Nul si aucune ROM de ce jeu n'est trouvée.
    const Install* pick(const std::string& game, const std::string& chosen = {}) const;
    // Relance la recherche si le contenu du dossier des ROM a changé depuis la dernière.
    void scan_if_changed();

    // Dossier des fonds d'écran et de la musique : ceux de cette version, sinon d'une autre version du même jeu, sinon vide.
    fs::path ambience(const std::string& id) const;

    // Police du jeu de cette version, tirée de sa ROM et gardée dans data/polices. Vide si la ROM manque ou n'a pas livré ses lettres.
    // Sans lien avec l'objet : la lecture se fait en arrière-plan.
    static Bytes font(const fs::path& data, const Install& install);
    static Bytes saved_font(const fs::path& data, const std::string& id); // seulement si elle est déjà faite, et entière

    std::vector<Install> installs;
    std::vector<RomFile> roms;
    std::string scan_error;

    void scan(); // en arrière-plan
    bool scanning() const { return scan_.valid(); }
    // Identifie en arrière-plan un fichier choisi par l'utilisateur ; s'il est jouable, il est retenu pour sa version.
    void add(const fs::path& path);
    bool adding() const { return add_.valid(); }
    std::optional<RomFile> added; // résultat, à reprendre par l'interface
    std::string add_error;
    void set_rom_dir(const fs::path& dir);

    // Une seule opération à la fois.
    void start(Job job, const std::string& id);
    void cancel() { process_.reset(); }
    bool busy() const { return process_ != nullptr; }
    Job job() const { return job_; }
    const std::string& target() const { return target_; }
    // Avancement de la compilation, de 0 à 1 ; négatif s'il n'est pas encore connu.
    float progress() const { return progress_; }
    const char* stage() const { return stage_; }

    bool can_compile() const;      // moteur et compilateur là, ou téléchargeables
    bool must_install() const;     // il faut d'abord Job::Install
    uint64_t install_size() const; // octets à télécharger
    std::vector<fs::path> compiled_files(const std::string& id) const; // existants
    void remove(const std::string& id); // efface compiled_files

    // À appeler à chaque image. Renvoie le code de sortie quand l'opération se termine.
    std::optional<int> update();

    fs::path program(const std::string& id) const; // le moteur, avec l'icône de ce jeu

private:
    struct ScanResult {
        std::vector<RomFile> roms;
        std::string error;
    };
    static ScanResult scan_folder(const fs::path& dir);
    void refresh();
    Tools tools() const;
    fs::path game_dir(const std::string& id) const { return data() / "jeux" / id; }
    fs::path module(const std::string& id) const; // le jeu traduit

    Config config_;
    fs::path programs_;
    std::future<ScanResult> scan_;
    fs::file_time_type scanned_{}; // date du dossier à la dernière recherche
    std::future<RomFile> add_;
    std::unique_ptr<Process> process_;
    Job job_ = Job::Play;
    std::string target_;
    float progress_ = -1;
    const char* stage_ = "";
    int tick_ = 0;
};

std::string read_tail(const fs::path& path, size_t bytes); // fin d'un journal, coupée au début d'une ligne

} // namespace ozld::launcher
