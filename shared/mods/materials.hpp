#pragma once
// Matières réalistes pour les murs et les sols : relief, fissures, brins d'herbe, fibres du bois. Tout est calculé ici, sans aucune image
// extérieure ; la texture d'origine donne les couleurs et la structure (joints des pierres, planches), et le décor reste reconnaissable.
#include "enlarge.hpp"

namespace ozld::mods {

enum class Material : char {
    None = '.', Grass = 'g', Dirt = 'd', Sand = 'a', Rock = 'r', Stone = 's', Mossy = 'h', // Mossy : pierre, et herbe là où l'image est verte
    WoodDown = 'v', WoodAcross = 'z', Bark = 'b', Leaves = 'f', Metal = 't', Cloth = 'c',
};
// L'image agrandie `factor` fois et recouverte de sa matière. Deux textures voisines de même taille se raccordent.
Pixels dress(const Pixels& image, uint32_t factor, Shape shape, Material material);

} // namespace ozld::mods
