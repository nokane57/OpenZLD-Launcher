#pragma once
// Écoute du micro par SDL, dans son propre fil : l'ouvrir prend parfois un dixième de seconde, et le jeu ne doit pas l'attendre.
// Le micro n'est ouvert qu'entre listen(true) et listen(false). Le son est analysé aussitôt puis oublié : ni fichier, ni envoi.
#include "melody.hpp"
#include <SDL.h>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>

namespace ozld::melody {

// Ce que le micro donne en ce moment.
struct Heard {
    enum class State { Closed, Opening, Listening, Absent } state = State::Closed;
    double hz = 0;
    float level = 0;
    Listener::Event event = Listener::Event::None; // dernier air entendu, rendu une seule fois
    const Song* song = nullptr;
};

// D'où vient le son : le micro, ou un chanteur fabriqué dans les essais.
class Ear {
public:
    virtual ~Ear() = default;
    virtual void listen(bool on, const std::vector<const Song*>& songs) = 0;
    virtual Heard hear() = 0;
};

class Microphone : public Ear {
public:
    explicit Microphone(std::string device = {}) : device_(std::move(device)), thread_([this](std::stop_token stop) { run(stop); }) {}

    void listen(bool on, const std::vector<const Song*>& songs) override {
        {
            std::lock_guard lock(mutex_);
            if (on == wanted_) return;
            wanted_ = on, turn_++, songs_ = songs;
            heard_ = {.state = on ? Heard::State::Opening : Heard::State::Closed};
        }
        wake_.notify_all();
    }
    Heard hear() override {
        std::lock_guard lock(mutex_);
        const Heard h = heard_;
        heard_.event = Listener::Event::None;
        return h;
    }

private:
    void run(std::stop_token stop) {
        std::unique_lock lock(mutex_);
        while (!stop.stop_requested()) {
            if (!wake_.wait(lock, stop, [&] { return wanted_; })) return;
            const unsigned turn = turn_;
            Listener listener;
            listener.expect(songs_);
            lock.unlock();
            const SDL_AudioDeviceID id = open();
            lock.lock();
            const auto current = [&] { return wanted_ && turn == turn_ && !stop.stop_requested(); };
            if (current()) heard_.state = id ? Heard::State::Listening : Heard::State::Absent;
            while (current() && id && SDL_GetAudioDeviceStatus(id) == SDL_AUDIO_PLAYING) { // arrêté : micro débranché
                lock.unlock();
                std::array<float, 1600> samples;
                const size_t got = SDL_DequeueAudio(id, samples.data(), sizeof samples) / sizeof(float);
                const auto event = listener.push(std::span(samples).first(got));
                lock.lock();
                if (!current()) break;
                heard_.hz = listener.hz(), heard_.level = listener.level();
                if (event != Listener::Event::None) heard_.event = event, heard_.song = listener.found();
                if (got < samples.size()) wake_.wait_for(lock, stop, std::chrono::milliseconds(10), [&] { return !current(); });
            }
            lock.unlock();
            if (id) SDL_CloseAudioDevice(id);
            lock.lock();
            if (current()) { // absent ou débranché : nouvel essai dans deux secondes
                heard_ = {.state = Heard::State::Absent};
                wake_.wait_for(lock, stop, std::chrono::seconds(2), [&] { return !current(); });
            }
        }
    }
    SDL_AudioDeviceID open() const {
        SDL_AudioSpec want{};
        want.freq = kRate, want.format = AUDIO_F32SYS, want.channels = 1, want.samples = 256;
        SDL_AudioDeviceID id = device_.empty() ? 0 : SDL_OpenAudioDevice(device_.c_str(), 1, &want, nullptr, 0);
        if (!id) id = SDL_OpenAudioDevice(nullptr, 1, &want, nullptr, 0);
        if (id) SDL_PauseAudioDevice(id, 0);
        return id;
    }

    const std::string device_;
    std::mutex mutex_;
    std::condition_variable_any wake_;
    bool wanted_ = false;
    unsigned turn_ = 0;
    std::vector<const Song*> songs_;
    Heard heard_;
    std::jthread thread_; // en dernier : il s'arrête avant que le reste ne disparaisse
};

} // namespace ozld::melody
