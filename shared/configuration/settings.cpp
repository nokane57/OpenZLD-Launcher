#include "settings.hpp"
#include <algorithm>
#include <charconv>
#include <format>

namespace ozld {

namespace {
constexpr const char* kNames[kActions] = {"a", "b", "z", "start", "l", "r", "c_haut", "c_bas", "c_gauche", "c_droite", "croix_haut", "croix_bas",
                                          "croix_gauche", "croix_droite", "stick_haut", "stick_bas", "stick_gauche", "stick_droite"};
constexpr std::string_view kOr = " ou "; // aucun nom de touche ne le contient, contrairement à la virgule

template <typename T> void number(const Values& values, const char* key, T& out, T low, T high) {
    const auto it = values.find(key);
    if (it == values.end()) return;
    T v{};
    const char* end = it->second.data() + it->second.size();
    if (const auto r = std::from_chars(it->second.data(), end, v); r.ec == std::errc() && r.ptr == end && v == v) out = std::clamp(v, low, high);
}
void flag(const Values& values, const char* key, bool& out) {
    if (const auto it = values.find(key); it != values.end() && (it->second == "oui" || it->second == "non")) out = it->second == "oui";
}
const char* yes_no(bool v) { return v ? "oui" : "non"; }

void bindings(const Values& values, const std::string& prefix, BindingSet& set) {
    for (size_t i = 0; i < kActions; i++) {
        const auto it = values.find(prefix + kNames[i]);
        if (it == values.end()) continue;
        const std::string& v = it->second;
        const size_t cut = v.find(kOr);
        set[i] = {v.substr(0, cut), cut == std::string::npos ? "" : v.substr(cut + kOr.size())};
    }
}
void bindings(Values& values, const std::string& prefix, const BindingSet& set) {
    for (size_t i = 0; i < kActions; i++) {
        const auto& [a, b] = set[i];
        values[prefix + kNames[i]] = a.empty() ? b : b.empty() ? a : a + std::string(kOr) + b;
    }
}
} // namespace

// Touches désignées par leur place : W A S D vaut Z Q S D sur un clavier français.
BindingSet Settings::default_keyboard() {
    return {{{"Space"}, {"Left Shift"}, {"Q"}, {"Return"}, {"Tab"}, {"E"}, {"Up"}, {"Down"}, {"Left"}, {"Right"}, {"I"}, {"K"}, {"J"}, {"L"},
             {"W"}, {"S"}, {"A"}, {"D"}}};
}
BindingSet Settings::default_pad() {
    return {{{"a"}, {"x"}, {"+lefttrigger"}, {"start"}, {"leftshoulder"}, {"+righttrigger", "rightshoulder"}, {"-righty"}, {"+righty", "b"},
             {"-rightx", "y"}, {"+rightx"}, {"dpup"}, {"dpdown"}, {"dpleft"}, {"dpright"}, {"-lefty"}, {"+lefty"}, {"-leftx"}, {"+leftx"}}};
}

Settings Settings::load(const fs::path& path) {
    const Values v = read_values(path);
    Settings s;
    flag(v, "image.plein_ecran", s.fullscreen);
    number(v, "image.largeur", s.width, 320, 15360);
    number(v, "image.hauteur", s.height, 240, 8640);
    number(v, "image.echelle", s.scale, kMinScale, 1800);
    number(v, "image.msaa", s.msaa, 0, 8);
    if (s.msaa != 2 && s.msaa != 4 && s.msaa != 8) s.msaa = 0;
    flag(v, "image.filtre_console", s.three_point);
    flag(v, "image.large", s.wide);
    flag(v, "image.contours", s.smooth_edges);
    flag(v, "jeu.corrections", s.fix_glitches);
    number(v, "image.realisme", s.realism, 0, 3);
    number(v, "image.ombres", s.shadows, 0, 100);
    number(v, "image.relief", s.relief, 0, 100);
    number(v, "image.lumieres", s.lights, 0, 100);
    number(v, "image.eau", s.water, 0, 100);
    number(v, "image.brume", s.mist, 0, 100);
    number(v, "image.ciel", s.sky, 0, 100);
    number(v, "image.herbe", s.grass, 0, 100);
    flag(v, "rayons.actifs", s.rays);
    number(v, "rayons.ombres", s.ray_shadows, 0, 3);
    number(v, "rayons.reflets", s.ray_reflections, 0, 3);
    number(v, "rayons.lumiere_indirecte", s.ray_indirect, 0, 3);
    number(v, "rayons.debruitage", s.ray_smoothing, 0, 3);
    if (const auto it = v.find("image.ips"); it != v.end() && it->second == "illimite") s.fps = kUnlimited;
    else number(v, "image.ips", s.fps, 0, kUnlimited);
    if (s.fps > 0) s.fps = std::max(s.fps, 30);
    if (const auto it = v.find("image.api"); it != v.end() && (it->second == "d3d12" || it->second == "vulkan")) s.graphics_api = it->second;
    number(v, "son.volume", s.volume, 0, 100);
    number(v, "son.voix", s.voices, 0, 100);
    if (const auto it = v.find("son.sortie"); it != v.end()) s.audio_device = it->second;
    flag(v, "son.micro", s.microphone);
    if (const auto it = v.find("son.entree"); it != v.end()) s.input_device = it->second;
    number(v, "manette.zone_morte", s.dead_zone, 0, 60);
    number(v, "manette.sensibilite", s.sensitivity, 50, 200);
    bindings(v, "clavier.", s.keyboard);
    bindings(v, "manette.", s.pad);
    return s;
}

void Settings::save(const fs::path& path) const {
    Values v{{"image.plein_ecran", yes_no(fullscreen)}, {"image.largeur", std::to_string(width)}, {"image.hauteur", std::to_string(height)},
             {"image.echelle", std::to_string(scale)}, {"image.msaa", std::to_string(msaa)}, {"image.filtre_console", yes_no(three_point)},
             {"image.large", yes_no(wide)}, {"image.contours", yes_no(smooth_edges)}, {"jeu.corrections", yes_no(fix_glitches)}, {"image.realisme", std::to_string(realism)},
             {"image.ombres", std::to_string(shadows)}, {"image.relief", std::to_string(relief)}, {"image.lumieres", std::to_string(lights)}, {"image.eau", std::to_string(water)}, {"image.brume", std::to_string(mist)}, {"image.ciel", std::to_string(sky)}, {"image.herbe", std::to_string(grass)}, {"rayons.actifs", yes_no(rays)}, {"rayons.ombres", std::to_string(ray_shadows)}, {"rayons.reflets", std::to_string(ray_reflections)},
             {"rayons.lumiere_indirecte", std::to_string(ray_indirect)}, {"rayons.debruitage", std::to_string(ray_smoothing)}, {"image.ips", fps == kUnlimited ? "illimite" : std::to_string(fps)}, {"image.api", graphics_api}, {"son.volume", std::to_string(volume)}, {"son.voix", std::to_string(voices)}, {"son.sortie", audio_device}, {"son.micro", yes_no(microphone)}, {"son.entree", input_device},
             {"manette.zone_morte", std::to_string(dead_zone)}, {"manette.sensibilite", std::to_string(sensitivity)}};
    bindings(v, "clavier.", keyboard);
    bindings(v, "manette.", pad);
    update_values(path, v);
}

} // namespace ozld
