#include "music.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ozld::launcher {

constexpr double kForce = 7000; // force visée, sur 32768

Music::~Music() { if (device_) SDL_CloseAudioDevice(device_); }

void SDLCALL Music::fill(void* self, Uint8* out, int bytes) {
    auto& m = *static_cast<Music*>(self);
    auto* s = reinterpret_cast<int16_t*>(out);
    const float target = m.target_;
    float gain = m.gain_;
    for (int i = 0; i + 1 < bytes / 2; i += 2) {
        gain += std::clamp(target - gain, -m.step_, m.step_);
        if (m.ended_) { s[i] = s[i + 1] = 0; continue; }
        for (int c = 0; c < 2; c++) s[i + c] = int16_t(std::lround(m.samples_[m.at_ + size_t(c)] * gain * gain)); // au carré : un réglage fin dans le bas
        if (gain > 0 && (m.at_ += 2) >= m.samples_.size()) m.at_ = 0, m.ended_ = true;
    }
    m.gain_ = gain;
}

void Music::open(const fs::path& file) {
    if (device_) SDL_CloseAudioDevice(device_), device_ = 0;
    file_ = file, samples_.clear(), at_ = 0, gain_ = 0, ended_ = false; // un fichier illisible n'est pas relu à chaque image
    if (file.empty()) return;
    SDL_AudioSpec spec{};
    Uint8* data = nullptr;
    Uint32 bytes = 0;
    if (!SDL_LoadWAV(utf8(file).c_str(), &spec, &data, &bytes)) return;
    if (spec.format == AUDIO_S16LSB && spec.channels == 2 && bytes >= 4) {
        samples_.resize(bytes / 4 * 2);
        std::memcpy(samples_.data(), data, samples_.size() * 2);
        // Les morceaux viennent de la console à des niveaux très différents, tous bas : les ramener à la même force, sans saturer.
        double power = 0;
        for (const int16_t v : samples_) power += double(v) * v;
        const double force = std::sqrt(power / double(samples_.size()));
        const double k = kForce / std::max(force, 500.0);
        for (int16_t& v : samples_) { // au-delà de la moitié de l'échelle, les crêtes sont arrondies au lieu d'être coupées
            const double x = std::abs(v * k) / 32767, y = x < 0.5 ? x : 0.5 + 0.48 * std::tanh((x - 0.5) / 0.48);
            v = int16_t(std::lround(std::copysign(y * 32767, v)));
        }
        spec.samples = 1024, spec.callback = fill, spec.userdata = this;
        step_ = 1.f / float(spec.freq); // une seconde pour un fondu complet
        device_ = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
        if (device_) SDL_PauseAudioDevice(device_, 0);
    }
    SDL_FreeWAV(data);
}

void Music::want(const fs::path& file, float volume) {
    if (file != file_) {
        target_ = 0;
        if (device_ && gain_ > 0.001f && !ended_) return; // l'ancienne finit de s'éteindre
        open(file);
    }
    target_ = volume;
}

} // namespace ozld::launcher
