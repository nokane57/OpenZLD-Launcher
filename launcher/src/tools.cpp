#include "tools.hpp"
#include "hash.hpp"
#include "process.hpp"
#include "tools_list.hpp" // moteur.cfg, inclus à la construction
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <thread>

namespace ozld::launcher {

fs::path system_program(const char* name) {
#ifdef _WIN32
    const wchar_t* windows = _wgetenv(L"SystemRoot");
    return fs::path(windows ? windows : L"C:\\Windows") / "System32" / (std::string(name) + ".exe");
#else
    for (const char* dir : {"/usr/bin", "/bin", "/app/bin"}) if (fs::exists(fs::path(dir) / name)) return fs::path(dir) / name;
    throw std::runtime_error(std::string("programme manquant : ") + name);
#endif
}

namespace {
#ifdef _WIN32
constexpr const char *kSystem = ".windows", *kExe = ".exe";
#else
constexpr const char *kSystem = ".linux", *kExe = "";
#endif

const Values& list() {
    static const Values all = parse_values(kToolsList);
    return all;
}

} // namespace
std::string built_in(const std::string& key) {
    const auto it = list().find(key);
    return it == list().end() ? "" : it->second;
}
namespace {

struct Package {
    std::string url, sha256;
    uint64_t size;
    explicit Package(const std::string& name) : url(built_in(name + kSystem + ".url")), sha256(built_in(name + kSystem + ".sha256")), size(std::strtoull(built_in(name + kSystem + ".taille").c_str(), nullptr, 10)) {}
    bool usable() const { return url.starts_with("https://") && sha256.size() == 64 && size; }
};

bool engine_here(const fs::path& dir) { return fs::exists(dir / (std::string("n64build") + kExe)) && fs::exists(dir / "liaison" / "link.hpp"); }

// Attend la fin du programme, en appelant `each` de temps en temps.
template <class F> void complete(Process& p, const char* what, const fs::path& log, F each) {
    std::optional<int> code;
    while (!(code = p.exit_code())) each(), std::this_thread::sleep_for(std::chrono::milliseconds(200));
    if (*code == 0) return;
    const Bytes said = fs::exists(log) ? read_file(log) : Bytes();
    throw std::runtime_error(std::string(what) + " (code " + std::to_string(*code) + ")\n" + std::string(said.begin(), said.end()));
}

// `target` n'apparaît qu'une fois entier : une installation interrompue ne passe jamais pour finie.
void install(const Package& package, const fs::path& target, bool strip, uint64_t& before, uint64_t total) {
    if (!package.usable()) throw std::runtime_error("ce launcher ne sait pas où télécharger " + utf8(target.filename()));
    fs::path archive = target, unpacked = target;
    archive += ".archive", unpacked += ".partiel";
    const fs::path log = target.parent_path() / "installation.log";
    fs::create_directories(target.parent_path());
    std::printf("Téléchargement : %s\n", package.url.c_str());
    {
        // HTTPS seulement, redirections comprises ; rien n'est lu avant que l'empreinte soit vérifiée.
        Process curl(system_program("curl"), {"-q", "--proto", "=https", "--proto-redir", "=https", "--fail", "--location", "--silent", "--show-error", "--connect-timeout", "30",
                                              "--speed-limit", "500", "--speed-time", "60", // un serveur muet ne bloque pas l'installation
                                              "--retry", "3", "--max-filesize", std::to_string(package.size), "--output", utf8(archive), package.url}, target.parent_path(), log);
        complete(curl, "téléchargement impossible : vérifiez la connexion à Internet", log, [&] {
            std::error_code ec;
            const auto got = fs::file_size(archive, ec);
            if (!ec) std::printf("[%d/100] téléchargement\n", int((before + got) * 95 / total));
        });
    }
    before += package.size;
    const Bytes data = read_file(archive);
    if (data.size() != package.size || sha256(data) != package.sha256) {
        fs::remove(archive);
        throw std::runtime_error("fichier téléchargé différent de celui attendu, il a été effacé : " + package.url);
    }
    std::printf("Empreinte vérifiée\n");
    fs::remove_all(unpacked);
    fs::create_directories(unpacked);
    std::vector<std::string> args{"-xf", utf8(archive), "-C", utf8(unpacked)};
    if (strip) args.push_back("--strip-components=1");
    Process tar(system_program("tar"), args, target.parent_path(), log);
    complete(tar, "archive impossible à ouvrir", log, [] {});
    fs::remove_all(target);
    fs::rename(unpacked, target);
    fs::remove(archive), fs::remove(log);
}
} // namespace

bool Tools::ready() const { return engine_here(engine) && fs::exists(zig); }
uint64_t Tools::missing() const { return (engine_here(engine) ? 0 : Package("moteur").size) + (fs::exists(zig) ? 0 : Package("zig").size); }
bool Tools::available() const { return (engine_here(engine) || Package("moteur").usable()) && (fs::exists(zig) || Package("zig").usable()); }

Tools find_tools(const fs::path& data, const fs::path& programs) {
    Tools t;
    t.engine = engine_here(programs) ? programs : data / "moteur" / built_in("moteur.version");
    t.zig = data / "outils" / ("zig-" + built_in("zig.version")) / (std::string("zig") + kExe);
    t.link = built_in("moteur.liaison");
    return t;
}

void install_tools(const fs::path& data, const fs::path& programs, bool keep) {
    const Tools t = find_tools(data, programs);
    const uint64_t total = std::max<uint64_t>(1, t.missing());
    uint64_t before = 0;
    if (!engine_here(t.engine)) install(Package("moteur"), t.engine, false, before, total);
    if (!fs::exists(t.zig)) install(Package("zig"), t.zig.parent_path(), true, before, total);
    if (!keep) remove_old_tools(data, programs);
    std::printf("[100/100] prêt\n");
}

void remove_old_tools(const fs::path& data, const fs::path& programs) {
    const Tools t = find_tools(data, programs);
    for (const fs::path& kept : {data / "moteur" / t.engine.filename(), t.zig.parent_path()}) {
        std::error_code ec;
        std::vector<fs::path> old;
        for (auto& f : fs::directory_iterator(kept.parent_path(), ec)) 
            if (const auto name = utf8(f.path().filename()); f.path().filename() != kept.filename() && (kept.filename() == t.engine.filename() ? name.find_first_not_of("0123456789.") == name.npos : name.starts_with("zig-"))) old.push_back(f.path());
        if (fs::exists(kept)) for (auto& f : old) fs::remove_all(f, ec);
    }
}

} // namespace ozld::launcher
