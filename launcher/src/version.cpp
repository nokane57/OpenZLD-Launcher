#include "update.hpp"

// À part : les essais fabriquent un second launcher, d'une autre version, en ne changeant que ce fichier.
const char* ozld::launcher::version() { return OPENZLD_VERSION; }
