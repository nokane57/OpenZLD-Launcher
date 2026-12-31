#include "decor.hpp"
#ifdef _WIN32
#include <string>
#include <windows.h>
#endif

namespace ozld::launcher {

#ifdef _WIN32
std::span<const uint8_t> decor(std::string_view file) {
    const HMODULE self = GetModuleHandleW(nullptr);
    std::wstring name = L"DECOR_" + std::wstring(file.begin(), file.end());
    for (wchar_t& c : name) if (c == L'.' || c == L'-') c = L'_'; // comme dans CMakeLists.txt
    const HRSRC found = FindResourceW(self, name.c_str(), MAKEINTRESOURCEW(10)); // RT_RCDATA
    const HGLOBAL data = found ? LoadResource(self, found) : nullptr;
    const void* at = data ? LockResource(data) : nullptr;
    return at ? std::span(static_cast<const uint8_t*>(at), SizeofResource(self, found)) : std::span<const uint8_t>();
}
#else
struct Embedded { const char* name; const uint8_t *begin, *end; };
extern const Embedded kDecor[]; // écrit par CMake, fini par un nom nul
std::span<const uint8_t> decor(std::string_view file) {
    for (const Embedded* e = kDecor; e->name; e++) if (file == e->name) return {e->begin, e->end};
    return {};
}
#endif

} // namespace ozld::launcher
