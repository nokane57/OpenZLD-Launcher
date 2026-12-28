#pragma once
// Traduit clavier et manette PC en manette N64, d'après les réglages. Partagé par le jeu et par l'essai des touches du launcher.
#include "settings.hpp"
#include <SDL.h>
#include <algorithm>
#include <cmath>

namespace ozld {

struct PadState {
    uint16_t buttons = 0;
    int8_t x = 0, y = 0;
};

class Bindings {
public:
    static constexpr int kStick = 80; // course utile du stick d'origine

    explicit Bindings(const Settings& s) : dead_(s.dead_zone / 100.0), sensitivity_(s.sensitivity / 100.0) {
        for (size_t i = 0; i < kActions; i++)
            for (size_t k = 0; k < 2; k++) {
                keys_[i][k] = SDL_GetScancodeFromName(s.keyboard[i][k].c_str());
                pad_[i][k] = parse(s.pad[i][k]);
                if (!s.keyboard[i][k].empty() && keys_[i][k] == SDL_SCANCODE_UNKNOWN) unknown.push_back(s.keyboard[i][k]);
                if (!s.pad[i][k].empty() && !pad_[i][k].known()) unknown.push_back(s.pad[i][k]);
            }
    }

    // `keys` : tableau de SDL_GetKeyboardState. `pad` peut être nul.
    PadState read(const uint8_t* keys, SDL_GameController* pad) const {
        // Bits de la manette N64, dans l'ordre des actions.
        constexpr uint16_t bits[] = {0x8000, 0x4000, 0x2000, 0x1000, 0x20, 0x10, 8, 4, 2, 1, 0x800, 0x400, 0x200, 0x100};
        PadState out;
        for (size_t i = 0; i < std::size(bits); i++) if (key(i, keys) || value(i, pad) > (trigger(i) ? 0.4 : 0.5)) out.buttons |= bits[i];
        const auto side = [&](Action plus, Action minus) { return key(size_t(plus), keys) - key(size_t(minus), keys); };
        out.x = int8_t(side(Action::StickRight, Action::StickLeft) * kStick);
        out.y = int8_t(side(Action::StickUp, Action::StickDown) * kStick);
        const double x = value(size_t(Action::StickRight), pad) - value(size_t(Action::StickLeft), pad);
        const double y = value(size_t(Action::StickUp), pad) - value(size_t(Action::StickDown), pad);
        if (const double length = std::hypot(x, y); length > dead_ && length > 0) {
            // La course utile va de la zone morte à 95 % ; la direction est conservée.
            const double scale = std::min(1.0, (length - dead_) / (0.95 - dead_) * sensitivity_) * kStick / length;
            out.x = int8_t(std::lround(x * scale)), out.y = int8_t(std::lround(y * scale));
        }
        return out;
    }

    // Vrai si l'action est demandée en ce moment.
    bool active(Action a, const uint8_t* keys, SDL_GameController* pad) const { return key(size_t(a), keys) || value(size_t(a), pad) > 0.5; }

    std::vector<std::string> unknown; // noms qui ne correspondent à rien

private:
    struct Source {
        SDL_GameControllerButton button = SDL_CONTROLLER_BUTTON_INVALID;
        SDL_GameControllerAxis axis = SDL_CONTROLLER_AXIS_INVALID;
        int sign = 0;
        bool known() const { return button != SDL_CONTROLLER_BUTTON_INVALID || axis != SDL_CONTROLLER_AXIS_INVALID; }
    };
    static Source parse(const std::string& name) {
        Source s;
        if (name.starts_with('+') || name.starts_with('-'))
            s.axis = SDL_GameControllerGetAxisFromString(name.c_str() + 1), s.sign = name[0] == '+' ? 1 : -1;
        else if (!name.empty()) s.button = SDL_GameControllerGetButtonFromString(name.c_str());
        return s;
    }
    bool trigger(size_t i) const {
        return pad_[i][0].axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || pad_[i][0].axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    }
    int key(size_t i, const uint8_t* keys) const {
        return std::ranges::any_of(keys_[i], [&](SDL_Scancode k) { return k != SDL_SCANCODE_UNKNOWN && keys[k]; });
    }
    double value(size_t i, SDL_GameController* pad) const {
        double v = 0;
        if (pad)
            for (const Source& s : pad_[i]) {
                if (s.button != SDL_CONTROLLER_BUTTON_INVALID) v = std::max(v, double(SDL_GameControllerGetButton(pad, s.button)));
                else if (s.axis != SDL_CONTROLLER_AXIS_INVALID) v = std::max(v, s.sign * SDL_GameControllerGetAxis(pad, s.axis) / 32767.0);
            }
        return std::min(v, 1.0);
    }

    std::array<std::array<SDL_Scancode, 2>, kActions> keys_{};
    std::array<std::array<Source, 2>, kActions> pad_{};
    double dead_, sensitivity_;
};

} // namespace ozld
