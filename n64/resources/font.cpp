#include "font.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <stdexcept>
#include <string_view>

namespace ozld::n64 {
namespace {

constexpr int kSide = 16, kGlyph = kSide * kSide / 2; // 4 bits par point
constexpr int kFine = 4;                              // finesse du tracé : sous-divisions d'un point
constexpr int kUnits = 64;                            // unités de la police par point
constexpr int kBase = 12;                             // ligne d'écriture, en points depuis le haut de la case
constexpr float kAscent = 12.6f, kDescent = 4.9f;     // interligne ; le jeu écrit plus gros et plus large qu'une police de Windows à hauteur égale
constexpr float kTight = 0.75f, kSpace = 5.5f;        // lettres resserrées, et largeur de l'espace : le jeu espace pour une image de 320 points
constexpr int kSmoothing = 40;                        // passes de lissage du contour
constexpr float kLevel = 0.37f;                       // densité à laquelle passe le contour

// Caractères de la case 0x80 à la première icône de bouton.
constexpr std::u32string_view kAccents = U"ÀÁÂÄÇÈÉÊËÏÔÖÙÛÜßàáâäçèéêëïôöùûü";
constexpr std::u32string_view kMajoraAccents = U"ÀÁÂÄÇÈÉÊËÌÍÎÏÑÒÓÔÖÙÚÛÜßàáâäçèéêëìíîïñòóôöùúûü¡¿ª";

struct Letter {
    int width = kSide;       // points stockés par ligne
    float advance = 0;       // vers la lettre suivante
    std::vector<float> ink;  // 0 à 1, kSide lignes
    float at(int x, int y) const { return x < 0 || y < 0 || x >= width || y >= kSide ? 0.f : ink[size_t(y * width + x)]; }
};
using Letters = std::map<char32_t, Letter>;

// Largeurs des lettres : table de flottants du code du jeu, reconnue à ses premières valeurs.
std::vector<float> widths(const Bytes& code, size_t count) {
    constexpr float kFirst[] = {8, 8, 6, 9, 9, 14, 12};
    const auto value = [&](size_t at) { return std::bit_cast<float>(be32(&code[at])); };
    for (size_t at = 0; at + count * 4 <= code.size(); at += 4) {
        size_t i = 0;
        while (i < std::size(kFirst) && value(at + i * 4) == kFirst[i]) i++;
        if (i < std::size(kFirst)) continue;
        std::vector<float> out(count);
        for (i = 0; i < count; i++) out[i] = value(at + i * 4);
        if (std::ranges::all_of(out, [](float w) { return w >= 1 && w <= kSide; })) return out;
    }
    throw std::runtime_error("police du jeu : largeurs introuvables");
}

Letters read_letters(const Rom& rom) {
    Bytes found;
    for (size_t i = 0; i < rom.files.size(); i++) {
        const DmaEntry& e = rom.files[i];
        const uint32_t size = e.vrom_end - e.vrom_start;
        if (!e.exists() || e.compressed() || (size != 139 * kGlyph && size != 140 * kGlyph && size != 156 * kGlyph)) continue;
        Bytes f = rom.file(i);
        const auto blank = [&](int c) { return std::all_of(f.begin() + (c - 32) * kGlyph, f.begin() + (c - 31) * kGlyph, [](uint8_t b) { return b == 0; }); };
        if (!blank(' ') || blank('!') || blank('A') || blank('z')) continue;
        if (!found.empty()) throw std::runtime_error("police du jeu : deux fichiers possibles");
        found = std::move(f);
    }
    if (found.empty()) throw std::runtime_error("police du jeu : lettres introuvables");
    const bool majora = found.size() == 156 * kGlyph;
    const std::u32string_view accents = majora ? kMajoraAccents : kAccents;
    const std::vector<float> wide = widths(rom.file(size_t(rom.profile->code.dma_index)), 96 + accents.size());

    Letters out;
    const auto read = [&](char32_t c, size_t cell) {
        Letter l;
        l.advance = c == U' ' ? kSpace + kTight : wide[cell];
        for (size_t i = 0; i < kGlyph; i++) l.ink.push_back(float(found[cell * kGlyph + i] >> 4) / 15), l.ink.push_back(float(found[cell * kGlyph + i] & 15) / 15);
        out[c] = std::move(l);
    };
    for (char32_t c = 32; c < 127; c++) if (c != U'\\') read(c, c - 32); // la case de « \ » contient un yen
    read(U'¥', U'\\' - 32);
    if (majora) read(U'°', 95);
    for (size_t i = 0; i < accents.size(); i++) read(accents[i], 96 + i);
    // Les cartouches européennes d'Ocarina ont un « î » à la place du « Á » (vu sur la planche des lettres).
    if (!majora && !rom.profile->gamecube && std::string_view(rom.profile->region) == "EUROPE") {
        auto node = out.extract(U'Á');
        node.key() = U'î';
        out.insert(std::move(node));
    }
    return out;
}

// Signes du français que le jeu n'a pas : assemblés avec les siens.
void complete(Letters& all) {
    const auto join = [&](char32_t name, std::initializer_list<std::pair<char32_t, float>> parts, int down = 0) {
        if (all.contains(name)) return;
        Letter l;
        float width = 0;
        for (auto [c, at] : parts) width = std::max(width, at + all.at(c).advance);
        l.advance = width, l.width = int(width) + kSide, l.ink.resize(size_t(l.width) * kSide);
        for (auto [c, at] : parts)
            for (int y = 0; y < kSide; y++) for (int x = 0; x < kSide; x++) {
                const int to = y + down;
                if (to >= 0 && to < kSide) { float& ink = l.ink[size_t(to * l.width + x + int(at))]; ink = std::max(ink, all.at(c).at(x, y)); }
            }
        all[name] = std::move(l);
    };
    // Une base sous l'accent d'une autre lettre : les quatre premières lignes d'une minuscule, les deux premières d'une majuscule.
    const auto accent = [&](char32_t name, char32_t base, char32_t from, int rows) {
        if (all.contains(name)) return;
        Letter l = all.at(base);
        const Letter& hat = all.at(from);
        const auto centre = [&](const Letter& a, int first, int last) {
            float sum = 0, all_ink = 0;
            for (int y = first; y < last; y++) for (int x = 0; x < kSide; x++) sum += a.at(x, y) * float(x), all_ink += a.at(x, y);
            return all_ink > 0 ? sum / all_ink : 0;
        };
        const int shift = int(std::lround(centre(l, rows, kSide) - centre(hat, 0, rows)));
        for (int y = 0; y < rows; y++) for (int x = 0; x < kSide; x++) l.ink[size_t(y * kSide + x)] = hat.at(x - shift, y);
        all[name] = std::move(l);
    };
    accent(U'î', U'ï', U'ê', 4), accent(U'Î', U'Ï', U'Ê', 2);
    const float o = all.at(U'o').advance, cap = all.at(U'O').advance, dot = all.at(U'.').advance;
    join(U'œ', {{U'o', 0}, {U'e', o - 2}});
    join(U'Œ', {{U'O', 0}, {U'E', cap - 4}});
    join(U'æ', {{U'a', 0}, {U'e', all.at(U'a').advance - 2}});
    join(U'«', {{U'<', 0}, {U'<', 5}});
    join(U'»', {{U'>', 0}, {U'>', 5}});
    join(U'…', {{U'.', 0}, {U'.', dot}, {U'.', 2 * dot}});
    join(U'·', {{U'.', 0}}, -4);
    join(U'’', {{U'\'', 0}});
    join(U'–', {{U'-', 0}, {U'-', 2}});
    join(U'—', {{U'-', 0}, {U'-', 3}, {U'-', 6}});
    all[U'\u00A0'] = all[U'\u202F'] = all.at(U' ');
}

// ------------------------------------------------------------------ tracé

struct Point { float x, y; };

// Un trait plus fin qu'un point est gris dans le jeu, comme la barre du « e » : renforcé, il ne se coupe pas.
Letter firm(const Letter& l) {
    Letter out = l;
    for (int y = 0; y < kSide; y++) for (int x = 0; x < l.width; x++) {
        const float v = l.at(x, y), least = v - 0.12f, going = v * 0.7f;
        const float up = l.at(x, y - 1), down = l.at(x, y + 1), before = l.at(x - 1, y), after = l.at(x + 1, y);
        const bool across = up < least && down < least && before >= going && after >= going; // au milieu d'un trait couché, ou debout
        const bool along = before < least && after < least && up >= going && down >= going;
        if (v > 0.25f && v < 0.65f && (across || along)) out.ink[size_t(y * l.width + x)] = std::min(0.65f, v * 1.5f);
    }
    // Deux points sombres qui ne se touchent que par un coin, comme dans un accent circonflexe, restent liés.
    for (int y = 0; y + 1 < kSide; y++) for (int x = 0; x + 1 < l.width; x++) for (const int side : {0, 1}) {
        const int a = x + side, b = x + 1 - side;
        if (l.at(a, y) < 0.5f || l.at(b, y + 1) < 0.5f || l.at(b, y) > 0.2f || l.at(a, y + 1) > 0.2f) continue;
        for (const size_t gap : {size_t(y * l.width + b), size_t((y + 1) * l.width + a)}) out.ink[gap] = std::max(out.ink[gap], 0.2f);
    }
    return out;
}

// Efface les escaliers du dessin sans rétrécir la lettre : un pas vers la moyenne des voisins, un pas plus grand en sens inverse (Taubin).
void smooth(std::vector<Point>& loop) {
    const size_t n = loop.size();
    std::vector<Point> before;
    for (int pass = 0; pass < 2 * kSmoothing; pass++) {
        before = loop;
        const float step = pass % 2 ? -0.53f : 0.5f;
        for (size_t i = 0; i < n; i++) {
            const Point &a = before[(i + n - 1) % n], &b = before[(i + 1) % n];
            loop[i].x += step * ((a.x + b.x) / 2 - loop[i].x), loop[i].y += step * ((a.y + b.y) / 2 - loop[i].y);
        }
    }
}
struct Whole { int x, y; };
using Outline = std::vector<std::vector<Whole>>;

// Densité entre les points, par une courbe qui passe par chacun (Catmull-Rom).
float density(const Letter& l, float x, float y) {
    const auto weights = [](float t) {
        return std::array{((-0.5f * t + 1) * t - 0.5f) * t, (1.5f * t - 2.5f) * t * t + 1, ((-1.5f * t + 2) * t + 0.5f) * t, (0.5f * t - 0.5f) * t * t};
    };
    const int left = int(std::floor(x)), top = int(std::floor(y));
    const auto across = weights(x - float(left)), down = weights(y - float(top));
    float sum = 0;
    for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) sum += across[size_t(i)] * down[size_t(j)] * l.at(left - 1 + i, top - 1 + j);
    return sum;
}

// Suit la ligne de densité kLevel (« marching squares »), l'encre à droite.
Outline trace(const Letter& l) {
    const int w = (l.width + 3) * kFine, h = (kSide + 3) * kFine; // un point et demi de marge de chaque côté
    std::vector<float> f(size_t(w + 1) * size_t(h + 1));
    const auto place = [](int i) { return float(i) / kFine - 2.f; };
    for (int y = 1; y < h; y++) for (int x = 1; x < w; x++) f[size_t(y * (w + 1) + x)] = density(l, place(x), place(y)) - kLevel;
    for (int x = 0; x <= w; x++) f[size_t(x)] = f[size_t(h * (w + 1) + x)] = -kLevel;
    for (int y = 0; y <= h; y++) f[size_t(y * (w + 1))] = f[size_t(y * (w + 1) + w)] = -kLevel;

    const auto value = [&](int x, int y) { return f[size_t(y * (w + 1) + x)]; };
    const auto edge = [&](int x, int y, bool vertical) { return (y * (w + 1) + x) * 2 + vertical; };
    std::map<int, int> next; // d'un bord de maille traversé au suivant
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const bool a = value(x, y) > 0, b = value(x + 1, y) > 0, c = value(x + 1, y + 1) > 0, d = value(x, y + 1) > 0;
        const int top = edge(x, y, false), right = edge(x + 1, y, true), bottom = edge(x, y + 1, false), left = edge(x, y, true);
        // En tournant dans le sens des aiguilles, le contour entre là où l'encre finit et sort là où elle commence.
        const bool joined = value(x, y) + value(x + 1, y) + value(x + 1, y + 1) + value(x, y + 1) > 0;
        const std::array corners{a, b, c, d};
        const std::array sides{top, right, bottom, left};
        for (size_t i = 0; i < 4; i++) {
            if (corners[i] || !corners[(i + 1) % 4]) continue; // sides[i] : du vide à l'encre
            size_t end = (i + 1) % 4;
            if (const bool saddle = a == c && b == d; saddle && joined) end = (i + 3) % 4;
            else while (!(corners[end] && !corners[(end + 1) % 4])) end = (end + 1) % 4;
            next[sides[end]] = sides[i];
        }
    }
    const auto point = [&](int id) {
        const bool vertical = id & 1;
        const int x = id / 2 % (w + 1), y = id / 2 / (w + 1);
        const float from = value(x, y), to = vertical ? value(x, y + 1) : value(x + 1, y), t = from / (from - to);
        const float px = place(x) + (vertical ? 0 : t / kFine) + 0.5f, py = place(y) + (vertical ? t / kFine : 0) + 0.5f;
        return Point{px * kUnits, (float(kBase) - py) * kUnits};
    };
    Outline out;
    while (!next.empty()) {
        std::vector<Point> loop;
        for (auto it = next.begin(); it != next.end();) {
            const int to = it->second;
            loop.push_back(point(it->first));
            next.erase(it);
            it = next.find(to);
        }
        if (loop.size() < 6) continue;
        smooth(loop);
        std::vector<Whole> whole;
        for (auto [x, y] : loop) whole.push_back({int(std::lround(x)), int(std::lround(y))});
        out.push_back(std::move(whole));
    }
    return out;
}

// ------------------------------------------------------------------ fichier TrueType

struct Writer {
    Bytes data;
    Writer& u16(int v) { data.push_back(uint8_t(v >> 8)), data.push_back(uint8_t(v)); return *this; }
    Writer& u32(uint32_t v) { return u16(int(v >> 16)).u16(int(v & 0xFFFF)); }
    Writer& zeros(size_t n) { data.resize(data.size() + n); return *this; }
};

uint32_t checksum(const Bytes& data) {
    uint32_t sum = 0;
    for (size_t i = 0; i < data.size(); i++) sum += uint32_t(data[i]) << (24 - 8 * (i % 4));
    return sum;
}

} // namespace

Bytes game_font(const Rom& rom) {
    Letters letters = read_letters(rom);
    complete(letters);

    Writer glyf, loca, hmtx, cmap;
    int left = 0, bottom = 0, right = 0, top = 0, most_points = 0, most_loops = 0, widest = 0;
    cmap.u16(0).u16(1).u16(3).u16(10).u32(12).u16(12).u16(0).u32(uint32_t(16 + 12 * letters.size())).u32(0).u32(uint32_t(letters.size()));
    loca.u32(0).u32(0);
    hmtx.u16(8 * kUnits).u16(0); // lettre 0 : inconnue, vide
    uint32_t index = 1;
    for (auto& [c, letter] : letters) {
        cmap.u32(c).u32(c).u32(index++);
        const Outline outline = trace(firm(letter));
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0, points = 0;
        if (!outline.empty()) {
            x0 = y0 = 1 << 14, x1 = y1 = -x0;
            for (auto& loop : outline) for (auto [x, y] : loop) x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            glyf.u16(int(outline.size())).u16(x0).u16(y0).u16(x1).u16(y1);
            for (auto& loop : outline) points += int(loop.size()), glyf.u16(points - 1);
            glyf.u16(0).data.insert(glyf.data.end(), size_t(points), uint8_t(1)); // tous les points sont sur le contour
            for (const bool vertical : {false, true}) {
                int last = 0;
                for (auto& loop : outline) for (auto [x, y] : loop) glyf.u16((vertical ? y : x) - last), last = vertical ? y : x;
            }
            while (glyf.data.size() % 4) glyf.data.push_back(0);
        }
        loca.u32(uint32_t(glyf.data.size()));
        const int advance = int(std::lround((letter.advance - kTight) * kUnits));
        hmtx.u16(advance).u16(x0);
        left = std::min(left, x0), bottom = std::min(bottom, y0), right = std::max(right, x1), top = std::max(top, y1);
        most_points = std::max(most_points, points), most_loops = std::max(most_loops, int(outline.size())), widest = std::max(widest, advance);
    }

    Writer head, hhea, maxp;
    head.u32(0x10000).u32(0x10000).u32(0).u32(0x5F0F3CF5).u16(3).u16(kSide * kUnits).zeros(16).u16(left).u16(bottom).u16(right).u16(top).u16(0).u16(8).u16(2).u16(1).u16(0);
    hhea.u32(0x10000).u16(int(kAscent * kUnits)).u16(-int(kDescent * kUnits)).u16(0).u16(widest).zeros(6).u16(1).zeros(14).u16(int(index));
    maxp.u32(0x10000).u16(int(index)).u16(most_points).u16(most_loops).u16(0).u16(0).u16(1).zeros(16);

    const std::pair<const char*, Bytes*> tables[] = {{"cmap", &cmap.data}, {"glyf", &glyf.data}, {"head", &head.data}, {"hhea", &hhea.data},
                                                     {"hmtx", &hmtx.data}, {"loca", &loca.data}, {"maxp", &maxp.data}}; // par ordre alphabétique
    Writer out;
    out.u32(0x10000).u16(7).u16(64).u16(2).u16(48);
    size_t at = 12 + 16 * std::size(tables), head_at = 0;
    for (auto& [name, data] : tables) {
        if (data == &head.data) head_at = at;
        out.data.insert(out.data.end(), name, name + 4);
        out.u32(checksum(*data)).u32(uint32_t(at)).u32(uint32_t(data->size()));
        at += (data->size() + 3) & ~size_t(3);
    }
    for (auto& [name, data] : tables) {
        out.data.insert(out.data.end(), data->begin(), data->end());
        while (out.data.size() % 4) out.data.push_back(0);
    }
    put_be32(&out.data[head_at + 8], 0xB1B0AFBA - checksum(out.data));
    return out.data;
}

} // namespace ozld::n64
