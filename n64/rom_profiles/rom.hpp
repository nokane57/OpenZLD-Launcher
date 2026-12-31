#pragma once
#include "bytes.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ozld::n64 {

enum class ByteOrder { Unknown, Z64, V64, N64 };
const char* name(ByteOrder order);

ByteOrder detect_byte_order(ByteView data);
// Convertit une copie en mémoire vers l'ordre z64 (big-endian). La source n'est jamais modifiée.
Bytes to_z64(Bytes data, ByteOrder from);

struct Header {
    uint32_t crc1, crc2;
    std::string title;
    std::string code; // ex. NZLP
    int revision;
};
Header read_header(ByteView z64);

// Somme de contrôle IPL3 pour la puce CIC 6105/7105 (utilisée par Ocarina of Time et Majora's Mask).
// Elle ne couvre que le premier Mio après 0x1000 ; seule l'empreinte complète prouve l'intégrité.
struct Crc { uint32_t crc1, crc2; };
std::optional<Crc> crc_6105(ByteView z64);

// Segment exécutable chargé à une adresse fixe.
struct CodeSegment {
    const char* name;
    int dma_index;
    uint32_t vram;
    uint32_t text_end; // début du microcode RSP, juste après le code CPU
};

// Branchement de ozld::native::<name>.
enum class HookKind {
    Replace,  // remplace la fonction
    Before,   // s'exécute juste avant elle
    Filter,   // s'exécute juste avant elle, et peut l'annuler en mettant 1 dans le registre 0, que le code traduit ne lit jamais
    Isolated, // la remplace seulement sans noyau (tests) ; le jeu garde son propre code
};
struct NativeHook {
    uint32_t address;
    const char* name;
    HookKind kind = HookKind::Replace;
};

// Instruction qui retire de la vie à un boss gardant la sienne hors de l'endroit commun à tous les personnages.
struct OwnLife {
    uint32_t address;
    uint8_t bytes; // taille du nombre
};

// Norme vidéo : elle fixe la cadence du jeu et l'horloge du son.
struct Video { uint32_t type, clock, rate; }; // osTvType, horloge en Hz, trames par seconde
constexpr Video kPal{0, 49656530, 50}, kNtsc{1, 48681812, 60};

struct PiDevice {
    uint32_t first_use, handle;
};

// Variables et points d'entrée du système d'exploitation d'origine (libultra).
struct System {
    uint32_t entry = 0, stack = 0; // établis par l'amorce de la cartouche
    uint32_t destroy_thread = 0;   // osDestroyThread
    uint32_t send_message = 0;     // osSendMesg
    uint32_t run_queue = 0, running_thread = 0, event_table = 0;
    uint32_t final_rom = 0, clock_rate = 0, vi_clock = 0;
    uint32_t vi_contexts = 0, vi_current = 0, vi_next = 0, vi_mode = 0;
    uint32_t vi_extend = 0; // lignes ajoutées en haut de l'image (osViExtendVStart)
    uint32_t pi_table = 0;
    PiDevice cart = {}, drive = {};
};

// Ce qui distingue les deux jeux, quelle que soit la version.
struct Game {
    const char* name;
    bool flash;             // sauvegarde en mémoire flash de 128 Kio, sinon en SRAM de 32 Kio
    uint32_t graphics_list; // première tâche graphique en attente dans l'ordonnanceur du jeu
    const char* save_mark;  // marque inscrite dans chaque partie enregistrée
    uint32_t life;          // vie d'un personnage, un octet ; les dégâts qu'il vient de recevoir sont dans l'octet suivant
};
extern const Game kOcarina, kMajora;

struct Profile {
    const char* id;
    const char* region; // USA / JAPAN / EUROPE
    const char* revision;
    bool gamecube;      // réédition GameCube, distincte des cartouches N64
    const char* md5;
    const char* sha1;
    // Les champs suivants ne sont renseignés que pour les versions réellement testées ici.
    const char* decompressed_md5 = nullptr;
    uint32_t dmadata = 0;
    CodeSegment boot = {};
    CodeSegment code = {};
    std::vector<NativeHook> native = {};
    uint32_t yaz0_decompress = 0; // void Yaz0_Decompress(uintptr_t rom, void* dst, size_t size), utilisée par les tests
    uint32_t overlay_load = 0;    // size_t Overlay_Load(vromStart, vromEnd, vramStart, vramEnd, ram), utilisée par les tests
    System system = {};
    CodeSegment n64dd = {}; // prise en charge du lecteur 64DD, cartouches seulement ; dma_index 0 : absent
    const Game* game = &kOcarina;
    std::vector<OwnLife> own_lives = {}; // King Dodongo, Barinade

    // Majora's Mask GameCube, bien qu'européenne, est une version 60 Hz : son code audio fixe la cadence à 60 sans regarder la norme
    // de la console, et le refus des consoles non européennes, présent sur les cartouches, y a été retiré.
    const Video& video() const { return std::string_view(region) == "EUROPE" && !(gamecube && game == &kMajora) ? kPal : kNtsc; }
    bool supported() const { return decompressed_md5 != nullptr; }
};

std::span<const Profile> profiles();
const Profile* find_profile_by_id(const std::string& id);

// Jeu reconnu par le SHA-1 de sa ROM, une fois dans l'ordre z64.
struct Identity {
    std::string game, region, revision;
    const Profile* profile = nullptr; // nul : reconnu, mais ce projet ne sait pas encore le traduire
    bool playable() const { return profile && profile->supported(); }
};
std::optional<Identity> identify(const std::string& sha1);

} // namespace ozld::n64
