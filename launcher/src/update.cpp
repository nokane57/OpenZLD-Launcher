#include "update.hpp"
#include "hash.hpp"
#include "tools.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <json/json.hpp>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#endif

namespace ozld::launcher {

namespace {
using json = nlohmann::json;
#ifdef _WIN32
constexpr const char *kProgram = "OpenZLD-Launcher.exe", *kAsset = "OpenZLD-Launcher-windows-portable.zip";
#else
constexpr const char *kProgram = "OpenZLD-Launcher", *kAsset = "OpenZLD-Launcher.flatpak";
#endif
constexpr uint64_t kMostList = 4 << 20, kMostFile = 200 << 20;
constexpr double kEvery = 6 * 3600, kRetry = 30 * 60; // secondes

// Tout se passe dans un dossier voisin du programme, donc sur le même disque : un remplacement n'est qu'un changement de nom.
fs::path work(const fs::path& programs) { return programs / "mise-a-jour"; }
fs::path fresh(const fs::path& programs) { return work(programs) / "neuf"; }
fs::path former(const fs::path& programs) { return work(programs) / "ancien"; }
fs::path ready_file(const fs::path& programs) { return work(programs) / "prete.cfg"; }
fs::path alive_file(const fs::path& programs) { return work(programs) / "demarre"; }
fs::path state_file(const fs::path& data) { return data / "mise-a-jour" / "etat.cfg"; }

std::optional<std::array<int, 3>> numbers(const std::string& v) {
    std::array<int, 3> out{};
    size_t at = 0;
    for (int i = 0; i < 3; i++) {
        const size_t end = i < 2 ? v.find('.', at) : v.size();
        if (end == v.npos || end == at || end - at > 5) return {};
        for (; at < end; at++) {
            if (v[at] < '0' || v[at] > '9') return {};
            out[size_t(i)] = out[size_t(i)] * 10 + (v[at] - '0');
        }
        at++;
    }
    return out;
}
bool digest_like(const std::string& s) { return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos; }
// Un fichier du programme : un nom simple, jamais un chemin ni un fichier de réglages.
bool program_file(const std::string& name) {
    return !name.empty() && name.size() < 80 && name[0] != '.' && std::ranges::all_of(name, [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-' || c == '_'; }) && !name.ends_with(".cfg");
}
std::string text_of(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return {};
    const Bytes all = read_file(path);
    return {all.begin(), all.end()};
}
// Vide si le programme a dû être arrêté : trop long, ou le launcher se ferme.
std::optional<int> wait(Process& p, int seconds, const std::atomic<bool>& stop) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (!stop && std::chrono::steady_clock::now() < end) {
        if (const auto code = p.exit_code()) return code;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return {};
}
void refuse_version(const fs::path& data, const std::string& version, const std::string& why) {
    fs::create_directories(state_file(data).parent_path());
    update_values(state_file(data), {{"ecartee", version}, {"raison", why}});
}
} // namespace

bool newer(const std::string& a, const std::string& b) {
    const auto x = numbers(a), y = numbers(b);
    return x && y && *x > *y;
}

std::optional<Release> newest(const std::string& list, const std::string& files, const std::string& asset, const std::string& current) {
    const json all = json::parse(list, nullptr, false);
    if (!all.is_array()) throw std::runtime_error("GitHub a répondu autre chose que la liste des versions.");
    const auto text = [](const json& j, const char* key) { const auto it = j.find(key); return it != j.end() && it->is_string() ? it->get<std::string>() : std::string(); };
    const auto no = [](const json& j, const char* key) { const auto it = j.find(key); return it != j.end() && it->is_boolean() && !it->get<bool>(); };
    std::optional<Release> best;
    for (auto& r : all) {
        // « v1.2.3 » seulement : le moteur est publié au même endroit, sous un autre nom.
        const std::string tag = r.is_object() ? text(r, "tag_name") : "";
        if (!tag.starts_with('v') || !no(r, "draft") || !no(r, "prerelease") || !newer(tag.substr(1), best ? best->version : current)) continue;
        const auto assets = r.find("assets");
        if (assets == r.end() || !assets->is_array()) continue;
        for (auto& a : *assets) {
            if (!a.is_object() || text(a, "name") != asset) continue;
            const auto size = a.find("size");
            const std::string digest = text(a, "digest");
            if (size == a.end() || !size->is_number_unsigned() || !digest.starts_with("sha256:")) continue;
            const Release found{tag.substr(1), text(a, "browser_download_url"), digest.substr(7), size->get<uint64_t>()};
            if (found.url == files + tag + "/" + asset && digest_like(found.sha256) && found.size && found.size <= kMostFile) best = found;
        }
    }
    return best;
}

Updater::Updater(Place place) : place_(std::move(place)), list_(built_in("maj.liste")), files_(built_in("maj.fichiers")) {
    if (const std::string start = "http://127.0.0.1:"; place_.server.starts_with(start) && place_.server.size() > start.size() && place_.server.find_first_not_of("0123456789", start.size()) == std::string::npos)
        list_ = place_.server + "/liste", files_ = place_.server + "/fichiers/";
#ifdef _WIN32
    if (find_tools(place_.data, place_.programs).engine == place_.programs) by_hand_ = "Ce launcher a été construit sur ce PC : il ne se remplace pas lui-même.";
    else if (!fs::exists(place_.programs / kProgram)) by_hand_ = std::string("Le programme a été renommé : il doit s'appeler ") + kProgram + " pour se mettre à jour seul.";
    else if (!place_.rom_dir.empty()) {
        try { require_replaceable(place_.programs, place_.rom_dir); }
        catch (const std::exception&) { by_hand_ = "Le launcher se trouve dans le dossier de vos ROM, où rien n'est jamais écrit. Déplacez-le pour qu'il se mette à jour seul."; }
    }
#else
    by_hand_ = "Sous Linux, le launcher est installé par le système : téléchargez le nouveau paquet pour le mettre à jour.";
#endif
    const Values v = read_values(state_file(place_.data));
    if (const auto it = v.find("ecartee"); it != v.end() && newer(it->second, launcher::version())) {
        refused_ = it->second;
        const auto why = v.find("raison");
        notice_ = "La version " + refused_ + " a été écartée. " + (why == v.end() ? "" : why->second);
    }
    if (const std::string v2 = prepared(place_.programs); by_hand_.empty() && newer(v2, launcher::version())) release_.version = v2, state_ = State::Ready;
}

Updater::~Updater() {
    // Windows ou un antivirus peut retenir le lancement d'un programme neuf : fermer le launcher n'attend pas plus.
    *stop_ = true;
    if (preparing_.valid()) preparing_.wait_for(std::chrono::seconds(5));
}

std::string Updater::page(const std::string& version) const { return built_in("maj.page") + "v" + version; }

void Updater::check() {
    if (busy() || state_ == State::Ready) return;
    asked_ = true, next_ = 0, refused_.clear(), notice_.clear();
}

void Updater::later(const std::string& why) {
    request_.reset();
    state_ = State::Idle, notice_ = why, next_ = now_ + kRetry;
}

void Updater::refuse(const std::string& why) {
    refused_ = release_.version;
    try { refuse_version(place_.data, refused_, why); } catch (const std::exception&) {} // sinon elle sera seulement réessayée à la prochaine ouverture
    later("La version " + refused_ + " a été écartée. " + why);
}

std::vector<std::string> Updater::curl(const std::string& url, const fs::path& to, uint64_t most) const {
    const std::string only = url.starts_with("https:") ? "=https" : "=http"; // en clair, seulement vers ce PC (essais)
    std::vector<std::string> args{"-q", "--proto", only, "--proto-redir", only, "--fail", "--location", "--max-redirs", "5", "--silent", "--show-error", "--connect-timeout", "20", "--speed-limit", "500", "--speed-time", "60",
                                  "--user-agent", std::string("OpenZLD-Launcher/") + launcher::version(), "--max-filesize", std::to_string(most), "--output", utf8(to)};
    if (only == "=http") args.insert(args.end(), {"--noproxy", "*"});
    args.push_back(url);
    return args;
}

void Updater::update(double now, bool automatic, bool free) {
    now_ = now;
    try {
        if (request_) {
            if (const auto code = request_->exit_code()) {
                request_.reset();
                if (*code) return later("GitHub ne répond pas : la recherche de mise à jour n'a pas abouti. Nouvel essai plus tard.");
                if (state_ == State::Checking) answered();
                else state_ = State::Preparing;
            }
            return;
        }
        if (state_ == State::Preparing) {
            if (!preparing_.valid()) { // l'essai ouvre une fenêtre cachée : jamais pendant une partie
                if (!free) return;
                std::packaged_task<Outcome()> work([r = release_, p = place_, stop = stop_] { return prepare(r, p, *stop); });
                preparing_ = work.get_future();
                std::thread(std::move(work)).detach();
                return;
            }
            if (preparing_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
            const Outcome done = preparing_.get();
            if (done.problem.empty()) state_ = State::Ready, notice_.clear();
            else if (done.for_good) refuse(done.problem);
            else later(done.problem);
            return;
        }
        if (state_ == State::Ready || now < next_ || (!automatic && !asked_)) return;
        asked_ = false;
        const fs::path dir = place_.data / "mise-a-jour";
        if (!place_.rom_dir.empty()) require_outside_rom_dir(dir, place_.rom_dir);
        fs::create_directories(dir);
        fs::remove(dir / "liste");
        state_ = State::Checking;
        request_ = std::make_unique<Process>(system_program("curl"), curl(list_, dir / "liste", kMostList), dir, dir / "curl.log");
    } catch (const std::exception& e) {
        later(e.what());
    }
}

void Updater::answered() {
    const fs::path list = place_.data / "mise-a-jour" / "liste";
    const std::string said = text_of(list);
    fs::remove(list);
    const auto found = newest(said, files_, kAsset, launcher::version());
    checked_ = true, next_ = now_ + kEvery;
    if (refused_.empty()) notice_.clear();
    state_ = State::Idle;
    if (!found || found->version == refused_) return;
    release_ = *found;
    refused_.clear(), notice_.clear();
    if (by_hand_.empty()) {
        require_replaceable(place_.programs, place_.rom_dir); // le dossier des ROM a pu changer depuis l'ouverture
        try { write_file(work(place_.programs) / "essai", std::string("1")), fs::remove(work(place_.programs) / "essai"); }
        catch (const std::exception&) { by_hand_ = "Windows empêche le launcher d'écrire dans son propre dossier : la mise à jour est à installer à la main."; }
    }
    if (!by_hand_.empty()) { state_ = State::Available; return; }
    fs::create_directories(work(place_.programs));
    state_ = State::Downloading;
    request_ = std::make_unique<Process>(system_program("curl"), curl(release_.url, work(place_.programs) / "archive.zip", release_.size), place_.data, place_.data / "mise-a-jour" / "curl.log");
}

Updater::Outcome Updater::prepare(const Release& release, const Place& place, const std::atomic<bool>& stop) {
    const fs::path dir = work(place.programs), archive = dir / "archive.zip", unpacked = dir / "deballe", target = fresh(place.programs), log = place.data / "mise-a-jour" / "preparation.log";
    try {
        require_replaceable(place.programs, place.rom_dir);
        const Bytes data = read_file(archive);
        if (data.size() != release.size || sha256(data) != release.sha256) {
            fs::remove(archive);
            return {"Le fichier téléchargé n'est pas celui publié : il a été effacé sans être ouvert. Nouvel essai plus tard."};
        }
        fs::remove_all(unpacked), fs::remove_all(target);
        fs::create_directories(unpacked), fs::create_directories(target);
        {
            Process tar(system_program("tar"), {"-xf", utf8(archive), "-C", utf8(unpacked)}, place.data, log);
            const auto code = wait(tar, 120, stop);
            if (code != 0) return {"L'archive de la mise à jour n'a pas pu être ouverte."};
        }
        Values ready{{"version", release.version}};
        for (auto& f : fs::directory_iterator(unpacked / "OpenZLD-Launcher")) {
            const std::string name = utf8(f.path().filename());
            if (name.ends_with(".cfg")) continue; // les réglages du joueur restent les siens
            if (!program_file(name) || !f.is_regular_file() || f.is_symlink()) return {"L'archive publiée contient un fichier inattendu : " + name, true};
            ready["fichier." + name] = sha256(read_file(f.path()));
            fs::rename(f.path(), target / name);
        }
        fs::remove_all(unpacked), fs::remove(archive);
        if (!ready.contains(std::string("fichier.") + kProgram)) return {"L'archive publiée ne contient pas le launcher.", true};
        {
            // Le nouveau programme s'ouvre-t-il ici, et est-il bien la version annoncée ?
            Process trial(target / kProgram, {"--essai"}, place.data, log);
            const auto code = wait(trial, 60, stop);
            std::string said = text_of(log);
            std::erase(said, '\r');
            if (stop) return {"Essai interrompu."};
            if (code != 0 || said != "OpenZLD-Launcher " + release.version + "\n") return {"Elle ne s'est pas ouverte correctement pendant l'essai. Votre version actuelle est intacte.", true};
        }
        if (find_tools(place.data, place.programs).ready()) {
            // Son moteur d'abord : après la mise à jour, les jeux restent jouables même sans Internet. L'ancien moteur reste en place.
            Process engine(target / kProgram, {"--installer", "--garder"}, place.root, log);
            if (wait(engine, 3600, stop) != 0) return {"Le moteur de la version " + release.version + " n'a pas pu être téléchargé. Nouvel essai plus tard."};
        }
        if (stop) return {"Préparation interrompue."};
        std::string text;
        for (auto& [key, value] : ready) text += key + " = " + value + "\n";
        write_file(ready_file(place.programs), text); // en dernier : sa présence veut dire que tout est là
        return {};
    } catch (const std::exception& e) {
        return {std::string("Mise à jour interrompue : ") + e.what()};
    }
}

void require_replaceable(const fs::path& programs, const fs::path& rom_dir) {
    if (rom_dir.empty()) return;
    require_outside_rom_dir(programs, rom_dir);
    require_apart_from_rom_dir(work(programs), rom_dir);
}

std::string prepared(const fs::path& programs) {
    const Values v = read_values(ready_file(programs));
    const auto it = v.find("version");
    return it != v.end() && numbers(it->second) ? it->second : std::string();
}

void confirm(const fs::path& programs) {
    try { write_file(alive_file(programs), std::string(version())); } catch (const std::exception&) {} // au pire, l'ancienne attend un peu plus
}

void tidy(const fs::path& programs) {
    std::error_code ec;
    if (!fs::exists(work(programs), ec)) return;
    for (const fs::path& p : {ready_file(programs), alive_file(programs), work(programs) / "archive.zip", work(programs) / "deballe", fresh(programs), former(programs)}) fs::remove_all(p, ec);
    fs::remove(work(programs), ec); // seulement s'il est vide
}

#ifdef _WIN32
UpdateTurn::UpdateTurn(const fs::path& programs) {
    std::error_code ec;
    const fs::path place = fs::weakly_canonical(programs, ec);
    std::wstring name = (ec ? programs : place).wstring();
    CharLowerBuffW(name.data(), DWORD(name.size()));
    const std::string key = sha256(ByteView(reinterpret_cast<const uint8_t*>(name.data()), name.size() * sizeof(wchar_t))).substr(0, 32);
    lock_ = CreateMutexW(nullptr, FALSE, (L"Local\\OpenZLD-maj-" + std::wstring(key.begin(), key.end())).c_str());
    if (!lock_) return;
    const auto wait = [&](DWORD ms) { const DWORD r = WaitForSingleObject(lock_, ms); return r == WAIT_OBJECT_0 || r == WAIT_ABANDONED; };
    held_ = wait(0);
    if (!held_) waited_ = true, held_ = wait(90'000); // plus que le délai donné à une nouvelle version pour démarrer
    if (!held_) { CloseHandle(lock_); throw std::runtime_error("une mise à jour est déjà en cours"); }
}
UpdateTurn::~UpdateTurn() {
    if (!lock_) return;
    if (held_) ReleaseMutex(lock_);
    CloseHandle(lock_);
}

namespace {
void rename_or_throw(const fs::path& from, const fs::path& to) {
    // Un antivirus peut tenir un fichier neuf quelques instants.
    for (int i = 0;; i++) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return;
        const DWORD error = GetLastError();
        if (i == 20 || (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED)) throw std::runtime_error("fichier impossible à remplacer (erreur " + std::to_string(error) + ") : " + utf8(to.filename()));
        Sleep(100);
    }
}

struct Move { fs::path from, to; };
// Défait dans l'ordre inverse. Un pas impossible n'empêche pas les autres.
void undo(const std::vector<Move>& done) {
    for (auto m = done.rbegin(); m != done.rend(); ++m) try { rename_or_throw(m->to, m->from); } catch (const std::exception&) {}
}

HANDLE start(const fs::path& program, const std::vector<std::string>& args) {
    std::wstring line = L"\"" + program.wstring() + L"\"";
    for (auto& a : args) { // mêmes règles que Process : une barre inverse ne compte que devant un guillemet
        line += L" \"";
        size_t slashes = 0;
        for (const wchar_t c : from_utf8(a).wstring()) {
            if (c == L'\\') { slashes++; continue; }
            line.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\'), slashes = 0;
            line += c;
        }
        line.append(slashes * 2, L'\\') += L'"';
    }
    STARTUPINFOW about{};
    about.cb = sizeof(about);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &about, &info)) return nullptr;
    CloseHandle(info.hThread);
    return info.hProcess;
}
} // namespace

void swap_in(const fs::path& programs) {
    const Values ready = read_values(ready_file(programs));
    std::vector<std::string> names;
    for (auto& [key, digest] : ready) {
        if (!key.starts_with("fichier.")) continue;
        const std::string name = key.substr(8);
        std::error_code ec;
        const fs::path file = fresh(programs) / name;
        if (!program_file(name) || !fs::is_regular_file(file, ec) || sha256(read_file(file)) != digest) {
            tidy(programs);
            throw std::runtime_error("la mise à jour préparée est incomplète ou abîmée : elle sera téléchargée à nouveau");
        }
        if (name != kProgram) names.push_back(name);
    }
    if (!newer(prepared(programs), version()) || !ready.contains(std::string("fichier.") + kProgram)) {
        tidy(programs);
        throw std::runtime_error("aucune version plus récente n'est prête");
    }
    names.push_back(kProgram); // en dernier : jusque-là, l'ancien launcher est entier
    std::error_code ec;
    fs::remove_all(former(programs), ec), fs::remove(alive_file(programs), ec);
    fs::create_directories(former(programs));
    std::vector<Move> done;
    try {
        const auto move = [&](const fs::path& from, const fs::path& to) { rename_or_throw(from, to), done.push_back({from, to}); };
        for (auto& n : names) {
            if (fs::exists(programs / n)) move(programs / n, former(programs) / n);
            move(fresh(programs) / n, programs / n);
        }
    } catch (const std::exception&) {
        undo(done);
        throw;
    }
}

bool relaunch(const fs::path& programs, const fs::path& data, std::vector<std::string> args) {
    const std::string fresh_version = prepared(programs);
    const Values ready = read_values(ready_file(programs));
    std::error_code ec;
    fs::remove(ready_file(programs), ec); // quoi qu'il arrive, elle ne sera pas mise en place deux fois
    std::vector<std::string> with = args;
    with.push_back("--apres-maj"), with.push_back(version());
    std::string why = "Elle n'a pas pu être lancée.";
    if (const HANDLE p = start(programs / kProgram, with)) {
        bool over = false, alive = false;
        for (int i = 0; i < 600 && !alive && !over; i++) {
            over = WaitForSingleObject(p, 100) == WAIT_OBJECT_0;
            alive = fs::exists(alive_file(programs), ec);
        }
        CloseHandle(p);
        if (alive || !over) return true; // encore ouverte au bout d'une minute : lente, pas en panne
        why = "Elle s'est arrêtée au démarrage. La version " + std::string(version()) + " a été remise en place.";
    }
    std::vector<Move> back;
    for (auto& [key, digest] : ready) {
        if (!key.starts_with("fichier.")) continue;
        const std::string n = key.substr(8);
        if (fs::exists(former(programs) / n, ec)) back.push_back({programs / n, former(programs) / n});
        back.push_back({fresh(programs) / n, programs / n});
    }
    undo(back);
    refuse_version(data, fresh_version, why);
    const HANDLE p = start(programs / kProgram, args);
    if (!p) throw std::runtime_error("la mise à jour a échoué et la version précédente ne redémarre pas. Réinstallez le launcher dans le même dossier : vos jeux et vos sauvegardes y sont toujours.");
    CloseHandle(p);
    return false;
}

void record_version(const fs::path& programs, const std::string& at) {
    const std::wstring key = from_utf8(at.empty() ? "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{8F0B7F5E-6C0E-4C39-9E0B-0D6A1F5B7C21}_is1" : at).wstring(); // AppId de windows.iss
    const auto value = [&](const wchar_t* name) {
        wchar_t text[1024]{};
        DWORD size = sizeof(text);
        return RegGetValueW(HKEY_CURRENT_USER, key.c_str(), name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? std::wstring(text) : std::wstring();
    };
    const std::wstring place = value(L"InstallLocation"), old = value(L"DisplayVersion"), now = from_utf8(version()).wstring();
    std::error_code ec;
    if (place.empty() || old.empty() || old == now || !fs::equivalent(fs::path(place), programs, ec)) return; // une autre copie
    const auto put = [&](const wchar_t* name, const std::wstring& text) { RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, text.c_str(), DWORD((text.size() + 1) * sizeof(wchar_t))); };
    std::wstring title = value(L"DisplayName");
    if (const size_t cut = title.rfind(old); cut != title.npos) put(L"DisplayName", title.replace(cut, old.size(), now));
    put(L"DisplayVersion", now);
}
#else
UpdateTurn::UpdateTurn(const fs::path&) {}
UpdateTurn::~UpdateTurn() = default;
void swap_in(const fs::path&) { throw std::runtime_error("sous Linux, le launcher est remplacé par le système"); }
bool relaunch(const fs::path&, const fs::path&, std::vector<std::string>) { return false; }
void record_version(const fs::path&, const std::string&) {}
#endif

} // namespace ozld::launcher
