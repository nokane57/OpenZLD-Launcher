// Point d'entrée commun des outils : arguments et console en UTF-8, erreurs rapportées avec un code de sortie.
#include "platform.hpp"
#include <cstdio>
#include <exception>
#ifdef _WIN32
#include <windows.h>
#endif

static int run(std::vector<std::string> args) {
    try {
        return ozld::tool_main(std::move(args));
    } catch (const std::exception& e) {
        std::fprintf(stderr, "erreur : %s\n", e.what());
        return 1;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    // La page de codes appartient à la console, pas au processus : la rétablir en sortant.
    const UINT previous = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    std::vector<std::string> args;
    for (int i = 1; i < argc; i++) args.push_back(ozld::utf8(ozld::fs::path(argv[i])));
    const int code = run(std::move(args));
    SetConsoleOutputCP(previous);
    return code;
}
#else
int main(int argc, char** argv) { return run({argv + 1, argv + argc}); }
#endif
