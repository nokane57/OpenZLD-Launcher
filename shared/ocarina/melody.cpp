#include "melody.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace ozld::melody {

namespace {
// Notes relevées en jouant chaque air dans le jeu (essais « ocarina » de n64/tests). A : bouton A ; B, D, G, H : C bas, droite, gauche, haut.
constexpr Song kSongs[] = {
    {"berceuse", "Berceuse de Zelda", Game::Ocarina, 12, "GHDGHD"},
    {"epona", "Chant d'Epona", Game::Ocarina, 13, "HGDHGD"},
    {"saria", "Chant de Saria", Game::Ocarina, 14, "BDGBDG"},
    {"soleil", "Chant du Soleil", Game::Ocarina, 15, "DBHDBH"},
    {"temps", "Chant du Temps", Game::Ocarina, 16, "DABDAB"},
    {"tempetes", "Chant des Tempêtes", Game::Ocarina, 17, "ABHABH"},
    {"menuet", "Menuet des Bois", Game::Ocarina, 6, "AHGDGD"},
    {"bolero", "Boléro du Feu", Game::Ocarina, 7, "BABADBDB"},
    {"serenade", "Sérénade de l'Eau", Game::Ocarina, 8, "ABDDG"},
    {"requiem", "Requiem des Esprits", Game::Ocarina, 9, "ABADBA"},
    {"nocturne", "Nocturne de l'Ombre", Game::Ocarina, 10, "GDDAGDB"},
    {"prelude", "Prélude de la Lumière", Game::Ocarina, 11, "HDHDGH"},

    {"sonate", "Sonate de l'Éveil", Game::Majora, 6, "HGHGADA"},
    {"gorons", "Berceuse des Gorons", Game::Majora, 7, "ADGADGDA"},
    {"bossa", "Bossa Nova des Flots", Game::Majora, 8, "GHGDBGD"},
    {"vide", "Hymne du Vide", Game::Majora, 9, "DGDBDHG"},
    {"ordre", "Ode de l'Ordre", Game::Majora, 10, "DBABDH"},
    {"temps", "Chant du Temps", Game::Majora, 12, "DABDAB"},
    {"temps_inverse", "Chant du Temps inversé", Game::Majora, 12, "BADBAD"},
    {"temps_double", "Chant du Temps doublé", Game::Majora, 12, "DDAABB"},
    {"apaisement", "Chant de l'Apaisement", Game::Majora, 13, "GDBGDB"},
    {"epona", "Chant d'Epona", Game::Majora, 14, "HGDHGD"},
    {"envol", "Chant de l'Envol", Game::Majora, 15, "BGHBGH"},
    {"tempetes", "Chant des Tempêtes", Game::Majora, 16, "ABHABH"},
    {"gorons_debut", "Introduction de la berceuse", Game::Majora, 24, "ADGADG"},
};

constexpr int kWindow = 1024;            // 64 ms : deux périodes de la voix la plus grave
constexpr int kLowest = 65, kShortest = 4; // hertz ; période la plus courte, en échantillons
constexpr double kClear = 0.85;          // netteté d'une note, de 0 à 1
constexpr float kQuiet = 0.0006f;
constexpr int kBreath = 20, kPause = 45, kEnd = 160; // en relevés de 10 ms
constexpr size_t kLeast = 70, kMost = 1500;          // durée chantée d'un air
constexpr double kFar = 3, kGood = 0.62, kMargin = 0.1; // demi-tons

// Une même note répétée n'en fait qu'une : en fredonnant, rien ne les sépare toujours.
std::string joined(std::string_view notes) {
    std::string out;
    for (const char c : notes) if (out.empty() || out.back() != c) out += c;
    return out;
}
} // namespace

std::span<const Song> songs() { return kSongs; }

const Song* find(Game game, std::string_view id) {
    for (const Song& s : kSongs) if (s.game == game && id == s.id) return &s;
    return nullptr;
}

uint16_t button(char note) {
    switch (note) {
    case 'A': return 0x8000;
    case 'B': return 4;
    case 'D': return 1;
    case 'G': return 2;
    case 'H': return 8;
    default: return 0;
    }
}

int semitone(char note) { return note == 'B' ? 3 : note == 'D' ? 7 : note == 'G' ? 9 : note == 'H' ? 12 : 0; }

std::vector<const Song*> learned(Game game, uint32_t quest) {
    std::vector<const Song*> out;
    for (const Song& s : kSongs) if (s.game == game && (quest >> s.quest & 1)) out.push_back(&s);
    // L'introduction est le début de la berceuse entière : une fois celle-ci apprise, elle ne sert plus.
    if (std::ranges::any_of(out, [](const Song* s) { return std::string_view(s->id) == "gorons"; }))
        std::erase_if(out, [](const Song* s) { return std::string_view(s->id) == "gorons_debut"; });
    return out;
}

// Ressemblance du son avec lui-même, décalé d'une période (méthode de McLeod).
double pitch(std::span<const float> x) {
    const int n = int(x.size()), longest = std::min(kRate / kLowest, n / 2);
    if (longest <= kShortest + 2) return 0;
    std::array<double, kRate / kLowest + 1> like{};
    double power = 1e-12;
    for (const float v : x) power += 2. * v * v;
    for (int t = 0; t <= longest; t++) {
        std::array<float, 8> lanes{}; // huit sommes de front : le compilateur les calcule ensemble
        const float *p = x.data(), *q = p + t;
        int i = 0;
        for (; i + 8 <= n - t; i += 8) for (int k = 0; k < 8; k++) lanes[size_t(k)] += p[i + k] * q[i + k];
        double product = 0;
        for (const float v : lanes) product += v;
        for (; i < n - t; i++) product += double(p[i]) * q[i];
        like[size_t(t)] = 2 * product / power;
        power -= double(p[t]) * p[t] + double(p[n - 1 - t]) * p[n - 1 - t]; // le recouvrement perd un échantillon de chaque côté
    }
    const auto peak = [&](int t) { return t > 0 && t < longest && like[size_t(t)] >= like[size_t(t - 1)] && like[size_t(t)] > like[size_t(t + 1)]; };
    int from = 1;
    while (from < longest && like[size_t(from)] > 0) from++; // le son se ressemble toujours sans décalage
    const auto top = [&](int t) { // hauteur du sommet, entre deux échantillons
        const double a = like[size_t(t - 1)], b = like[size_t(t)], c = like[size_t(t + 1)], bend = a - 2 * b + c;
        return bend < 0 ? b - (a - c) * (a - c) / (8 * bend) : b;
    };
    double best = 0;
    for (int t = from; t < longest; t++) if (peak(t)) best = std::max(best, top(t));
    if (best < kClear) return 0;
    int period = 0;
    for (int t = std::max(from, kShortest); t < longest && !period; t++) if (peak(t) && top(t) >= 0.92 * best) period = t;
    if (!period) return 0;
    const auto refine = [&](int t) {
        const double a = like[size_t(t - 1)], b = like[size_t(t)], c = like[size_t(t + 1)], bend = a - 2 * b + c;
        return bend < 0 ? t + 0.5 * (a - c) / bend : double(t);
    };
    // Un sifflement dure à peine quelques échantillons par période : en mesurer plusieurs d'un coup donne sa hauteur exacte.
    double exact = refine(period);
    for (int many = 2; exact * many < longest - 2; many *= 2) {
        const int near_ = int(std::lround(exact * many));
        int t = near_;
        for (int d = -1; d <= 1; d++) if (like[size_t(near_ + d)] > like[size_t(t)]) t = near_ + d;
        if (!peak(t) || like[size_t(t)] < 0.8 * best) break;
        exact = refine(t) / many;
    }
    return kRate / exact;
}

// L'air est découpé au mieux en autant de morceaux que de notes, pour chaque ton possible. Chaque note doit durer un minimum :
// un air plus long que celui chanté ne peut pas cacher ses notes en trop.
double Listener::distance(std::span<const float> x, const Song& song) {
    const std::string notes = joined(song.notes);
    const size_t n = x.size(), count = notes.size();
    const size_t least = std::max<size_t>(4, n * 3 / (10 * count));
    if (n < least * count) return kFar;
    const auto [low, high] = std::ranges::minmax(x);
    std::vector<double> sum(n + 1), before(n + 1), now(n + 1);
    const auto try_tone = [&](double tone) {
        std::ranges::fill(before, std::numeric_limits<double>::infinity());
        before[0] = 0;
        for (const char note : notes) {
            const double wanted = tone + semitone(note);
            for (size_t i = 0; i < n; i++) sum[i + 1] = sum[i] + std::min(std::abs(x[i] - wanted), kFar);
            double start = std::numeric_limits<double>::infinity();
            for (size_t i = 0; i <= n; i++) {
                if (i >= least) start = std::min(start, before[i - least] - sum[i - least]);
                now[i] = start + sum[i];
            }
            std::swap(before, now);
        }
        return before[n] / double(n);
    };
    double best = kFar, at = low; // par demi-tons entiers, puis plus finement autour du meilleur
    for (double tone = low - 12; tone <= high; tone += 1) if (const double d = try_tone(tone); d < best) best = d, at = tone;
    const double around = at;
    for (const double d : {-0.75, -0.5, -0.25, 0.25, 0.5, 0.75}) best = std::min(best, try_tone(around + d));
    return best;
}

const Song* Listener::match(bool finished) const {
    std::vector<float> thin; // la médiane de trois relevés suffit, et écarte les sauts d'un seul
    for (size_t i = 0; i + 2 < heard_.size(); i += 3) thin.push_back(std::max(std::min(heard_[i], heard_[i + 1]), std::min(std::max(heard_[i], heard_[i + 1]), heard_[i + 2])));
    std::vector<size_t> starts{0};
    for (auto it = breaths_.rbegin(); it != breaths_.rend() && starts.size() < 6; ++it) if (*it > 0 && heard_.size() - *it >= kLeast) starts.push_back(*it);
    for (const size_t from : starts) {
        const Song* best = nullptr;
        double first = kFar, second = kFar;
        for (const Song* s : songs_) {
            const bool brief = joined(s->notes).size() < 4; // trois notes : c'est aussi le début d'autres airs, il faut en attendre la fin
            if (brief && from) continue;
            const double d = distance(std::span(thin).subspan(std::min(from / 3, thin.size())), *s);
            if (d < first) second = first, first = d, best = s;
            else second = std::min(second, d);
            if (brief && !finished && best == s) return nullptr;
        }
        if (best && first < kGood && second - first > kMargin) return best;
    }
    return nullptr;
}

void Listener::forget() { heard_.clear(), breaths_.clear(), silence_ = 0; }

Listener::Event Listener::step() {
    const std::span<const float> frame(window_.data(), size_t(kWindow));
    double power = 0;
    for (size_t i = size_t(kWindow - 2 * kHop); i < size_t(kWindow); i++) power += double(frame[i]) * frame[i];
    level_ = float(std::sqrt(power / (2 * kHop)));
    // Bruit de la pièce : suivi aussitôt quand il baisse, très lentement quand il monte, pour qu'un air ne passe pas pour du bruit.
    floor_ = std::clamp(level_, kQuiet, floor_ * 1.0007f);
    hz_ = level_ > 2.5f * floor_ ? pitch(frame) : 0;
    if (hz_ > 0) {
        if (silence_ >= kBreath && !heard_.empty()) breaths_.push_back(heard_.size());
        silence_ = 0, heard_.push_back(float(12 * std::log2(hz_ / 440)));
    } else silence_++;
    const bool full = heard_.size() >= kMost, finished = silence_ == kEnd || full;
    if (heard_.empty() || (silence_ != kPause && !finished)) return Event::None;
    if (heard_.size() < kLeast) { // un bruit, ou le début d'un air
        if (finished) forget();
        return Event::None;
    }
    found_ = match(finished);
    if (found_) { forget(); return Event::Found; }
    if (finished) { forget(); return Event::Unknown; }
    return Event::None;
}

Listener::Event Listener::push(std::span<const float> samples) {
    Event event = Event::None;
    for (const float raw : samples) {
        const float s = std::isfinite(raw) ? std::clamp(raw, -1.f, 1.f) : 0;
        low_out_ = s - low_in_ + 0.98f * low_out_, low_in_ = s; // retire les grondements et le décalage du micro
        window_.push_back(low_out_);
        if (window_.size() < size_t(kWindow)) continue;
        if (const Event e = step(); e != Event::None) event = e;
        window_.erase(window_.begin(), window_.begin() + kHop);
    }
    return event;
}

} // namespace ozld::melody
