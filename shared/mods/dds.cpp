#include "dds.hpp"
#include <algorithm>
#include <cmath>

namespace ozld::mods {

Pixels halve(const Pixels& in) {
    Pixels out{std::max(1u, in.w / 2), std::max(1u, in.h / 2), {}};
    out.rgba.resize(size_t(out.w) * out.h * 4);
    for (uint32_t y = 0; y < out.h; y++)
        for (uint32_t x = 0; x < out.w; x++) {
            uint32_t sum[3]{}, plain[3]{}, alpha = 0;
            for (uint32_t k = 0; k < 4; k++) {
                const uint8_t* p = &in.rgba[(size_t(std::min(y * 2 + (k >> 1), in.h - 1)) * in.w + std::min(x * 2 + (k & 1), in.w - 1)) * 4];
                for (int c = 0; c < 3; c++) sum[c] += p[c] * p[3], plain[c] += p[c];
                alpha += p[3];
            }
            uint8_t* o = &out.rgba[(size_t(y) * out.w + x) * 4];
            for (int c = 0; c < 3; c++) o[c] = uint8_t(alpha ? (sum[c] + alpha / 2) / alpha : (plain[c] + 2) / 4);
            o[3] = uint8_t((alpha + 2) / 4);
        }
    return out;
}

namespace {

// Bloc BC7 en mode 6 : une seule droite de couleurs, opacité comprise, et 16 positions sur cette droite. Suffisant pour des images douces.
void block(const uint8_t (&px)[16][4], uint8_t* out) {
    float mean[4]{}, axis[4]{1, 1, 1, 0.5f}, spread[4][4]{};
    for (auto& p : px) for (int c = 0; c < 4; c++) mean[c] += float(p[c]) / 16;
    for (auto& p : px) for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) spread[i][j] += (float(p[i]) - mean[i]) * (float(p[j]) - mean[j]);
    for (int turn = 0; turn < 6; turn++) { // direction de plus grande étendue
        float next[4]{}, top = 1e-9f;
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) next[i] += spread[i][j] * axis[j];
        for (float v : next) top = std::max(top, std::abs(v));
        if (top <= 1e-6f) break;
        for (int i = 0; i < 4; i++) axis[i] = next[i] / top;
    }
    float size = 1e-9f, low = 1e9f, high = -1e9f;
    for (float v : axis) size += v * v;
    for (auto& p : px) {
        float t = 0;
        for (int c = 0; c < 4; c++) t += (float(p[c]) - mean[c]) * axis[c] / size;
        low = std::min(low, t), high = std::max(high, t);
    }
    constexpr int kWeights[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    int ends[2][4], shared[2];
    for (int e = 0; e < 2; e++) {
        float best = 1e9f;
        for (int bit = 0; bit < 2; bit++) { // dernier bit commun aux quatre composantes
            int q[4];
            float error = 0;
            for (int c = 0; c < 4; c++) {
                const float v = mean[c] + axis[c] * (e ? high : low);
                q[c] = std::clamp(int(std::lround((v - float(bit)) / 2)), 0, 127);
                error += (float(q[c] * 2 + bit) - v) * (float(q[c] * 2 + bit) - v);
            }
            if (error < best) best = error, shared[e] = bit, std::copy_n(q, 4, ends[e]);
        }
    }
    float from[4], way[4], length = 1e-9f;
    for (int c = 0; c < 4; c++) from[c] = float(ends[0][c] * 2 + shared[0]), way[c] = float(ends[1][c] * 2 + shared[1]) - from[c], length += way[c] * way[c];
    int index[16];
    for (int i = 0; i < 16; i++) {
        float t = 0;
        for (int c = 0; c < 4; c++) t += (float(px[i][c]) - from[c]) * way[c];
        const float w = std::clamp(t / length, 0.f, 1.f) * 64;
        int k = std::clamp(int(w * 15 / 64 + 0.5f), 0, 15);
        for (int n : {k - 1, k + 1}) if (n >= 0 && n < 16 && std::abs(float(kWeights[n]) - w) < std::abs(float(kWeights[k]) - w)) k = n;
        index[i] = k;
    }
    if (index[0] > 7) { // le premier indice n'a que trois bits
        std::swap(ends[0], ends[1]), std::swap(shared[0], shared[1]);
        for (int& k : index) k = 15 - k;
    }
    uint64_t bits[2]{};
    int at = 0;
    const auto put = [&](uint32_t v, int n) { for (int i = 0; i < n; i++, at++) bits[at / 64] |= uint64_t(v >> i & 1) << at % 64; };
    put(1 << 6, 7);
    for (int c = 0; c < 4; c++) put(uint32_t(ends[0][c]), 7), put(uint32_t(ends[1][c]), 7);
    put(uint32_t(shared[0]), 1), put(uint32_t(shared[1]), 1);
    for (int i = 0; i < 16; i++) put(uint32_t(index[i]), i ? 4 : 3);
    for (int i = 0; i < 16; i++) out[i] = uint8_t(bits[i / 8] >> i % 8 * 8);
}

void append(Bytes& out, const Pixels& image, bool compressed) {
    if (!compressed) return void(out.insert(out.end(), image.rgba.begin(), image.rgba.end()));
    for (uint32_t y = 0; y < image.h; y += 4)
        for (uint32_t x = 0; x < image.w; x += 4) {
            uint8_t px[16][4];
            for (uint32_t i = 0; i < 16; i++) std::copy_n(&image.rgba[(size_t(std::min(y + i / 4, image.h - 1)) * image.w + std::min(x + i % 4, image.w - 1)) * 4], 4, px[i]);
            out.resize(out.size() + 16);
            block(px, &out[out.size() - 16]);
        }
}

void write(const fs::path& path, Pixels image, bool compressed) {
    uint32_t mips = 1;
    while (std::max(image.w, image.h) >> mips) mips++;
    Bytes out(148);
    const auto put = [&](size_t at, uint32_t v) { for (int i = 0; i < 4; i++) out[at + size_t(i)] = uint8_t(v >> 8 * i); };
    put(0, 0x20534444), put(4, 124), put(8, compressed ? 0xA1007 : 0x2100F), put(12, image.h), put(16, image.w), put(20, compressed ? image.w * image.h : image.w * 4), put(28, mips);
    put(76, 32), put(80, 4), put(84, 0x30315844), put(108, 0x401008), put(128, compressed ? 98 : 28), put(132, 3), put(140, 1); // DX10, BC7 ou R8G8B8A8, 2D
    for (uint32_t m = 0; m < mips; m++) {
        append(out, image, compressed);
        if (m + 1 < mips) image = halve(image);
    }
    write_file(path, out);
}

} // namespace

void write_dds(const fs::path& path, Pixels image) { write(path, std::move(image), false); }
void write_bc7(const fs::path& path, Pixels image) {
    const bool whole = image.w % 4 == 0 && image.h % 4 == 0;
    write(path, std::move(image), whole);
}

} // namespace ozld::mods
