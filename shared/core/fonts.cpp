#include "fonts.hpp"
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <system_error>

namespace ozld {
namespace {
#ifdef _WIN32
fs::path find(std::string_view name) {
    const fs::path path = fs::path("C:/Windows/Fonts") / name;
    std::error_code error;
    return fs::is_regular_file(path, error) ? path : fs::path();
}
#else
// Chaque distribution a son rangement ; dans un Flatpak, celles du système sont sous /run/host.
std::map<std::string, fs::path> inventory() {
    std::map<std::string, fs::path> found;
    for (const char* folder : {"/usr/share/fonts", "/usr/local/share/fonts", "/run/host/fonts", "/run/host/local-fonts"}) {
        std::error_code error;
        fs::recursive_directory_iterator i(folder, fs::directory_options::skip_permission_denied | fs::directory_options::follow_directory_symlink, error);
        for (int n = 0; !error && i != fs::recursive_directory_iterator() && n < 20000; i.increment(error), n++)
            if (i.depth() > 8) i.disable_recursion_pending();
            else if (const auto kind = i->path().extension(); kind == ".ttf" || kind == ".otf") found.try_emplace(i->path().filename().string(), i->path());
    }
    return found;
}
fs::path find(std::string_view name) {
    static const auto all = inventory();
    const auto it = all.find(std::string(name));
    return it == all.end() ? fs::path() : it->second;
}
#endif
} // namespace

fs::path system_font(FontStyle style) {
    const auto first = [](std::initializer_list<std::string_view> names) {
        for (auto name : names) if (auto path = find(name); !path.empty()) return path;
        return fs::path();
    };
#ifdef _WIN32
    switch (style) {
        case FontStyle::Bold: return first({"seguisb.ttf", "segoeuib.ttf"});
        case FontStyle::Title: return first({"pala.ttf"});
        case FontStyle::Italic: return first({"palai.ttf"});
        default: return first({"segoeui.ttf"});
    }
#else
    switch (style) {
        case FontStyle::Bold: return first({"DejaVuSans-Bold.ttf", "NotoSans-Bold.ttf", "LiberationSans-Bold.ttf"});
        case FontStyle::Title: return first({"DejaVuSerif.ttf", "NotoSerif-Regular.ttf", "LiberationSerif-Regular.ttf"});
        case FontStyle::Italic: return first({"DejaVuSerif-Italic.ttf", "NotoSerif-Italic.ttf", "LiberationSerif-Italic.ttf", "DejaVuSerif.ttf"});
        default: return first({"DejaVuSans.ttf", "NotoSans-Regular.ttf", "LiberationSans-Regular.ttf"});
    }
#endif
}

} // namespace ozld
