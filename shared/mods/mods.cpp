#include "mods.hpp"
#include <algorithm>
#include <atomic>
#include <format>
#include <fstream>
#include <json/json.hpp>
#include <map>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <thread>
#include <utility>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#include <stb/stb_image.h>

namespace ozld::mods {
namespace {

constexpr size_t kMaxFiles = 200'000;
constexpr uint64_t kMaxBytes = 8ull << 30, kMaxText = 64u << 20, kMaxCache = 512u << 20;
constexpr uint32_t kMaxSide = 16384;

std::string extension(const std::string& name) { // en minuscules, point compris
    const size_t dot = name.rfind('.'), slash = name.find_last_of("/\\");
    return dot == std::string::npos || (slash != std::string::npos && dot < slash) ? "" : lower(name.substr(dot));
}
std::string extension(const fs::path& p) { return extension(utf8(p.filename())); }

std::vector<std::string> split(const std::string& text) {
    std::vector<std::string> out;
    for (auto part : std::views::split(text, ',')) {
        std::string s(part.begin(), part.end());
        s.erase(0, s.find_first_not_of(' ')), s.erase(s.find_last_not_of(' ') + 1);
        if (!s.empty()) out.push_back(s);
    }
    return out;
}
std::string join(const std::vector<std::string>& all) {
    std::string out;
    for (auto& s : all) out += (out.empty() ? "" : ", ") + s;
    return out;
}

bool data_file(const std::string& name) { // tout le reste, programmes compris, n'est jamais copié
    static const std::set<std::string> known = {".cfg", ".json", ".png", ".dds", ".rtz", ".jpg", ".jpeg", ".bmp", ".txt", ".md", ".bin"};
    return known.contains(extension(name));
}

uint32_t little(const Bytes& b, size_t i) { return uint32_t(b[i] | b[i + 1] << 8 | b[i + 2] << 16) | uint32_t(b[i + 3]) << 24; }
uint32_t big(const Bytes& b, size_t i) { return uint32_t(b[i]) << 24 | uint32_t(b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]); }

// Octets par bloc de 4x4 points ; 0 : 4 octets par point ; -1 : format que RT64 ne sait pas afficher.
int block_of(uint32_t dxgi) {
    if (dxgi >= 70 && dxgi <= 99 && (dxgi - 70) % 3 == 0 && dxgi != 85 && dxgi != 88 && dxgi != 91) return -1;          // « sans type » : la carte graphique refuse de les lire
    if ((dxgi >= 71 && dxgi <= 72) || (dxgi >= 80 && dxgi <= 81)) return 8;                                             // BC1, BC4
    if ((dxgi >= 74 && dxgi <= 78) || (dxgi >= 83 && dxgi <= 84) || (dxgi >= 95 && dxgi <= 99)) return 16;              // BC2, BC3, BC5, BC6H, BC7
    return dxgi == 28 || dxgi == 87 ? 0 : -1;                                                                           // RGBA8, BGRA8
}

// Un PNG entier : signature, dimensions, puis chaque morceau à sa place jusqu'à la fin. RT64 s'arrêterait net sur un fichier coupé.
bool png_ok(const Bytes& b) {
    constexpr uint8_t kSign[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (b.size() < 45 || !std::equal(kSign, kSign + 8, b.begin()) || big(b, 8) != 13 || big(b, 12) != 0x49484452) return false;
    const uint32_t w = big(b, 16), h = big(b, 20);
    if (!w || !h || w > kMaxSide || h > kMaxSide) return false;
    bool data = false;
    for (size_t at = 8; b.size() - at >= 12;) {
        const uint32_t n = big(b, at), kind = big(b, at + 4);
        if (n > b.size() - at - 12) return false;
        data |= kind == 0x49444154 && n; // IDAT
        if (kind == 0x49454E44) return data; // IEND
        at += 12 + size_t(n);
    }
    return false;
}

// RT64 lit un DDS sans vérifier sa longueur : elle doit être au moins celle qu'annonce l'en-tête.
bool dds_ok(const Bytes& b, uint64_t length) {
    if (b.size() < 128 || little(b, 0) != 0x20534444) return false;
    const auto word = [&](size_t i) { return little(b, i); };
    const uint32_t h = word(12), w = word(16), code = word(84), mips = std::max(1u, word(28));
    // Mêmes règles que le lecteur de RT64 : un en-tête ambigu lui ferait lire bien plus que ce qui est mesuré ici.
    if (word(8) & 0x800000 || word(112) & 0x20FE00) return false; // volume, cube
    const bool named = word(80) & 4;
    if (named != (code != 0)) return false;
    if (!named) { // RGBA8 ou BGRA8, rien d'autre
        const bool rgba = word(92) == 0xFF && word(96) == 0xFF00 && word(100) == 0xFF0000, bgra = word(92) == 0xFF0000 && word(96) == 0xFF00 && word(100) == 0xFF;
        if (!(word(80) & 0x40) || !(rgba || bgra) || word(104) != 0xFF000000) return false;
    }
    uint64_t size = 128;
    int block = 0;
    if (code == 0x30315844) { // DX10
        if (b.size() < 148 || word(132) != 3 || word(140) != 1 || word(136) & 4) return false; // ni volume, ni tableau, ni cube
        size = 148;
        if ((block = block_of(word(128))) < 0) return false;
    } else if (code == 0x31545844) block = 8;                               // DXT1
    else if (code == 0x33545844 || code == 0x35545844) block = 16;          // DXT3, DXT5
    else if (code || word(88) != 32) return false;
    if (!w || !h || w > kMaxSide || h > kMaxSide || mips > 15 || (std::max(w, h) >> (mips - 1)) == 0) return false;
    for (uint32_t m = 0; m < mips; m++) {
        const uint32_t aw = block ? (w + 3) & ~3u : w, ah = block ? (h + 3) & ~3u : h; // RT64 arrondit au bloc avant de réduire
        const uint64_t mw = std::max(1u, aw >> m), mh = std::max(1u, ah >> m);
        size += block ? (mw + 3) / 4 * ((mh + 3) / 4) * uint64_t(block) : mw * mh * 4;
    }
    return length >= size;
}

// `strict` : le pack demande que RT64 attende ses images (« stall »). Il ne vérifie alors pas qu'elles se décodent, et s'arrêterait : on les
// décode donc ici, avec le même lecteur. Les autres sont décodées à côté, et une image illisible y est seulement laissée de côté.
bool image_ok(const Contents& from, const Contents::File& f, bool strict) {
    try {
        if (extension(f.name) != ".png") return dds_ok(from.read(f, 148), f.size);
        const Bytes b = from.read(f);
        if (!png_ok(b) || !strict) return png_ok(b);
        int w = 0, h = 0;
        const std::unique_ptr<stbi_uc, void (*)(void*)> data(stbi_load_from_memory(b.data(), int(b.size()), &w, &h, nullptr, 4), stbi_image_free);
        return data != nullptr;
    } catch (const std::exception&) { return false; }
}

// Cache des petites réductions (rt64-low-mip-cache.bin), fait par l'outil de RT64 et présent dans beaucoup de packs. RT64 le suit sans
// rien vérifier : chaque taille, chaque place et chaque format doivent être exactement ceux que cet outil écrit.
bool cache_ok(const Bytes& b) {
    for (size_t at = 0; at < b.size();) {
        const auto room = [&](uint64_t n) { return n <= b.size() - at; };
        if (!room(28)) return false;
        const uint32_t version = little(b, at + 4), w = little(b, at + 8), h = little(b, at + 12), format = little(b, at + 16), mips = little(b, at + 20), length = little(b, at + 24);
        const int block = block_of(format);
        if (little(b, at) != 0x434D4F4C || version > 3 || !w || !h || w > kMaxSide || h > kMaxSide || block < 0 || !mips || mips > 15 || (std::max(w, h) >> (mips - 1)) == 0) return false;
        if (block && (w % 4 || h % 4)) return false;
        at += 28;
        if (length > 1024 || !room(uint64_t(mips) * 8 + length)) return false;
        const size_t sizes = at, pitches = at + size_t(mips) * 4;
        at += size_t(mips) * 8 + length;
        for (uint32_t m = 0; m < mips; m++) {
            const size_t place = (at + 511) & ~size_t(511);
            const uint32_t size = little(b, sizes + m * 4), pitch = little(b, pitches + m * 4);
            const uint32_t mw = std::max(1u, w >> m), mh = std::max(1u, h >> m);
            const uint64_t row = block ? uint64_t(mw + 3) / 4 * uint64_t(block) : uint64_t(mw) * 4, rows = block ? (mh + 3) / 4 : mh;
            if (pitch % 256 || pitch < row || pitch > row + 512 || size < rows * pitch || place > b.size() || size > b.size() - place) return false;
            at = place + size;
        }
    }
    return !b.empty();
}

// Un dossier de textures RT64, `base` étant sa place dans `from` (vide : la racine).
void read_pack(Mod& mod, const Contents& from, const std::string& base) {
    const std::string prefix = base.empty() ? "" : base + "/";
    try {
        const auto* sheet = from.find(prefix + "rt64.json");
        if (!sheet) throw std::runtime_error("absent");
        if (sheet->size > kMaxText) throw std::runtime_error("trop gros");
        const Bytes text = from.read(*sheet);
        // Relire un texte trop imbriqué épuiserait la pile, ce que rien ne rattrape.
        const nlohmann::json db = nlohmann::json::parse(text.begin(), text.end(), [](int depth, nlohmann::json::parse_event_t, nlohmann::json&) {
            if (depth > 64) throw std::runtime_error("trop imbriqué");
            return true;
        });
        const bool strict = lower(db.dump()).contains("\"stall\"");
        const std::string scheme = db.contains("configuration") ? db["configuration"].value("autoPath", "rice") : "rice";

        // RT64 retrouve les images par leur nom dans tous les sous-dossiers, citées ou non : toutes sont contrôlées.
        std::vector<const Contents::File*> images;
        for (auto& f : from.files()) {
            if (!f.name.starts_with(prefix)) continue;
            if (readable(f.name) != f.name) throw std::runtime_error("nom de fichier mal codé, à renommer sans accent : " + readable(f.name)); // RT64 s'arrêterait dessus
            const std::string e = extension(f.name);
            if (e == ".png" || e == ".dds") images.push_back(&f);
            if (lower(f.name.substr(prefix.size())) == "rt64-low-mip-cache.bin" && (f.size > kMaxCache || !cache_ok(from.read(f)))) throw std::runtime_error("cache de réductions abîmé : " + f.name);
        }
        std::vector<char> good(images.size());
        {
            std::atomic<size_t> next = 0;
            std::vector<std::jthread> team;
            for (unsigned i = 0; i < std::clamp<unsigned>(std::thread::hardware_concurrency() / 2, 1, unsigned(images.size() / 64 + 1)); i++)
                team.emplace_back([&] { for (size_t n; (n = next++) < images.size();) good[n] = image_ok(from, *images[n], strict); });
        }
        size_t bad = 0;
        std::string first;
        std::set<std::string> usable;
        std::map<std::string, std::string> by_hash; // nom sans extension -> image, comme RT64 en mode « rt64 »
        for (size_t i = 0; i < images.size(); i++) {
            const std::string name = lower(images[i]->name.substr(prefix.size()));
            mod.bytes += images[i]->size;
            if (!good[i]) { if (!bad++) first = images[i]->name; continue; }
            usable.insert(name);
            const std::string file = name.substr(name.rfind('/') + 1);
            by_hash[file.substr(0, file.find('.'))] = name;
        }
        for (auto& t : db.at("textures")) {
            const std::string hash = lower(t.at("hashes").value("rt64", ""));
            std::string path = t.value("path", "");
            if (path.empty() && scheme == "rt64") {
                if (by_hash.contains(hash)) mod.replaced.insert(std::stoull(hash, nullptr, 16));
                continue;
            }
            if (path.empty()) { mod.countable = false; continue; }
            if (!safe(path)) throw std::runtime_error("chemin interdit : " + readable(path));
            std::ranges::replace(path, '\\', '/');
            path = lower(path);
            if (const std::string e = extension(path); e == ".png" || e == ".dds") path.resize(path.size() - 4);
            if (usable.contains(path + ".dds") || usable.contains(path + ".png")) mod.replaced.insert(std::stoull(hash, nullptr, 16));
        }
        if (bad) mod.problems.push_back(std::format("{} image(s) illisible(s), dont {}", bad, first));
        else if (mod.countable && mod.replaced.empty()) mod.problems.push_back("aucune des images que cite rt64.json n'est là");
    } catch (const std::exception& e) {
        mod.problems.push_back("rt64.json invalide : " + std::string(e.what()));
    }
}

// Dossier de `file` le moins profond de l'archive ; vide s'il n'y est pas.
std::optional<std::string> root_of(const Contents& all, const std::string& file) {
    std::optional<std::string> best;
    for (auto& f : all.files())
        if (f.name == file || f.name.ends_with("/" + file))
            if (const std::string at = f.name.substr(0, f.name.size() - file.size()); !best || at.size() < best->size()) best = at;
    if (best && !best->empty()) best->pop_back();
    return best;
}

Mod read_mod(const fs::path& path) {
    const bool folder = fs::is_directory(path);
    Mod mod;
    mod.id = utf8(path.filename()), mod.dir = path;
    std::ranges::replace(mod.id, ',', '_'); // la virgule sépare les noms dans mods.cfg
    mod.name = folder ? mod.id : utf8(path.stem());
    const Contents all(path);
    const auto root = root_of(all, "mod.cfg");
    const auto add = [&](const std::string& inside) {
        read_pack(mod, all, inside);
        mod.textures.push_back(folder ? Textures{inside.empty() ? path : path / from_utf8(inside), ""} : Textures{path, inside});
    };
    if (!root) { // un pack de textures RT64 se suffit à lui-même
        const auto pack = root_of(all, "rt64.json");
        if (!pack) throw std::runtime_error("ni mod.cfg ni pack de textures RT64 (rt64.json) à l'intérieur");
        add(*pack);
        return mod;
    }
    const std::string prefix = root->empty() ? "" : *root + "/";
    const auto* sheet = all.find(prefix + "mod.cfg");
    if (sheet->size > (1u << 20)) { mod.problems.push_back("mod.cfg illisible"); return mod; }
    const Bytes text = all.read(*sheet);
    Values v;
    for (auto& [key, value] : parse_values(std::string(text.begin(), text.end()))) v[readable(key)] = readable(value); // un texte mal codé ferait échouer l'ouverture des chemins
    if (!v["nom"].empty()) mod.name = v["nom"];
    mod.description = v["description"], mod.author = v["auteur"], mod.version = v["version"], mod.game = v["jeu"];
    mod.profiles = split(v["versions"]), mod.regions = split(v["regions"]), mod.needs = split(v["dependances"]);
    if (v["format"] != "1") mod.problems.push_back("format de mod inconnu : « " + v["format"] + " »");
    if (mod.game.empty()) mod.problems.push_back("mod.cfg n'indique pas le jeu");
    const auto allowed = [&](std::string& name) { // le problème est alors noté
        std::ranges::replace(name, '\\', '/');
        while (name.ends_with('/')) name.pop_back();
        if (name == "." || (safe(name) && (!folder || is_inside(path / from_utf8(prefix + name), path)))) return true;
        mod.problems.push_back("chemin interdit : " + name);
        return false;
    };
    if (std::string image = v["image"]; !image.empty() && allowed(image)) {
        if (all.find(prefix + image)) mod.picture = prefix + image;
        else mod.problems.push_back("fichier absent : " + image);
    }
    auto wanted = split(v["textures"]);
    if (wanted.empty() && all.find(prefix + "rt64.json")) wanted = {"."};
    for (std::string t : wanted) {
        if (!allowed(t)) continue;
        if (extension(t) == ".rtz") { // un paquet posé dans un dossier est lu sur place ; dans une archive, il faudrait l'extraire
            if (!folder) mod.problems.push_back("un paquet .rtz ne peut pas être dans une archive : mettez son contenu à la place, ou installez-le seul (" + t + ")");
            else if (!all.find(prefix + t)) mod.problems.push_back("fichier absent : " + t);
            else {
                const fs::path file = path / from_utf8(prefix + t);
                const Contents packet(file);
                const auto at = root_of(packet, "rt64.json");
                if (!at) { mod.problems.push_back("aucun rt64.json dans " + t); continue; }
                read_pack(mod, packet, *at);
                mod.textures.push_back({file, *at});
            }
            continue;
        }
        const std::string inside = t == "." ? *root : prefix + t;
        if (!all.find(inside.empty() ? "rt64.json" : inside + "/rt64.json")) { mod.problems.push_back("dossier de textures absent, ou sans rt64.json : " + t); continue; }
        add(inside);
    }
    if (mod.textures.empty() && mod.problems.empty()) mod.problems.push_back("le mod ne contient aucune texture");
    return mod;
}

void copy_folder(const fs::path& from, const fs::path& to) {
    size_t files = 0;
    uint64_t total = 0;
    for (auto& f : fs::recursive_directory_iterator(from)) {
        if (f.is_symlink() || !f.is_regular_file() || !data_file(utf8(f.path().filename()))) continue;
        if (++files > kMaxFiles || (total += f.file_size()) > kMaxBytes) throw std::runtime_error("dossier refusé : trop gros");
        const fs::path target = to / f.path().lexically_relative(from);
        fs::create_directories(target.parent_path());
        fs::copy_file(f.path(), target);
    }
}

std::string identifier(const std::string& name) {
    std::string id;
    for (const char c : lower(name)) {
        if (std::isalnum(uint8_t(c)) && uint8_t(c) < 128) id += c;
        else if (!id.empty() && id.back() != '-') id += '-';
    }
    while (!id.empty() && id.back() == '-') id.pop_back();
    id.resize(std::min<size_t>(id.size(), 48));
    return id.empty() || !safe(id) ? "mod" : id;
}

struct Temporary {
    fs::path path;
    ~Temporary() { std::error_code ec; fs::remove_all(path, ec); }
};

} // namespace

Mod open(const fs::path& path) {
    try { return read_mod(path); } catch (const std::exception& e) { // un mod abîmé n'empêche ni les autres ni le launcher de s'ouvrir
        Mod broken;
        broken.id = broken.name = utf8(path.filename()), broken.dir = path, broken.problems.push_back(e.what());
        std::ranges::replace(broken.id, ',', '_');
        return broken;
    }
}

Bytes picture(const Mod& mod) {
    const Contents all(mod.dir);
    const auto* f = mod.picture.empty() ? nullptr : all.find(mod.picture);
    return f && f->size <= (16u << 20) ? all.read(*f) : Bytes();
}

Collection::Collection(fs::path dir, bool read) : dir_(std::move(dir)) { if (read) refresh(); }

void Collection::refresh() {
    std::vector<std::pair<Stamp, Mod>> before = std::exchange(known_, {});
    mods.clear();
    std::error_code ec;
    for (auto& f : fs::directory_iterator(dir_, ec)) {
        const std::string name = utf8(f.path().filename()), e = extension(name);
        if (name.starts_with('.') || (!f.is_directory() && e != ".zip" && e != ".rtz")) continue;
        if (f.is_directory()) { // dossier de travail d'un auteur : relu à chaque fois
            mods.push_back(open(f.path()));
            continue;
        }
        const Stamp stamp{name, f.file_size(ec), f.last_write_time(ec)};
        const auto old = std::ranges::find(before, stamp, &std::pair<Stamp, Mod>::first); // une grosse archive inchangée n'est pas relue
        mods.push_back(old != before.end() ? old->second : open(f.path()));
        known_.emplace_back(stamp, mods.back());
    }
    Values v = read_values(dir_ / "mods.cfg");
    const auto order = split(v["ordre"]), on = split(v["actifs"]);
    for (auto& m : mods) m.enabled = std::ranges::contains(on, m.id);
    // Un mod copié à la main, absent de la liste, vient en dernier.
    std::ranges::sort(mods, {}, [&](const Mod& m) { return std::pair(std::ranges::find(order, m.id) - order.begin(), m.id); });
}

void Collection::save() const {
    std::vector<std::string> order, on;
    for (auto& m : mods) {
        order.push_back(m.id);
        if (m.enabled) on.push_back(m.id);
    }
    fs::create_directories(dir_);
    update_values(dir_ / "mods.cfg", {{"ordre", join(order)}, {"actifs", join(on)}});
}

const Mod* Collection::find(const std::string& id) const {
    const auto i = std::ranges::find(mods, id, &Mod::id);
    return i == mods.end() ? nullptr : &*i;
}

const Mod* Collection::needed(const std::string& text) const {
    if (const Mod* exact = find(text)) return exact;
    const auto same = [&](const std::string& other) { return identifier(other) == identifier(text); };
    const auto i = std::ranges::find_if(mods, [&](const Mod& m) { return same(m.name) || same(m.id) || same(utf8(from_utf8(m.id).stem())); });
    return i == mods.end() ? nullptr : &*i;
}

std::string Collection::install(const fs::path& source) {
    const bool folder = fs::is_directory(source);
    if (!folder && extension(source) != ".zip" && extension(source) != ".rtz") throw std::runtime_error("il faut une archive .zip, un paquet .rtz ou un dossier");
    if (is_inside(source, dir_) && !fs::equivalent(source, dir_)) throw std::runtime_error("ce fichier est déjà dans le dossier : il suffit de le choisir dans la liste");
    if (folder && is_inside(dir_, source)) throw std::runtime_error("ce dossier contient celui des mods");
    const Mod mod = read_mod(source); // contrôlé avant d'être copié
    if (!mod.problems.empty()) throw std::runtime_error(mod.problems.front());
    const fs::path to = dir_ / source.filename();
    if (fs::exists(to)) throw std::runtime_error("« " + utf8(source.filename()) + " » est déjà installé. Supprimez-le d'abord pour le remplacer.");
    Temporary work{dir_ / ".installation"};
    fs::remove_all(work.path);
    fs::create_directories(dir_);
    if (folder) copy_folder(source, work.path);
    else {
        if (fs::space(dir_).available < fs::file_size(source) + (1ull << 30)) throw std::runtime_error("pas assez de place sur le disque"); // toujours 1 Go de libre
        fs::copy_file(source, work.path);
    }
    fs::rename(work.path, to);
    refresh();
    const auto i = std::ranges::find(mods, mod.id, &Mod::id);
    if (i == mods.end()) throw std::runtime_error("le fichier copié est introuvable");
    i->enabled = true;
    std::rotate(mods.begin(), i, i + 1); // le dernier installé passe devant : c'est ce que l'on s'attend à voir
    save();
    return mod.id;
}

void Collection::remove(const std::string& id) {
    const Mod* mod = find(id);
    if (!mod) return;
    fs::remove_all(mod->dir);
    refresh();
    save();
}

void Collection::enable(const std::string& id, bool on) {
    for (auto& m : mods) if (m.id == id) m.enabled = on;
    save();
}

void Collection::move(const std::string& id, int by) {
    auto i = std::ranges::find(mods, id, &Mod::id);
    while (by && i != mods.end()) {
        auto j = i;
        do {
            if (by < 0 ? j == mods.begin() : j + 1 == mods.end()) { save(); return; }
            by < 0 ? --j : ++j;
        } while (!j->game.empty() && !i->game.empty() && j->game != i->game);
        std::iter_swap(i, j);
        i = j, by += by < 0 ? 1 : -1;
    }
    save();
}

std::string Collection::refusal(const Mod& mod, const Target& target) const {
    if (!mod.problems.empty()) return mod.problems.front();
    if (!mod.game.empty() && mod.game != target.game) return "prévu pour " + mod.game;
    if (!mod.profiles.empty() && !std::ranges::contains(mod.profiles, target.profile)) return "pas prévu pour cette version (" + join(mod.profiles) + ")";
    if (!mod.regions.empty() && !std::ranges::contains(mod.regions, target.region)) return "pas prévu pour cette région (" + join(mod.regions) + ")";
    for (auto& id : mod.needs) {
        const Mod* other = needed(id);
        if (!other) return "a besoin de « " + id + " », qui n'est pas installé";
        if (!other->enabled) return "a besoin de « " + other->name + " », qui est désactivé";
        if (!other->problems.empty() || (!other->game.empty() && !mod.game.empty() && other->game != mod.game)) return "a besoin de « " + other->name + " », qui ne peut pas être chargé";
    }
    return {};
}

std::vector<const Mod*> Collection::active(const Target& target) const {
    std::vector<const Mod*> out;
    for (auto& m : mods) if (m.enabled && refusal(m, target).empty()) out.push_back(&m);
    return out;
}

size_t Collection::hidden(const Mod& mod, const Target& target) const {
    std::set<uint64_t> above;
    for (const Mod* m : active(target)) {
        if (m->id == mod.id) break;
        above.insert(m->replaced.begin(), m->replaced.end());
    }
    return size_t(std::ranges::count_if(mod.replaced, [&](uint64_t h) { return above.contains(h); }));
}

} // namespace ozld::mods
