#pragma once

#include "DuelSim.h"

// A simple opponent for practicing alone. It presses buttons like a player would,
// so the fight itself does not know the difference.

namespace duel
{
enum class DummyMode : int32_t
{
	Human,          // No dummy: player 2 is a person.
	Stand,
	Block,
	RollAway,       // After being hit, rolls backward. Catch it with a delayed attack.
	RollThrough,    // After being hit, rolls past you.
	AttackBack,     // After being hit, swings at once. Beat it with an immediate light.
	HeavyBack,      // After being hit, taps heavy.
	Swing,          // Keeps swinging. Roll through it and backstab.
	SwingHeavy,     // Keeps swinging heavies in place: a tapped one, then a fully charged one.
	JumpIn,         // Jumps at you with an early, a late or no attack.
	JumpOver,       // Jumps over you, then attacks from the other side.
	DashIn,         // Dashes at you from far away, with a dash light and a dash heavy in turn.
	RollIn,         // Rolls at you, then does a rolling light and a rolling heavy in turn.
	CrouchAttack,   // Stays crouched and swings low. Jump in on it.
	Retreat,        // Backs off in manual when you come close.
	Mix,            // After being hit, picks one of the answers above at random.
	Count,
};

struct Dummy
{
	DummyMode mode = DummyMode::Human;
	uint32_t random = 12345;
	int32_t wasStunned = 0;
	int32_t timer = 0;
	int32_t choice = 0;
};

DUELSIM_API Input DummyInput(Dummy& dummy, const State& state, const Params& params, int32_t player);
DUELSIM_API const char* DummyName(DummyMode mode);
} // namespace duel
