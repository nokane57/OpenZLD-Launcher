#include "platform.hpp"
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <aclapi.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ozld {

std::string utf8(const fs::path& p) {
    auto s = p.u8string();
    return {s.begin(), s.end()};
}
fs::path from_utf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

Bytes read_file(const fs::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("lecture impossible : " + utf8(path));
    Bytes data(size_t(in.tellg()));
    in.seekg(0);
    if (!data.empty() && !in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size())))
        throw std::runtime_error("lecture incomplète : " + utf8(path));
    return data;
}

void write_file(const fs::path& path, ByteView data) {
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
        out.flush();
        if (!out) throw std::runtime_error("écriture impossible : " + utf8(path));
    }
    // Un autre programme peut lire l'ancien fichier à cet instant : Windows refuse alors de le remplacer. Il a vite fini.
    std::error_code ec;
    for (int i = 0; i < 40; i++) {
        fs::rename(tmp, path, ec);
        if (!ec) return;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    fs::rename(tmp, path);
}
void write_file(const fs::path& path, const std::string& text) {
    write_file(path, ByteView(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
}
bool write_if_changed(const fs::path& path, const std::string& text) {
    if (fs::exists(path)) {
        Bytes old = read_file(path);
        if (std::string(old.begin(), old.end()) == text) return false;
    }
    write_file(path, text);
    return true;
}

bool is_inside(const fs::path& child, const fs::path& parent) {
    fs::path c = fs::weakly_canonical(fs::absolute(child)), p = fs::weakly_canonical(fs::absolute(parent));
    for (;; c = c.parent_path()) {
        std::error_code ec;
        if (c == p || fs::equivalent(c, p, ec)) return true;
        if (c == c.parent_path()) return false;
    }
}

void require_outside_rom_dir(const fs::path& output, const fs::path& rom_dir) {
    if (is_inside(output, rom_dir))
        throw std::runtime_error("refus d'écrire dans le répertoire des ROM originales : " + utf8(output));
}

void require_apart_from_rom_dir(const fs::path& output, const fs::path& rom_dir) {
    require_outside_rom_dir(output, rom_dir);
    if (is_inside(rom_dir, output)) throw std::runtime_error("refus : ce dossier contient celui des ROM originales : " + utf8(output));
}

static std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
static void parse_config(std::istream& in, Values& values) {
    for (std::string line; std::getline(in, line);) {
        line = trim(line);
        size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        values[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
}

// Texte du fichier, vide s'il n'existe pas. Pendant la lecture, un autre programme peut le remplacer : le jeu et le launcher partagent le carnet.
// Un fichier présent mais illisible lève une erreur : le croire vide ferait perdre son contenu à l'écriture suivante.
static std::string read_shared(const fs::path& path) {
#ifdef _WIN32
    fs::path next = path;
    next += ".tmp"; // présent pendant un remplacement (write_file)
    DWORD error = 0;
    for (int i = 0; i < 400; i++, Sleep(5)) { // refusé un instant pendant un remplacement, ou par un antivirus
        const HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) {
            error = GetLastError();
            std::error_code ec;
            if (fs::is_directory(path, ec)) return {};
            if (error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION) continue;
            if (i < 40 && error == ERROR_FILE_NOT_FOUND && (fs::exists(next, ec) || fs::exists(path, ec))) continue;
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_INVALID_NAME) return {};
            break;
        }
        std::string text;
        char part[8192];
        DWORD n = 0;
        BOOL read;
        while ((read = ReadFile(f, part, sizeof(part), &n, nullptr)) && n) text.append(part, n);
        error = GetLastError();
        CloseHandle(f);
        if (!read) continue; // lecture interrompue : ne pas la prendre pour la fin du fichier
        std::erase(text, '\r');
        return text;
    }
    throw std::runtime_error("lecture impossible (erreur " + std::to_string(error) + ") : " + utf8(path));
#else
    std::ifstream in(path);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
#endif
}

Values read_values(const fs::path& path) {
    Values values;
    try {
        std::istringstream in(read_shared(path));
        parse_config(in, values);
    } catch (const std::runtime_error& e) { std::fprintf(stderr, "%s\n", e.what()); } // `update_values`, elle, refuse d'écrire
    return values;
}

Values parse_values(const std::string& text) {
    Values values;
    std::istringstream in(text.starts_with("\xEF\xBB\xBF") ? text.substr(3) : text); // marque que laissent certains éditeurs
    parse_config(in, values);
    return values;
}

void update_values(const fs::path& path, const Values& values) {
    std::string text;
    Values left = values;
    std::istringstream in(read_shared(path));
    for (std::string line; std::getline(in, line);) {
        const size_t eq = line.find('=');
        const std::string key = eq == std::string::npos ? "" : trim(line.substr(0, eq));
        if (values.contains(key)) {
            if (left.erase(key)) text += key + " = " + values.at(key) + '\n'; // un doublon disparaît
        } else text += line + '\n';
    }
    for (auto& [key, value] : left) text += key + " = " + value + '\n';
    write_if_changed(path, text);
}

static std::string environment(const char* name) {
#ifdef _WIN32
    std::wstring wide(name, name + std::char_traits<char>::length(name));
    const wchar_t* v = _wgetenv(wide.c_str());
    return v ? utf8(fs::path(v)) : std::string();
#else
    const char* v = std::getenv(name);
    return v ? v : "";
#endif
}

fs::path user_data_dir() {
#ifdef _WIN32
    const std::string dir = environment("LOCALAPPDATA");
#else
    std::string dir = environment("XDG_DATA_HOME");
    if (dir.empty() && !environment("HOME").empty()) dir = environment("HOME") + "/.local/share";
#endif
    if (dir.empty()) throw std::runtime_error("dossier de l'utilisateur introuvable");
    return from_utf8(dir);
}

bool owned_here(const fs::path& path) {
#ifdef _WIN32
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR all = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &all) != ERROR_SUCCESS) return false;
    bool ok = owner && (IsWellKnownSid(owner, WinBuiltinAdministratorsSid) || IsWellKnownSid(owner, WinLocalSystemSid));
    HANDLE token = nullptr;
    if (owner && !ok && OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        alignas(TOKEN_USER) BYTE me[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE];
        DWORD size = 0;
        ok = GetTokenInformation(token, TokenUser, me, sizeof(me), &size) && EqualSid(owner, reinterpret_cast<TOKEN_USER*>(me)->User.Sid);
        CloseHandle(token);
    }
    LocalFree(all);
    return ok;
#else
    struct stat s {};
    return stat(path.c_str(), &s) == 0 && (s.st_uid == geteuid() || s.st_uid == 0);
#endif
}

Config Config::load(const fs::path& start, bool here) {
    Config cfg;
    cfg.root = start;
    for (fs::path dir = cfg.root;; dir = dir.parent_path()) {
        const bool sure = here && dir == start;
        const auto accepted = [&](const fs::path& f) {
            if (!fs::exists(f)) return false;
            if (sure || owned_here(f)) return true;
            std::fprintf(stderr, "ignoré, car il appartient à un autre compte de ce PC : %s\n", utf8(f).c_str());
            return false;
        };
        if (accepted(dir / "openzld.cfg")) {
            cfg.root = dir, cfg.found = true;
            for (auto& [key, value] : read_values(dir / "openzld.cfg")) cfg.values[key] = value;
            if (accepted(dir / "openzld.local.cfg")) for (auto& [key, value] : read_values(dir / "openzld.local.cfg")) cfg.values[key] = value;
            break;
        }
        if (dir == dir.parent_path()) break;
    }
    return cfg;
}

static fs::path expand(const Config& cfg, std::string value) {
    if (value.starts_with("~/")) value = environment("HOME") + value.substr(1);
    fs::path p = from_utf8(value);
    return p.is_absolute() ? p : cfg.root / p;
}

#ifdef _WIN32
static const std::string kRomDir = ".rom_dir.windows";
#else
static const std::string kRomDir = ".rom_dir.linux";
#endif

void Config::set_n64_rom_dir(const fs::path& dir) {
    update_values(root / "openzld.local.cfg", {{"n64" + kRomDir, utf8(dir)}});
    values["n64" + kRomDir] = utf8(dir);
}
fs::path Config::rom_dir(const std::string& console) const {
    std::string value = environment(console == "3ds" ? "OPENZLD_3DS_ROM_DIR" : "OPENZLD_N64_ROM_DIR");
    if (const auto it = values.find(console + kRomDir); value.empty() && it != values.end()) value = it->second;
    if (value.empty()) throw std::runtime_error("répertoire des ROM non configuré (voir openzld.cfg)");
    return expand(*this, value);
}
fs::path Config::rom_file(const std::string& profile) const {
    const auto it = values.find("n64.rom." + profile);
    return it == values.end() || it->second.empty() ? fs::path() : expand(*this, it->second);
}
void Config::set_rom_file(const std::string& profile, const fs::path& path) {
    const std::string key = "n64.rom." + profile;
    update_values(root / "openzld.local.cfg", {{key, utf8(path)}});
    values[key] = utf8(path);
}
fs::path Config::data_dir() const {
    return expand(*this, values.contains("data_dir") ? values.at("data_dir") : "data");
}

} // namespace ozld
