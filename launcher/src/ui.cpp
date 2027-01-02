#include "ui.hpp"
#include "decor.hpp"
#include "fonts.hpp"
#include "names.hpp"
#include <chrono>
#include <cmath>
#include <ctime>
#include <format>
#include <nfd.h>
#include <utility>
#include <SDL_syswm.h>
#undef None // X11, sous Linux, en fait un nombre
#define STBI_NO_STDIO
#include <stb_image.h>

namespace ozld::launcher {

namespace {
constexpr uint32_t kInk = 0xF1F0E4, kBad = 0xE88A74;
constexpr double kViewTime = 12, kFade = 1.5; // diaporama, en secondes

// Ocarina of Time : l'or de la Triforce sur la forêt. Majora's Mask : l'orange des yeux du masque sur la nuit de Bourg-Clocher.
constexpr Theme kOcarina{0xE3C46B, 0xB2BBA6, 0x0B130E, 0x14201A, 0x33463A, 0x24362B, 0x314838, 0x3E5A47, 0x1F3B2A};
constexpr Theme kMajora{0xF39A4E, 0xB9ACC6, 0x120A1B, 0x1D1229, 0x44305A, 0x33214A, 0x452D62, 0x573A7B, 0x3A1C52};
const Theme& theme_of(const std::string& game) { return game == "Majora's Mask" ? kMajora : kOcarina; }

constexpr const char* kActionLabels[kActions] = {"A", "B", "Z", "Start", "L", "R", "C haut", "C bas", "C gauche", "C droite", "Croix haut", "Croix bas",
                                                 "Croix gauche", "Croix droite", "Stick haut", "Stick bas", "Stick gauche", "Stick droite"};

std::string now_text() {
    const std::time_t t = std::time(nullptr);
    char out[64];
    std::strftime(out, sizeof(out), "%d/%m/%Y à %H:%M", std::localtime(&t));
    return out;
}
// Celui des fichiers de réglages, sinon celui inscrit à la construction.
std::string site_of(const Config& config) {
    const auto it = config.values.find("site.adresse");
    return it == config.values.end() ? built_in("site.adresse") : it->second;
}
} // namespace

Preferences Preferences::load(const fs::path& path) {
    const Values v = read_values(path);
    const auto get = [&](const std::string& key) { const auto it = v.find(key); return it == v.end() ? std::string() : it->second; };
    Preferences p;
    p.version = get("version");
    if (const std::string m = get("musique.volume"); !m.empty() && m.size() < 4 && m.find_first_not_of("0123456789") == std::string::npos) p.music = std::min(100, std::stoi(m));
    p.playing = get("musique.active") != "non";
    p.updates = get("maj.auto") != "non";
    p.game_font = get("ecriture") != "systeme";
    p.game_views = get("fond.style") == "jeu";
    p.hardware = get("materiel");
    p.background = from_utf8(get("fond")), p.cover = from_utf8(get("jaquette"));
    const std::string accent = get("couleur");
    if (accent.size() == 6 && accent.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) p.accent = uint32_t(std::stoul(accent, nullptr, 16));
    if (p.accent == 0xDCDFA8) p.accent = 0; // couleur unique des versions précédentes, écrite même sans choix
    for (auto& [key, value] : v) {
        if (key.starts_with("joue.")) p.last_played[key.substr(5)] = value;
        if (key.starts_with("jeu.")) p.versions[key.substr(4)] = value;
    }
    return p;
}
void Preferences::save(const fs::path& path) const {
    Values v{{"version", version}, {"fond", utf8(background)}, {"fond.style", game_views ? "jeu" : "illustration"}, {"jaquette", utf8(cover)}, {"couleur", accent ? std::format("{:06x}", accent) : ""}, {"musique.volume", std::to_string(music)}, {"musique.active", playing ? "oui" : "non"}, {"ecriture", game_font ? "jeu" : "systeme"}, {"materiel", hardware}, {"maj.auto", updates ? "oui" : "non"}};
    for (auto& [game, id] : versions) v["jeu." + game] = id;
    for (auto& [id, date] : last_played) v["joue." + id] = date;
    update_values(path, v);
}

Ui::Ui(SDL_Window* window, SDL_Renderer* renderer, Library& library) : window_(window), renderer_(renderer), library_(library), account_(library.data(), site_of(library.config())), mods_(library.data() / "mods", false), packs_(library.data() / "packs", false), theme_(&kOcarina) {
    settings_ = saved_ = Settings::load(library.data() / "settings.cfg");
    preferences_ = Preferences::load(library.data() / "launcher.cfg");
    float dpi = 96;
    if (SDL_GetDisplayDPI(SDL_GetWindowDisplayIndex(window), nullptr, &dpi, nullptr) == 0) scale_ = std::max(1.f, dpi / 96);

    ImGuiIO& io = ImGui::GetIO();
    const auto font = [&](FontStyle style) -> ImFont* {
        const std::string file = utf8(system_font(style));
        if (file.empty()) return nullptr;
        if (system_file_.empty()) system_file_ = file;
        return io.Fonts->AddFontFromFileTTF(file.c_str());
    };
    ui_ = font(FontStyle::Plain);
    if (!ui_) ui_ = io.Fonts->AddFontDefault();
    bold_ = font(FontStyle::Bold), title_ = font(FontStyle::Title), italic_ = font(FontStyle::Italic);
    if (!bold_) bold_ = ui_;
    if (!title_) title_ = ui_;
    if (!italic_) italic_ = title_;
    system_ = {ui_, bold_, title_, italic_};
    io.FontDefault = ui_;
    dialogs_ = NFD_Init() == NFD_OKAY; // Linux sans bureau : pas de fenêtre de choix
    read_mods();
}

Ui::~Ui() {
    save_settings();
    if (dialogs_) NFD_Quit();
    if (pad_) SDL_GameControllerClose(pad_);
    for (auto* p : {&background_, &former_, &cover_}) if (p->texture) SDL_DestroyTexture(p->texture);
    for (auto& [game, p] : game_pictures_) if (p.texture) SDL_DestroyTexture(p.texture);
    for (auto& [file, p] : decors_) if (p.texture) SDL_DestroyTexture(p.texture);
    for (auto& [id, p] : mod_pictures_) if (p.texture) SDL_DestroyTexture(p.texture);
}

// ---------------------------------------------------------------- actions

const Install* Ui::pick(const std::string& game) const {
    const auto chosen = preferences_.versions.find(game);
    return library_.pick(game, chosen == preferences_.versions.end() ? "" : chosen->second);
}

bool Ui::chosen(const std::string& game) const {
    const auto id = preferences_.versions.find(game);
    if (id == preferences_.versions.end() || id->second.empty()) return false;
    const auto i = std::ranges::find(library_.installs, id->second, &Install::id);
    return i != library_.installs.end() && !i->rom.empty();
}

Install* Ui::selected() {
    auto& all = library_.installs;
    for (auto& i : all) {
        if (i.id != preferences_.version) continue;
        if (library_.scanning() && i.rom.empty()) return &i;
        if (const Install* p = pick(i.game)) return &all[size_t(p - all.data())];
    }
    // Premier lancement : une version prête, sinon une dont la ROM est là.
    for (auto& i : all) if (i.ready()) return &i;
    for (auto& i : all) if (!i.rom.empty()) return &i;
    return &all.front();
}

void Ui::message(std::string title, std::string text) { dialog_ = {std::move(title), std::move(text), "Fermer", {}, false}; }

void Ui::play(const std::string& id) {
    if (library_.busy()) { // seule une opération lancée par le launcher lui-même cède la place
        if (!std::exchange(quiet_, false)) return;
        library_.cancel();
    }
    run(Job::Play, id);
}

void Ui::run(Job job, const std::string& id) {
    if (library_.busy()) return;
    save_settings();
    try {
        library_.start(job, id);
        if (job == Job::Play) {
            music_.silence();
            preferences_.version = id;
            preferences_.last_played[id] = now_text();
            save_preferences();
        }
    } catch (const std::exception& e) {
        message("Lancement impossible", e.what());
    }
}

void Ui::finished(int code) {
    const Job job = library_.job();
    const std::string id = library_.target();
    log_path_ = library_.log(id, job), log_time_ = 0;
    if (code != 0) {
        quiet_ = false, compiled_now_ = false;
        std::string tail = read_tail(log_path_, 900);
        for (const char* mark : {"erreur : ", "ARRÊT "}) // le programme dit pourquoi il s'arrête : ne montrer que cela
            if (const size_t at = tail.rfind(mark); at != std::string::npos) { tail.erase(0, at); break; }
        message(job == Job::Play ? "Le jeu s'est arrêté sur une erreur" : job == Job::Check ? "La vérification a échoué" : job == Job::Install ? "L'installation a échoué" : job == Job::Ambience ? "Les fonds et la musique n'ont pas pu être fabriqués" : "La compilation a échoué",
                (tail.empty() ? std::format("Aucun détail écrit (code {:X}).", unsigned(code)) : tail) + "\nJournal complet : " + utf8(log_path_));
        return;
    }
    if (job == Job::Check || job == Job::Ambience) views_id_.clear(), game_pictures_[std::ranges::find(library_.installs, id, &Install::id)->game].path.clear(); // images nouvelles
    if (job == Job::Check) {
        if (std::exchange(compiled_now_, false)) ready_ = std::ranges::find(library_.installs, id, &Install::id)->game, quiet_ = false;
        else if (!std::exchange(quiet_, false)) message("Le jeu est prêt", "La ROM a le SHA-1 attendu, et le jeu natif a tourné 600 trames sans erreur.");
    }
    // Une compilation est toujours suivie d'un essai : c'est lui qui prouve que le résultat fonctionne.
    // Un moteur plus récent sait souvent charger le jeu déjà traduit : il est alors seulement essayé.
    if (job == Job::Install) run(std::ranges::find(library_.installs, id, &Install::id)->compiled ? Job::Check : Job::Compile, id);
    if (job == Job::Compile) compiled_now_ = true, run(Job::Check, id);
    if (job == Job::Ambience) quiet_ = false;
}

void Ui::choose_rom() {
    const nfdu8filteritem_t filter[] = {{"ROM Nintendo 64", "z64,n64,v64"}};
    nfdu8char_t* path = nullptr;
    const std::string start = utf8(library_.config().n64_rom_dir());
    if (!can_choose()) return;
    const nfdresult_t r = NFD_OpenDialogU8(&path, filter, 1, start.empty() || !fs::is_directory(from_utf8(start)) ? nullptr : start.c_str());
    if (r == NFD_ERROR) message("ROM impossible à choisir", NFD_GetError() ? NFD_GetError() : "");
    if (r != NFD_OKAY) return;
    library_.add(from_utf8(path));
    NFD_FreePathU8(path);
}

bool Ui::can_choose() {
    if (!dialogs_) message("Fenêtre de choix indisponible", "Ce système n'en propose pas ici. Déposez le fichier dans la fenêtre, ou placez-le dans le dossier voulu.");
    return dialogs_;
}

void Ui::rom_added() {
    if (!library_.add_error.empty()) message("ROM illisible", std::exchange(library_.add_error, {}));
    if (!library_.added) return;
    const RomFile rom = *std::exchange(library_.added, std::nullopt);
    const std::string file = utf8(rom.path.filename());
    if (rom.sha1.empty()) message("Ce n'est pas une ROM Nintendo 64", file);
    else if (rom.name.empty())
        message("ROM inconnue", file + "\nTitre inscrit : " + rom.title + "\nSHA-1 : " + rom.sha1 +
                "\n\nCe SHA-1 ne correspond à aucune version connue : la copie est modifiée, abîmée, ou c'est un autre jeu.");
    else if (rom.profile.empty()) message(rom.name, "Cette ROM est reconnue, mais OpenZLD ne sait pas encore en faire un jeu natif.\nSHA-1 : " + rom.sha1);
    else {
        page_ = Page::Home;
        choose_version(*std::ranges::find(library_.installs, rom.profile, &Install::id));
        if (!selected()->compiled) prepare(rom.profile); // sinon « Jouer » est déjà possible
    }
}

void Ui::choose_version(const Install& i) {
    preferences_.version = preferences_.versions[i.game] = i.id;
    save_preferences();
}

// Une étape à la fois, sans gêner : « Jouer » reste possible et passe avant.
void Ui::prepare_quietly() {
    if (library_.busy() || library_.scanning() || no_quiet_ || !dialog_.title.empty()) return;
    std::vector<const Install*> ready; // la version affichée, puis une par autre jeu
    if (const Install* i = selected(); i->ready()) ready.push_back(i);
    for (auto& i : library_.installs) if (i.ready() && std::ranges::none_of(ready, [&](auto* r) { return r->game == i.game; })) ready.push_back(&i);
    const auto step = [&](Job job, const Install& i) {
        if (!tried_.insert(i.id + "/" + std::to_string(int(job))).second) return false;
        run(job, i.id);
        return quiet_ = library_.busy();
    };
    for (const Install* i : ready) {
        if (!fs::exists(library_.picture(i->id)) && step(Job::Check, *i)) return;
        if (!library_.ambience(i->id).empty()) continue;
        if (step(Job::Ambience, *i)) return;
    }
}

void Ui::prepare(const std::string& id) {
    if (library_.busy()) return;
    const auto i = std::ranges::find(library_.installs, id, &Install::id);
    if (i->compiled) run(Job::Check, id);
    else compile(id);
}

void Ui::compile(const std::string& id) {
    if (!library_.can_compile()) return message("Version non compilée", "La ROM est reconnue, mais ce launcher ne sait pas où trouver le moteur du jeu. Installez sa dernière version.");
    run(library_.must_install() ? Job::Install : Job::Compile, id); // l'installation est suivie de la compilation
}

void Ui::choose_rom_dir() {
    std::string start;
    try { start = utf8(library_.config().n64_rom_dir()); } catch (const std::exception&) {}
    nfdu8char_t* path = nullptr;
    if (!can_choose()) return;
    const nfdresult_t r = NFD_PickFolderU8(&path, start.empty() || !fs::is_directory(from_utf8(start)) ? nullptr : start.c_str());
    if (r == NFD_ERROR) message("Dossier impossible à choisir", NFD_GetError() ? NFD_GetError() : "");
    if (r != NFD_OKAY) return;
    const fs::path chosen = from_utf8(path);
    NFD_FreePathU8(path);
    try {
        library_.set_rom_dir(chosen);
        if (library_.config().n64_rom_dir() != chosen)
            message("Dossier imposé", "La variable d'environnement OPENZLD_N64_ROM_DIR passe avant ce choix. Supprimez-la pour qu'il prenne effet.");
    } catch (const std::exception& e) {
        message("Dossier non enregistré", e.what());
    }
}

void Ui::choose_image(fs::path& target) {
    const nfdu8filteritem_t filter[] = {{"Images", "png,jpg,jpeg,bmp"}};
    nfdu8char_t* path = nullptr;
    if (!can_choose()) return;
    const nfdresult_t r = NFD_OpenDialogU8(&path, filter, 1, nullptr);
    if (r == NFD_ERROR) message("Image impossible à choisir", NFD_GetError() ? NFD_GetError() : "");
    if (r != NFD_OKAY) return;
    Picture trial;
    load(trial, from_utf8(path));
    if (trial.texture) {
        target = from_utf8(path);
        SDL_DestroyTexture(trial.texture);
        save_preferences();
    } else message("Image illisible", std::string(path) + "\nFormats acceptés : PNG, JPEG et BMP.");
    NFD_FreePathU8(path);
}

constexpr const char* kDecorPath = "decor:"; // chemin d'une image inscrite dans le programme
fs::path scenery(const std::string& game) { return std::string(kDecorPath) + (game == "Majora's Mask" ? "temple.jpg" : "heros.jpg"); }

const Ui::Picture& Ui::decor_picture(const char* file) {
    Picture& p = decors_[file];
    load(p, std::string(kDecorPath) + file);
    return p;
}

bool Ui::image(const char* file, ImVec2 center, ImVec2 box, ImU32 tint, bool stretch) {
    const Picture& p = decor_picture(file);
    if (!p.texture) return false;
    if (const float k = std::min(box.x / p.width, box.y / p.height); !stretch) box = {p.width * k, p.height * k};
    ImGui::GetWindowDrawList()->AddImage(ImTextureID(p.texture), {center.x - box.x / 2, center.y - box.y / 2}, {center.x + box.x / 2, center.y + box.y / 2}, {0, 0}, {1, 1}, tint);
    return true;
}

void Ui::end_panel() {
    ImGui::EndChild();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    auto* draw = ImGui::GetWindowDrawList();
    const auto border = [&](float out, float alpha, float thick) { draw->AddRect({a.x - s(out), a.y - s(out)}, {b.x + s(out), b.y + s(out)}, accent(alpha), s(6 + out), 0, s(thick)); };
    border(1, 0.25f, 1), border(4, 0.7f, 1.5f);
    const ImVec2 c{(a.x + b.x) / 2, a.y - s(4)};
    draw->AddNgonFilled(c, s(8), color(theme_->night), 4), draw->AddNgonFilled(c, s(6), accent(), 4);
}

void Ui::load(Picture& picture, const fs::path& path, int widest) {
    if (picture.path == path) return;
    if (picture.texture) SDL_DestroyTexture(picture.texture);
    picture = {path};
    if (const std::string name = utf8(path); name.starts_with(kDecorPath)) return draw(picture, decor(name.substr(std::string_view(kDecorPath).size())), widest);
    if (path.empty() || !fs::exists(path)) return;
    try { draw(picture, read_file(path), widest); } catch (const std::exception&) {} // reste sans image
}

void Ui::draw(Picture& picture, std::span<const uint8_t> data, int widest) {
    if (data.empty()) return;
    int w = 0, h = 0;
    // Quelques Ko peuvent annoncer une image immense : ses dimensions sont lues avant de la décoder.
    if (!stbi_info_from_memory(data.data(), int(data.size()), &w, &h, nullptr) || w <= 0 || h <= 0 || int64_t(w) * h > 64'000'000) return;
    stbi_uc* pixels = stbi_load_from_memory(data.data(), int(data.size()), &w, &h, nullptr, 4);
    if (!pixels) return;
    if (const int n = widest ? w / widest : 1; n > 1) { // moyenne de n x n points, écrite sur place
        const int rw = w / n, rh = h / n;
        for (int y = 0; y < rh; y++) for (int x = 0; x < rw; x++) for (int c = 0; c < 4; c++) {
            int sum = 0;
            for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) sum += pixels[((y * n + j) * w + x * n + i) * 4 + c];
            pixels[(y * rw + x) * 4 + c] = stbi_uc(sum / (n * n));
        }
        w = rw, h = rh;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    picture.texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (picture.texture) SDL_SetTextureBlendMode(picture.texture, SDL_BLENDMODE_BLEND), SDL_UpdateTexture(picture.texture, nullptr, pixels, w * 4);
    picture.width = float(w), picture.height = float(h);
    stbi_image_free(pixels);
}

void Ui::save_settings() {
    if (settings_ == saved_) return;
    try {
        settings_.save(library_.data() / "settings.cfg");
        saved_ = settings_;
    } catch (const std::exception& e) {
        saved_ = settings_; // ne pas répéter le message à chaque image
        message("Réglages non enregistrés", e.what());
    }
}

// ---------------------------------------------------------------- commandes

bool Ui::swallows(const SDL_Event& e) const {
    return capture_.active && (e.type == SDL_KEYDOWN || e.type == SDL_TEXTINPUT);
}

void Ui::bind(const std::string& name) {
    BindingSet& set = capture_.pad ? settings_.pad : settings_.keyboard;
    // Une même entrée ne commande qu'une action : la nouvelle l'emporte.
    if (!name.empty()) for (auto& b : set) for (auto& v : b) if (v == name) v.clear();
    set[capture_.action][capture_.slot] = name;
    for (auto& b : set) if (b[0].empty()) std::swap(b[0], b[1]);
    capture_.active = false, capture_.release = true;
}

void Ui::event(const SDL_Event& e) {
    if (e.type == SDL_CONTROLLERDEVICEADDED && !pad_) pad_ = SDL_GameControllerOpen(e.cdevice.which);
    if (e.type == SDL_CONTROLLERDEVICEREMOVED && pad_ && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad_)))
        SDL_GameControllerClose(pad_), pad_ = nullptr;
    if (e.type == SDL_DROPFILE) {
        const fs::path file = from_utf8(e.drop.file);
        SDL_free(e.drop.file);
        const std::string kind = utf8(file.extension());
        if (fs::is_directory(file) || kind == ".zip" || kind == ".rtz") install_mod(file, page_ == Page::Settings && tab_ == Tab::Textures);
        else library_.add(file);
    }
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_MINIMIZED) music_.silence();
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) {
        library_.scan_if_changed(); // une ROM a pu être ajoutée au dossier, ou une archive à celui des packs
        if (page_ == Page::Mods || page_ == Page::Settings) read_mods();
    }
    if (!capture_.active) return;
    if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        const SDL_Scancode code = e.key.keysym.scancode;
        if (code == SDL_SCANCODE_ESCAPE) capture_.active = false;
        else if (code == SDL_SCANCODE_DELETE) bind("");
        else if (code == SDL_SCANCODE_F11) {} // réservée au plein écran
        else if (const char* name = SDL_GetScancodeName(code); !capture_.pad && *name) bind(name);
    } else if (capture_.pad && e.type == SDL_CONTROLLERBUTTONDOWN) {
        bind(SDL_GameControllerGetStringForButton(SDL_GameControllerButton(e.cbutton.button)));
    } else if (capture_.pad && e.type == SDL_CONTROLLERAXISMOTION && std::abs(int(e.caxis.value)) > 20000) {
        bind((e.caxis.value > 0 ? "+" : "-") + std::string(SDL_GameControllerGetStringForAxis(SDL_GameControllerAxis(e.caxis.axis))));
    }
}

// ---------------------------------------------------------------- éléments

void Ui::fonts() {
    const std::string& game = selected()->game;
    if (preferences_.game_font && !game_fonts_.contains(game)) {
        Bytes font;
        bool done = false;
        if (const auto reading = reading_fonts_.find(game); reading != reading_fonts_.end()) {
            if (reading->second.wait_for(std::chrono::seconds(0)) == std::future_status::ready) font = reading->second.get(), done = true, reading_fonts_.erase(reading);
        } else if (const Install* i = selected(); true) {
            font = Library::saved_font(library_.data(), i->id), done = !font.empty();
            if (!done && !i->rom.empty()) reading_fonts_[game] = std::async(std::launch::async, [data = library_.data(), install = *i] { return Library::font(data, install); });
        }
        if (done) {
            ImFont* made = nullptr;
            if (!font.empty()) {
                ImFontAtlas* atlas = ImGui::GetIO().Fonts;
                void* copy = ImGui::MemAlloc(font.size()); // l'atlas en devient propriétaire
                std::ranges::copy(font, static_cast<uint8_t*>(copy));
                made = atlas->AddFontFromMemoryTTF(copy, int(font.size()));
                ImFontConfig rest; // les signes que le jeu n'a pas viennent du système
                rest.MergeMode = true;
                if (made && !system_file_.empty()) atlas->AddFontFromFileTTF(system_file_.c_str(), 0, &rest);
            }
            game_fonts_[game] = made;
        }
    }
    const auto it = game_fonts_.find(game);
    ImFont* const f = preferences_.game_font && it != game_fonts_.end() ? it->second : nullptr;
    ui_ = f ? f : system_.ui, bold_ = f ? f : system_.bold, title_ = f ? f : system_.title, italic_ = f ? f : system_.italic;
    ImGui::GetIO().FontDefault = ui_;
}

ImU32 Ui::color(uint32_t rgb, float alpha) const { return IM_COL32(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, int(alpha * 255)); }

void Ui::text(ImFont* font, float size, ImU32 c, const std::string& t) {
    ImGui::PushFont(font, size);
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextUnformatted(t.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

bool Ui::button(const std::string& label, bool primary, float width, bool enabled) {
    ImGui::BeginDisabled(!enabled);
    bool plaque = false;
    if (primary) { // une plaque dorée ; son cadre déborde un peu du bouton
        const ImVec2 at = ImGui::GetCursorScreenPos(), size{s(width), s(54)};
        const bool over = ImGui::IsMouseHoveringRect(at, {at.x + size.x, at.y + size.y});
        plaque = image("cadre.png", {at.x + size.x / 2, at.y + size.y / 2 - s(6)}, {size.x + s(26), s(92)}, color(over || !enabled ? 0xFFFFFF : 0xE2E2E2, enabled ? 1.f : 0.5f), true);
    }
    if (plaque) {
        for (const auto c : {ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive}) ImGui::PushStyleColor(c, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Text, color(0xFFF0B8));
        ImGui::PushFont(bold_, 20);
    } else if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, accent());
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, accent(0.88f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, accent(0.75f));
        ImGui::PushStyleColor(ImGuiCol_Text, color(theme_->night));
        ImGui::PushFont(bold_, 20);
    }
    const bool pressed = ImGui::Button(label.c_str(), {s(width), s(primary ? 54.f : 36.f)});
    if (primary) ImGui::PopFont(), ImGui::PopStyleColor(4);
    ImGui::EndDisabled();
    return pressed;
}

void Ui::row(const char* label, const char* help) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (help) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - s(6));
        ImGui::PushFont(nullptr, 14);
        ImGui::PushStyleColor(ImGuiCol_Text, color(theme_->dim));
        ImGui::TextWrapped("%s", help);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::Dummy({0, s(6)});
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}

bool Ui::combo(const char* id, const std::vector<std::string>& names, int& index) {
    bool changed = false;
    if (ImGui::BeginCombo(id, index >= 0 && size_t(index) < names.size() ? names[size_t(index)].c_str() : "—")) {
        for (int i = 0; i < int(names.size()); i++) {
            ImGui::PushID(i);
            if (ImGui::Selectable(names[size_t(i)].c_str(), i == index)) index = i, changed = true;
            if (i == index) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

void Ui::progress_bar(float width) {
    const float p = library_.progress();
    const std::string label = p < 0 ? std::string(library_.stage()) + "…" : std::format("{} : {:.0f} %", library_.stage(), p * 100);
    text(ui_, 16, color(kInk), label);
    const ImVec2 at = ImGui::GetCursorScreenPos(), size{s(width), s(6)};
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, {at.x + size.x, at.y + size.y}, color(theme_->line), s(3));
    if (p >= 0) draw->AddRectFilled(at, {at.x + size.x * p, at.y + size.y}, accent(), s(3));
    else { // durée inconnue : un segment qui glisse
        const float t = std::fmod(float(ImGui::GetTime()) * 0.6f, 1.f) * 1.3f - 0.3f;
        draw->AddRectFilled({at.x + size.x * std::max(0.f, t), at.y}, {at.x + size.x * std::min(1.f, t + 0.3f), at.y + size.y}, accent(), s(3));
    }
    ImGui::Dummy({size.x, size.y + s(8)});
    if (button("Annuler")) library_.cancel(), no_quiet_ |= quiet_, quiet_ = false, compiled_now_ = false;
}

// ---------------------------------------------------------------- pages

void Ui::background() {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    auto* draw = ImGui::GetWindowDrawList();
    const std::string& id = selected()->id;
    const double now = ImGui::GetTime();
    const fs::path mine = !preferences_.background.empty() && fs::exists(preferences_.background) ? preferences_.background : fs::path();
    const bool painted = mine.empty() && !preferences_.game_views && !decor(utf8(scenery(selected()->game)).substr(std::string_view(kDecorPath).size())).empty();
    if (const std::string key = id + "|" + utf8(mine) + (painted ? "|peint" : ""); views_id_ != key) {
        views_id_ = key, view_ = 0, views_.clear();
        if (const fs::path dir = library_.ambience(id); !mine.empty()) views_ = {mine};
        else if (painted) views_ = {scenery(selected()->game)};
        else if (!dir.empty()) {
            for (auto& f : fs::directory_iterator(dir)) if (f.path().extension() == ".jpg") views_.push_back(f.path());
            std::ranges::sort(views_);
            if (selected()->game == "Ocarina of Time" && !views_.empty()) views_.resize(1); // toujours le château
        }
        if (views_.empty()) views_ = {library_.picture(id)};
        tracks_.clear();
        if (const fs::path dir = library_.ambience(id); !dir.empty()) {
            for (auto& f : fs::directory_iterator(dir / "musique")) if (f.path().extension() == ".wav") tracks_.push_back(f.path());
            std::ranges::sort(tracks_);
            tracks_.insert(tracks_.begin(), dir / "theme.wav");
        }
    }
    if (views_.size() > 1 && background_.path == views_[view_] && now > background_.since + kViewTime) view_ = (view_ + 1) % views_.size();
    if (background_.path != views_[view_] && now > former_.since) {
        std::swap(background_, former_);
        load(background_, views_[view_]);
        background_.since = now, former_.since = now + kFade; // pas d'autre changement pendant un fondu
    }
    draw->AddRectFilledMultiColor({0, 0}, size, color(theme_->panel), color(theme_->glow), color(theme_->night), color(theme_->night));
    const float shown = former_.texture ? float(std::clamp((now - background_.since) / kFade, 0.0, 1.0)) : 1;
    const auto fill = [&](const Picture& p, float alpha, double age) { // remplit la fenêtre sans déformer, en avançant lentement
        if (!p.texture || alpha <= 0) return;
        const float k = std::max(size.x / p.width, size.y / p.height) * (mine.empty() ? 1 + 0.05f * float(std::min(1.0, age / (kViewTime + 2 * kFade))) : 1);
        const float w = size.x / (p.width * k), h = size.y / (p.height * k);
        draw->AddImage(ImTextureID(p.texture), {0, 0}, size, {(1 - w) / 2, (1 - h) / 2}, {(1 + w) / 2, (1 + h) / 2}, color(0xFFFFFF, alpha));
    };
    if (shown < 1) fill(former_, 1, kViewTime + kFade);
    fill(background_, shown, now - background_.since);
    if (page_ == Page::Home) {
        const ImU32 dark = color(theme_->night, 0.9f), clear = color(theme_->night, 0);
        draw->AddRectFilledMultiColor({0, 0}, {size.x * 0.6f, size.y}, dark, clear, clear, dark);
        draw->AddRectFilledMultiColor({0, size.y - s(230)}, size, clear, clear, dark, dark);
        draw->AddRectFilledMultiColor({0, 0}, {size.x, s(110)}, color(theme_->night, 0.7f), color(theme_->night, 0.7f), clear, clear);
    } else draw->AddRectFilled({0, 0}, size, color(theme_->night, 0.72f));
}

void Ui::navigation() {
    image("embleme.png", {s(34), s(41)}, {s(46), s(46)}, color(0xFFFFFF));
    ImGui::SetCursorPos({s(64), s(30)});
    const std::pair<Page, const char*> pages[] = {{Page::Home, "Accueil"}, {Page::Settings, "Paramètres"}, {Page::Trophies, "Trophées"}, {Page::Mods, "Mods"}, {Page::Manage, "Gestion du jeu"}};
    for (auto [page, name] : pages) {
        ImGui::PushFont(bold_, 17);
        const ImVec2 at = ImGui::GetCursorScreenPos(), size = ImGui::CalcTextSize(name);
        if (ImGui::InvisibleButton(name, {size.x, size.y + s(10)}, ImGuiButtonFlags_EnableNav)) {
            page_ = page, save_settings();
            if (page == Page::Mods || page == Page::Settings) read_mods(); // les dossiers ont pu changer
        }
        const bool on = page_ == page;
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddText(at, color(on || ImGui::IsItemHovered() ? kInk : theme_->dim), name);
        if (on) {
            const float y = at.y + size.y + s(6), x = at.x + size.x / 2;
            draw->AddRectFilledMultiColor({at.x, y - s(1)}, {x, y + s(1)}, accent(0), accent(), accent(), accent(0)), draw->AddRectFilledMultiColor({x, y - s(1)}, {at.x + size.x, y + s(1)}, accent(), accent(0), accent(0), accent());
            draw->AddNgonFilled({x, y}, s(5), accent(), 4);
        }
        ImGui::PopFont();
        ImGui::SameLine(0, s(32));
    }
    ImGui::NewLine();
}

void Ui::idle() {
    prepare_quietly();
    start_pending();
    music_.silence();
}

void Ui::start_pending() {
    if (start_.empty() || library_.scanning()) return;
    const std::string id = std::exchange(start_, {});
    const auto i = std::ranges::find(library_.installs, id, &Install::id);
    if (i != library_.installs.end() && i->ready()) play(id);
    else message("Jeu introuvable", "Cette version n'est plus compilée, ou sa ROM n'est plus là.");
}

Tray::Games Ui::playable() const {
    Tray::Games all;
    for (auto& i : library_.installs)
        if (const Install* p = pick(i.game); p == &i && i.ready() && chosen(i.game)) all.push_back({i.id, i.game, library_.program(i.id)});
    return all;
}

void Ui::music() {
    if (tracks_.empty()) return music_.want({}, 0);
    size_t& at = track_[selected()->game];
    at %= tracks_.size();
    if (music_.ended()) {
        if (at = (at + 1) % tracks_.size(); tracks_.size() == 1) music_.restart();
    }
    music_.want(tracks_[at], preferences_.playing && !hearing_.ear ? float(preferences_.music) / 100 : 0);
}

void Ui::player() {
    if (tracks_.empty()) return;
    const float width = s(430), left = ImGui::GetIO().DisplaySize.x - width - s(40), top = s(24), side = s(32);
    size_t& at = track_[selected()->game];
    at %= tracks_.size();
    auto* draw = ImGui::GetWindowDrawList();
    // Dessins des boutons : 0 précédent, 1 marche ou pause, 2 suivant.
    const char* help[] = {"Morceau précédent", preferences_.playing ? "Couper la musique" : "Reprendre la musique", "Morceau suivant"};
    for (int b = 0; b < 3; b++) {
        ImGui::SetCursorPos({left + float(b) * (side + s(4)), top});
        ImGui::PushID(b);
        const bool pressed = ImGui::InvisibleButton("musique", {side, side}, ImGuiButtonFlags_EnableNav);
        const bool over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", help[b]);
        const ImVec2 c{(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
        const ImU32 ink = over ? accent() : color(kInk);
        const float r = s(7);
        if (over) draw->AddCircleFilled(c, side / 2, color(kInk, 0.1f));
        if (b == 1 && preferences_.playing) {
            draw->AddRectFilled({c.x - r * 0.8f, c.y - r}, {c.x - r * 0.2f, c.y + r}, ink), draw->AddRectFilled({c.x + r * 0.2f, c.y - r}, {c.x + r * 0.8f, c.y + r}, ink);
        } else {
            const float d = b == 0 ? -1.f : 1.f;
            draw->AddTriangleFilled({c.x - r * 0.7f * d, c.y - r}, {c.x - r * 0.7f * d, c.y + r}, {c.x + r * 0.9f * d, c.y}, ink);
            if (b != 1) draw->AddRectFilled({c.x + r * 0.9f * d - s(1), c.y - r}, {c.x + r * 0.9f * d + s(1.5f), c.y + r}, ink);
        }
        if (pressed) {
            if (b == 1) preferences_.playing = !preferences_.playing;
            else at = (at + (b == 0 ? tracks_.size() - 1 : 1)) % tracks_.size(), preferences_.playing = true;
            save_preferences();
        }
        ImGui::PopID();
    }
    std::string name = "Thème principal";
    if (at) name = utf8(tracks_[at].stem()), name.erase(0, name.find(' ') + 1); // « 03 Bois perdus »
    const ImVec2 origin{left + 3 * (side + s(4)) + s(8), top};
    ImGui::PushFont(bold_, 15);
    draw->PushClipRect(origin, {origin.x + s(170), origin.y + side}, true);
    draw->AddText({origin.x, origin.y + s(1)}, color(preferences_.playing ? kInk : theme_->dim), name.c_str());
    ImGui::PopFont();
    ImGui::PushFont(ui_, 12);
    draw->AddText({origin.x, origin.y + s(18)}, color(theme_->dim), std::format("{} / {} · {}", at + 1, tracks_.size(), preferences_.playing ? std::format("volume {} %", preferences_.music) : "en pause").c_str());
    ImGui::PopFont();
    draw->PopClipRect();
    ImGui::SetCursorPos({left + width - s(130), top + s(5)});
    ImGui::SetNextItemWidth(s(130));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {s(6), s(2)});
    ImGui::PushFont(ui_, 13);
    ImGui::SliderInt("##volume du launcher", &preferences_.music, 0, 100, "", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) save_preferences();
    ImGui::PopFont();
    ImGui::PopStyleVar();
}

void Ui::home() {
    Install& now = *selected();
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetCursorPos({s(64), std::max(s(84), size.y * 0.13f)});
    // Petits textes posés sur le paysage : clairs et ombrés, sinon le décor les mange.
    const auto note = [&](float height, const std::string& words) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::PushFont(ui_, height);
        for (const ImVec2 off : {ImVec2{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {1, 2}})
            ImGui::GetWindowDrawList()->AddText({at.x + s(off.x), at.y + s(off.y)}, color(theme_->night, 0.6f), words.c_str());
        ImGui::PopFont();
        text(ui_, height, color(kInk), words);
    };
    ImGui::BeginGroup();
    text(italic_, 27, accent(), "The Legend of Zelda");
    text(title_, 70, color(kInk), now.game);
    ImGui::Dummy({0, s(14)});

    const bool chosen = this->chosen(now.game), waiting = library_.scanning() && now.rom.empty();
    if (chosen) note(16, "Version détectée : " + now.label());
    ImGui::Dummy({0, s(20)});

    const bool quiet = library_.busy() && quiet_;
    if (library_.busy() && library_.job() != Job::Play && !quiet) progress_bar(430);
    else if (library_.adding() || waiting) note(16, library_.adding() ? "Identification de la ROM…" : "Recherche de vos ROM…");
    else if (!chosen) {
        if (button("Sélectionner la ROM", true, 260)) choose_rom();
        note(15, "Ou déposez-la dans cette fenêtre. Sa version est reconnue automatiquement,\npuis le jeu est compilé pour ce PC. Le fichier d'origine n'est jamais modifié.");
    } else {
        if (button("Jouer", true, 210)) now.compiled ? play(now.id) : prepare(now.id);
        ImGui::SameLine(0, s(14));
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + s(9));
        if (button("Changer de ROM")) choose_rom();
        ImGui::Dummy({0, s(4)});
        const auto played = preferences_.last_played.find(now.id);
        if (quiet) progress_bar(430); // « Jouer » reste possible
        else note(15, played != preferences_.last_played.end() ? "Dernière partie le " + played->second : now.compiled ? "Jamais lancée"
                                   : library_.must_install() ? std::format("Le premier lancement télécharge le moteur et le compilateur ({:.0f} Mo), puis traduit votre ROM pour ce PC.\nCela n'a lieu qu'une fois.", double(library_.install_size()) / 1e6)
                                   : "Le premier lancement traduit et compile le jeu pour ce PC. Cela n'a lieu qu'une fois.");
    }
    ImGui::EndGroup();
    games(now.game);

    load(cover_, preferences_.cover);
    if (cover_.texture) {
        const float k = std::min(size.x * 0.28f / cover_.width, size.y * 0.62f / cover_.height);
        const ImVec2 box{cover_.width * k, cover_.height * k}, at{size.x - s(64) - box.x, (size.y - box.y) / 2 + s(20)};
        if (at.x > s(560)) ImGui::GetWindowDrawList()->AddImage(ImTextureID(cover_.texture), at, {at.x + box.x, at.y + box.y});
    }
}

void Ui::games(const std::string& now) {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    std::vector<std::string> names;
    for (auto& i : library_.installs) if (std::ranges::find(names, i.game) == names.end()) names.push_back(i.game);
    const float h = std::min(s(118), size.y * 0.15f), w = h * 16 / 9;
    ImGui::SetCursorPos({s(64), size.y - h - s(60)});
    text(bold_, 15, color(theme_->dim), "Vos jeux");
    ImGui::SetCursorPos({s(64), size.y - h - s(32)});
    for (auto& game : names) {
        const Install* last = pick(game);
        ImGui::PushID(game.c_str());
        const ImVec2 at = ImGui::GetCursorScreenPos(), end{at.x + w, at.y + h};
        if (ImGui::InvisibleButton("jeu", {w, h}, ImGuiButtonFlags_EnableNav)) {
            if (last) preferences_.version = last->id, save_preferences();
            else choose_rom();
        }
        const bool on = game == now, over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        const Theme& look = theme_of(game);
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(at, end, color(look.panel), s(6));
        {
            const fs::path dir = last ? library_.ambience(last->id) : fs::path();
            Picture& p = game_pictures_[game];
            load(p, !last ? scenery(game) : dir.empty() ? library_.picture(last->id) : dir / "01.jpg", int(w));
            if (p.texture) {
                const float k = std::max(w / p.width, h / p.height), u = w / (p.width * k), v = h / (p.height * k);
                draw->AddImageRounded(ImTextureID(p.texture), at, end, {(1 - u) / 2, (1 - v) / 2}, {(1 + u) / 2, (1 + v) / 2}, color(0xFFFFFF, on || over ? 1.f : 0.6f), s(6));
            }
        }
        draw->AddRectFilledMultiColor({at.x, end.y - h * 0.6f}, {end.x, end.y - s(6)}, color(look.night, 0), color(look.night, 0), color(look.night, 0.9f), color(look.night, 0.9f));
        draw->AddRectFilled({at.x, end.y - s(6)}, end, color(look.night, 0.9f), s(6), ImDrawFlags_RoundCornersBottom);
        const std::string state = library_.scanning() && !last ? "Recherche…" : chosen(game) ? last->label() : "ROM à sélectionner";
        ImGui::PushFont(bold_, 16);
        draw->AddText({at.x + s(12), end.y - s(44)}, color(kInk), game.c_str());
        ImGui::PopFont();
        ImGui::PushFont(ui_, 13);
        draw->AddText({at.x + s(12), end.y - s(24)}, color(look.dim), state.c_str());
        ImGui::PopFont();
        if (on || over) draw->AddRect(at, end, color(look.accent, on ? 1.f : 0.5f), s(6), 0, s(on ? 2.5f : 1.5f));
        ImGui::PopID();
        ImGui::SameLine(0, s(16));
    }
    ImGui::NewLine();
}

void Ui::settings() {
    ImGui::SetCursorPos({s(64), s(96)});
    ImGui::BeginGroup();
    const std::pair<Tab, const char*> tabs[] = {{Tab::Image, "Image"}, {Tab::Textures, "Textures"}, {Tab::Sound, "Son"}, {Tab::Controls, "Commandes"}, {Tab::Look, "Apparence"}, {Tab::Account, "Compte"}, {Tab::Updates, "Mises à jour"}};
    for (auto [tab, name] : tabs) {
        if (tab == Tab::Account && !account_.available()) continue; // le site n'est pas ouvert
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, {0, 0.5f});
        if (ImGui::Selectable(name, tab_ == tab, 0, {s(150), s(36)})) tab_ = tab;
        ImGui::PopStyleVar();
    }
    ImGui::EndGroup();
    ImGui::SameLine(0, s(40));
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {s(28), s(24)});
    ImGui::BeginChild("reglages", {std::min(s(820), size.x - s(318)), size.y - s(130)}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    if (tab_ == Tab::Image) computer();
    if (tab_ == Tab::Controls) controls_settings();
    else if (tab_ == Tab::Textures) texture_settings();
    else if (tab_ == Tab::Account) account_settings();
    else if (tab_ == Tab::Updates) update_settings();
    else if (ImGui::BeginTable("lignes", 2)) {
        ImGui::TableSetupColumn("nom", ImGuiTableColumnFlags_WidthStretch, 1.1f);
        ImGui::TableSetupColumn("valeur", ImGuiTableColumnFlags_WidthStretch, 1);
        if (tab_ == Tab::Image) image_settings();
        if (tab_ == Tab::Sound) sound_settings();
        if (tab_ == Tab::Look) look_settings();
        ImGui::EndTable();
    }
    if (tab_ != Tab::Look && tab_ != Tab::Textures && tab_ != Tab::Account && tab_ != Tab::Updates) {
        ImGui::Dummy({0, s(6)});
        text(ui_, 14, color(theme_->dim), "Ces réglages s'appliquent au prochain lancement du jeu.");
    }
    end_panel();
    if (!ImGui::IsAnyItemActive()) save_settings();
}

void Ui::examine(const std::string& simulated) {
    simulated_ = !simulated.empty(), asked_ = true;
    examining_ = std::async(std::launch::async, [simulated] { return simulated.empty() ? detect() : parse_hardware(simulated); });
}

void Ui::advise_now() {
    const auto best = advise(pc_, settings_);
    if (!best || *best == settings_) return;
    before_ = settings_, settings_ = *best;
    save_settings();
}

std::string Ui::advice_text(const Settings& best) {
    std::string out;
    for (auto& c : differences(settings_, best)) out += (out.empty() ? "" : "\n") + ("·  " + c);
    return out;
}

void Ui::examined() {
    if (examining_.valid() && examining_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        pc_ = examining_.get();
        SDL_DisplayMode screen{};
        if (!simulated_ && SDL_GetDesktopDisplayMode(std::max(0, SDL_GetWindowDisplayIndex(window_)), &screen) == 0) pc_.width = screen.w, pc_.height = screen.h, pc_.rate = screen.refresh_rate;
    }
    // Une seule proposition par PC. Elle attend l'accueil, sans opération ni message en cours.
    if (!pc_.known() || preferences_.hardware == pc_.signature() || !dialog_.title.empty() || page_ != Page::Home || installing_.valid()) return;
    preferences_.hardware = pc_.signature();
    save_preferences();
    const auto best = advise(pc_, settings_);
    if (!best) return;
    if (!fs::exists(library_.data() / "settings.cfg")) return advise_now(); // premier lancement : rien à respecter
    const std::string list = advice_text(*best);
    if (list.empty()) return;
    dialog_ = {"Des graphismes conseillés pour ce PC", std::format("{}, écran {} × {} à {} images par seconde.\n\nCes réglages changeraient :\n{}\n\nVous les retrouverez dans Paramètres, Image.", pc_.graphics,
               pc_.width, pc_.height, pc_.rate, list), "Appliquer", [this] { advise_now(); }, false, "Garder les miens"};
}

void Ui::computer() {
    if (!asked_) return;
    text(bold_, 20, color(kInk), "Ce PC");
    if (examining_.valid()) text(ui_, 15, color(theme_->dim), "Mesure de la carte graphique…");
    else if (!pc_.known()) text(ui_, 15, color(theme_->dim), "La carte graphique n'a pas pu être mesurée : aucun réglage n'est conseillé.");
    else {
        ImGui::PushStyleColor(ImGuiCol_Text, color(theme_->dim));
        ImGui::PushFont(nullptr, 15);
        ImGui::TextWrapped("%s", std::format("{}{}  ·  écran {} × {}, {} images par seconde\n{}{:.0f} Go de mémoire", pc_.graphics,
                                             pc_.video_memory >= 1024 ? std::format(", {:.0f} Go", pc_.video_memory / 1024.) : "", pc_.width, pc_.height, pc_.rate,
                                             pc_.processor.empty() ? "" : pc_.processor + "  ·  ", pc_.memory / 1024.).c_str());
        ImGui::PopFont();
        ImGui::PopStyleColor();
        const auto best = advise(pc_, settings_);
        const std::string changes = best ? advice_text(*best) : "";
        if (changes.empty()) text(ui_, 15, accent(), "Vos réglages sont ceux conseillés pour ce PC.");
        else {
            text(ui_, 15, color(kInk), "Conseillé pour ce PC :");
            text(ui_, 15, color(theme_->dim), changes);
            if (button("Appliquer les réglages conseillés")) advise_now();
            ImGui::SameLine();
        }
        if (before_ && !(*before_ == settings_)) {
            if (button("Remettre mes réglages")) settings_ = *before_, before_.reset(), save_settings();
            ImGui::SameLine();
        }
    }
    if (!examining_.valid()) {
        if (button("Mesurer à nouveau")) examine();
    }
    ImGui::Dummy({0, s(14)});
}

void Ui::ray_settings() {
    const char* missing = nullptr;
#ifndef _WIN32
    missing = "Pas encore disponible sous Linux : les ombres et reflets classiques servent à la place.";
#else
    if (settings_.graphics_api == "vulkan") missing = "Il demande Direct3D 12 : choisissez « Automatique » ou « Direct3D 12 » dans Interface graphique, plus bas.";
    else if (pc_.rays == 0) missing = "Cette carte graphique ne sait pas lancer de rayons : les ombres et reflets classiques servent à la place.";
#endif
    row("Lancer de rayons", missing ? missing : "Ombres, lumière renvoyée par le décor et reflets de l'eau suivent de vrais rayons, même hors de l'image. Demande une carte graphique "
                                                "récente ; si elle ne suit pas, le rendu classique reste le plus rapide.");
    using Levels = std::array<int, 4>; // ombres, reflets, lumière indirecte, débruitage
    constexpr std::array<Levels, 3> ready{{{1, 1, 1, 1}, {2, 2, 2, 2}, {3, 3, 3, 3}}};
    const Levels now{settings_.ray_shadows, settings_.ray_reflections, settings_.ray_indirect, settings_.ray_smoothing};
    int level = !settings_.rays ? 0 : 4;
    for (int i = 0; settings_.rays && i < 3; i++) if (ready[size_t(i)] == now) level = i + 1;
    ImGui::BeginDisabled(missing != nullptr);
    if (combo("##rayons", {"Non", "Léger", "Équilibré", "Maximal", "Personnalisé"}, level)) {
        settings_.rays = level > 0;
        if (level > 0 && level < 4) std::tie(settings_.ray_shadows, settings_.ray_reflections, settings_.ray_indirect, settings_.ray_smoothing) = std::tuple_cat(ready[size_t(level - 1)]);
        else if (level == 4) settings_.ray_smoothing = settings_.ray_smoothing == 3 ? 2 : 3; // un premier écart, à doser ci-dessous
    }
    if (settings_.rays) {
        const auto part = [&](const char* name, const char* id, int& value, const char* none, const char* help) {
            row(name, help);
            combo(id, {none, "Basse", "Moyenne", "Haute"}, value);
        };
        part("Rayons : ombres", "##rombres", settings_.ray_shadows, "Classiques", "Haute : à la définition de l'image, cinq fois plus de travail en 4K.");
        part("Rayons : reflets de l'eau", "##rreflets", settings_.ray_reflections, "Classiques", "Plus haut, l'eau reflète plus loin.");
        part("Rayons : lumière indirecte", "##rindirecte", settings_.ray_indirect, "Aucune", "Les murs et le sol se renvoient leur couleur.");
        part("Rayons : débruitage", "##rdebruit", settings_.ray_smoothing, "Aucun", "Efface le grain. Sans lui, l'image est plus nette mais grésille.");
    }
    ImGui::EndDisabled();
}

void Ui::image_settings() {
    row("Rendu", settings_.realism == 3 ? "Le rendu réaliste, plus de vraies ombres, l'eau, la brume et les lumières, à doser ci-dessous."
                                        : "Réaliste : ombres de contact, brume, halo des lumières et couleurs de film. Naturel : les couleurs et le halo seulement.");
    combo("##rendu", {"D'origine (console)", "Naturel", "Réaliste", "Nouvelle génération"}, settings_.realism);
    if (settings_.realism == 3) {
        const auto part = [&](const char* name, const char* id, int& value, const char* help = nullptr) {
            row(name, help);
            ImGui::SliderInt(id, &value, 0, 100, value ? "%d %%" : "Aucun", ImGuiSliderFlags_AlwaysClamp);
        };
        part("Ombres du soleil et de la lune", "##ombres", settings_.shadows, "Elles suivent l'heure du jeu.");
        part("Relief et reflets", "##relief", settings_.relief);
        part("Lumière des torches et des fées", "##lumieres", settings_.lights);
        part("Eau : reflets et vagues", "##eau", settings_.water);
        part("Brume et rayons de lumière", "##brume", settings_.mist);
        part("Nuages", "##ciel", settings_.sky);
        part("Herbe et feuillages", "##herbe", settings_.grass, "De vrais brins poussent là où le sol du jeu est vert ; les arbres et buissons bougent au vent. Moins d'herbe allège aussi le travail de la carte graphique.");
        ray_settings();
    }

    row("Format de l'image", "Le grand écran montre plus de décor sur les côtés. Des objets peuvent y apparaître tard : le jeu était prévu pour le 4:3.");
    int wide = settings_.wide;
    if (combo("##format", {"4:3 d'origine", "Grand écran"}, wide)) {
        settings_.wide = wide == 1;
        std::tie(settings_.width, settings_.height) = settings_.wide ? std::pair{1600, 900} : std::pair{1280, 960};
    }

    row("Affichage", "F11 bascule aussi pendant le jeu.");
    int mode = settings_.fullscreen;
    if (combo("##mode", {"Fenêtre", "Plein écran"}, mode)) settings_.fullscreen = mode == 1;

    if (!settings_.fullscreen) {
        row("Taille de la fenêtre");
        std::vector<std::pair<int, int>> sizes = {{640, 480}, {960, 720}, {1280, 960}, {1440, 1080}, {1600, 1200}, {1920, 1440}, {2880, 2160}};
        if (settings_.wide) sizes = {{1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3840, 2160}};
        const std::pair now{settings_.width, settings_.height};
        if (std::ranges::find(sizes, now) == sizes.end()) sizes.push_back(now);
        std::vector<std::string> names;
        for (auto [w, h] : sizes) names.push_back(std::format("{} × {}", w, h));
        int i = int(std::ranges::find(sizes, now) - sizes.begin());
        if (combo("##taille", names, i)) std::tie(settings_.width, settings_.height) = sizes[size_t(i)];
    }

    row("Images par seconde", "Le jeu d'origine en calcule 17 à 20. Celles ajoutées sont calculées entre deux des siennes : les mouvements sont plus fluides, à la "
                              "même vitesse, dans la limite de ce que l'écran peut montrer. F10 pendant le jeu.");
    std::vector<int> rates(kFrameRates.begin(), kFrameRates.end());
    if (std::ranges::find(rates, settings_.fps) == rates.end()) rates.push_back(settings_.fps);
    std::vector<std::string> speeds;
    for (const int r : rates) speeds.push_back(r == 0 ? "D'origine (17 à 20)" : r == kUnlimited ? "Illimité" : std::to_string(r));
    int rate = int(std::ranges::find(rates, settings_.fps) - rates.begin());
    if (combo("##ips", speeds, rate)) settings_.fps = rates[size_t(rate)];

    SDL_DisplayMode screen{};
    SDL_GetDesktopDisplayMode(std::max(0, SDL_GetWindowDisplayIndex(window_)), &screen);
    const int shown = settings_.base(screen.h), most = max_scale(shown), lines = settings_.lines(screen.h);
    row("Échelle du rendu", std::format("Image calculée : {} lignes{}. À 100 %, celle de {}. Plus haut, jusqu'à la 8K, elle est plus fine et charge la carte graphique ; plus bas, "
                                        "le jeu est plus léger. F7 et F8 pendant le jeu.", lines, lines >= kMaxLines ? " (8K)" : lines == 2160 ? " (4K)" : "", settings_.fullscreen ? "l'écran" : "la fenêtre").c_str());
    settings_.scale = std::min(settings_.scale, most);
    if (ImGui::SliderInt("##echelle", &settings_.scale, kMinScale, most, "%d %%", ImGuiSliderFlags_AlwaysClamp)) {
        settings_.scale = std::min((settings_.scale + 2) / 5 * 5, most);
        if (std::abs(settings_.scale - 100) <= most / 80) settings_.scale = 100; // 100 % s'attrape facilement
    }

    row("Anticrénelage", "Adoucit le bord des objets.");
    int level = settings_.msaa == 8 ? 3 : settings_.msaa == 4 ? 2 : settings_.msaa == 2 ? 1 : 0;
    if (combo("##msaa", {"Aucun", "2x", "4x", "8x"}, level)) settings_.msaa = level ? 1 << level : 0;

    row("Contours lissés", "Efface les escaliers dans l'image finie, textures découpées et textes compris. S'ajoute à l'anticrénelage, pour presque rien.");
    int edges = settings_.smooth_edges;
    if (combo("##contours", {"Non", "Oui"}, edges)) settings_.smooth_edges = edges == 1;

    row("Glitchs des speedruns", "Ocarina of Time : épée infinie, glissades, échange d'objets équipés, sorties de boss détournées… Corrigés, le jeu en sort de lui-même.");
    int glitches = !settings_.fix_glitches;
    if (combo("##glitchs", {"Corrigés", "D'origine"}, glitches)) settings_.fix_glitches = glitches == 0;

    row("Filtre des textures", "La console mélangeait trois points voisins ; le filtre bilinéaire, quatre.");
    int filter = !settings_.three_point;
    if (combo("##filtre", {"D'origine (trois points)", "Bilinéaire"}, filter)) settings_.three_point = filter == 0;

    row("Interface graphique", "À changer seulement si le jeu ne s'affiche pas.");
#ifdef _WIN32
    int api = settings_.graphics_api == "d3d12" ? 1 : settings_.graphics_api == "vulkan" ? 2 : 0;
    if (combo("##api", {"Automatique", "Direct3D 12", "Vulkan"}, api)) settings_.graphics_api = api == 1 ? "d3d12" : api == 2 ? "vulkan" : "auto";
#else
    int api = 0;
    combo("##api", {"Vulkan"}, api); // la seule ici
#endif
}

void Ui::texture_settings() {
    const Install& now = *selected();
    text(bold_, 20, color(kInk), "Pack de textures · " + now.game);
    text(ui_, 14, color(theme_->dim), "Posez une archive .zip ou .rtz dans le dossier des packs, puis choisissez-la ici. Elle est lue telle quelle, sans être décompressée.\nLe choix prend effet au prochain lancement du jeu.");
    ImGui::Dummy({0, s(4)});
    if (button("Ouvrir le dossier des packs")) open_folder(packs_.dir());
    ImGui::SameLine();
    if (button("Ajouter un pack…", false, 0, mods_free())) choose_mod(false, true);
    if (reading_.valid() || installing_.valid()) {
        ImGui::SameLine();
        text(ui_, 16, color(kInk), "Lecture…");
    }
    ImGui::Dummy({0, s(8)});
    const fs::path chosen = mods::chosen_pack(packs_.dir(), now.game);
    const auto pick = [&](const fs::path& pack) {
        try { mods::choose_pack(packs_.dir(), now.game, pack); } catch (const std::exception& e) { message("Choix non enregistré", e.what()); }
    };
    if (ImGui::BeginTable("packs", 3, ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("choix", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("pack", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("actions", ImGuiTableColumnFlags_WidthFixed);
        const auto line = [&](const char* id, const std::string& name, const std::string& more, bool on, bool usable) {
            ImGui::PushID(id);
            ImGui::TableNextRow(0, s(56));
            ImGui::TableNextColumn();
            ImGui::Dummy({0, s(4)});
            ImGui::BeginDisabled(!usable);
            const bool hit = ImGui::RadioButton("##choix", on);
            ImGui::EndDisabled();
            ImGui::TableNextColumn();
            ImGui::Dummy({0, s(2)});
            text(bold_, 17, color(kInk), name);
            ImGui::PushStyleColor(ImGuiCol_Text, color(usable ? theme_->dim : kBad));
            ImGui::PushFont(ui_, 14);
            ImGui::TextWrapped("%s", more.c_str());
            ImGui::PopFont();
            ImGui::PopStyleColor();
            ImGui::Dummy({0, s(2)});
            ImGui::TableNextColumn();
            return hit;
        };
        if (line("aucun", "Textures d'origine", "Celles de la console, sans pack.", chosen.empty(), true)) pick({}), ImGui::PopID();
        else ImGui::PopID();
        bool found = chosen.empty();
        for (auto& pack : packs_.mods) {
            if (!pack.game.empty() && pack.game != now.game) continue;
            const std::string refusal = packs_.refusal(pack, {now.game, now.id, now.region});
            const bool on = !chosen.empty() && pack.dir.filename() == chosen.filename();
            found |= on;
            const std::string size = pack.countable ? std::format("{} textures, {:.0f} Mo", pack.replaced.size(), double(pack.bytes) / 1e6) : std::format("{:.0f} Mo de textures", double(pack.bytes) / 1e6);
            if (line(pack.id.c_str(), pack.name, refusal.empty() ? size + (pack.author.empty() ? "" : " · " + pack.author) : "Inutilisable : " + refusal, on, refusal.empty())) pick(pack.dir);
            ImGui::Dummy({0, s(2)});
            if (button("Supprimer…", false, 0, mods_free() && !game_running()))
                dialog_ = {"Supprimer « " + pack.name + " » ?", "Ce fichier sera effacé :\n" + utf8(pack.dir) + "\n\nLe jeu et les sauvegardes ne changent pas.", "Supprimer",
                           [this, id = pack.id, on, pick] { packs_.remove(id); if (on) pick({}); }, false};
            ImGui::PopID();
        }
        if (!found && !reading_.valid() && !installing_.valid()) {
            line("absent", utf8(chosen.filename()), "Ce pack n'est plus dans le dossier : le jeu garde ses textures d'origine.", true, false);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void Ui::sound_settings() {
    row("Volume");
    ImGui::SliderInt("##volume", &settings_.volume, 0, 100, "%d %%", ImGuiSliderFlags_AlwaysClamp);
    row("Voix des personnages", "Fichiers du dossier data/voix. 0 % : seulement le texte.");
    ImGui::SliderInt("##voix", &settings_.voices, 0, 100, "%d %%", ImGuiSliderFlags_AlwaysClamp);
    row("Sortie", "Si elle est débranchée, le jeu utilise celle du système.");
    std::vector<std::string> names{"Celle du système"};
    for (int i = 0; i < SDL_GetNumAudioDevices(0); i++) if (const char* n = SDL_GetAudioDeviceName(i, 0)) names.push_back(n);
    int now = 0;
    if (!settings_.audio_device.empty()) {
        auto it = std::ranges::find(names, settings_.audio_device);
        if (it == names.end()) names.push_back(settings_.audio_device), it = names.end() - 1;
        now = int(it - names.begin());
    }
    if (combo("##sortie", names, now)) settings_.audio_device = now ? names[size_t(now)] : "";
    microphone_settings();
}

void Ui::microphone_settings() {
    row("Ocarina au micro", "Sifflez ou fredonnez un chant que Link a appris. Le micro n'est ouvert que lorsqu'il tient l'ocarina. Rien n'est enregistré ni envoyé.");
    ImGui::Checkbox("##micro", &settings_.microphone);
    if (!settings_.microphone) return hearing_.ear.reset();
    row("Micro", "S'il est débranché, le jeu utilise celui du système. Un casque évite que le jeu s'entende lui-même.");
    std::vector<std::string> names{"Celui du système"};
    for (int i = 0; i < SDL_GetNumAudioDevices(1); i++) if (const char* n = SDL_GetAudioDeviceName(i, 1)) names.push_back(n);
    int now = 0;
    if (!settings_.input_device.empty()) {
        auto it = std::ranges::find(names, settings_.input_device);
        if (it == names.end()) names.push_back(settings_.input_device), it = names.end() - 1;
        now = int(it - names.begin());
    }
    if (combo("##entree", names, now)) settings_.input_device = now ? names[size_t(now)] : "";
    row("Essai du micro", "Tous les chants des deux jeux sont reconnus ici, appris ou non.");
    microphone_test();
}

void Ui::microphone_test() {
    using State = melody::Heard::State;
    if (button(hearing_.ear ? "Arrêter l'essai" : "Essayer")) {
        if (hearing_.ear) hearing_.ear.reset();
        else hearing_ = {.ear = std::make_unique<melody::Microphone>(settings_.input_device), .device = settings_.input_device, .last = {}, .heard = {}};
    }
    if (!hearing_.ear) return;
    hearing_.drawn = SDL_GetTicks64();
    if (hearing_.device != settings_.input_device) hearing_.ear = std::make_unique<melody::Microphone>(hearing_.device = settings_.input_device);
    std::vector<const melody::Song*> all = melody::learned(melody::Game::Ocarina, ~0u);
    for (const auto* song : melody::learned(melody::Game::Majora, ~0u)) // les chants communs aux deux jeux ne comptent qu'une fois
        if (std::ranges::none_of(all, [&](auto* s) { return s->notes == song->notes; })) all.push_back(song);
    hearing_.ear->listen(true, all);
    const auto h = hearing_.heard = hearing_.ear->hear();
    if (h.event == melody::Listener::Event::Found && h.song) hearing_.last = std::string("Reconnu : ") + h.song->name;
    else if (h.event == melody::Listener::Event::Unknown) hearing_.last = "Air non reconnu, recommencez";
    // Force du son, en décibels : de -60 à 0.
    const float db = 20 * std::log10(std::max(h.level, 1e-4f)), force = std::clamp(1 + db / 60, 0.f, 1.f);
    ImGui::Dummy({0, s(4)});
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, h.hz > 0 ? accent() : color(theme_->dim, 0.6f));
    ImGui::ProgressBar(h.state == State::Listening ? force : 0, {-FLT_MIN, s(8)}, "");
    ImGui::PopStyleColor();
    static constexpr const char* kNotes[] = {"do", "do dièse", "ré", "ré dièse", "mi", "fa", "fa dièse", "sol", "sol dièse", "la", "la dièse", "si"};
    const int note = h.hz > 0 ? (int(std::lround(12 * std::log2(h.hz / 440))) % 12 + 21) % 12 : 0;
    text(ui_, 15, color(theme_->dim), h.state == State::Absent ? "Micro introuvable, ou refusé par le système." : h.state != State::Listening ? "Ouverture du micro…" : h.hz > 0 ? std::string("Note entendue : ") + kNotes[note] : "J'écoute…");
    text(bold_, 16, color(kInk), hearing_.last.empty() ? "Sifflez un chant, puis faites une courte pause." : hearing_.last);
}

void Ui::controls_settings() {
    const auto type = pad_ ? SDL_GameControllerGetType(pad_) : SDL_CONTROLLER_TYPE_UNKNOWN;
    const char* pad = pad_ ? SDL_GameControllerName(pad_) : nullptr;
    text(ui_, 15, color(theme_->dim), pad_ ? std::string("Manette : ") + (pad ? pad : "sans nom") : "Aucune manette branchée");
    text(ui_, 15, color(theme_->dim), "Cliquez sur une case, puis appuyez. Suppr vide la case, Échap annule. Une action s'allume quand vous l'utilisez.");
    ImGui::Dummy({0, s(8)});
    const Bindings bindings(settings_);
    const uint8_t* keys = SDL_GetKeyboardState(nullptr);
    if (ImGui::BeginTable("commandes", 5)) {
        ImGui::TableSetupColumn("N64", ImGuiTableColumnFlags_WidthStretch, 1);
        for (const char* n : {"Clavier", "ou", "Manette", "ou "}) ImGui::TableSetupColumn(n, ImGuiTableColumnFlags_WidthStretch, 1.15f);
        ImGui::TableNextRow();
        for (const char* n : {"Nintendo 64", "Clavier", "ou", "Manette", "ou"}) ImGui::TableNextColumn(), text(bold_, 15, color(theme_->dim), n);
        for (size_t a = 0; a < kActions; a++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(bindings.active(Action(a), keys, pad_) ? accent() : color(kInk)), "%s", kActionLabels[a]);
            for (size_t k = 0; k < 4; k++) {
                ImGui::TableNextColumn();
                const bool is_pad = k > 1;
                const size_t slot = k % 2;
                const bool waiting = capture_.active && capture_.pad == is_pad && capture_.action == a && capture_.slot == slot;
                const std::string& name = (is_pad ? settings_.pad : settings_.keyboard)[a][slot];
                ImGui::PushID(int(a * 4 + k));
                if (waiting) ImGui::PushStyleColor(ImGuiCol_Button, accent(0.35f));
                const std::string label = waiting ? "Appuyez…" : is_pad ? pad_name(name, type) : key_name(name);
                if (ImGui::Button(label.c_str(), {-FLT_MIN, 0})) capture_ = {true, is_pad, false, a, slot};
                if (waiting) ImGui::PopStyleColor();
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    ImGui::Dummy({0, s(10)});
    if (ImGui::BeginTable("stick", 2)) {
        row("Zone morte du stick", "À augmenter si Link marche tout seul.");
        ImGui::SliderInt("##morte", &settings_.dead_zone, 0, 60, "%d %%", ImGuiSliderFlags_AlwaysClamp);
        row("Sensibilité du stick");
        ImGui::SliderInt("##sensibilite", &settings_.sensitivity, 50, 200, "%d %%", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndTable();
    }
    if (button("Rétablir les commandes d'origine")) {
        const Settings fresh;
        settings_.keyboard = fresh.keyboard, settings_.pad = fresh.pad, settings_.dead_zone = fresh.dead_zone, settings_.sensitivity = fresh.sensitivity;
    }
}

void Ui::look_settings() {
    const auto image = [&](const char* label, const char* help, fs::path& path, const char* none) {
        ImGui::PushID(label);
        row(label, help);
        text(ui_, 15, color(theme_->dim), path.empty() ? none : utf8(path.filename()));
        if (button("Choisir…")) choose_image(path);
        if (!path.empty()) {
            ImGui::SameLine();
            if (button("Retirer")) path.clear(), save_preferences();
        }
        ImGui::Dummy({0, s(12)});
        ImGui::PopID();
    };
    row("Fond", "L'illustration du launcher, ou les images du jeu tirées de votre ROM.");
    int views = preferences_.game_views;
    if (combo("##fond", {"Illustration", "Images du jeu"}, views)) preferences_.game_views = views == 1, save_preferences();
    image("Votre image de fond", "Elle remplace le fond choisi au-dessus.", preferences_.background, "Aucune");
    row("Fonds et musique du jeu", "À refaire après un changement de textures, pour que les fonds les montrent.");
    if (button("Refaire", false, 0, selected()->ready() && !library_.busy())) run(Job::Ambience, selected()->id);
    if (library_.busy() && library_.job() == Job::Ambience) progress_bar(300);
    image("Jaquette", "Affichée à droite de l'accueil.", preferences_.cover, "Aucune");
    row("Écriture", "Celle des dialogues du jeu affiché, lue dans votre ROM.");
    int letters = !preferences_.game_font;
    if (combo("##ecriture", {"Celle du jeu", "Celle du système"}, letters)) preferences_.game_font = letters == 0, save_preferences();
    row("Couleur", "Chaque jeu a la sienne, sauf si vous en imposez une.");
    if (button("Celle du jeu", false, 0, preferences_.accent != 0)) preferences_.accent = 0, save_preferences();
    for (const uint32_t c : {0xE3C46Bu, 0x8FC98Bu, 0x7FB4E8u, 0xE8A27Au, 0xC3A3E8u}) {
        ImGui::PushID(int(c));
        const ImVec4 v = ImGui::ColorConvertU32ToFloat4(color(c));
        if (ImGui::ColorButton("##teinte", v, ImGuiColorEditFlags_NoTooltip, {s(34), s(34)})) preferences_.accent = c, save_preferences();
        ImGui::SameLine();
        ImGui::PopID();
    }
    ImVec4 v = ImGui::ColorConvertU32ToFloat4(accent());
    float rgb[] = {v.x, v.y, v.z};
    if (ImGui::ColorEdit3("##libre", rgb, ImGuiColorEditFlags_NoInputs)) {
        const auto byte = [](float f) { return uint32_t(std::lround(f * 255)); };
        preferences_.accent = byte(rgb[0]) << 16 | byte(rgb[1]) << 8 | byte(rgb[2]);
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) save_preferences();
}


void Ui::update() {
    if (hearing_.ear && SDL_GetTicks64() - hearing_.drawn > 500) hearing_.ear.reset();
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    account_.update(now);
    if (updater_) {
        try { updater_->rom_dir(library_.config().n64_rom_dir()); } catch (const std::exception&) {} // aucun dossier choisi
        updater_->update(now, preferences_.updates, !library_.busy());
    }
}

void Ui::open_page(const std::string& url) {
    if (browser_ && SDL_OpenURL(url.c_str())) message("Navigateur impossible à ouvrir", "Ouvrez cette page vous-même : " + url);
}

void Ui::account_settings() {
    using State = launcher::Account::State;
    const auto plural = [](size_t n) { return std::format("{} trophée{}", n, n > 1 ? "s" : ""); };
    text(bold_, 20, color(kInk), account_.state() == State::Linked ? "Relié au compte " + account_.name() : "Compte OpenZLD");
    ImGui::PushTextWrapPos(0);
    if (account_.state() == State::None || account_.state() == State::Asking) {
        text(ui_, 16, color(kInk), "Un compte garde vos trophées sur le site. Il n'est pas nécessaire pour jouer.");
        text(ui_, 15, color(theme_->dim), "La connexion se fait dans votre navigateur : le launcher ne voit jamais votre mot de passe. Il pourra envoyer vos trophées, et rien d'autre. Ni sauvegarde, ni ROM.");
        ImGui::Dummy({0, s(10)});
        if (button(account_.busy() ? "Demande en cours…" : "Relier mon compte", false, 0, !account_.busy())) account_.link(), opened_ = false;
    } else if (account_.state() == State::Waiting) {
        if (!std::exchange(opened_, true)) open_page(account_.link_page());
        text(ui_, 16, color(kInk), "Tapez ce code dans la page qui vient de s'ouvrir :");
        ImGui::Dummy({0, s(6)});
        text(bold_, 44, accent(), account_.code());
        text(ui_, 15, color(theme_->dim), account_.link_page() + "\nLe code sert une fois, pendant 10 minutes. Ne le donnez à personne.");
        ImGui::Dummy({0, s(10)});
        if (button("Rouvrir la page")) open_page(account_.link_page());
        ImGui::SameLine();
        if (button("Annuler")) account_.cancel();
    } else {
        bool on = account_.sending() == true;
        if (ImGui::Checkbox("Envoyer mes trophées", &on)) account_.set_sending(on);
        const size_t waiting = account_.waiting();
        text(ui_, 16, color(kInk), !waiting ? "Tout est à jour sur le site." : on ? plural(waiting) + " en attente d'envoi." : plural(waiting) + (waiting > 1 ? " ne sont pas envoyés." : " n'est pas envoyé."));
        text(ui_, 15, color(theme_->dim), "Sans connexion, ils attendent sur ce PC et partent plus tard, sans doublon.");
        ImGui::Dummy({0, s(10)});
        if (account_.failing()) {
            if (button("Réessayer", false, 0, !account_.busy())) account_.retry();
            ImGui::SameLine();
        }
        if (button("Voir mon compte")) open_page(account_.site() + "/compte");
        ImGui::SameLine();
        if (button("Se déconnecter")) account_.unlink();
    }
    if (!account_.notice().empty()) {
        ImGui::Dummy({0, s(8)});
        text(ui_, 15, color(kBad), account_.notice());
    }
    ImGui::PopTextWrapPos();
}

void Ui::restart_updated() {
    if (!updater_ || updater_->state() != Updater::State::Ready || !restartable()) return;
    save_settings();
    try {
        fs::path roms;
        try { roms = library_.config().n64_rom_dir(); } catch (const std::exception&) {} // aucun dossier choisi
        require_replaceable(programs_, roms);
        swap_in(programs_);
        restart_ = true;
    } catch (const std::exception& e) {
        message("Mise à jour impossible", std::string(e.what()) + "\n\nVotre version actuelle continue de fonctionner.");
    }
}

void Ui::update_settings() {
    using State = Updater::State;
    text(bold_, 20, color(kInk), std::string("OpenZLD-Launcher ") + version());
    ImGui::PushTextWrapPos(0);
    if (!updater_) {
        text(ui_, 16, color(theme_->dim), "Les mises à jour ne sont pas cherchées pendant un essai.");
        return ImGui::PopTextWrapPos();
    }
    const Updater& u = *updater_;
    const State now = u.state();
    const std::string line = now == State::Checking ? "Recherche d'une nouvelle version…" : now == State::Downloading ? "Téléchargement de la version " + u.version() + "…"
                             : now == State::Preparing ? "Vérification de la version " + u.version() + "…" : now == State::Ready ? "La version " + u.version() + " est prête."
                             : now == State::Available ? "La version " + u.version() + " est disponible." : !u.notice().empty() ? "" : u.checked() ? "Vous avez la dernière version." : "Pas encore cherché depuis l'ouverture.";
    if (!line.empty()) text(ui_, 16, color(kInk), line);
    if (!u.notice().empty()) text(ui_, 15, color(kBad), u.notice());
    if (now == State::Available || (now == State::Idle && !u.by_hand().empty())) text(ui_, 15, color(theme_->dim), u.by_hand());
    ImGui::Dummy({0, s(8)});
    if (now == State::Ready) {
        if (button("Redémarrer maintenant", false, 0, restartable())) restart_updated();
        ImGui::SameLine();
    } else if (now != State::Available) {
        if (button("Chercher maintenant", false, 0, !u.busy())) updater_->check();
        ImGui::SameLine();
    }
    if (now == State::Ready || now == State::Available) { if (button("Voir les nouveautés")) open_page(u.page(u.version())); }
    else if (button("Notes de cette version")) open_page(u.page(version()));
    ImGui::Dummy({0, s(12)});
    if (ImGui::Checkbox(u.by_hand().empty() ? "Mettre à jour automatiquement" : "Prévenir quand une version sort", &preferences_.updates)) save_preferences();
    if (u.by_hand().empty()) text(ui_, 15, color(theme_->dim), "Une nouvelle version est téléchargée en silence, vérifiée et essayée, puis mise en place au prochain démarrage du launcher. Si elle ne démarre pas, la précédente revient toute seule.\nVos sauvegardes, vos réglages et vos ROM ne sont pas touchés.");
    text(ui_, 15, color(theme_->dim), "La recherche se fait sur GitHub, à l'ouverture puis toutes les six heures. Rien n'est envoyé sur vous ni sur vos jeux. Décochée, elle n'a lieu que si vous la demandez.");
    ImGui::PopTextWrapPos();
}

// Une ligne discrète en bas à droite de l'accueil, jamais une fenêtre à fermer.
void Ui::update_banner() {
    using State = Updater::State;
    const State now = updater_ ? updater_->state() : State::Idle;
    const bool ready = now == State::Ready, there = now == State::Available, done = !updated_from_.empty();
    if (hide_banner_ || (!ready && !there && !done)) {
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        image("logo.png", {size.x - s(170), size.y - s(112)}, {s(260), s(170)}, color(0xFFFFFF));
        return;
    }
    const std::string which = ready || there ? updater_->version() : version();
    const ImVec2 size = ImGui::GetIO().DisplaySize, box{s(390), s(112)};
    ImGui::SetCursorPos({size.x - box.x - s(40), size.y - box.y - s(32)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {s(18), s(14)});
    ImGui::BeginChild("nouvelle version", box, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar();
    text(bold_, 16, color(kInk), ready ? "Version " + which + " prête" : there ? "Version " + which + " disponible" : "Launcher à jour : " + which);
    text(ui_, 13, color(theme_->dim), ready ? preferences_.updates ? "Elle s'installe au prochain démarrage." : "Elle s'installe quand vous le décidez." : there ? "À installer vous-même." : "La version " + updated_from_ + " a été remplacée.");
    if (ready) {
        if (button("Redémarrer", false, 0, restartable())) restart_updated();
        ImGui::SameLine();
    }
    if (button("Nouveautés")) open_page(updater_->page(which));
    ImGui::SameLine();
    if (button("Masquer")) hide_banner_ = true;
    end_panel();
}

void Ui::choose_mod(bool folder, bool pack) {
    const nfdu8filteritem_t filter[] = {{pack ? "Pack de textures" : "Mod ou pack de textures", "zip,rtz"}};
    nfdu8char_t* path = nullptr;
    if (!can_choose()) return;
    const nfdresult_t r = folder ? NFD_PickFolderU8(&path, nullptr) : NFD_OpenDialogU8(&path, filter, 1, nullptr);
    if (r == NFD_ERROR) message("Fichier impossible à choisir", NFD_GetError() ? NFD_GetError() : "");
    if (r != NFD_OKAY) return;
    install_mod(from_utf8(path), pack);
    NFD_FreePathU8(path);
}

void Ui::read_mods() {
    if (reading_.valid() || installing_.valid() || !dialog_.title.empty()) return; // la question posée porte sur la liste affichée
    reading_ = std::async(std::launch::async, [now = Lists{mods_, packs_}]() mutable { now.mods.refresh(), now.packs.refresh(); return std::move(now); });
}

void Ui::install_mod(const fs::path& source, bool pack) {
    if (installing_.valid()) return;
    if (reading_.valid()) {
        try { Lists now = reading_.get(); mods_ = std::move(now.mods), packs_ = std::move(now.packs); } catch (const std::exception& e) { return message("Dossier illisible", e.what()); }
        mod_pictures_clear();
    }
    if (!pack) page_ = Page::Mods;
    const mods::Collection& to = pack ? packs_ : mods_;
    try {
        require_outside_rom_dir(to.dir(), library_.config().n64_rom_dir());
        installing_ = std::async(std::launch::async, [all = to, source, pack]() mutable { const std::string id = all.install(source); return Installed{std::move(all), id, pack}; });
    } catch (const std::exception& e) {
        message("Ajout impossible", e.what());
    }
}

void Ui::mods_ready() {
    const auto done = [](const auto& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
    if (done(reading_)) {
        try { Lists now = reading_.get(); mods_ = std::move(now.mods), packs_ = std::move(now.packs); } catch (const std::exception& e) { message("Dossier illisible", e.what()); }
        mod_pictures_clear();
    }
    if (!done(installing_)) return;
    try {
        Installed now = installing_.get();
        mod_pictures_clear();
        const std::string game = selected()->game;
        (now.pack ? packs_ : mods_) = std::move(now.all);
        const mods::Mod* mod = (now.pack ? packs_ : mods_).find(now.id);
        if (!mod) return;
        if (!mod->game.empty() && mod->game != game) message(mod->name, "Le fichier est ajouté. Il est prévu pour " + mod->game + " : choisissez ce jeu sur l'accueil pour le voir ici.");
        else if (now.pack) mods::choose_pack(packs_.dir(), game, mod->dir); // celui que l'on ajoute est celui que l'on veut voir
    } catch (const std::exception& e) { message("Fichier refusé", e.what()); }
}

void Ui::open_folder(const fs::path& dir) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (SDL_OpenURL(utf8(dir).c_str())) message("Dossier impossible à ouvrir", utf8(dir));
}

void Ui::trophies() {
    const std::string game = selected()->game;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetCursorPos({s(64), s(96)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {s(28), s(24)});
    ImGui::BeginChild("trophees", {std::min(s(1150), size.x - s(128)), size.y - s(130)}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    text(bold_, 20, color(kInk), game);
    const auto* set = trophies::find(game);
    if (!set) {
        text(ui_, 16, color(theme_->dim), "Pas encore de trophées pour ce jeu.");
        return end_panel();
    }
    if (!book_ || book_->list().data() != set->list.data() || ImGui::GetTime() - book_time_ > 2)
        book_.emplace(trophies::Book::file(library_.data(), *set), *set), book_time_ = ImGui::GetTime();
    const auto all = book_->list();
    const size_t won = book_->won();
    text(ui_, 14, color(theme_->dim), std::format("{} trophées sur {}, communs à toutes les versions du jeu. Pendant la partie, F9 les montre.", won, all.size()));
    if (account_.available()) {
        const bool linked = account_.state() == launcher::Account::State::Linked;
        if (linked) text(ui_, 14, color(theme_->dim), !account_.waiting() ? "Tout est à jour sur le site." : std::format("{} pas encore sur le site, les deux jeux compris.", account_.waiting()));
        else if (button("Relier mon compte")) page_ = Page::Settings, tab_ = Tab::Account;
    }
    ImGui::Dummy({0, s(4)});
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 bar = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    draw->AddRectFilled(bar, {bar.x + width, bar.y + s(6)}, color(theme_->line), s(3));
    if (won) draw->AddRectFilled(bar, {bar.x + std::max(s(6), width * float(won) / float(all.size())), bar.y + s(6)}, accent(), s(3));
    ImGui::Dummy({0, s(18)});
    const auto cup = [&](ImVec2 at, float d, ImU32 ink) {
        const auto p = [&](float x, float y) { return ImVec2{at.x + x * d, at.y + y * d}; };
        for (const float side : {0.24f, 0.76f}) draw->AddCircle(p(side, 0.27f), d * 0.12f, ink, 0, d * 0.06f);
        draw->PathLineTo(p(0.23f, 0.08f)), draw->PathLineTo(p(0.77f, 0.08f)), draw->PathLineTo(p(0.77f, 0.3f));
        draw->PathBezierCubicCurveTo(p(0.76f, 0.5f), p(0.62f, 0.62f), p(0.5f, 0.64f)), draw->PathBezierCubicCurveTo(p(0.38f, 0.62f), p(0.24f, 0.5f), p(0.23f, 0.3f));
        draw->PathFillConvex(ink);
        draw->AddRectFilled(p(0.45f, 0.6f), p(0.55f, 0.82f), ink), draw->AddRectFilled(p(0.3f, 0.8f), p(0.7f, 0.92f), ink, d * 0.03f);
    };
    if (ImGui::BeginTable("liste", 2)) {
        for (auto& t : all) {
            const bool has = book_->has(t.id);
            constexpr std::array<uint32_t, 4> kMetal{0xCC8550, 0xC8D2E0, 0xFACC54, 0x9EE6F5};
            ImGui::TableNextColumn();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            constexpr std::array kMedals{"bronze.png", "argent.png", "or.png", "coupe.png"};
            if (!image(kMedals[size_t(t.grade)], {at.x + s(22), at.y + s(25)}, {s(44), s(50)}, has ? color(0xFFFFFF) : color(0x4A524D, 0.6f)))
                cup({at.x, at.y + s(4)}, s(40), has ? color(kMetal[size_t(t.grade)]) : color(0x4C5550));
            const float x = ImGui::GetCursorPosX() + s(54);
            ImGui::SetCursorPosX(x);
            text(bold_, 17, has ? color(kInk) : color(theme_->dim), t.name);
            ImGui::SameLine(0, s(10));
            text(ui_, 13, has ? accent() : color(theme_->dim), has ? book_->date(t.id) : trophies::name(t.grade));
            ImGui::SetCursorPosX(x);
            ImGui::PushTextWrapPos(x + ImGui::GetContentRegionAvail().x - s(14));
            text(ui_, 14, color(theme_->dim), t.text);
            ImGui::PopTextWrapPos();
            ImGui::Dummy({0, s(6)});
        }
        ImGui::EndTable();
    }
    end_panel();
}

void Ui::mods() {
    const Install& now = *selected();
    const mods::Target target{now.game, now.id, now.region};
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetCursorPos({s(64), s(96)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {s(28), s(24)});
    ImGui::BeginChild("mods", {std::min(s(1010), size.x - s(128)), size.y - s(130)}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();
    text(bold_, 20, color(kInk), now.game);
    text(ui_, 14, color(theme_->dim), "Les archives sont lues telles quelles, sans être décompressées. Quand deux mods remplacent la même texture, celui du haut l'emporte.\nLes changements s'appliquent au prochain lancement du jeu.");
    const bool free = mods_free();
    if (button("Ouvrir le dossier des mods")) open_folder(mods_.dir());
    ImGui::SameLine();
    if (button("Ajouter un mod…", false, 0, free)) choose_mod(false);
    ImGui::SameLine();
    if (button("Ajouter un dossier…", false, 0, free)) choose_mod(true);
    if (installing_.valid() || reading_.valid()) {
        ImGui::SameLine();
        text(ui_, 16, color(kInk), "Lecture…");
    }
    ImGui::Dummy({0, s(10)});
    std::vector<size_t> shown;
    for (size_t i = 0; i < mods_.mods.size(); i++) if (mods_.mods[i].game == now.game || mods_.mods[i].game.empty()) shown.push_back(i);
    if (shown.empty() && !installing_.valid() && !reading_.valid())
        text(ui_, 16, color(theme_->dim), "Aucun mod pour ce jeu. Posez une archive .zip ou .rtz dans le dossier des mods, ou déposez-la ici, puis cochez-la.");
    if (!shown.empty() && ImGui::BeginTable("liste", 4, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn("actif", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("image", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("fiche", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("actions", ImGuiTableColumnFlags_WidthFixed);
        ImGui::BeginDisabled(!free);
        std::vector<mods::Mod> copy; // une action change la liste pendant son affichage
        for (const size_t i : shown) copy.push_back(mods_.mods[i]);
        for (size_t i = 0; i < copy.size(); i++) mod_row(copy[i], target, i == 0, i + 1 == copy.size());
        ImGui::EndDisabled();
        ImGui::EndTable();
    }
    end_panel();
}

void Ui::mod_row(const mods::Mod& mod, const mods::Target& target, bool first, bool last) {
    ImGui::PushID(mod.id.c_str());
    ImGui::TableNextRow(0, s(86));
    ImGui::TableNextColumn();
    ImGui::Dummy({0, s(4)});
    bool on = mod.enabled;
    const bool broken = !mod.problems.empty();
    ImGui::BeginDisabled(broken);
    if (ImGui::Checkbox("##actif", &on)) mods_.enable(mod.id, on);
    ImGui::EndDisabled();
    ImGui::TableNextColumn();
    if (!mod.picture.empty()) {
        const auto [at, fresh] = mod_pictures_.try_emplace(mod.id);
        Picture& p = at->second;
        if (fresh) try { draw(p, mods::picture(mod), 224); } catch (const std::exception&) {} // reste sans image
        if (p.texture) {
            const float k = std::min(s(112) / p.width, s(72) / p.height);
            ImGui::Dummy({0, s(2)});
            ImGui::Image(ImTextureID(p.texture), {p.width * k, p.height * k});
        }
    }
    ImGui::TableNextColumn();
    ImGui::Dummy({0, s(2)});
    text(bold_, 17, color(kInk), mod.name + (mod.version.empty() ? "" : "  " + mod.version));
    ImGui::PushFont(ui_, 14);
    ImGui::PushStyleColor(ImGuiCol_Text, color(theme_->dim));
    if (!mod.author.empty()) ImGui::TextUnformatted(("Par " + mod.author).c_str());
    if (!mod.description.empty()) ImGui::TextWrapped("%s", mod.description.c_str());
    ImGui::PopStyleColor();
    const std::string refusal = mods_.refusal(mod, target);
    if (broken || (mod.enabled && !refusal.empty())) {
        ImGui::PushStyleColor(ImGuiCol_Text, color(kBad));
        ImGui::TextWrapped("%s", ("Non chargé : " + refusal).c_str());
        ImGui::PopStyleColor();
    } else {
        std::string line = mod.textures.empty() ? "" : mod.countable ? std::format("{} textures", mod.replaced.size()) : "Pack de textures";
        if (const size_t n = mod.enabled ? mods_.hidden(mod, target) : 0) line += std::format(", dont {} déjà remplacées par un mod plus haut", n);
        ImGui::PushStyleColor(ImGuiCol_Text, color(theme_->dim));
        ImGui::TextWrapped("%s", line.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::PopFont();
    ImGui::Dummy({0, s(4)});
    ImGui::TableNextColumn();
    ImGui::Dummy({0, s(2)});
    if (button("Monter", false, 0, !first)) mods_.move(mod.id, -1);
    ImGui::SameLine();
    if (button("Descendre", false, 0, !last)) mods_.move(mod.id, 1);
    ImGui::SameLine();
    if (button("Supprimer…"))
        dialog_ = {"Supprimer « " + mod.name + " » ?", (fs::is_directory(mod.dir) ? "Ce dossier sera effacé :\n" : "Ce fichier sera effacé :\n") + utf8(mod.dir) + "\n\nLe jeu et les sauvegardes ne changent pas.", "Supprimer",
                   [this, id = mod.id] { mods_.remove(id); mod_pictures_clear(); }, false};
    ImGui::PopID();
}

void Ui::manage() {
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetCursorPos({s(64), s(96)});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {s(28), s(24)});
    ImGui::BeginChild("gestion", {std::min(s(1010), size.x - s(128)), size.y - s(130)}, ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleVar();

    text(bold_, 20, color(kInk), "Dossier des ROM");
    std::string dir, problem = library_.scan_error;
    try { dir = utf8(library_.config().n64_rom_dir()); } catch (const std::exception& e) { problem = e.what(); }
    ImGui::TextWrapped("%s", dir.empty() ? "Non choisi" : dir.c_str());
    if (!problem.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, color(kBad));
        ImGui::TextWrapped("%s", problem.c_str());
        ImGui::PopStyleColor();
    }
    if (button("Ajouter une ROM…", false, 0, !library_.busy() && !library_.adding())) choose_rom();
    ImGui::SameLine();
    if (button("Changer de dossier…", false, 0, !library_.busy())) choose_rom_dir();
    ImGui::SameLine();
    if (button(library_.scanning() ? "Recherche en cours…" : "Chercher à nouveau", false, 0, !library_.scanning())) library_.scan();
    text(ui_, 14, color(theme_->dim), "Les ROM sont reconnues par leur SHA-1 et seulement lues : rien n'est écrit dans leur dossier.");
    ImGui::Dummy({0, s(16)});

    text(bold_, 20, color(kInk), "Versions");
    if (library_.busy() && library_.job() != Job::Play) {
        progress_bar(430);
        log_path_ = library_.log(library_.target(), library_.job());
    }
    if (ImGui::BeginTable("versions", 3, ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn("version", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableSetupColumn("etat", ImGuiTableColumnFlags_WidthStretch, 2.6f);
        ImGui::TableSetupColumn("actions", ImGuiTableColumnFlags_WidthFixed);
        for (auto& i : library_.installs) {
            ImGui::PushID(i.id.c_str());
            ImGui::TableNextRow(0, s(50));
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            text(ui_, 15, color(kInk), i.game + "\n" + i.label());
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            text(ui_, 15, color(theme_->dim), (i.rom.empty() ? "ROM absente" : utf8(i.rom.filename())) + (i.compiled ? "\nCompilée" : "\nNon compilée"));
            ImGui::TableNextColumn();
            const bool free = !library_.busy();
            if (const Install* used = pick(i.game); std::ranges::count_if(library_.installs, [&](auto& o) { return o.game == i.game && !o.rom.empty(); }) > 1) {
                if (button(used == &i ? "Utilisée" : "Utiliser", false, 0, used != &i && !i.rom.empty())) choose_version(i);
                ImGui::SameLine();
            }
            if (library_.can_compile()) {
                if (button(i.compiled ? "Recompiler" : "Compiler", false, 0, free && !i.rom.empty())) compile(i.id);
                ImGui::SameLine();
            }
            if (button("Vérifier", false, 0, free && i.ready())) run(Job::Check, i.id);
            ImGui::SameLine();
            if (button("Supprimer…", false, 0, free && i.compiled)) {
                std::string list = "Ces fichiers seront effacés :\n";
                for (auto& f : library_.compiled_files(i.id)) list += "\n" + utf8(f.lexically_relative(library_.config().root));
                dialog_ = {"Supprimer " + i.game + " (" + i.label() + ") ?", list + "\n\nLa ROM et les sauvegardes sont conservées. Pour rejouer, il faudra recompiler, ce qui prend plusieurs minutes.",
                           "Supprimer", [this, id = i.id] { library_.remove(id); }, false};
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    std::string others;
    for (auto& r : library_.roms)
        if (r.profile.empty()) others += "\n" + (r.name.empty() ? utf8(r.path.filename()) + " : SHA-1 inconnu, " + r.sha1 : r.name + " : reconnue, pas encore jouable");
    if (!others.empty()) {
        ImGui::Dummy({0, s(10)});
        text(ui_, 15, color(theme_->dim), "Autres ROM du dossier :" + others);
    }
    ImGui::Dummy({0, s(16)});

    text(bold_, 20, color(kInk), "Fichiers");
    const auto open = [&](const char* label, const fs::path& folder) {
        if (button(label)) {
            std::error_code ec;
            fs::create_directories(folder, ec);
            std::string url = "file:///";
            for (const unsigned char c : utf8(folder)) url += c == '\\' ? "/" : std::isalnum(c) || strchr("/:.-_", c) ? std::string(1, char(c)) : std::format("%{:02X}", c);
            if (SDL_OpenURL(url.c_str())) message("Dossier impossible à ouvrir", SDL_GetError());
        }
        ImGui::SameLine();
    };
    open("Ouvrir les sauvegardes", library_.data() / "saves");
    open("Ouvrir les journaux", library_.data() / "logs");
    ImGui::NewLine();

    if (log_path_.empty() && fs::exists(library_.log(selected()->id, Job::Play))) log_path_ = library_.log(selected()->id, Job::Play);
    if (!log_path_.empty()) {
        if (log_time_ == 0 || SDL_GetTicks() > log_time_ + 500) log_text_ = read_tail(log_path_, 6000), log_time_ = SDL_GetTicks();
        ImGui::Dummy({0, s(16)});
        text(bold_, 20, color(kInk), "Dernier journal");
        text(ui_, 14, color(theme_->dim), utf8(log_path_.filename()));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, color(theme_->night, 0.8f));
        ImGui::BeginChild("journal", {0, s(220)}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        ImGui::PushFont(nullptr, 14);
        ImGui::TextUnformatted(log_text_.c_str());
        ImGui::PopFont();
        if (library_.busy()) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }
    end_panel();
}

void Ui::dialogs() {
    if (dialog_.title.empty()) return;
    const std::string id = dialog_.title + "###dialogue";
    if (!dialog_.open) ImGui::OpenPopup(id.c_str()), dialog_.open = true;
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({size.x / 2, size.y / 2}, ImGuiCond_Always, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({std::min(s(680), size.x - s(40)), 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {s(28), s(24)});
    if (ImGui::BeginPopupModal(id.c_str(), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        text(bold_, 21, color(kInk), dialog_.title);
        ImGui::Dummy({0, s(4)});
        ImGui::TextWrapped("%s", dialog_.text.c_str());
        ImGui::Dummy({0, s(12)});
        bool close = false;
        const auto action = dialog_.action;
        if (action) {
            if (button(dialog_.button)) {
                close = true;
                dialog_ = {};
                try { action(); } catch (const std::exception& e) { message("Opération impossible", e.what()); }
            }
            ImGui::SameLine();
        }
        if (!close && (button(action ? dialog_.refuse : "Fermer") || ImGui::IsKeyPressed(ImGuiKey_Escape))) close = true, dialog_ = {};
        ImGui::SetItemDefaultFocus();
        if (close) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void Ui::frame() {
    theme_ = &theme_of(selected()->game);
    fonts();
    for (const int c : {ImGuiCol_CheckMark, ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive}) ImGui::GetStyle().Colors[c] = ImGui::ColorConvertU32ToFloat4(accent());
    ImGuiStyle& style = ImGui::GetStyle();
    if (!styled_) {
        styled_ = true;
        style = ImGuiStyle();
        style.FontSizeBase = 17, style.FontScaleDpi = scale_;
        style.WindowBorderSize = 0, style.FrameRounding = 4, style.ChildRounding = 6, style.PopupRounding = 6, style.GrabRounding = 4;
        style.FramePadding = {12, 7}, style.ItemSpacing = {10, 8}, style.CellPadding = {6, 4}, style.ScrollbarSize = 12, style.ChildBorderSize = 0;
        style.ScaleAllSizes(scale_);
    }
    auto* c = style.Colors;
    const auto set = [&](ImGuiCol i, ImU32 v) { c[i] = ImGui::ColorConvertU32ToFloat4(v); };
    set(ImGuiCol_Text, color(kInk)), set(ImGuiCol_WindowBg, color(theme_->night)), set(ImGuiCol_ChildBg, color(theme_->panel, 0.85f)), set(ImGuiCol_PopupBg, color(theme_->panel));
    for (auto i : {ImGuiCol_FrameBg, ImGuiCol_Button}) set(i, color(theme_->button));
    for (auto i : {ImGuiCol_FrameBgHovered, ImGuiCol_ButtonHovered}) set(i, color(theme_->hover));
    for (auto i : {ImGuiCol_FrameBgActive, ImGuiCol_ButtonActive}) set(i, color(theme_->active));
    set(ImGuiCol_Header, color(kInk, 0.12f)), set(ImGuiCol_HeaderHovered, color(kInk, 0.08f)), set(ImGuiCol_HeaderActive, color(kInk, 0.18f));
    set(ImGuiCol_SliderGrab, accent()), set(ImGuiCol_SliderGrabActive, accent()), set(ImGuiCol_NavCursor, accent());
    set(ImGuiCol_TableBorderLight, color(theme_->line)), set(ImGuiCol_Border, color(theme_->line)), set(ImGuiCol_ScrollbarBg, color(theme_->night, 0));
    set(ImGuiCol_ModalWindowDimBg, color(0x000000, 0.6f));

    // Pendant une capture, les touches ne doivent pas aussi déplacer la sélection.
    if (capture_.release) {
        bool held = false;
        if (pad_) for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) held |= SDL_GameControllerGetButton(pad_, SDL_GameControllerButton(b)) != 0;
        if (pad_) for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) held |= std::abs(int(SDL_GameControllerGetAxis(pad_, SDL_GameControllerAxis(a)))) > 12000;
        capture_.release = held;
    }
    if (page_ != Page::Settings || tab_ != Tab::Controls) capture_.active = false;
    ImGuiIO& io = ImGui::GetIO();
    const int nav = ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    if (capture_.active || capture_.release) io.ConfigFlags &= ~nav;
    else io.ConfigFlags |= nav;

    prepare_quietly();
    start_pending();
    music();

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::Begin("launcher", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleVar(2);
    // Avant de dessiner : une image déjà placée dans la page ne peut plus être détruite.
    mods_ready();
    if (std::exchange(forget_pictures_, false)) {
        for (auto& [id, p] : mod_pictures_) if (p.texture) SDL_DestroyTexture(p.texture);
        mod_pictures_.clear();
    }
    background();
    navigation();
    player();
    if (page_ == Page::Home) home(), update_banner();
    if (page_ == Page::Settings) settings();
    if (page_ == Page::Trophies) trophies();
    if (page_ == Page::Mods) mods();
    if (page_ == Page::Manage) manage();
    rom_added();
    examined();
    if (account_.state() == launcher::Account::State::Linked && !account_.sending() && dialog_.title.empty() && !library_.busy()) {
        const size_t n = account_.waiting();
        account_.set_sending(false); // sans réponse claire, rien ne part
        dialog_ = {"Relié au compte " + account_.name(), std::format("Envoyer vos trophées sur le site, maintenant et à chaque nouveau ?\n\n{}Votre profil est privé au départ : vous choisissez sur le site qui peut les voir. Ce choix se change dans Paramètres, Compte.",
                   n ? std::format("{} déjà gagné{} sur ce PC {} avec : si quelqu'un d'autre a joué ici, les siens aussi.\n\n", n, n > 1 ? "s" : "", n > 1 ? "partiront" : "partira") : ""), "Envoyer", [this] { account_.set_sending(true); }, false, "Pas maintenant"};
    }
    dialogs();
    ImGui::End();
}

} // namespace ozld::launcher
