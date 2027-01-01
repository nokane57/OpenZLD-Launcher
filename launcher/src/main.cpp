// OpenZLD-Launcher [--play VERSION] [--script ÉTAPES]
// --play : lance ce jeu sans montrer la fenêtre ; l'icône près de l'horloge permet ensuite de la rouvrir.
// --installer : télécharge le moteur et le compilateur, sans fenêtre (voir tools.hpp).
// --essai : ouvre une fenêtre cachée, écrit sa version et s'arrête. --apres-maj ANCIENNE : premier démarrage après une mise à jour. Voir update.hpp.
// Launcher : choix de la version, réglages, compilation, lancement. Il ne contient rien du jeu et le lance comme un programme séparé.
// --script, pour les essais : « IMAGE:ordre;... » avec click:X:Y, key:NOM, drop:FICHIER, shot:FICHIER.bmp, end,
// tray (montre l'icône), closed (échoue si la fenêtre ne s'est pas fermée)
// compte:ÉTAT, qui attend code, relie, a-jour, coupe ou aucun (aucune page web ne s'ouvre),
// maj:ÉTAT, qui attend prete, aucune, disponible, echec ou calme (prete ou aucune) ; redemarrer, qui met en place la version prête,
// et idle, qui suspend le compte des images tant qu'une opération est en cours. La fenêtre reste masquée et mesure 1280x800 ; les
// ordres passent par les mêmes événements que la souris et le clavier. Elle ne mesure pas le PC, sauf avec --materiel : « reel », ou la
// description d'un PC simulé (voir parse_hardware).
#define SDL_MAIN_HANDLED
#include "tray.hpp"
#include "ui.hpp"
#include <cstdio>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>
#include <SDL_syswm.h>
#undef None // X11, sous Linux, en fait un nombre
#include <sstream>
#include <stdexcept>

using namespace ozld;

namespace {
struct Step {
    int frame = 0;
    std::vector<std::string> words;
};
std::vector<Step> parse_script(const std::string& text) {
    std::vector<Step> steps;
    std::stringstream all(text);
    for (std::string item; std::getline(all, item, ';');) {
        Step step;
        const size_t cut = item.find(':');
        step.frame = std::stoi(item.substr(0, cut));
        // Un chemin Windows contient « : » : shot et key prennent tout le reste.
        std::string rest = cut == std::string::npos ? "" : item.substr(cut + 1);
        const size_t name = rest.find(':');
        step.words.push_back(rest.substr(0, name));
        if (name != std::string::npos) {
            rest = rest.substr(name + 1);
            const size_t comma = step.words[0] == "click" ? rest.find(':') : std::string::npos;
            step.words.push_back(rest.substr(0, comma));
            if (comma != std::string::npos) step.words.push_back(rest.substr(comma + 1));
        }
        steps.push_back(std::move(step));
    }
    return steps;
}

void save_window(SDL_Renderer* renderer, const std::string& path) {
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(renderer, &w, &h);
    SDL_Surface* image = SDL_CreateRGBSurfaceWithFormat(0, w, h, 24, SDL_PIXELFORMAT_BGR24);
    const bool ok = image && SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_BGR24, image->pixels, image->pitch) == 0 && SDL_SaveBMP(image, path.c_str()) == 0;
    SDL_FreeSurface(image);
    if (!ok) throw std::runtime_error("image impossible à enregistrer : " + path);
}

// Un openzld.cfg à côté du launcher rend l'installation portable. Sinon : celui du dossier courant ou du dossier du launcher, ou au-dessus ;
// à défaut, tout va dans le dossier de l'utilisateur. `here` : le dossier courant a été choisi par le launcher lui-même.
Config load_config(const fs::path& programs, bool here = false) {
    if (fs::exists(programs / "openzld.cfg")) return Config::load(programs);
    if (const Config config = Config::load(fs::current_path(), here); config.found) return config;
    if (const Config config = Config::load(programs, false); config.found) return config; // lancé d'ailleurs, par un raccourci par exemple
    const fs::path home = user_data_dir() / "OpenZLD";
    fs::create_directories(home / "roms");
    if (!fs::exists(home / "openzld.cfg")) write_file(home / "openzld.cfg", std::string("# Écrit par OpenZLD-Launcher.\nn64.rom_dir.windows = roms\nn64.rom_dir.linux = roms\ndata_dir = data\n"));
    return Config::load(home);
}

// Ce que la mise à jour demande avant de remplacer quoi que ce soit : s'ouvrir ici, et dire qui l'on est.
int trial_main() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("SDL : ") + SDL_GetError());
    SDL_Window* window = SDL_CreateWindow("OpenZLD-Launcher", 0, 0, 320, 200, SDL_WINDOW_HIDDEN);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1, 0) : nullptr;
    if (!renderer || SDL_RenderClear(renderer)) throw std::runtime_error(std::string("SDL : ") + SDL_GetError());
    SDL_DestroyRenderer(renderer), SDL_DestroyWindow(window), SDL_Quit();
    std::printf("OpenZLD-Launcher %s\n", launcher::version());
    return 0;
}

int install_main(bool keep) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    char* base = SDL_GetBasePath();
    const fs::path programs = base ? from_utf8(base).parent_path() : fs::current_path();
    SDL_free(base);
    const Config config = load_config(programs, keep); // `keep` : lancé par l'ancienne version, d'un dossier choisi par elle
    try { require_apart_from_rom_dir(config.data_dir(), config.n64_rom_dir()); }
    catch (const std::exception& e) { std::fprintf(stderr, "erreur : %s\n", e.what()); return 1; }
    launcher::install_tools(config.data_dir(), programs, keep);
    return 0;
}

int launcher_main(const std::vector<std::string>& args) {
#ifdef _WIN32
    // Un programme illisible ou incomplet doit échouer, pas ouvrir une boîte de Windows qui bloque tout. Les programmes lancés en héritent :
    // une nouvelle version à qui il manque un fichier s'arrête aussitôt, et l'ancienne revient.
    SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS);
#endif
    std::vector<Step> script;
    std::string play, computer, updated_from;
    std::vector<std::string> again; // pour redémarrer de la même façon
    for (size_t i = 0; i < args.size(); i++) {
        if (args[i] == "--script" && i + 1 < args.size()) script = parse_script(args[++i]);
        else if (args[i] == "--play" && i + 1 < args.size()) play = args[++i];
        else if (args[i] == "--apres-maj" && i + 1 < args.size()) updated_from = args[++i];
        else if (args[i] == "--materiel" && i + 1 < args.size()) computer = args[++i];
        else throw std::runtime_error("option inconnue : " + args[i]);
    }
    for (size_t i = 0; i < args.size(); i++) if (args[i] == "--apres-maj") i++; else again.push_back(args[i]);
    const bool scripted = !script.empty();
    if (!scripted && updated_from.empty() && launcher::Tray::hand_over(play)) return 0; // déjà ouvert
    launcher::Tray::identify();
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1"), SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, scripted ? "unaware" : "permonitorv2");
    if (scripted) SDL_setenv("SDL_AUDIODRIVER", "dummy", 0); // les essais restent silencieux
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_AUDIO) && SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER))
        throw std::runtime_error(std::string("SDL : ") + SDL_GetError());

    char* base = SDL_GetBasePath(); // disponible sans SDL_Init
    const fs::path programs = base ? from_utf8(base).parent_path() : fs::current_path();
    SDL_free(base);
    launcher::Place place;
    bool restart = false;
    {
        const Config config = load_config(programs);
        place = {programs, config.data_dir(), config.root, {}, {}};
        try { place.rom_dir = config.n64_rom_dir(); } catch (const std::exception&) {} // pas encore choisi
        if (const auto it = config.values.find("maj.serveur"); it != config.values.end()) place.server = it->second;
    }
    const bool updates = !scripted || !place.server.empty(); // un essai ne va jamais sur Internet
    if (updates && updated_from.empty()) {
        // Une version prête prend la place avant que rien ne s'ouvre. Sinon, les restes de la précédente mise à jour s'effacent.
        try {
            const launcher::UpdateTurn turn(programs); // un second launcher ouvert pendant un remplacement attend qu'il soit fini
            if (!scripted && turn.waited() && launcher::Tray::hand_over(play)) { SDL_Quit(); return 0; } // la nouvelle version est ouverte
            launcher::require_replaceable(programs, place.rom_dir);
            if (!launcher::newer(launcher::prepared(programs), launcher::version())) launcher::tidy(programs);
            else if (launcher::Preferences::load(place.data / "launcher.cfg").updates) {
                launcher::swap_in(programs);
                SDL_Quit();
                launcher::relaunch(programs, place.data, again);
                return 0;
            }
        } catch (const std::exception& e) { std::fprintf(stderr, "mise à jour non faite : %s\n", e.what()); } // la version en place continue
    }
    launcher::Library library(load_config(programs), programs);

    float dpi = 96;
    if (!scripted) SDL_GetDisplayDPI(0, nullptr, &dpi, nullptr);
    const float scale = std::max(1.f, dpi / 96);
    SDL_Window* window = SDL_CreateWindow("OpenZLD-Launcher", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, int(1280 * scale), int(800 * scale),
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (scripted || (!play.empty() && launcher::Tray::supported()) ? SDL_WINDOW_HIDDEN : 0));
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (!renderer) throw std::runtime_error(std::string("SDL : ") + SDL_GetError());
    SDL_SetWindowMinimumSize(window, int(900 * scale), int(640 * scale));
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplSDL2_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer2_Init(renderer);
    {
        launcher::Ui ui(window, renderer, library);
        size_t step = 0;
        int rounds = 0;
        bool running = true, closed = !play.empty() && launcher::Tray::supported(); // closed : il ne reste que l'icône
        std::optional<launcher::Tray> tray;
        if (!scripted && launcher::Tray::supported()) tray.emplace();
        if (!scripted || !computer.empty()) ui.examine(computer == "reel" ? "" : computer);
        if (!play.empty()) ui.start_with(play);
        if (scripted) ui.no_browser();
        if (updates) ui.watch_updates(place, updated_from);
        const auto open = [&] { closed = false, SDL_ShowWindow(window), SDL_RestoreWindow(window), SDL_RaiseWindow(window); };
        for (int frame = 0; running; frame++) {
            std::string shot;
            for (; step < script.size() && script[step].frame <= frame; step++) {
                const auto& w = script[step].words;
                SDL_Event e{};
                if (w[0] == "click" && w.size() == 3) {
                    const int x = std::stoi(w[1]), y = std::stoi(w[2]);
                    e.motion = {SDL_MOUSEMOTION, 0, SDL_GetWindowID(window), 0, 0, x, y, 0, 0};
                    SDL_PushEvent(&e);
                    for (const uint32_t type : {SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP}) {
                        e.button = {type, 0, SDL_GetWindowID(window), 0, SDL_BUTTON_LEFT, uint8_t(type == SDL_MOUSEBUTTONDOWN), 1, 0, x, y};
                        SDL_PushEvent(&e);
                    }
                } else if (w[0] == "key" && w.size() == 2) {
                    const SDL_Scancode code = SDL_GetScancodeFromName(w[1].c_str());
                    if (code == SDL_SCANCODE_UNKNOWN) throw std::runtime_error("touche inconnue : " + w[1]);
                    for (const uint32_t type : {SDL_KEYDOWN, SDL_KEYUP}) {
                        e.key = {type, 0, SDL_GetWindowID(window), uint8_t(type == SDL_KEYDOWN), 0, 0, 0, {code, SDL_GetKeyFromScancode(code), 0, 0}};
                        SDL_PushEvent(&e);
                    }
                } else if (w[0] == "drop" && w.size() == 2) {
                    e.drop = {SDL_DROPFILE, 0, SDL_strdup(w[1].c_str()), SDL_GetWindowID(window)};
                    SDL_PushEvent(&e);
                } else if (w[0] == "shot" && w.size() == 2) shot = w[1];
                else if (w[0] == "idle") { if (library.busy() || library.scanning() || library.adding() || ui.installing()) { frame--; break; } }
                else if (w[0] == "compte" && w.size() == 2) { // attend cet état du compte
                    using State = launcher::Account::State;
                    const auto& a = ui.account();
                    const bool there = w[1] == "code" ? a.state() == State::Waiting : w[1] == "relie" ? a.state() == State::Linked : w[1] == "aucun" ? a.state() == State::None && !a.busy()
                                     : w[1] == "coupe" ? a.failing() : w[1] == "a-jour" && a.state() == State::Linked && !a.busy() && !a.failing() && a.sending() == true && !a.waiting();
                    if (!there) { frame--; break; }
                    std::printf("compte %s %s\n", w[1].c_str(), a.code().c_str()), std::fflush(stdout);
                }
                else if (w[0] == "maj" && w.size() == 2 && ui.updater()) { // attend que la recherche en soit là
                    using State = launcher::Updater::State;
                    const auto& u = *ui.updater();
                    const bool there = w[1] == "prete" ? u.state() == State::Ready : w[1] == "disponible" ? u.state() == State::Available : w[1] == "aucune" ? u.state() == State::Idle && u.checked() && u.notice().empty()
                                     : w[1] == "calme" ? !u.busy() && (u.checked() || u.state() == State::Ready) : w[1] == "echec" && u.state() == State::Idle && !u.notice().empty();
                    if (!there) { frame--; break; }
                    std::printf("maj %s %s %s\n", w[1].c_str(), u.version().c_str(), u.notice().c_str()), std::fflush(stdout);
                }
                else if (w[0] == "redemarrer") ui.restart_updated();
                else if (w[0] == "tray") tray.emplace();
                else if (w[0] == "closed") { if (!closed || !tray) throw std::runtime_error("la fenêtre aurait dû se fermer"); }
                else if (w[0] == "end") running = false;
                else throw std::runtime_error("ordre de script inconnu : " + w[0]);
            }
            for (SDL_Event e; SDL_PollEvent(&e);) {
                if (e.type == SDL_QUIT) running = false;
                if (!ui.swallows(e)) ImGui_ImplSDL2_ProcessEvent(&e);
                ui.event(e);
            }
            ui.update();
            if (ui.must_restart()) { restart = true; break; }
            if (!updated_from.empty() && ++rounds == 5) { // cinq tours sans incident : la nouvelle version fonctionne
                launcher::confirm(programs);
                launcher::record_version(programs);
                launcher::remove_old_tools(place.data, programs);
            }
            const bool playing = ui.game_running();
            if (const auto code = library.update()) ui.finished(*code);
            if (tray) {
                tray->games(ui.playable());
                while (const auto order = tray->take()) {
                    using Order = launcher::Tray::Order;
                    if (order->kind == Order::Quit) running = false;
                    else if (ui.game_running()) continue; // un jeu à la fois
                    else if (order->kind == Order::Play) ui.start_with(order->id);
                    else open();
                }
                if (const std::string game = ui.take_ready(); !game.empty()) {
                    closed = true, SDL_HideWindow(window);
                    tray->notify(game + " est prêt", "Clic droit sur cette icône pour jouer ou rouvrir le launcher.");
                }
                if (closed && ui.needs_window()) open();
            }
            if (ui.game_running()) { // le jeu a sa propre fenêtre
                if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN)) SDL_HideWindow(window);
                SDL_Delay(100);
                continue;
            }
            if (closed) { ui.idle(); SDL_Delay(50); continue; }
            if (playing && !scripted) SDL_ShowWindow(window), SDL_RaiseWindow(window);
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) { SDL_Delay(50); continue; }
            ImGui_ImplSDLRenderer2_NewFrame();
            ImGui_ImplSDL2_NewFrame();
            ImGui::NewFrame();
            ui.frame();
            ImGui::Render();
            SDL_RenderClear(renderer);
            ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer);
            if (!shot.empty()) save_window(renderer, shot);
            SDL_RenderPresent(renderer);
            if (scripted) SDL_Delay(5);
        }
    }
    ImGui_ImplSDLRenderer2_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (restart) {
        std::optional<launcher::UpdateTurn> turn;
        try { turn.emplace(programs); } catch (const std::exception&) {} // les fichiers sont déjà en place : il faut redémarrer
        launcher::relaunch(programs, place.data, again);
    }
    return 0;
}
} // namespace

int ozld::tool_main(std::vector<std::string> args) {
    try {
        if (args == std::vector<std::string>{"--installer"}) return install_main(false);
        if (args == std::vector<std::string>{"--installer", "--garder"}) return install_main(true);
        if (args == std::vector<std::string>{"--essai"}) return trial_main();
        return launcher_main(args);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "erreur : %s\n", e.what());
        if (args.empty()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "OpenZLD-Launcher", e.what(), nullptr); // aucune console à regarder
        return 1;
    }
}
