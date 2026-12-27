#pragma once

#include "DuelParams.h"

#include <cstdint>
#include <type_traits>

#ifndef DUELSIM_API
#define DUELSIM_API // Empty when built without Unreal.
#endif

// The whole fight. The same State, Params and Inputs always give the same next State.
//
// For rollback:
//   save:    State saved = state;
//   load:    state = saved;
//   advance: Step(state, params, input0, input1);
//   compare: Checksum(state)

namespace duel
{
// One player's buttons for one frame. This is all that has to be sent over the network.
using Input = uint16_t;
constexpr Input InLeft = 1 << 0;
constexpr Input InRight = 1 << 1;
constexpr Input InLight = 1 << 2;
constexpr Input InHeavy = 1 << 3;
constexpr Input InRoll = 1 << 4;
constexpr Input InBlock = 1 << 5;
constexpr Input InLock = 1 << 6; // Each press switches between lock and manual.
constexpr Input InJump = 1 << 7;
constexpr Input InUp = 1 << 8;   // In manual, aims a light or a heavy upward.
constexpr Input InDown = 1 << 9; // Crouches.

enum class Action : int32_t
{
	Free,         // Standing or walking.
	Turn,
	Light,
	HeavyCharge,  // Holding heavy. The swing starts on release.
	Heavy,
	Backstab,     // The grab, then the stab if the grab missed.
	Critical,     // Carrying out a backstab after the grab caught them.
	Riposte,
	Roll,
	Block,
	BlockStun,
	HitStun,
	GuardBroken,  // Blocked without enough stamina: open to a riposte.
	CriticalHit,  // Held by a backstab, before the blow lands.
	Down,         // Knocked down. Cannot be hit until standing again.
	Dead,
	JumpStart,    // Still on the ground.
	Jump,
	Land,
	Falling,      // Hit out of the air. Ends in Down.
	AirLight,     // Lasts until landing, or until the swing is over if that is later.
	AirHeavy,
	Dash,         // Running. Always the way the fighter faces. Holding block guards at full speed.
	DashLight,
	DashHeavy,
	Crouch,
	RollLight,    // Right after a roll, or while crouching.
	RollHeavy,
};

// What happened on the latest step. For sounds and effects; the fight never reads it.
enum Event : uint32_t
{
	EvSwing = 1 << 0,
	EvHit = 1 << 1,       // This player was hit.
	EvBlocked = 1 << 2,   // This player blocked.
	EvBackstab = 1 << 4,  // This player's backstab grab caught the opponent.
	EvRiposte = 1 << 5,   // This player landed a riposte.
	EvGuardBreak = 1 << 6,
	EvAvoided = 1 << 7,   // This player's roll or jump went through an attack.
	EvDeath = 1 << 8,
	EvGrabMissed = 1 << 9,     // This player's grab missed, so the stab follows.
	EvCriticalDamage = 1 << 10, // This player took a backstab's damage.
	EvPunished = 1 << 11,  // This player was hit or grabbed while recovering. Only for show.
	EvArmored = 1 << 12,   // This player was hit, but hyper armor kept the heavy going.
};

// Only 32-bit integers, no pointers: copying the struct is a complete save.
struct Fighter
{
	int32_t x;
	int32_t y;            // Height of the feet above the ground.
	int32_t facing;       // 1 = right, -1 = left.
	Action action;
	int32_t frame;        // Frames spent in the current action.
	int32_t duration;     // Length of the current action. 0 = until something ends it.
	int32_t moveTotal;    // Signed distance covered by the current action.
	int32_t moved;        // How much of it is done.
	int32_t hasHit;       // The current attack has already connected.
	int32_t charge;       // Frames a heavy was held beyond a tap. Set when it is released.
	int32_t chargeTurn;   // Frames spent turning around during a heavy or a jump.
	int32_t locked;       // 1 = always turns toward the opponent. 0 = faces the direction held.
	int32_t actionLocked; // The same, from when the current action started.
	int32_t aim;          // 1 = this swing goes upward. Fixed once the sword comes out.
	int32_t airFrame;     // Which frame of the jump this is, from 1. 0 = not jumping.
	int32_t airTotal;     // Signed distance of the jump, without drift.
	int32_t grabSafe;     // Frames left after getting up in which no backstab can start or catch.
	int32_t health;
	int32_t stamina;
	int32_t regenDelay;
	int32_t lastInput;
	int32_t dashHeld;     // Frames the roll button has been held. 0 = up, or used up until the next press.
	int32_t openingDash;  // 1 = the roll button is still held from before the round, and no direction was held yet.
	int32_t rollDirection; // The last direction held during that press.
	int32_t afterRoll;    // Frames left in which an attack still comes out as a rolling one.
	int32_t buffered;     // A button pressed a little early, waiting to come out.
	int32_t bufferFrames;
	int32_t waited;       // 1 = the buffered light sat through a locked turn, so it comes out as a normal light.
	uint32_t events;
};

struct State
{
	int32_t frame;
	int32_t round;
	int32_t roundOver;    // Counts down after a knockout. 0 = fighting.
	int32_t hitStop;      // Frames both fighters stay frozen after an impact. Presses still count.
	int32_t wins[2];
	Fighter p[2];
};

static_assert(std::is_trivially_copyable_v<State>, "State must stay a plain copy");
static_assert(sizeof(State) == sizeof(int32_t) * (6 + 2 * 29), "State must have no padding");

// In a match's first frames, a held roll button counts as held from before the round: nobody can press it
// that fast, and online the first inputs only arrive after the input delay.
constexpr int32_t kOpeningFrames = 4;

DUELSIM_API State MakeState(const Params& params);
DUELSIM_API void Step(State& state, const Params& params, Input input0, Input input1);
DUELSIM_API uint32_t Checksum(const State& state);

// Helpers for drawing and for training dummies. They only read.
struct Box
{
	int32_t left;
	int32_t right;
	int32_t bottom;
	int32_t top;
};
// The numbers of the attack this action is, or null.
DUELSIM_API const AttackParams* FindAttack(const Params& params, Action action);
// What a miss costs this action, or null.
DUELSIM_API const WhiffParams* FindWhiff(const Params& params, Action action);
DUELSIM_API bool GetHitbox(const State& state, const Params& params, int32_t player, Box& out);
DUELSIM_API bool GetGrabBox(const State& state, const Params& params, int32_t player, Box& out);
DUELSIM_API Box GetBody(const Fighter& fighter, const Params& params);
// Holding up the shield: standing, walking, in block stun, or in a dash with block held.
DUELSIM_API bool IsGuarding(const Fighter& fighter);
// Crouching or in a low attack. The body can still be hit at its full height, so crouching ducks under
// nothing.
DUELSIM_API bool IsLow(Action action);
// The sword arm of a light or a heavy, while hitting it counts as hitting the fighter.
DUELSIM_API bool GetArmBox(const Fighter& fighter, const Params& params, Box& out);
// At the start of a jump, attacks can only hit the upper body.
DUELSIM_API bool AreLegsSafe(const Fighter& fighter, const Params& params);
DUELSIM_API bool IsInvulnerable(const Fighter& fighter, const Params& params);
// A heavy that was charged long enough: hits do damage but do not interrupt it.
DUELSIM_API bool HasArmor(const Fighter& fighter, const Params& params);
// Stuck at the end of an attack or a roll, and open to a hit.
DUELSIM_API bool IsRecovering(const Fighter& fighter, const Params& params);
DUELSIM_API bool IsOpponentBehind(const State& state, int32_t player);
DUELSIM_API int32_t TurnLength(const Params& params, bool locked);
DUELSIM_API bool CanAct(const Fighter& fighter);
DUELSIM_API int32_t ChargePercent(const Fighter& fighter, const Params& params); // 0 for a tap, 100 when full.
DUELSIM_API int32_t FramesUntilFree(const Fighter& fighter, const Params& params);
DUELSIM_API const char* ActionName(Action action);
} // namespace duel
