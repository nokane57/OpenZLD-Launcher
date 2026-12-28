#include "materials.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace ozld::mods {
namespace {

float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }

struct Rgb { float r = 0, g = 0, b = 0; };
Rgb operator*(Rgb c, float k) { return {c.r * k, c.g * k, c.b * k}; }
Rgb operator+(Rgb a, Rgb b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
Rgb mix(Rgb a, Rgb b, float t) { return a * (1 - t) + b * t; }
float light(Rgb c) { return c.r * 0.3f + c.g * 0.59f + c.b * 0.11f; }

template <class T> struct Plane { // les bords se rejoignent si l'image se répète, sinon ils se prolongent
    int w = 0, h = 0;
    bool wx = true, wy = true;
    std::vector<T> px;
    Plane(int w_, int h_, bool x, bool y) : w(w_), h(h_), wx(x), wy(y), px(size_t(w_) * size_t(h_)) {}
    size_t place(int x, int y) const {
        if (unsigned(x) >= unsigned(w)) x = wx ? (x % w + w) % w : std::clamp(x, 0, w - 1);
        if (unsigned(y) >= unsigned(h)) y = wy ? (y % h + h) % h : std::clamp(y, 0, h - 1);
        return size_t(y) * size_t(w) + size_t(x);
    }
    T& at(int x, int y) { return px[place(x, y)]; }
    const T& at(int x, int y) const { return px[place(x, y)]; }
    T sample(float x, float y) const {
        const int ix = int(std::floor(x)), iy = int(std::floor(y));
        const float tx = x - float(ix), ty = y - float(iy);
        return (at(ix, iy) * (1 - tx) + at(ix + 1, iy) * tx) * (1 - ty) + (at(ix, iy + 1) * (1 - tx) + at(ix + 1, iy + 1) * tx) * ty;
    }
};

// Moyenne glissante, deux passes dans chaque sens.
template <class T> Plane<T> blur(Plane<T> in, int radius) {
    if (radius < 1) return in;
    Plane<T> out = in;
    for (int pass = 0; pass < 4; pass++) {
        const bool across = pass % 2 == 0;
        const int lines = across ? in.h : in.w, length = across ? in.w : in.h;
        for (int l = 0; l < lines; l++) {
            const auto get = [&](int i) -> const T& { return across ? in.at(i, l) : in.at(l, i); };
            T sum{};
            for (int i = -radius; i <= radius; i++) sum = sum + get(i);
            for (int i = 0; i < length; i++) {
                (across ? out.at(i, l) : out.at(l, i)) = sum * (1.f / float(radius * 2 + 1));
                sum = sum + get(i + radius + 1) + get(i - radius) * -1.f;
            }
        }
        std::swap(in, out);
    }
    return in;
}

uint32_t scramble(int x, int y, uint32_t seed) {
    uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + seed * 2246822519u;
    h = (h ^ h >> 13) * 1274126177u;
    return h ^ h >> 16;
}
float unit(uint32_t h) { return float(h & 0xFFFF) / 65536; }

// Bruits répétables, mesurés en points d'origine : le dessin ne dépend pas de l'agrandissement, ni du contenu de l'image. C'est ce qui
// raccorde deux textures de même taille posées côte à côte.
struct Noise {
    float w, h; // taille de l'image d'origine
    uint32_t seed;
    float gradient(float x, float y, float cx, float cy, uint32_t s) const { // cx, cy : taille d'une cellule
        const int nx = std::max(1, int(std::lround(w / cx))), ny = std::max(1, int(std::lround(h / cy)));
        x *= float(nx) / w, y *= float(ny) / h;
        const int ix = int(std::floor(x)), iy = int(std::floor(y));
        const float fx = x - float(ix), fy = y - float(iy), u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
        const auto g = [&](int i, int j) {
            static constexpr float kDirections[8][2] = {{1, 0}, {.7071f, .7071f}, {0, 1}, {-.7071f, .7071f}, {-1, 0}, {-.7071f, -.7071f}, {0, -1}, {.7071f, -.7071f}};
            const auto& d = kDirections[scramble(((ix + i) % nx + nx) % nx, ((iy + j) % ny + ny) % ny, seed + s) & 7];
            return d[0] * (fx - float(i)) + d[1] * (fy - float(j));
        };
        return std::lerp(std::lerp(g(0, 0), g(1, 0), u), std::lerp(g(0, 1), g(1, 1), u), v) * 1.5f;
    }
    float sum(float x, float y, float cx, float cy, int octaves, uint32_t s) const {
        float out = 0, k = 0.5f;
        for (int i = 0; i < octaves; i++, k *= 0.5f, cx *= 0.5f, cy *= 0.5f) out += gradient(x, y, cx, cy, s + uint32_t(i)) * k;
        return out;
    }
    struct Cell { float near, edge, tint; }; // distance au centre le plus proche, distance à la frontière, valeur propre à la cellule
    Cell cells(float x, float y, float size, uint32_t s) const {
        const int nx = std::max(2, int(std::lround(w / size))), ny = std::max(2, int(std::lround(h / size)));
        x *= float(nx) / w, y *= float(ny) / h;
        const int ix = int(std::floor(x)), iy = int(std::floor(y));
        float a = 9, b = 9, tint = 0;
        for (int j = -1; j <= 1; j++)
            for (int i = -1; i <= 1; i++) {
                const uint32_t r = scramble(((ix + i) % nx + nx) % nx, ((iy + j) % ny + ny) % ny, seed + s);
                const float d = std::hypot(float(ix + i) + 0.1f + 0.8f * unit(r) - x, float(iy + j) + 0.1f + 0.8f * unit(r >> 8) - y);
                if (d < a) b = a, a = d, tint = unit(r >> 15);
                else b = std::min(b, d);
            }
        return {a, b - a, tint};
    }
};

struct Look {
    float keep;   // part des petits contrastes de l'image d'origine qui reste peinte ; le reste devient du relief
    float raise;  // relief tiré de l'image d'origine
    float depth;  // force de l'éclairage du relief
    float hollow; // assombrissement des creux
    float warp;   // ampleur, en points d'origine, de l'irrégularité donnée aux contours flous de l'image agrandie
};
Look look(Material m) {
    switch (m) {
    case Material::Rock: return {0.6f, 1.6f, 0.62f, 0.85f, 0.9f};
    case Material::Stone: case Material::Mossy: return {0.95f, 1.9f, 0.55f, 0.75f, 0.22f};
    case Material::Dirt: return {0.65f, 0.9f, 0.6f, 0.7f, 0.9f};
    case Material::Sand: return {0.8f, 1.2f, 0.35f, 0.3f, 0.4f};
    case Material::WoodDown: case Material::WoodAcross: return {0.9f, 1.2f, 0.5f, 0.6f, 0.08f};
    case Material::Bark: return {0.7f, 1.6f, 0.6f, 0.95f, 0.8f};
    case Material::Metal: return {0.95f, 1.3f, 0.45f, 0.4f, 0.2f};
    case Material::Cloth: return {0.95f, 0.5f, 0.3f, 0.3f, 0};
    default: return {1, 0, 0, 0, 0};
    }
}

struct Point { float height, tone; }; // relief en points d'origine ; tone : variation de clarté

Point surface(Material m, const Noise& n, float x, float y) {
    switch (m) {
    case Material::Rock: {
        const float wx = x + n.sum(x, y, 8, 8, 3, 1) * 3, wy = y + n.sum(x, y, 8, 8, 3, 11) * 3;
        const auto big = n.cells(wx, wy, 7, 21), small = n.cells(wx * 1.0f, wy, 2.6f, 22);
        const float ridge = 1 - std::abs(n.sum(wx, wy, 6, 6, 5, 31)) * 3.2f, crack = smooth(0.07f, 0, big.edge) * smooth(0.3f, 0.7f, big.tint), chip = smooth(0.14f, 0, small.edge) * smooth(0.35f, 0.7f, big.tint);
        return {(big.tint - 0.5f) * 0.5f + ridge * 0.45f + n.sum(x, y, 3, 3, 6, 41) * 0.9f - crack * 0.42f - chip * 0.22f,
                (big.tint - 0.5f) * 0.16f + n.sum(x, y, 10, 10, 4, 51) * 0.35f - crack * 0.14f - chip * 0.07f + n.sum(x, y, 0.5f, 0.5f, 2, 61) * 0.16f};
    }
    case Material::Stone: case Material::Mossy: {
        const float wx = x + n.sum(x, y, 5, 5, 3, 1) * 2.4f, wy = y + n.sum(x, y, 5, 5, 3, 11) * 2.4f;
        const auto vein = n.cells(wx, wy, 11, 21), pit = n.cells(x, y, 1.1f, 23);
        const float crack = smooth(0.035f, 0, vein.edge) * smooth(0.4f, 0.75f, vein.tint), hole = pit.tint > 0.62f ? smooth(0.32f, 0.12f, pit.near) : 0;
        return {n.sum(x, y, 4, 4, 6, 31) * 1.05f - crack * 0.6f - hole * 0.22f,
                n.sum(x, y, 7, 7, 4, 41) * 0.34f - crack * 0.35f - hole * 0.14f + n.sum(x, y, 0.4f, 0.4f, 2, 51) * 0.2f};
    }
    case Material::Dirt: {
        const auto big = n.cells(x + n.gradient(x, y, 1, 1, 71) * 0.3f, y, 2.4f, 21), small = n.cells(x, y, 0.9f, 22);
        const float r = 0.18f + 0.3f * big.tint, stone = big.tint > 0.45f ? std::sqrt(std::max(0.f, 1 - big.near * big.near / (r * r))) : 0;
        const float q = 0.34f * small.tint, bit = small.tint > 0.5f ? std::sqrt(std::max(0.f, 1 - small.near * small.near / (q * q))) : 0;
        return {n.sum(x, y, 5, 5, 6, 31) * 0.9f + stone * 0.55f + bit * 0.16f,
                n.sum(x, y, 6, 6, 4, 41) * 0.4f + (stone > 0 ? (big.tint - 0.6f) * 0.55f : 0) + (bit > 0 ? (small.tint - 0.72f) * 0.6f : 0) + n.sum(x, y, 0.3f, 0.3f, 2, 51) * 0.3f};
    }
    case Material::Sand: return {n.sum(x, y, 6, 6, 5, 31) * 0.5f + n.sum(x, y, 0.35f, 0.35f, 2, 41) * 0.08f, n.sum(x, y, 0.25f, 0.25f, 2, 51) * 0.34f + n.sum(x, y, 8, 8, 3, 61) * 0.14f};
    case Material::WoodAcross: case Material::WoodDown: {
        const bool down = m == Material::WoodDown; // u : en travers des fibres ; v : le long
        const auto fibre = [&](float cu, float cv, int octaves, uint32_t s, float bend) {
            return down ? n.sum(x + bend, y, cu, cv, octaves, s) : n.sum(x, y + bend, cv, cu, octaves, s);
        };
        const float bend = fibre(6, 12, 3, 1, 0) * 1.6f;
        const float ring = fibre(2.2f, 24, 3, 21, bend), line = 1 - std::abs(fibre(1.1f, 14, 2, 31, bend)) * 5, thread = fibre(0.28f, 5, 3, 41, bend * 0.6f);
        const float split = smooth(0.72f, 1, line);
        return {ring * 0.35f - split * 0.38f + thread * 0.16f, ring * 0.55f - split * 0.3f + thread * 0.75f};
    }
    case Material::Bark: {
        const float bend = n.sum(x, y, 8, 10, 4, 1) * 4;
        const float ridge = 1 - std::abs(n.gradient(x + bend, y, 4, 13, 21)) * 2.4f, fine = 1 - std::abs(n.gradient(x + bend * 1.3f, y, 1.5f, 5, 31)) * 2.2f;
        const float deep = smooth(0.5f, 1, ridge), thin = smooth(0.5f, 1, fine);
        return {-deep * 1.3f - thin * 0.45f + n.sum(x + bend, y, 1.4f, 3, 6, 41) * 0.8f, -deep * 0.45f - thin * 0.2f + n.sum(x, y, 5, 7, 5, 51) * 0.5f};
    }
    case Material::Metal: {
        const float rust = smooth(0.02f, 0.3f, n.sum(x, y, 6, 6, 5, 21)), scratch = smooth(0.8f, 1, 1 - std::abs(n.sum(x, y, 9, 0.5f, 2, 31)) * 6);
        return {n.sum(x, y, 5, 5, 4, 41) * 0.3f + rust * n.sum(x, y, 1, 1, 4, 51) * 0.35f, n.sum(x, y, 7, 0.2f, 2, 61) * 0.25f + scratch * 0.14f - rust * 0.16f};
    }
    case Material::Cloth: {
        const float a = std::sin(x * 4 * std::numbers::pi_v<float>), b = std::sin(y * 4 * std::numbers::pi_v<float>);
        return {std::max(a * a, b * b) * 0.1f + n.sum(x, y, 6, 6, 3, 21) * 0.4f, (a * b) * 0.12f + n.sum(x, y, 0.6f, 0.6f, 3, 31) * 0.2f};
    }
    default: return {0, 0};
    }
}

using Colors = Plane<Rgb>;

// Brins d'herbe, du plus sombre dessous au plus clair dessus. Chaque brin prend la couleur de l'image d'origine à sa racine.
void grass(Colors& out, const Colors& soil, const Noise& n, float k) {
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = soil.px[i] * 0.42f;
    const int count = int(n.w * n.h * 15);
    for (int i = 0; i < count; i++) {
        const uint32_t a = scramble(i, 1, n.seed), b = scramble(i, 2, n.seed), c = scramble(i, 3, n.seed);
        const float depth = float(i) / float(count);
        float x = unit(a) * n.w * k, y = unit(a >> 16) * n.h * k;
        const Rgb root = soil.at(int(x), int(y));
        const float vary = (unit(b) - 0.5f) * 0.5f + n.sum(x / k, y / k, 7, 7, 3, 81) * 0.7f, dry = unit(b >> 9) < 0.1f ? 0.35f : 0.f;
        const Rgb hue = mix({root.r * (1 + vary * 0.55f), root.g * (1 + vary * 0.4f), root.b * (1 + vary * 0.1f)}, {root.g * 1.2f, root.g * 1.02f, root.b}, dry);
        const float length = (0.9f + 1.7f * unit(c)) * k, width = (0.07f + 0.09f * unit(c >> 8)) * k, bend = (unit(c >> 13) - 0.5f) * 1.7f;
        float angle = unit(b >> 16) * 2 * std::numbers::pi_v<float>;
        const int steps = std::max(3, int(length * 1.3f));
        const float shade = 0.62f + 0.78f * depth;
        for (int s = 0; s < steps; s++) {
            const float t = float(s) / float(steps), dir = angle + bend * t, r = std::max(0.42f, width * (1 - t * t));
            const float dx = std::cos(dir), dy = std::sin(dir);
            x += dx * length / float(steps), y += dy * length / float(steps);
            for (int py = int(std::floor(y - r)); py <= int(y + r + 1); py++)
                for (int px = int(std::floor(x - r)); px <= int(x + r + 1); px++) {
                    const float cover = std::clamp(r + 0.5f - std::hypot(float(px) - x, float(py) - y), 0.f, 1.f);
                    if (cover <= 0) continue;
                    const float side = ((float(px) - x) * -dy + (float(py) - y) * dx) / std::max(r, 1.f);
                    const size_t at = size_t((py % out.h + out.h) % out.h) * size_t(out.w) + size_t((px % out.w + out.w) % out.w);
                    out.px[at] = mix(out.px[at], hue * (shade * (0.62f + 0.55f * t) * (1 + 0.22f * side)), cover);
                }
        }
    }
}

// Feuilles qui se chevauchent, avec nervure et ombre portée.
void leaves(Colors& out, const Colors& soil, const Noise& n, float k) {
    for (size_t i = 0; i < out.px.size(); i++) out.px[i] = soil.px[i] * 0.3f;
    const int count = int(n.w * n.h * 2.2f);
    for (int i = 0; i < count; i++) {
        const uint32_t a = scramble(i, 1, n.seed), b = scramble(i, 2, n.seed);
        const float depth = float(i) / float(count), cx = unit(a) * n.w * k, cy = unit(a >> 16) * n.h * k;
        const float length = (0.9f + 0.8f * unit(b)) * k, wide = length * (0.4f + 0.14f * unit(b >> 5)), turn = unit(b >> 16) * 2 * std::numbers::pi_v<float>;
        const Rgb hue = soil.at(int(cx), int(cy)) * ((0.55f + 0.85f * depth) * (0.8f + 0.4f * unit(b >> 11)));
        const float co = std::cos(turn), si = std::sin(turn);
        const int reach = int(length + 2);
        for (int j = -reach; j <= reach; j++)
            for (int l = -reach; l <= reach; l++) {
                const float s = (float(l) * co + float(j) * si) / length, t = (float(j) * co - float(l) * si) / wide;
                if (std::abs(s) >= 1) continue;
                const float edge = std::pow(1 - s * s, 0.75f) * (1 - 0.25f * s) - std::abs(t);
                const int px = int(cx) + l, py = int(cy) + j;
                const auto dot = [&](int qx, int qy) -> Rgb& { return out.px[size_t((qy % out.h + out.h) % out.h) * size_t(out.w) + size_t((qx % out.w + out.w) % out.w)]; };
                if (edge <= 0) { if (edge > -0.3f) dot(px + 1, py + 1) = dot(px + 1, py + 1) * 0.93f; continue; }
                const float vein = smooth(0.1f, 0, std::abs(t)) * 0.3f, half = t < 0 ? 1.14f : 0.86f;
                dot(px, py) = mix(dot(px, py), hue * (half * (0.85f + 0.25f * (s + 1) / 2) + vein), std::clamp(edge * wide, 0.f, 1.f));
            }
    }
}

} // namespace

Pixels dress(const Pixels& in, uint32_t factor, Shape shape, Material material) {
    if (material == Material::None) return enlarge(in, factor, shape);
    const uint32_t first = std::min(factor, 8u); // au-delà, l'image agrandie est lisse : l'interpoler suffit
    Shape plain = shape;
    plain.grain = false;
    const Pixels big = enlarge(in, first, plain);
    const int w = int(in.w * factor), h = int(in.h * factor);
    const float k = float(factor), ratio = float(first) / k;
    const Noise n{float(in.w), float(in.h), 7};

    Colors base(int(big.w), int(big.h), shape.repeat_x, shape.repeat_y);
    Plane<float> cover(base.w, base.h, shape.repeat_x, shape.repeat_y);
    for (size_t i = 0; i < base.px.size(); i++) base.px[i] = {float(big.rgba[i * 4]) / 255, float(big.rgba[i * 4 + 1]) / 255, float(big.rgba[i * 4 + 2]) / 255}, cover.px[i] = float(big.rgba[i * 4 + 3]) / 255;
    const Colors soft = blur(base, int(first)); // couleur sans les petits contrastes
    const auto from = [&](const auto& plane, int x, int y) { return plane.sample((float(x) + 0.5f) * ratio - 0.5f, (float(y) + 0.5f) * ratio - 0.5f); };

    const Look style = look(material);
    Colors out(w, h, shape.repeat_x, shape.repeat_y);
    const auto paint = [&](auto&& painter) {
        Colors soil(w, h, shape.repeat_x, shape.repeat_y);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) soil.at(x, y) = mix(from(soft, x, y), from(base, x, y), 0.6f);
        painter(out, soil, n, k);
    };
    if (material == Material::Grass) paint(grass);
    else if (material == Material::Leaves) paint(leaves);
    else {
        Plane<float> level(w, h, shape.repeat_x, shape.repeat_y), tone = level;
        Colors paintwork(w, h, shape.repeat_x, shape.repeat_y); // image d'origine aux contours cassés par le grain de la matière
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float u = (float(x) + 0.5f) / k, v = (float(y) + 0.5f) / k;
                const float ox = style.warp > 0 ? n.sum(u, v, 1.7f, 1.7f, 5, 101) * style.warp * 2 : 0, oy = style.warp > 0 ? n.sum(u, v, 1.7f, 1.7f, 5, 131) * style.warp * 2 : 0;
                paintwork.at(x, y) = base.sample((u + ox) * float(first) - 0.5f, (v + oy) * float(first) - 0.5f);
                const float around = light(from(soft, x, y)), here = light(paintwork.at(x, y));
                const float own = std::clamp((here - around) / (around + 0.06f), -0.8f, 0.8f); // joints et bords peints : creux et bosses
                const Point p = surface(material, n, u, v);
                level.at(x, y) = p.height + own * style.raise, tone.at(x, y) = p.tone;
            }
        const Plane<float> mean = blur(level, std::max(1, int(k * 0.8f)));
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float dx = (level.at(x + 1, y) - level.at(x - 1, y)) * k * 0.5f, dy = (level.at(x, y + 1) - level.at(x, y - 1)) * k * 0.5f;
                const float slope = (dx * 0.6f + dy * 0.8f) / std::sqrt(1 + (dx * dx + dy * dy) * 0.6f);
                const float lit = std::max(0.25f, 1 + style.depth * slope), deep = std::clamp(1 + style.hollow * (level.at(x, y) - mean.at(x, y)), 0.35f, 1.3f);
                Rgb c = mix(from(soft, x, y), paintwork.at(x, y), style.keep);
                const float warm = tone.at(x, y) * 0.12f; // les parties claires sont un peu plus chaudes
                c = {c.r * (1 + warm), c.g, c.b * (1 - warm)};
                out.at(x, y) = c * (lit * deep * std::max(0.3f, 1 + tone.at(x, y)));
            }
        if (material == Material::Mossy) {
            Colors lawn(w, h, shape.repeat_x, shape.repeat_y);
            std::swap(out, lawn);
            paint(grass);
            std::swap(out, lawn);
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    const Rgb c = mix(from(base, x, y), from(soft, x, y), 0.3f);
                    const float green = (c.g - std::max(c.r, c.b * 1.1f)) / (light(c) + 0.08f) + light(lawn.at(x, y)) * 0.12f;
                    out.at(x, y) = mix(out.at(x, y), lawn.at(x, y), smooth(0.08f, 0.16f, green));
                }
        }
    }

    // La clarté d'ensemble reste celle du jeu, sur de grandes zones : ni les ombres peintes ni les raccords ne changent.
    const Colors now = blur(out, std::max(1, int(k * 1.5f)));
    Pixels result{uint32_t(w), uint32_t(h), Bytes(size_t(w) * size_t(h) * 4)};
    const Colors target = blur(base, int(first) * 3 / 2);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const Rgb want = from(target, x, y), have = now.at(x, y);
            const float gain = std::clamp((light(want) + 0.01f) / (light(have) + 0.01f), 0.5f, 2.5f);
            const Rgb c = out.at(x, y) * gain;
            uint8_t* p = &result.rgba[(size_t(y) * size_t(w) + size_t(x)) * 4];
            p[0] = uint8_t(std::clamp(c.r, 0.f, 1.f) * 255 + 0.5f), p[1] = uint8_t(std::clamp(c.g, 0.f, 1.f) * 255 + 0.5f), p[2] = uint8_t(std::clamp(c.b, 0.f, 1.f) * 255 + 0.5f);
            p[3] = uint8_t(std::clamp(from(cover, x, y), 0.f, 1.f) * 255 + 0.5f);
        }
    return result;
}

} // namespace ozld::mods
