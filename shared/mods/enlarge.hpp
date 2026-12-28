#pragma once
// Agrandissement des textures d'origine. Aucun détail n'est inventé à partir d'une autre image : les contours sont redessinés nets et
// continus, les paliers de couleur de la console adoucis, et les matières reçoivent un grain fin, invisible aux petits facteurs.
#include "dds.hpp"

namespace ozld::mods {

struct Shape {
    bool repeat_x = false, repeat_y = false; // les bords opposés se touchent dans le jeu
    bool drawing = false;                    // texte, icône : contours francs, sans grain
    bool grain = true;                       // grain fin sur les matières
};
Pixels enlarge(const Pixels& image, uint32_t factor, Shape shape);

} // namespace ozld::mods
