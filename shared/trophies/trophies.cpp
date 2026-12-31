#include "trophies.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>

namespace ozld::trophies {
namespace {
using enum Grade;
constexpr Trophy kOcarina[] = {
    {kPlatinum, "Maître d'Hyrule", "Gagner tous les autres trophées.", Platinum, false},
    // Histoire
    {"epee_kokiri", "Le garçon sans fée", "Trouver l'épée Kokiri.", Bronze, false},
    {"emeraude", "L'adieu de l'Arbre Mojo", "Recevoir l'émeraude Kokiri.", Bronze, false},
    {"rubis", "Frère des Gorons", "Recevoir le rubis Goron.", Bronze, false},
    {"saphir", "La promesse de Ruto", "Recevoir le saphir Zora.", Bronze, false},
    {"ocarina_temps", "L'ocarina du Temps", "Retrouver l'ocarina laissé par Zelda.", Bronze, false},
    {"lumiere", "Sept ans plus tard", "Recevoir le médaillon de la lumière.", Silver, false},
    {"excalibur", "La lame purificatrice", "Porter l'épée de légende.", Bronze, false},
    {"foret", "Le sage de la forêt", "Recevoir le médaillon de la forêt.", Silver, false},
    {"feu", "Le sage du feu", "Recevoir le médaillon du feu.", Silver, false},
    {"eau", "Le sage de l'eau", "Recevoir le médaillon de l'eau.", Silver, false},
    {"ombre", "Le sage de l'ombre", "Recevoir le médaillon de l'ombre.", Silver, false},
    {"esprit", "Le sage de l'esprit", "Recevoir le médaillon de l'esprit.", Silver, false},
    {"fleches_lumiere", "Le cadeau de Zelda", "Recevoir les flèches de lumière.", Silver, false},
    {"ganon", "La chute du tyran", "Vaincre Ganon et finir le jeu.", Gold, false},
    {kFast, "Plus vite que le Temps", "Finir le jeu en moins de 7 heures. Le temps passé en pause ne compte pas.", Gold, false},
    // Difficultés
    {"difficulte_facile", "Aventurier", "Finir le jeu en Facile.", Bronze, false},
    {"difficulte_normal", "Héros du temps", "Finir le jeu en Normal.", Silver, false},
    {"difficulte_difficile", "Héros légendaire", "Finir le jeu en Difficile. Ouvre le mode Hardcore.", Gold, false},
    {"difficulte_hardcore", "Héros ultime", "Finir le jeu en Hardcore.", Gold, false},
    // Musique
    {"chants_enfance", "Les airs d'autrefois", "Apprendre la berceuse de Zelda, les chants d'Epona, de Saria, du soleil, du temps et des tempêtes.", Silver, true},
    {"chants_voyage", "Voyager en musique", "Apprendre les six airs qui mènent aux temples.", Silver, true},
    // Quêtes secondaires
    {"epona", "Une amie pour toujours", "Quitter le ranch Lon Lon avec Epona.", Bronze, true},
    {"masque_verite", "Marchand de bonheur", "Obtenir le masque de vérité.", Silver, true},
    {"biggoron", "Le forgeron géant", "Terminer les échanges et recevoir l'épée de Biggoron.", Gold, true},
    {"skulltula_10", "La malédiction se lève", "Détruire 10 Skulltulas d'or.", Bronze, true},
    {"skulltula_50", "Chasseur d'araignées", "Détruire 50 Skulltulas d'or.", Silver, true},
    {"skulltula_100", "La maison est propre", "Détruire les 100 Skulltulas d'or.", Gold, true},
    {"coeurs", "Un cœur immense", "Porter la vie à 20 cœurs.", Gold, true},
    {"magie", "Le don de la Grande Fée", "Recevoir le pouvoir magique.", Bronze, true},
    {"magie_double", "Débordant de magie", "Doubler la jauge de magie.", Silver, true},
    {"defense_double", "Peau de pierre", "Recevoir la double défense.", Gold, true},
    {"sorts", "Les trois déesses", "Réunir le feu de Din, le vent de Farore et l'amour de Nayru.", Silver, true},
    {"fleche_feu", "Le soleil du lac", "Obtenir les flèches de feu.", Bronze, true},
    {"fleche_glace", "L'épreuve des Gerudos", "Obtenir les flèches de glace.", Silver, true},
    {"gerudo", "Un voleur parmi les voleuses", "Recevoir la carte Gerudo.", Bronze, true},
    {"pierre_agonie", "Des secrets qui tremblent", "Trouver la pierre de souffrance.", Bronze, true},
    {"grappin", "Toujours plus loin", "Obtenir le super-grappin.", Bronze, true},
    {"marteau", "Le marteau des héros", "Obtenir la masse des titans.", Bronze, true},
    {"loupe", "L'œil de vérité", "Obtenir le monocle de vérité.", Bronze, true},
    {"bouteilles", "Collection de verre", "Posséder quatre bouteilles.", Silver, true},
    {"munitions", "Arsenal complet", "Avoir le plus grand carquois, le plus grand sac de bombes et le plus grand sac de graines.", Gold, true},
    {"bourse", "Riche comme un roi", "Obtenir la bourse de géant.", Silver, true},
    {"gants", "La force d'un sage", "Obtenir les gantelets d'or.", Silver, true},
    {"ecaille", "Le grand plongeon", "Obtenir l'écaille d'or.", Silver, true},
    {"tuniques", "Garde-robe d'Hyrule", "Posséder les tuniques Kokiri, Goron et Zora.", Bronze, true},
    {"bottes", "Bien chaussé", "Posséder les bottes de fer et les bottes de vol.", Bronze, true},
    {"bouclier_miroir", "Le reflet du désert", "Obtenir le bouclier miroir.", Bronze, true},
};
constexpr Trophy kMajora[] = {
    {kPlatinum, "Maître de Termina", "Gagner tous les autres trophées.", Platinum, false},
    // Histoire
    {"mojo", "Un corps de bois", "Se réveiller dans la peau d'une peste Mojo.", Bronze, false},
    {"ocarina", "Repris à Skull Kid", "Retrouver l'ocarina du Temps.", Bronze, false},
    {"aube", "L'aube d'un premier jour", "Retrouver le chant du temps.", Bronze, false},
    {"guerison", "Apaiser une âme", "Apprendre le chant de l'apaisement et recevoir le masque Mojo.", Bronze, false},
    {"goron", "L'esprit de Darmani", "Recevoir le masque Goron.", Bronze, false},
    {"zora", "La dernière chanson de Mikau", "Recevoir le masque Zora.", Bronze, false},
    {"odolwa", "Le marais respire", "Vaincre Odolwa et recevoir son masque.", Silver, false},
    {"goht", "Le printemps revient", "Vaincre Goht et recevoir son masque.", Silver, false},
    {"gyorg", "La mer s'apaise", "Vaincre Gyorg et recevoir son masque.", Silver, false},
    {"skorn", "La vallée trouve le repos", "Vaincre Skorn et recevoir son masque.", Silver, false},
    {"chants_temples", "Quatre airs, quatre peuples", "Apprendre les quatre airs qui ouvrent les temples.", Silver, false},
    {"ordre", "L'appel des Géants", "Apprendre l'ode de l'ordre.", Silver, false},
    {"lune", "Un pré sur la Lune", "Atteindre la Lune avec les masques des quatre boss.", Silver, false},
    {"majora", "L'aube d'un nouveau jour", "Vaincre Majora et finir le jeu.", Gold, false},
    {kFast, "Avant que la Lune tombe", "Finir le jeu en moins de 7 heures. Le temps passé en pause ne compte pas.", Gold, false},
    // Difficultés
    {"difficulte_facile", "Aventurier", "Finir le jeu en Facile.", Bronze, false},
    {"difficulte_normal", "Héros du temps", "Finir le jeu en Normal.", Silver, false},
    {"difficulte_difficile", "Héros légendaire", "Finir le jeu en Difficile. Ouvre le mode Hardcore.", Gold, false},
    {"difficulte_hardcore", "Héros ultime", "Finir le jeu en Hardcore.", Gold, false},
    // Musique et voyage
    {"epona", "Retrouvailles au ranch", "Apprendre le chant d'Epona.", Bronze, true},
    {"envol", "Sur les ailes du hibou", "Apprendre le chant de l'envol.", Bronze, true},
    {"tempetes", "Les larmes d'un compositeur", "Apprendre le chant des tempêtes.", Bronze, true},
    {"hiboux", "Le tour de Termina", "Réveiller les dix statues de hibou.", Silver, true},
    // Quêtes secondaires
    {"carnet", "Membre des Bombers", "Recevoir le carnet des Bombers.", Bronze, true},
    {"couple", "Nous attendrons l'aube", "Réunir Anju et Kafei et recevoir le masque des amoureux.", Gold, true},
    {"masques_10", "Dix visages", "Posséder 10 masques.", Bronze, true},
    {"masques_20", "Vingt visages", "Posséder 20 masques.", Silver, true},
    {"masques_tous", "Le vendeur est comblé", "Posséder les 24 masques.", Gold, true},
    {"puissance", "Une force terrible", "Recevoir le masque de la puissance des Fées.", Gold, true},
    {"magie", "Le don de la Grande Fée", "Recevoir le pouvoir magique.", Bronze, true},
    {"magie_double", "Débordant de magie", "Doubler la jauge de magie.", Silver, true},
    {"defense_double", "Peau de pierre", "Recevoir la double défense.", Silver, true},
    {"epee_fee", "La lame des Fées", "Recevoir l'épée de la Grande Fée.", Silver, true},
    {"maison_marais", "La malédiction du marais", "Trouver les 30 Skulltulas d'or du marais.", Silver, true},
    {"maison_ocean", "La malédiction de l'océan", "Trouver les 30 Skulltulas d'or de l'océan.", Silver, true},
    {"coeurs", "Un cœur immense", "Porter la vie à 20 cœurs.", Gold, true},
    {"epee_doree", "Le chef-d'œuvre du forgeron", "Porter l'épée dorée.", Silver, true},
    {"bouclier_miroir", "Le visage dans le miroir", "Obtenir le bouclier miroir.", Bronze, true},
    {"arc", "L'arc des héros", "Obtenir l'arc.", Bronze, true},
    {"fleches", "Feu, glace et lumière", "Réunir les trois flèches magiques.", Silver, true},
    {"grappin", "Toujours plus loin", "Obtenir le grappin.", Bronze, true},
    {"loupe", "L'œil de vérité", "Obtenir le monocle de vérité.", Bronze, true},
    {"boite", "Souriez !", "Obtenir la boîte à images.", Bronze, true},
    {"baril", "Permis de tout casser", "Obtenir un baril de poudre.", Bronze, true},
    {"bouteilles", "Collection de verre", "Posséder six bouteilles.", Gold, true},
    {"munitions", "Arsenal complet", "Avoir le plus grand carquois et le plus grand sac de bombes.", Silver, true},
    {"bourse", "Riche comme un roi", "Obtenir la bourse de géant.", Silver, true},
};
constexpr Set kSets[] = {{"Ocarina of Time", "ocarina.cfg", kOcarina}, {"Majora's Mask", "majora.cfg", kMajora}};
} // namespace

const Set* find(const std::string& game) {
    const auto it = std::ranges::find_if(kSets, [&](const Set& s) { return game.find(s.game) != std::string::npos; });
    return it == std::end(kSets) ? nullptr : it;
}
const char* name(Grade grade) { return std::array{"Bronze", "Argent", "Or", "Platine"}[size_t(grade)]; }

Book::Book(fs::path path, const Set& set) : path_(std::move(path)), set_(set), values_(read_values(path_)) {}

std::string Book::date(const std::string& id) const {
    const auto it = values_.find("trophee." + id);
    return it == values_.end() ? "" : it->second.substr(0, 10);
}
size_t Book::won() const {
    return size_t(std::ranges::count_if(list(), [&](const Trophy& t) { return has(t.id); }));
}

bool Book::unlock(const std::string& id) {
    if (has(id) || std::ranges::none_of(list(), [&](const Trophy& t) { return t.id == id; })) return false;
    if (id == kPlatinum && won() + 1 < list().size()) return false;
    const auto now = std::chrono::current_zone()->to_local(std::chrono::system_clock::now());
    values_["trophee." + id] = std::format("{:%F}", std::chrono::year_month_day{std::chrono::floor<std::chrono::days>(now)});
    return changed_ = true;
}

double Book::time(const std::string& game) const {
    const auto it = values_.find("temps." + game);
    if (it == values_.end()) return -1;
    double v = -1;
    const auto r = std::from_chars(it->second.data(), it->second.data() + it->second.size(), v);
    return r.ec == std::errc() && std::isfinite(v) && v >= 0 ? v : -1;
}
void Book::set_time(const std::string& game, double seconds) {
    const std::string value = seconds < 0 ? "inconnu" : std::format("{:.1f}", seconds);
    if (auto& v = values_["temps." + game]; v != value) v = value, changed_ = true;
}
std::string Book::note(const std::string& key) const {
    const auto it = values_.find(key);
    return it == values_.end() ? "" : it->second;
}
void Book::set_note(const std::string& key, const std::string& value) {
    if (auto& v = values_[key]; v != value) v = value, changed_ = true;
}
std::vector<std::string> Book::finished(Level level) {
    std::vector<std::string> out;
    for (size_t i = level == Level::Normal ? 1 : 0; i <= size_t(level); i++) // Normal ne donne pas Facile : rien ne le demande
        if (const std::string id = trophy_of(Level(i)); unlock(id)) out.push_back(id);
    return out;
}
void Book::save() {
    if (!changed_) return;
    fs::create_directories(path_.parent_path());
    update_values(path_, values_);
    changed_ = false;
}

} // namespace ozld::trophies
