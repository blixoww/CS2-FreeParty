#pragma once
// In-memory rewrite of the animation scripts of characters the game never lets you walk
// with (Clotilde, Altina), so their field attack works. Nothing is written to disk: the
// loaded script's function table is pointed at new code built from the game's own files.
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

// Called (by the hook on 0x5E24A0) right after the game read an animation script file into an
// actor's script holder, before any of it runs. For McBurn and Duvalie, who have no riding
// animation, the holder gets a larger copy of their script with riding functions added.
// Returns the holder's script (the new copy when replaced).
void* OnScriptFileRead(void* holder, const char* path, void* data);

}  // namespace anipatch
