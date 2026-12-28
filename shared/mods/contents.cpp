#include "contents.hpp"
#include <algorithm>
#include <format>
#include <fstream>
#include <miniz/miniz.h>
#include <stdexcept>
#include <zstd.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ozld::mods {
namespace {
constexpr size_t kMaxFiles = 200'000;
constexpr uint64_t kMaxFile = 1ull << 30, kMaxTotal = 64ull << 30; // rien n'est extrait : la limite ne sert qu'à écarter les archives absurdes
constexpr int kStored = 0, kDeflate = 8, kZstd = 93;
}

std::string lower(std::string s) {
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string readable(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const auto at = [&](size_t k) { return i + k < s.size() ? uint8_t(s[i + k]) : uint8_t(0); };
        const uint8_t c = at(0);
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool ok = n != 0;
        for (size_t k = 1; ok && k < n; k++) ok = (at(k) & 0xC0) == 0x80;
        // Formes trop longues, moitiés de paires et au-delà de U+10FFFF : Windows refuse de les convertir.
        ok = ok && !(c == 0xE0 && at(1) < 0xA0) && !(c == 0xED && at(1) > 0x9F) && !(c == 0xF0 && at(1) < 0x90) && !(c == 0xF4 && at(1) > 0x8F);
        if (ok) out += s.substr(i, n), i += n;
        else out += '_', i++;
    }
    return out;
}

bool safe(const std::string& path) {
    if (path.empty() || path.size() > 200) return false;
    std::string part;
    for (size_t i = 0; i <= path.size(); i++) {
        const char c = i < path.size() ? path[i] : '/';
        if (c != '/' && c != '\\') {
            if (uint8_t(c) < 32 || std::string_view("<>:\"|?*").contains(c)) return false;
            part += c;
            continue;
        }
        if (part.empty()) { if (i == path.size()) break; return false; } // un dossier d'archive finit par « / »
        const std::string stem = lower(part.substr(0, part.find('.')));
        const bool port = stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) && std::isdigit(uint8_t(stem[3]));
        if (part.back() == '.' || part.back() == ' ' || port || stem == "con" || stem == "conin$" || stem == "conout$" || stem == "nul" || stem == "aux" || stem == "prn") return false; // « . » et « .. » compris
        part.clear();
    }
    return true;
}

struct Contents::View {
    const uint8_t* data = nullptr;
    uint64_t size = 0;
#ifdef _WIN32
    HANDLE file = INVALID_HANDLE_VALUE, map = nullptr;
    explicit View(const fs::path& p) {
        // Pas de partage en écriture : le fichier ne peut pas changer pendant la lecture.
        file = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        LARGE_INTEGER n{};
        if (file == INVALID_HANDLE_VALUE || !GetFileSizeEx(file, &n) || n.QuadPart <= 0) return;
        map = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
        if (map) data = static_cast<const uint8_t*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0));
        if (data) size = uint64_t(n.QuadPart);
    }
    ~View() {
        if (data) UnmapViewOfFile(data);
        if (map) CloseHandle(map);
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    }
#else
    explicit View(const fs::path& p) {
        const int f = open(p.c_str(), O_RDONLY);
        struct stat s{};
        if (f >= 0 && !fstat(f, &s) && s.st_size > 0)
            if (void* m = mmap(nullptr, size_t(s.st_size), PROT_READ, MAP_PRIVATE, f, 0); m != MAP_FAILED) data = static_cast<const uint8_t*>(m), size = uint64_t(s.st_size);
        if (f >= 0) close(f);
    }
    ~View() { if (data) munmap(const_cast<uint8_t*>(data), size_t(size)); }
#endif
    View(const View&) = delete;
};

Contents::Contents(const fs::path& path) : path_(path) {
    uint64_t total = 0;
    const auto add = [&](File f) {
        if (files_.size() >= kMaxFiles) throw std::runtime_error("trop de fichiers");
        if (f.size > kMaxFile || (total += f.size) > kMaxTotal) throw std::runtime_error("trop gros : " + readable(f.name));
        files_.push_back(std::move(f));
    };
    if (fs::is_directory(path)) {
        for (auto& f : fs::recursive_directory_iterator(path))
            if (f.is_symlink()) throw std::runtime_error("lien au lieu d'un fichier : " + readable(utf8(f.path().filename()))); // RT64 le suivrait sans que rien n'ait été contrôlé
            else if (f.is_regular_file()) {
                std::string name = utf8(f.path().lexically_relative(path));
                std::ranges::replace(name, '\\', '/');
                add({name, f.file_size()});
            }
    } else {
        view_ = std::make_shared<View>(path);
        mz_zip_archive zip{};
        if (!view_->data || !mz_zip_reader_init_mem(&zip, view_->data, size_t(view_->size), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY)) throw std::runtime_error("archive illisible");
        const std::unique_ptr<mz_zip_archive, void (*)(mz_zip_archive*)> end(&zip, [](mz_zip_archive* z) { mz_zip_reader_end(z); });
        for (uint32_t i = 0; i < zip.m_total_files; i++) {
            mz_zip_archive_file_stat s;
            if (!mz_zip_reader_file_stat(&zip, i, &s)) throw std::runtime_error("archive abîmée");
            if (s.m_is_directory) continue;
            std::string name = s.m_filename;
            std::ranges::replace(name, '\\', '/');
            const auto bad = [&](const char* why) { throw std::runtime_error(std::string(why) + " : " + readable(name)); };
            if (!safe(name)) bad("chemin interdit dans l'archive");
            if (s.m_is_encrypted) bad("fichier protégé par mot de passe");
            if (s.m_method != kStored && s.m_method != kDeflate && s.m_method != kZstd) bad("compression non prise en charge");
            // La place réelle des données est dans l'en-tête du fichier, que RT64 suit sans regarder s'il sort de l'archive.
            const uint64_t head = s.m_local_header_ofs, all = view_->size;
            if (all < 30 || head > all - 30) bad("archive abîmée");
            const uint8_t* h = view_->data + head;
            const uint64_t at = head + 30 + (h[26] | h[27] << 8) + (h[28] | h[29] << 8);
            if (std::string_view(reinterpret_cast<const char*>(h), 4) != "PK\x03\x04" || at > all || s.m_comp_size > all - at) bad("archive abîmée");
            if (s.m_method == kStored && s.m_comp_size != s.m_uncomp_size) bad("archive abîmée");
            add({name, s.m_uncomp_size, at, s.m_comp_size, s.m_crc32, int(s.m_method)});
        }
    }
    std::ranges::sort(files_, {}, &File::name);
    if (const auto twice = std::ranges::adjacent_find(files_, {}, &File::name); twice != files_.end()) throw std::runtime_error("fichier en double dans l'archive : " + readable(twice->name));
}

const Contents::File* Contents::find(const std::string& name) const {
    const auto i = std::ranges::lower_bound(files_, name, {}, &File::name);
    return i != files_.end() && i->name == name ? &*i : nullptr;
}

Bytes Contents::read(const File& f, uint64_t limit) const {
    const auto fail = [&] { throw std::runtime_error("fichier abîmé : " + readable(f.name)); };
    Bytes out(size_t(std::min(limit, f.size)));
    const bool whole = out.size() == f.size;
    if (!view_) {
        std::ifstream in(path_ / from_utf8(f.name), std::ios::binary);
        if (!in.read(reinterpret_cast<char*>(out.data()), std::streamsize(out.size()))) fail();
        return out;
    }
    const uint8_t* from = view_->data + f.at;
    if (f.method == kStored) std::copy_n(from, out.size(), out.begin());
    else if (f.method == kDeflate) {
        const auto state = std::make_unique<tinfl_decompressor>();
        tinfl_init(state.get());
        size_t in = size_t(f.packed), done = out.size();
        uint8_t none = 0, *to = out.empty() ? &none : out.data();
        const tinfl_status s = tinfl_decompress(state.get(), from, &in, to, to, &done, TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        if (done != out.size() || (whole ? s != TINFL_STATUS_DONE : s != TINFL_STATUS_DONE && s != TINFL_STATUS_HAS_MORE_OUTPUT)) fail();
    } else {
        const std::unique_ptr<ZSTD_DStream, size_t (*)(ZSTD_DStream*)> stream(ZSTD_createDStream(), ZSTD_freeDStream);
        ZSTD_DCtx_setParameter(stream.get(), ZSTD_d_windowLogMax, 27); // 128 Mo de mémoire au plus
        ZSTD_inBuffer in{from, size_t(f.packed), 0};
        uint8_t extra = 0; // un octet de trop trahit une taille annoncée fausse
        ZSTD_outBuffer to{out.data(), out.size(), 0}, over{&extra, 1, 0};
        size_t left = 1;
        for (size_t before = ~size_t(0); left && to.pos < to.size && before != in.pos + to.pos;) {
            before = in.pos + to.pos;
            if (ZSTD_isError(left = ZSTD_decompressStream(stream.get(), &to, &in))) fail();
        }
        if (whole && left && (ZSTD_isError(left = ZSTD_decompressStream(stream.get(), &over, &in)) || left || over.pos)) fail();
        if (to.pos != to.size) fail();
    }
    if (whole && mz_crc32(MZ_CRC32_INIT, out.data(), out.size()) != f.crc) fail();
    return out;
}

} // namespace ozld::mods
