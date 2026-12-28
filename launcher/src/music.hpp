#pragma once
// Musique du launcher : un fichier WAV à la fois, avec un fondu à chaque changement. À volume nul, la lecture s'arrête où elle en est.
#include "platform.hpp"
#include <SDL.h>
#include <atomic>
#include <vector>

namespace ozld::launcher {

class Music {
public:
    ~Music();
    // À appeler à chaque image : fait entendre ce fichier à ce volume (0 à 1). Un chemin vide fait taire la musique.
    void want(const fs::path& file, float volume);
    bool ended() const { return ended_; } // le morceau est fini : demander le suivant
    void restart() { ended_ = false; }     // rejouer le même
    void silence() { target_ = 0; } // le fondu se termine seul

private:
    static void SDLCALL fill(void* self, Uint8* out, int bytes);
    void open(const fs::path& file);

    SDL_AudioDeviceID device_ = 0;
    std::vector<int16_t> samples_; // stéréo ; ne change que lorsque le périphérique est fermé
    size_t at_ = 0;
    float step_ = 0;
    fs::path file_;
    std::atomic<bool> ended_ = false;
    std::atomic<float> target_ = 0, gain_ = 0;
};

} // namespace ozld::launcher
