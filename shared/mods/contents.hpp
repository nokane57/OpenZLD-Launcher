#pragma once
// Ce que contient un mod ou un pack : un dossier, ou une archive .zip / .rtz lue sur place, sans rien extraire sur le disque.
// RT64 relit ensuite la même archive en faisant confiance à ses en-têtes : tout ce qu'il croira est contrôlé ici, à l'ouverture.
#include "platform.hpp"
#include <memory>

namespace ozld::mods {

class Contents {
public:
    struct File {
        std::string name; // tel quel dans l'archive, « / » entre les dossiers
        uint64_t size = 0;
        uint64_t at = 0, packed = 0; // archive : place et taille des données
        uint32_t crc = 0;
        int method = 0;
    };
    explicit Contents(const fs::path& path); // lève une erreur si l'archive est abîmée ou piégée

    const std::vector<File>& files() const { return files_; } // triés par nom, sans les dossiers
    const File* find(const std::string& name) const;
    // Les `limit` premiers octets. Un fichier lu en entier est vérifié (taille et somme de contrôle).
    Bytes read(const File& file, uint64_t limit = ~0ull) const;

private:
    struct View; // archive ouverte en mémoire
    fs::path path_;
    std::shared_ptr<View> view_; // vide pour un dossier
    std::vector<File> files_;
};

std::string lower(std::string s);
// L'UTF-8 correct ne change pas ; tout autre octet devient « _ ».
std::string readable(const std::string& s);
// Chemin venu d'un mod : relatif, sans remontée, lecteur, flux NTFS ni nom réservé par Windows.
bool safe(const std::string& path);

} // namespace ozld::mods
