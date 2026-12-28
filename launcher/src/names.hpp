#pragma once
// Noms affichés pour les touches et les boutons, selon le clavier et la manette de l'utilisateur.
#include <SDL.h>
#include <map>
#include <string>

namespace ozld::launcher {

inline std::string key_name(const std::string& stored) {
    if (stored.empty()) return "—";
    static const std::map<SDL_Scancode, const char*> french = {
        {SDL_SCANCODE_SPACE, "Espace"}, {SDL_SCANCODE_RETURN, "Entrée"}, {SDL_SCANCODE_BACKSPACE, "Retour arrière"}, {SDL_SCANCODE_LSHIFT, "Maj gauche"},
        {SDL_SCANCODE_RSHIFT, "Maj droite"}, {SDL_SCANCODE_LCTRL, "Ctrl gauche"}, {SDL_SCANCODE_RCTRL, "Ctrl droite"}, {SDL_SCANCODE_LALT, "Alt"},
        {SDL_SCANCODE_RALT, "Alt Gr"}, {SDL_SCANCODE_UP, "Flèche haut"}, {SDL_SCANCODE_DOWN, "Flèche bas"}, {SDL_SCANCODE_LEFT, "Flèche gauche"},
        {SDL_SCANCODE_RIGHT, "Flèche droite"}, {SDL_SCANCODE_CAPSLOCK, "Verr. maj"}, {SDL_SCANCODE_INSERT, "Inser"}, {SDL_SCANCODE_DELETE, "Suppr"},
        {SDL_SCANCODE_HOME, "Début"}, {SDL_SCANCODE_END, "Fin"}, {SDL_SCANCODE_PAGEUP, "Page haut"}, {SDL_SCANCODE_PAGEDOWN, "Page bas"}};
    const SDL_Scancode code = SDL_GetScancodeFromName(stored.c_str());
    if (const auto it = french.find(code); it != french.end()) return it->second;
    const std::string local = SDL_GetKeyName(SDL_GetKeyFromScancode(code));
    return local.empty() ? stored : local;
}

inline std::string pad_name(const std::string& stored, SDL_GameControllerType type) {
    if (stored.empty()) return "—";
    static const std::map<std::string, const char*> common = {
        {"dpup", "Croix haut"}, {"dpdown", "Croix bas"}, {"dpleft", "Croix gauche"}, {"dpright", "Croix droite"}, {"start", "Start"}, {"back", "Select"},
        {"guide", "Accueil"}, {"leftstick", "Clic stick gauche"}, {"rightstick", "Clic stick droit"}, {"leftshoulder", "LB"}, {"rightshoulder", "RB"},
        {"+lefttrigger", "LT"}, {"+righttrigger", "RT"}, {"-leftx", "Stick gauche ←"}, {"+leftx", "Stick gauche →"}, {"-lefty", "Stick gauche ↑"},
        {"+lefty", "Stick gauche ↓"}, {"-rightx", "Stick droit ←"}, {"+rightx", "Stick droit →"}, {"-righty", "Stick droit ↑"},
        {"+righty", "Stick droit ↓"}, {"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}};
    static const std::map<std::string, const char*> playstation = {
        {"a", "Croix"}, {"b", "Rond"}, {"x", "Carré"}, {"y", "Triangle"}, {"leftshoulder", "L1"}, {"rightshoulder", "R1"}, {"+lefttrigger", "L2"},
        {"+righttrigger", "R2"}, {"start", "Options"}, {"back", "Share"}};
    static const std::map<std::string, const char*> nintendo = {{"leftshoulder", "L"}, {"rightshoulder", "R"}, {"+lefttrigger", "ZL"},
        {"+righttrigger", "ZR"}, {"start", "+"}, {"back", "−"}};
    const bool sony = type == SDL_CONTROLLER_TYPE_PS3 || type == SDL_CONTROLLER_TYPE_PS4 || type == SDL_CONTROLLER_TYPE_PS5;
    const bool nin = type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO || type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR;
    for (auto* names : {sony ? &playstation : nin ? &nintendo : &common, &common}) if (const auto it = names->find(stored); it != names->end()) return it->second;
    return stored;
}

} // namespace ozld::launcher
