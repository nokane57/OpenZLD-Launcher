#include "enlarge.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ozld::mods {
namespace {

using Color = std::array<float, 4>; // rouge, vert et bleu multipliés par l'opacité : pas de liseré autour des découpes
Color operator+(const Color& a, const Color& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3]}; }
Color operator*(const Color& a, float k) { return {a[0] * k, a[1] * k, a[2] * k, a[3] * k}; }
Color mix(const Color& a, const Color& b, float t) { return a * (1 - t) + b * t; }
float light(const Color& c) { return c[0] * 0.3f + c[1] * 0.59f + c[2] * 0.11f + c[3] * 0.5f; }
float gap(const Color& a, const Color& b) { return std::abs(a[0] - b[0]) * 0.3f + std::abs(a[1] - b[1]) * 0.59f + std::abs(a[2] - b[2]) * 0.11f + std::abs(a[3] - b[3]); }

struct Image {
    int w = 0, h = 0;
    bool wx = false, wy = false;
    std::vector<Color> px;
    Image(int w_, int h_, bool x, bool y) : w(w_), h(h_), wx(x), wy(y), px(size_t(w_) * size_t(h_)) {}
    Color& at(int x, int y) { return px[size_t(y) * size_t(w) + size_t(x)]; }
    const Color& operator()(int x, int y) const {
        if (unsigned(x) >= unsigned(w)) x = wx ? (x % w + w) % w : std::clamp(x, 0, w - 1);
        if (unsigned(y) >= unsigned(h)) y = wy ? (y % h + h) % h : std::clamp(y, 0, h - 1);
        return px[size_t(y) * size_t(w) + size_t(x)];
    }
    Color sample(float x, float y) const {
        const int ix = int(std::floor(x)), iy = int(std::floor(y));
        return mix(mix((*this)(ix, iy), (*this)(ix + 1, iy), x - float(ix)), mix((*this)(ix, iy + 1), (*this)(ix + 1, iy + 1), x - float(ix)), y - float(iy));
    }
};

// Le jeu dit seulement qu'une texture peut se répéter : les bords ne se suivent vraiment que si l'image a été dessinée pour.
bool joins(const Image& s, bool across) {
    const int n = across ? s.h : s.w, m = across ? s.w : s.h;
    const auto p = [&](int i, int k) { return across ? s(i, k) : s(k, i); };
    float seam = 0, inner = 0;
    for (int k = 0; k < n; k++) {
        seam += gap(p(0, k), p(m - 1, k));
        for (int i = 1; i < m; i++) inner += gap(p(i, k), p(i - 1, k)) / float(m - 1);
    }
    return seam <= inner * 1.6f + 0.02f * float(n);
}

// La console n'a que 32 niveaux par couleur : un dégradé y est fait de paliers ou d'un tramage. Seuls ces petits écarts sont lissés.
Image smooth_steps(const Image& s) {
    Image out = s;
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++) {
            const Color& c = s(x, y);
            Color sum{};
            float total = 0;
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) {
                    const Color& o = s(x + i, y + j);
                    float far = 0;
                    for (size_t k = 0; k < 4; k++) far = std::max(far, std::abs(o[k] - c[k]));
                    const float weight = std::max(0.f, 1 - far / 0.05f) * (i && j ? 0.5f : 1.f);
                    sum = sum + o * weight, total += weight;
                }
            out.at(x, y) = sum * (1 / total);
        }
    return out;
}

// Double l'image. Chaque point manquant est interpolé le long du contour qui le traverse, et non en travers : une diagonale reste une
// ligne au lieu d'un escalier. Bornes prises sur les voisins : aucun halo.
Image twice(const Image& s) {
    Image out(s.w * 2, s.h * 2, s.wx, s.wy);
    const auto four = [](const Color& a, const Color& b, const Color& c, const Color& d) {
        const Color r = (b + c) * 0.5625f + (a + d) * -0.0625f;
        Color o;
        for (size_t k = 0; k < 4; k++) o[k] = std::clamp(r[k], std::min(b[k], c[k]), std::max(b[k], c[k]));
        return o;
    };
    const auto choose = [](float e1, float e2) { const float a = 1 / (e1 * e1 * e1 + 1e-5f), b = 1 / (e2 * e2 * e2 + 1e-5f); return a / (a + b); };
    // Les points connus sont posés aux rangs pairs ; le décalage d'un quart de point est rattrapé à la fin.
    Image grid(s.w * 2, s.h * 2, s.wx, s.wy);
    for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w; x++) grid.at(x * 2, y * 2) = s(x, y);
    for (int y = 0; y < s.h; y++) // centres : entre quatre points
        for (int x = 0; x < s.w; x++) {
            float down = 0, up = 0; // écarts le long de chaque diagonale
            for (int j = -1; j <= 1; j++)
                for (int i = -1; i <= 1; i++) down += gap(s(x + i, y + j), s(x + i + 1, y + j + 1)), up += gap(s(x + i + 1, y + j), s(x + i, y + j + 1));
            const Color a = four(s(x - 1, y - 1), s(x, y), s(x + 1, y + 1), s(x + 2, y + 2)), b = four(s(x + 2, y - 1), s(x + 1, y), s(x, y + 1), s(x - 1, y + 2));
            grid.at(x * 2 + 1, y * 2 + 1) = mix(b, a, choose(down, up));
        }
    const auto known = [&](int x, int y) -> const Color& { // hors image sans répétition : le point connu le plus proche
        if (!s.wx) x = x < 0 ? x + 2 * ((1 - x) / 2) : x >= grid.w ? x - 2 * ((x - grid.w + 2) / 2) : x;
        if (!s.wy) y = y < 0 ? y + 2 * ((1 - y) / 2) : y >= grid.h ? y - 2 * ((y - grid.h + 2) / 2) : y;
        return grid(x, y);
    };
    Image full = grid;
    for (int y = 0; y < grid.h; y++)
        for (int x = (y + 1) & 1; x < grid.w; x += 2) {
            const Color &l = known(x - 1, y), &r = known(x + 1, y), &t = known(x, y - 1), &b = known(x, y + 1);
            const float across = gap(l, r) + 0.5f * (gap(known(x - 1, y - 2), known(x + 1, y - 2)) + gap(known(x - 1, y + 2), known(x + 1, y + 2)));
            const float along = gap(t, b) + 0.5f * (gap(known(x - 2, y - 1), known(x - 2, y + 1)) + gap(known(x + 2, y - 1), known(x + 2, y + 1)));
            full.at(x, y) = mix(four(known(x, y - 3), t, b, known(x, y + 3)), four(known(x - 3, y), l, r, known(x + 3, y)), choose(across, along));
        }
    for (int y = 0; y < out.h; y++) for (int x = 0; x < out.w; x++) out.at(x, y) = full.sample(float(x) - 0.5f, float(y) - 0.5f);
    return out;
}

// Contours resserrés : chaque point est repris un peu plus loin du centre du dégradé.
Image tighten(const Image& s, float reach, float amount) {
    std::vector<float> edge(s.px.size());
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++) edge[size_t(y) * size_t(s.w) + size_t(x)] = std::hypot(light(s(x + 1, y)) - light(s(x - 1, y)), light(s(x, y + 1)) - light(s(x, y - 1)));
    const auto e = [&](int x, int y) {
        x = s.wx ? (x + s.w) % s.w : std::clamp(x, 0, s.w - 1), y = s.wy ? (y + s.h) % s.h : std::clamp(y, 0, s.h - 1);
        return edge[size_t(y) * size_t(s.w) + size_t(x)];
    };
    Image out = s;
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++) {
            const float gx = e(x + 1, y) - e(x - 1, y), gy = e(x, y + 1) - e(x, y - 1), n = std::hypot(gx, gy);
            if (n < 0.003f) continue;
            const float step = std::min(1.f, n * 20) * reach;
            out.at(x, y) = mix(s(x, y), s.sample(float(x) - gx / n * step, float(y) - gy / n * step), amount);
        }
    return out;
}

// Rend à chaque point d'origine sa couleur moyenne, que les agrandissements successifs ont adoucie : le contraste ne se perd pas.
void restore(Image& big, const Image& small, int k, float amount) {
    for (int turn = 0; turn < 2; turn++) {
        Image lack = small;
        for (int y = 0; y < small.h; y++)
            for (int x = 0; x < small.w; x++) {
                Color sum{};
                for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) sum = sum + big.at(x * k + i, y * k + j);
                lack.at(x, y) = (small(x, y) + sum * (-1 / float(k * k))) * amount;
            }
        for (int y = 0; y < big.h; y++)
            for (int x = 0; x < big.w; x++) {
                Color& c = big.at(x, y);
                c = c + lack.sample((float(x) + 0.5f) / float(k) - 0.5f, (float(y) + 0.5f) / float(k) - 0.5f);
                c[3] = std::clamp(c[3], 0.f, 1.f);
                for (size_t i = 0; i < 3; i++) c[i] = std::clamp(c[i], 0.f, c[3]);
            }
    }
}

float noise(int x, int y, int seed) { // valeur fixe entre -1 et 1 : deux fabrications donnent le même pack
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(seed) * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return float((h ^ h >> 16) & 0xFFFF) / 32767.5f - 1;
}

// Grain des matières, proportionnel à ce que la texture d'origine montre déjà de relief : un aplat ou un dégradé reste lisse.
void grain(Image& big, const Image& small, int factor, int seed) {
    std::vector<float> rough(small.px.size());
    for (int y = 0; y < small.h; y++)
        for (int x = 0; x < small.w; x++) {
            float least = 9, sum = 0;
            for (const auto& [i, j] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) { const float g = gap(small(x, y), small(x + i, y + j)); least = std::min(least, g), sum += g; }
            rough[size_t(y) * size_t(small.w) + size_t(x)] = std::min(0.10f, (sum + least * 4) / 8); // un contour isolé compte peu
        }
    const auto level = [&](float x, float y) {
        const int ix = int(std::floor(x)), iy = int(std::floor(y));
        const auto r = [&](int i, int j) {
            i = small.wx ? (i + small.w) % small.w : std::clamp(i, 0, small.w - 1), j = small.wy ? (j + small.h) % small.h : std::clamp(j, 0, small.h - 1);
            return rough[size_t(j) * size_t(small.w) + size_t(i)];
        };
        const float tx = x - float(ix), ty = y - float(iy);
        return (r(ix, iy) * (1 - tx) + r(ix + 1, iy) * tx) * (1 - ty) + (r(ix, iy + 1) * (1 - tx) + r(ix + 1, iy + 1) * tx) * ty;
    };
    for (int y = 0; y < big.h; y++)
        for (int x = 0; x < big.w; x++) {
            Color& c = big.at(x, y);
            if (c[3] < 0.02f) continue;
            float value = 0, weight = 1;
            for (int cell = factor / 2; cell >= 1; cell /= 2, weight *= 0.75f) { // bruit doux, de plus en plus fin
                const int nx = big.w / cell, ny = big.h / cell, cx = x / cell, cy = y / cell;
                float tx = (float(x % cell) + 0.5f) / float(cell), ty = (float(y % cell) + 0.5f) / float(cell);
                tx = tx * tx * (3 - 2 * tx), ty = ty * ty * (3 - 2 * ty);
                const auto v = [&](int i, int j) { return noise(i % std::max(nx, 1), j % std::max(ny, 1), seed + cell); };
                value += weight * ((v(cx, cy) * (1 - tx) + v(cx + 1, cy) * tx) * (1 - ty) + (v(cx, cy + 1) * (1 - tx) + v(cx + 1, cy + 1) * tx) * ty);
            }
            const float k = 1 + value * 0.7f * level((float(x) + 0.5f) / float(factor) - 0.5f, (float(y) + 0.5f) / float(factor) - 0.5f);
            for (size_t i = 0; i < 3; i++) c[i] = std::min(c[i] * k, c[3]);
        }
}

} // namespace

Pixels enlarge(const Pixels& in, uint32_t factor, Shape shape) {
    Image small(int(in.w), int(in.h), false, false);
    for (size_t i = 0; i < small.px.size(); i++) {
        const uint8_t* p = &in.rgba[i * 4];
        const float a = float(p[3]) / 255;
        small.px[i] = {float(p[0]) / 255 * a, float(p[1]) / 255 * a, float(p[2]) / 255 * a, a};
    }
    small.wx = shape.repeat_x && joins(small, true), small.wy = shape.repeat_y && joins(small, false);
    small = smooth_steps(small);
    Image big = small;
    int k = 1;
    for (; k < int(factor); k *= 2) big = twice(big);
    restore(big, small, k, shape.drawing ? 1.f : 0.45f); // complète, elle ferait des filaments dans les matières bruitées
    // Une transition s'étale sur un point d'origine : la resserrer d'autant plus que l'agrandissement est fort.
    for (int pass = 0; pass < 2; pass++) big = tighten(big, float(k) * (shape.drawing ? 0.16f : 0.11f), shape.drawing ? 0.9f : 0.55f);
    if (shape.grain && !shape.drawing && k >= 4) grain(big, small, k, small.w * 31 + small.h);

    Pixels out{in.w * factor, in.h * factor, Bytes(size_t(in.w) * in.h * factor * factor * 4)};
    const float ratio = float(k) / float(factor);
    for (uint32_t y = 0; y < out.h; y++)
        for (uint32_t x = 0; x < out.w; x++) {
            Color c = k == int(factor) ? big(int(x), int(y)) : big.sample((float(x) + 0.5f) * ratio - 0.5f, (float(y) + 0.5f) * ratio - 0.5f);
            uint8_t* p = &out.rgba[(size_t(y) * out.w + x) * 4];
            const float a = std::clamp(c[3], 0.f, 1.f);
            if (a > 0.004f) for (size_t i = 0; i < 3; i++) p[i] = uint8_t(std::clamp(c[i] / a, 0.f, 1.f) * 255 + 0.5f);
            else std::copy_n(&in.rgba[(size_t(y / factor) * in.w + x / factor) * 4], 3, p); // le filtre du jeu mélange cette couleur au bord
            p[3] = uint8_t(a * 255 + 0.5f);
        }
    return out;
}

} // namespace ozld::mods
