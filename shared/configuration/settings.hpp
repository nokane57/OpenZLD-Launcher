#pragma once
// Réglages choisis dans le launcher et lus par le jeu : data/settings.cfg.
#include "platform.hpp"
#include <algorithm>
#include <array>

namespace ozld {

enum class Action { A, B, Z, Start, L, R, CUp, CDown, CLeft, CRight, Up, Down, Left, Right, StickUp, StickDown, StickLeft, StickRight, Count };
constexpr size_t kActions = size_t(Action::Count);

// Deux entrées possibles par action. Clavier : nom SDL de la place de la touche. Manette : nom SDL du bouton, ou de l'axe précédé
// de son sens (« +rightx »). Une chaîne vide ne correspond à rien.
using Binding = std::array<std::string, 2>;
using BindingSet = std::array<Binding, kActions>;

constexpr int kUnlimited = 1000;
constexpr int kMinScale = 25, kMaxLines = 4320; // l'échelle du rendu va jusqu'à la 8K
constexpr int scaled_lines(int lines, int percent) { return std::clamp(lines * percent / 100, 240, kMaxLines); }
constexpr int max_scale(int lines) { return std::max(100, (kMaxLines * 100 + lines - 1) / std::max(1, lines)); } // pour cent qui donne la 8K
constexpr std::array<int, 8> kFrameRates{0, 30, 60, 100, 120, 144, 240, kUnlimited};

struct Settings {
    bool fullscreen = false;
    int width = 1280, height = 960; // taille de la fenêtre
    int scale = 100;                // échelle du rendu, en pour cent de la fenêtre ou de l'écran (voir lines)
    int msaa = 0;                   // 0, 2, 4 ou 8
    bool three_point = true;        // filtre de textures de la console ; sinon bilinéaire
    bool smooth_edges = true;       // contours lissés dans l'image finie
    int shadows = 100, relief = 100, lights = 100, water = 100, mist = 100, sky = 100, grass = 100; // force de chaque effet du rendu 3, en %
    // Lancer de rayons, en plus du rendu 3 et en Direct3D 12 seulement. Chaque qualité va de 0 (le rendu classique s'en charge) à 3.
    bool rays = false;
    int ray_shadows = 2, ray_reflections = 2, ray_indirect = 2, ray_smoothing = 2;
    int realism = 2;                // 0 : image de la console ; 1 : couleurs et halo ; 2 : ombrage et ombres en plus ; 3 : ombres portées du soleil, relief et reflets (essai)
    int fps = 60;                   // images affichées par seconde ; 0 : celles du jeu (17 à 20) ; kUnlimited : autant que possible
    bool wide = false;              // champ de vision élargi à toute la fenêtre
    std::string graphics_api = "auto"; // auto, d3d12, vulkan

    bool fix_glitches = true; // corrige les failles des speedruns ; sinon le jeu garde les siennes

    int volume = 100;         // pour cent
    int voices = 100;         // voix des personnages, pour cent du volume ; 0 : aucune
    std::string audio_device; // vide : celui du système
    bool microphone = false;  // les chants de l'ocarina peuvent être sifflés ou fredonnés
    std::string input_device; // micro ; vide : celui du système

    BindingSet keyboard = default_keyboard(), pad = default_pad();
    int dead_zone = 12, sensitivity = 100; // stick de la manette, pour cent

    // Une valeur absente, illisible ou hors limites garde ou rejoint une valeur permise : le jeu doit toujours pouvoir démarrer.
    static Settings load(const fs::path& path);
    void save(const fs::path& path) const;
    int base(int screen) const { return fullscreen ? screen : height; }              // hauteur affichée : l'échelle 100 %
    int lines(int screen) const { return scaled_lines(base(screen), scale); } // hauteur de l'image calculée
    bool operator==(const Settings&) const = default;

    static BindingSet default_keyboard();
    static BindingSet default_pad();
};

} // namespace ozld
