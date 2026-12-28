#pragma once
// Polices du système.
#include "platform.hpp"

namespace ozld {

enum class FontStyle { Plain, Bold, Title, Italic };
// Chemin de la première trouvée ; vide si aucune.
fs::path system_font(FontStyle style);

} // namespace ozld
