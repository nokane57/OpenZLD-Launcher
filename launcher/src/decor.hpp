#pragma once
#include <cstdint>
#include <span>
#include <string_view>

namespace ozld::launcher {

// Une image de res/decor, inscrite dans le programme à la construction. Vide si elle n'y est pas : l'interface s'en passe.
std::span<const uint8_t> decor(std::string_view file);

} // namespace ozld::launcher
