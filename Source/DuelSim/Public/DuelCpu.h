#pragma once

#include "DuelSim.h"

// A computer opponent that plays whole matches. Like a dummy, it only presses buttons.
//
// It keeps one plan at a time, such as "walk into range and swing". It picks a new one when the plan is
// done, and drops it early for something it sees: a missed swing, a jump, an open back, a broken guard.
// It sees what the opponent does as late as a person would, and does not always take the chance.
// It also gets used to an opponent who always swings again after a hit or a block, and to one who never does.

namespace duel
{
struct CpuSkill
{
	int32_t reactionFrames = 16;   // How late it sees what the opponent does. At most kCpuMemory.
	int32_t reactionPercent = 70;  // How often it answers something it saw.
};

constexpr int32_t kCpuMemory = 60;

enum class CpuPlan : int32_t
{
	None,
	Approach,
	Retreat,
	Guard,
	Swing,        // Walks into range and presses `button`, after `delay` frames.
	LowSwing,     // The same from a crouch.
	Charge,       // Holds a heavy for `delay` frames, then lunges.
	Dash,         // Dashes in and presses `button`.
	JumpIn,       // Jumps in and presses `button` after `delay` frames in the air.
	RollIn,       // Rolls in and presses `button` out of the roll.
	RollAway,     // Guards for `delay` frames first.
	RollThrough,  // The same.
	Backstab,
};

struct Cpu
{
	uint32_t random = 12345;       // Give two CPUs different numbers, or they play the same.
	CpuPlan plan = CpuPlan::None;
	int32_t timer = 0;             // Frames spent on the plan.
	int32_t delay = 0;
	Input button = 0;
	int32_t guards = 0;            // Holds block while walking or dashing in.
	int32_t pressed = 0;           // The plan has pressed its button.
	int32_t round = 0;
	int32_t frames = 0;            // Frames remembered this round.
	int32_t expects = 50;          // How sure it is that you swing again right after a hit or a block, in percent.
	int32_t watching = 0;          // Frames left to see whether you do.
	int32_t answered = 0;          // When the last opponent action it thought about began.
	Fighter seen[kCpuMemory + 1];  // The opponent's latest frames, in a ring.
};

DUELSIM_API Input CpuInput(Cpu& cpu, const State& state, const Params& params, const CpuSkill& skill, int32_t player);
} // namespace duel
