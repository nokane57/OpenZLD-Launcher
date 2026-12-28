#include "library.hpp"
#include "font.hpp"
#include "hash.hpp"
#include "rom.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

namespace ozld::launcher {

namespace {
#ifdef _WIN32
constexpr const char *kExe = ".exe", *kModule = "jeu.dll";
#else
constexpr const char *kExe = "", *kModule = "jeu.so";
#endif
constexpr const char* kPictureFrame = "600"; // la lune et le cavalier de l'introduction

} // namespace

static std::string place(const std::string& region) { return region == "EUROPE" ? "Europe" : region == "USA" ? "États-Unis" : "Japon"; }
std::string Install::label() const { return place(region) + " · " + revision; }

static RomFile inspect(const fs::path& path) {
    RomFile rom{path, {}, {}, {}, {}};
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size < 0x100000 || size > 0x4000000) return rom;
    // L'en-tête d'abord : un dossier quelconque peut contenir beaucoup d'autres fichiers.
    Bytes head(0x1000);
    std::ifstream(path, std::ios::binary).read(reinterpret_cast<char*>(head.data()), std::streamsize(head.size()));
    if (n64::detect_byte_order(head) == n64::ByteOrder::Unknown) return rom;
    Bytes data = read_file(path);
    data = n64::to_z64(std::move(data), n64::detect_byte_order(data));
    rom.title = n64::read_header(data).title;
    rom.sha1 = sha1(data);
    if (const auto known = n64::identify(rom.sha1)) {
        rom.name = known->game + " (" + place(known->region) + " " + known->revision + ")";
        if (known->playable()) rom.profile = known->profile->id;
    }
    return rom;
}

std::string read_tail(const fs::path& path, size_t bytes) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const auto size = size_t(in.tellg()), from = size > bytes ? size - bytes : 0;
    std::string text(size - from, '\0');
    in.seekg(std::streamoff(from));
    in.read(text.data(), std::streamsize(text.size()));
    text.resize(size_t(in.gcount()));
    if (from) text.erase(0, text.find('\n') + 1);
    std::erase(text, '\r');
    return text;
}

Library::Library(Config config, fs::path programs) : config_(std::move(config)), programs_(std::move(programs)) {
    for (auto& p : n64::profiles()) if (p.supported()) installs.push_back({p.id, p.game->name, p.region, p.revision, {}, false});
    refresh();
    scan();
}

Tools Library::tools() const { return find_tools(data(), programs_); }
fs::path Library::program(const std::string& id) const { return tools().engine / (std::string(id.starts_with("mm-") ? "majora" : "ocarina") + kExe); }
fs::path Library::module(const std::string& id) const { return game_dir(id) / kModule; }
fs::path Library::log(const std::string& id, Job job) const {
    return data() / "logs" / (id + (job == Job::Play ? "" : job == Job::Check ? "-verification" : job == Job::Install ? "-installation" : job == Job::Ambience ? "-ambiance" : "-compilation") + ".log");
}
fs::path Library::picture(const std::string& id) const { return data() / "captures" / (id + "-" + kPictureFrame + ".bmp"); }

const Install* Library::pick(const std::string& game, const std::string& chosen) const {
    const Install* best = nullptr;
    int rank = 0;
    fs::file_time_type latest{};
    for (auto& i : installs) {
        if (i.game != game || i.rom.empty()) continue;
        if (i.id == chosen) return &i;
        std::error_code ec;
        const auto played = i.compiled ? fs::last_write_time(data() / "saves" / (i.id + ".sav"), ec) : fs::file_time_type{};
        const int mine = !i.compiled ? 1 : ec ? 2 : 3;
        if (mine > rank || (mine == 3 && rank == 3 && played > latest)) best = &i, rank = mine, latest = played;
    }
    return best;
}

void Library::scan_if_changed() {
    std::error_code ec;
    try {
        if (const auto now = fs::last_write_time(config_.n64_rom_dir(), ec); !ec && now != scanned_) scan();
    } catch (const std::exception&) {} // aucun dossier choisi : rien à surveiller
}

fs::path Library::ambience(const std::string& id) const {
    const auto folder = [&](const std::string& v) { return data() / "ambiance" / v; };
    const auto whole = [&](const std::string& v) { return fs::exists(folder(v) / "theme.wav") && fs::exists(folder(v) / "musique"); };
    if (whole(id)) return folder(id);
    const auto me = std::ranges::find(installs, id, &Install::id);
    for (auto& i : installs) if (me != installs.end() && i.game == me->game && whole(i.id)) return folder(i.id);
    return {};
}

namespace {
constexpr size_t kDigest = 40; // SHA-1 du fichier de police, écrit devant lui : une copie abîmée n'est jamais lue
fs::path font_path(const fs::path& data, const std::string& id) { return data / "polices" / (id + "-1.police"); } // 1 : version du tracé
}

Bytes Library::saved_font(const fs::path& data, const std::string& id) {
    const fs::path path = font_path(data, id);
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return {};
    const Bytes all = read_file(path);
    if (all.size() <= kDigest) return {};
    Bytes font(all.begin() + kDigest, all.end());
    return sha1(font) == std::string(all.begin(), all.begin() + kDigest) ? font : Bytes();
}

Bytes Library::font(const fs::path& data, const Install& install) {
    if (Bytes saved = saved_font(data, install.id); !saved.empty()) return saved;
    if (install.rom.empty()) return {};
    try {
        const auto rom = n64::open_rom_file(install.rom, install.id);
        if (!rom) return {};
        const Bytes font = n64::game_font(*rom);
        const std::string digest = sha1(font);
        Bytes all(digest.begin(), digest.end());
        all.insert(all.end(), font.begin(), font.end());
        write_file(font_path(data, install.id), all);
        return font;
    } catch (const std::exception&) { return {}; } // le launcher garde la police du système
}

Library::ScanResult Library::scan_folder(const fs::path& dir) {
    ScanResult out;
    try {
        if (!fs::is_directory(dir)) throw std::runtime_error("Dossier inaccessible : " + utf8(dir));
        for (auto& f : fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied)) {
            std::error_code ec;
            if (!f.is_regular_file(ec)) continue;
            if (RomFile rom = inspect(f.path()); !rom.sha1.empty()) out.roms.push_back(std::move(rom));
        }
        std::ranges::sort(out.roms, {}, &RomFile::path);
    } catch (const std::exception& e) {
        out.error = e.what();
    }
    return out;
}

void Library::scan() {
    if (scanning()) return;
    scan_error.clear();
    try {
        const fs::path dir = config_.n64_rom_dir();
        std::error_code ec;
        scanned_ = fs::last_write_time(dir, ec);
        scan_ = std::async(std::launch::async, scan_folder, dir);
    } catch (const std::exception& e) {
        scan_error = e.what();
    }
}

void Library::add(const fs::path& path) {
    if (adding()) return;
    add_error.clear();
    add_ = std::async(std::launch::async, inspect, path);
}

void Library::set_rom_dir(const fs::path& dir) {
    // Le launcher écrit ses réglages et ses journaux dans data : ce dossier et celui des ROM doivent rester séparés.
    if (is_inside(data(), dir) || is_inside(dir, data())) throw std::runtime_error("choisissez un dossier de ROM séparé de celui d'OpenZLD");
    config_.set_n64_rom_dir(dir);
    scan();
}

void Library::refresh() {
    const Tools t = tools();
    for (auto& i : installs) {
        i.compiled = fs::exists(program(i.id)) && fs::exists(module(i.id)) && read_values(game_dir(i.id) / "version.cfg")["moteur"] == t.link;
        const auto rom = std::ranges::find(roms, i.id, &RomFile::profile);
        i.rom = rom == roms.end() ? fs::path() : rom->path;
        if (const fs::path chosen = config_.rom_file(i.id); !chosen.empty() && fs::exists(chosen)) i.rom = chosen;
    }
}

bool Library::can_compile() const { return tools().available(); }
bool Library::must_install() const { return !tools().ready(); }
uint64_t Library::install_size() const { return tools().missing(); }

void Library::start(Job job, const std::string& id) {
    if (busy()) throw std::logic_error("opération déjà en cours");
    std::vector<std::string> args;
    fs::path exe = program(id);
    if (job == Job::Check) args = {"--frames", kPictureFrame, "--fast", "--check", "--shot", kPictureFrame};
    if (job == Job::Ambience) args = {"--ambience", utf8(data() / "ambiance" / id)};
    if (job != Job::Compile && job != Job::Install) args.insert(args.begin(), {"--module", utf8(module(id))});
    if (job == Job::Compile) {
        const Tools t = tools();
        exe = t.engine / (std::string("n64build") + kExe);
        args = {id, utf8(game_dir(id)), "--zig", utf8(t.zig), "--moteur", utf8(t.engine / "liaison")};
    }
    if (job == Job::Install) exe = programs_ / (std::string("OpenZLD-Launcher") + kExe), args = {"--installer"};
    process_ = std::make_unique<Process>(exe, args, config_.root, log(id, job));
    job_ = job, target_ = id, progress_ = -1, tick_ = 0, stage_ = job == Job::Check ? "Vérification" : job == Job::Install ? "Téléchargement du moteur et du compilateur" : job == Job::Ambience ? "Fonds d'écran et musique du jeu" : "Préparation";
}

std::vector<fs::path> Library::compiled_files(const std::string& id) const {
    if (!fs::exists(game_dir(id))) return {};
    return {game_dir(id)};
}

void Library::remove(const std::string& id) {
    if (busy()) throw std::logic_error("opération déjà en cours");
    for (auto& path : compiled_files(id)) {
        try {
            require_outside_rom_dir(path, config_.n64_rom_dir());
        } catch (const std::exception&) {
            refresh();
            throw;
        }
        fs::remove_all(path);
    }
    refresh();
}

std::optional<int> Library::update() {
    if (scan_.valid() && scan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        auto result = scan_.get();
        roms = std::move(result.roms), scan_error = std::move(result.error);
        refresh();
    }
    if (add_.valid() && add_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            RomFile rom = add_.get();
            if (!rom.profile.empty()) config_.set_rom_file(rom.profile, rom.path), refresh();
            added = std::move(rom);
        } catch (const std::exception& e) {
            add_error = e.what();
        }
    }
    if (!process_) return {};
    if ((job_ == Job::Compile || job_ == Job::Install || job_ == Job::Ambience) && tick_++ % 15 == 0) {
        // Le témoin est écrit quand toute la ROM est traduite ; la compilation n'en est alors qu'à son début.
        const bool translated = fs::exists(game_dir(target_) / "travail" / "stamp");
        if (job_ == Job::Compile) stage_ = translated ? "Compilation en code natif" : "Extraction de la ROM et traduction du code";
        // n64build et l'installation écrivent « [12/131] » à chaque étape.
        const std::string text = read_tail(log(target_, job_), 4096);
        if (const size_t at = text.rfind("\n["); at != std::string::npos) {
            int done = 0, total = 0;
            if (std::sscanf(text.c_str() + at, "\n[%d/%d]", &done, &total) == 2 && total > 0) progress_ = float(done) / float(total);
        }
    }
    const auto code = process_->exit_code();
    if (code) process_.reset(), refresh();
    return code;
}

} // namespace ozld::launcher
