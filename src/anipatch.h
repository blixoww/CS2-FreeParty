#pragma once
// In-memory rewrite of the animation scripts of characters the game never lets you walk with:
// field attacks (Clotilde, Altina and her mecha, Crow, McBurn, Duvalie) and link animations
// (McBurn, Duvalie). Nothing is written to disk: the loaded script's function table is pointed
// at new code built from the game's own files.
#include <cstdint>

namespace anipatch {

// Called on the main thread when `actor` (character `id`) becomes the controlled character.
// Patches its script if needed, then loads its battle animation pack. Returns true if
// something was done for this character.
bool PrepareFieldAttack(void* actor, uint16_t id);

// True if `actor`'s loaded script is the patched one (false: never prepared, or a new actor
// that reuses the address of a prepared one).
bool FieldAttackReady(void* actor, uint16_t id);

// While Altina is controlled: gives her mecha its animation script (once, separately).
void TickMecha(void* altina);

// Altina is not the controlled character: hide her mecha if it is still shown.
void HideMechaIfShown();

// Called (main thread) each time the game loads an animation script for an actor (0x5009A0,
// field and battle alike): gives McBurn's and Duvalie's copies the link animations they lack.
void OnScriptLoaded(void* actor, const char* name);

}  // namespace anipatch
