#pragma once
// Airs de l'ocarina reconnus à l'oreille : un son mono entre, le nom d'un air sort. Ni micro, ni jeu, ni fichier ici.
// L'air est reconnu à ses intervalles : il peut être sifflé, fredonné ou joué, dans n'importe quel ton et à n'importe quelle vitesse.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace ozld::melody {

enum class Game : uint8_t { Ocarina, Majora };

struct Song {
    const char* id;
    const char* name;
    Game game;
    int quest;               // bit de l'écran de quête qui dit que l'air est appris
    std::string_view notes;  // boutons : A, puis C bas, droite, gauche, haut (B D G H)
};
std::span<const Song> songs();                 // les deux jeux
const Song* find(Game game, std::string_view id);
uint16_t button(char note);                    // bouton de la manette N64
int semitone(char note);                       // hauteur, en demi-tons au-dessus de la note du bouton A
std::vector<const Song*> learned(Game game, uint32_t quest); // airs que la partie connaît

constexpr int kRate = 16000; // échantillons par seconde attendus
constexpr int kHop = 160;    // un relevé toutes les 10 ms

// Hauteur d'un son, en hertz ; 0 si le son n'en a pas de nette. `samples` : environ 64 ms.
double pitch(std::span<const float> samples);

class Listener {
public:
    enum class Event { None, Found, Unknown }; // Unknown : un air a été entendu, mais aucun de ceux attendus
    void expect(std::vector<const Song*> songs) { songs_ = std::move(songs); }
    Event push(std::span<const float> samples);
    const Song* found() const { return found_; }
    double hz() const { return hz_; }       // note entendue en ce moment ; 0 : aucune
    float level() const { return level_; }  // force du son, de 0 à 1
    void forget();                          // oublie l'air en cours

    // Note de ressemblance d'un relevé (en demi-tons) avec un air : écart moyen, 0 pour un air parfait.
    static double distance(std::span<const float> heard, const Song& song);

private:
    Event step();
    const Song* match(bool finished) const;
    std::vector<const Song*> songs_;
    const Song* found_ = nullptr;
    std::vector<float> window_, heard_;  // derniers échantillons ; demi-tons relevés depuis le début de l'air
    std::vector<size_t> breaths_;        // où l'air a été interrompu : ce qui précède n'en fait peut-être pas partie
    int silence_ = 0;
    float level_ = 0, floor_ = 0.0006f, low_in_ = 0, low_out_ = 0;
    double hz_ = 0;
};

} // namespace ozld::melody
