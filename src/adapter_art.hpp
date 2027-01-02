#pragma once
#include "session.hpp"
#include <definitive/pack.hpp>

// Packs usually name one adapter. The names of the three match one to one, so the lamps that no layer gives for EGA or
// CGA are taken from the VGA twin. The result is one more layer that belongs below all others, where anything made for
// the adapter itself wins.
def::PackLayer adapter_lights(const def::PackCatalog& catalog, std::span<const def::PackLayer> layers);
