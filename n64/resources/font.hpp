#pragma once
#include "archive.hpp"

namespace ozld::n64 {

// Police des dialogues du jeu, lue dans la ROM et rendue sous forme de fichier TrueType : 16 niveaux de gris de 16x16 points
// deviennent des contours, nets à toute taille. Le résultat vient de la ROM : à garder sur le PC du joueur.
// Lève std::runtime_error si les lettres ne sont pas trouvées.
Bytes game_font(const Rom& rom);

} // namespace ozld::n64
