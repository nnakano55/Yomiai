#include "DuelDummy.h"

namespace duel
{
namespace
{
uint32_t NextRandom(uint32_t& r)
{
	r ^= r << 13;
	r ^= r >> 17;
	r ^= r << 5;
	return r;
}

Input Answer(DummyMode mode, const Fighter& self)
{
	const Input forward = self.facing > 0 ? InRight : InLeft;
	switch (mode)
	{
	case DummyMode::RollAway: return InRoll;
	case DummyMode::RollThrough: return static_cast<Input>(InRoll | forward);
	case DummyMode::AttackBack: return InLight;
	case DummyMode::HeavyBack: return InHeavy;
	default: return 0;
	}
}

// Walks to its favorite distance, waits a moment, then jumps.
Input JumpAtThem(Dummy& dummy, const Fighter& self, int32_t gap)
{
	constexpr int32_t kNever = -1;
	constexpr int32_t kAttackAt[4] = {12, 26, 36, kNever}; // Frames after takeoff.
	const bool over = dummy.mode == DummyMode::JumpOver;
	const int32_t nearest = (over ? 100 : 300) * kUnitsPerCm;
	const int32_t farthest = (over ? 200 : 340) * kUnitsPerCm;
	const Input forward = self.facing > 0 ? InRight : InLeft;
	const Input back = self.facing > 0 ? InLeft : InRight;

	if (CanAct(self))
	{
		++dummy.timer;
		const bool ready = dummy.timer >= 40 && gap <= farthest;
		// Too close for too long, as in a corner: jump anyway.
		if (ready && (gap >= nearest || dummy.timer >= 100))
		{
			dummy.timer = 0;
			dummy.choice = static_cast<int32_t>(NextRandom(dummy.random) % 4);
			return Input(InJump | forward);
		}
		return gap > farthest ? forward : gap < nearest ? back : Input{0};
	}
	if (over)
	{
		return self.action == Action::Land ? InLight : forward;
	}
	const bool attack = self.action == Action::Jump && self.frame == kAttackAt[dummy.choice];
	return Input(forward | (attack ? InLight : 0));
}

// Makes room, waits a moment, then rolls in and attacks out of the roll.
Input RollAtThem(Dummy& dummy, const Params& params, const Fighter& self, int32_t gap)
{
	const Input forward = self.facing > 0 ? InRight : InLeft;
	const Input back = self.facing > 0 ? InLeft : InRight;
	const int32_t nearest = params.rollThroughDistance + 100 * kUnitsPerCm;
	const int32_t farthest = nearest + 60 * kUnitsPerCm;
	if (self.action == Action::Roll)
	{
		const bool press = self.frame == params.rollFrames - 5;
		dummy.timer = 0;
		dummy.choice = press ? 1 - dummy.choice : dummy.choice;
		return press ? (dummy.choice != 0 ? InLight : InHeavy) : Input{0};
	}
	if (!CanAct(self))
	{
		return 0;
	}
	++dummy.timer;
	const bool ready = dummy.timer >= 40 && gap <= farthest;
	// Too close for too long, as in a corner: roll anyway.
	if (ready && (gap >= nearest || dummy.timer >= 150))
	{
		return (self.lastInput & InRoll) ? Input{0} : Input(InRoll | forward);
	}
	return gap > farthest ? forward : gap < nearest ? back : Input{0};
}

// Makes room, waits a moment, then dashes in and attacks as soon as it reaches.
Input DashAtThem(Dummy& dummy, const Params& params, const Fighter& self, int32_t gap)
{
	const Input forward = self.facing > 0 ? InRight : InLeft;
	const Input back = self.facing > 0 ? InLeft : InRight;
	const bool heavy = dummy.choice != 0;
	const AttackParams& attack = heavy ? params.dashHeavy : params.dashLight;
	if (self.action == Action::Dash)
	{
		const bool reaches = gap <= attack.reach + attack.step;
		dummy.timer = 0;
		dummy.choice = reaches ? 1 - dummy.choice : dummy.choice;
		return Input(InRoll | forward | (!reaches ? 0 : heavy ? InHeavy : InLight));
	}
	if (!CanAct(self))
	{
		return 0;
	}
	++dummy.timer;
	// Too close for too long, as in a corner: go anyway.
	if ((dummy.timer >= 40 && gap >= 450 * kUnitsPerCm) || dummy.timer >= 150)
	{
		return Input(InRoll | forward);
	}
	return gap < 450 * kUnitsPerCm ? back : Input{0};
}

// Turns and walks away when you are close, then faces you again.
Input BackOff(const State& state, int32_t player, int32_t gap)
{
	const Fighter& self = state.p[player];
	const Input toward = state.p[1 - player].x > self.x ? InRight : InLeft;
	const Input away = toward == InRight ? InLeft : InRight;
	const bool leaving = (self.facing > 0 ? InRight : InLeft) == away;
	// Starts leaving at 200 cm, and keeps going until 300 cm.
	if (gap < (leaving ? 300 : 200) * kUnitsPerCm)
	{
		return away;
	}
	return leaving ? toward : Input{0};
}
} // namespace

Input DummyInput(Dummy& dummy, const State& state, const Params& params, int32_t player)
{
	const Fighter& self = state.p[player];
	if (state.hitStop > 0)
	{
		return Input(self.lastInput & ~InRoll); // Keeps holding what it held.
	}
	const bool stunned = self.action == Action::HitStun || self.action == Action::Down;
	// Answers on the first frame it can act after a hit or a knockdown.
	const bool justFreed = (stunned && FramesUntilFree(self, params) == 0) || (dummy.wasStunned != 0 && CanAct(self));
	dummy.wasStunned = stunned && FramesUntilFree(self, params) > 0 ? 1 : 0;

	const int32_t distance = state.p[1 - player].x - self.x;
	const int32_t gap = distance < 0 ? -distance : distance;

	// Every dummy plays locked, except the one that retreats.
	const bool wantsLock = dummy.mode != DummyMode::Retreat;
	if (dummy.mode != DummyMode::Human && (self.locked != 0) != wantsLock)
	{
		return (self.lastInput & InLock) ? Input{0} : InLock;
	}

	switch (dummy.mode)
	{
	case DummyMode::Block:
		return InBlock;
	case DummyMode::Swing:
		// Tap, wait, tap: holding the button down would only count once.
		dummy.timer = CanAct(self) ? dummy.timer + 1 : 0;
		return dummy.timer >= 20 ? InLight : Input{0};
	case DummyMode::SwingHeavy:
	{
		if (self.action == Action::HeavyCharge)
		{
			return dummy.choice == 0 ? InHeavy : Input{0}; // Every second one is held to full charge.
		}
		dummy.timer = CanAct(self) ? dummy.timer + 1 : 0;
		const bool press = dummy.timer > 0 && dummy.timer % 20 == 0;
		dummy.choice = press ? 1 - dummy.choice : dummy.choice;
		return press ? InHeavy : Input{0};
	}
	case DummyMode::JumpIn:
	case DummyMode::JumpOver:
		return JumpAtThem(dummy, self, gap);
	case DummyMode::DashIn:
		return DashAtThem(dummy, params, self, gap);
	case DummyMode::RollIn:
		return RollAtThem(dummy, params, self, gap);
	case DummyMode::CrouchAttack:
	{
		dummy.timer = CanAct(self) ? dummy.timer + 1 : 0;
		const bool press = dummy.timer > 0 && dummy.timer % 30 == 0;
		dummy.choice = press ? 1 - dummy.choice : dummy.choice;
		return Input(InDown | (!press ? 0 : dummy.choice != 0 ? InLight : InHeavy));
	}
	case DummyMode::Retreat:
		return BackOff(state, player, gap);
	case DummyMode::RollAway:
	case DummyMode::RollThrough:
	case DummyMode::AttackBack:
	case DummyMode::HeavyBack:
		return justFreed ? Answer(dummy.mode, self) : Input{0};
	case DummyMode::Mix:
	{
		if (!justFreed)
		{
			return 0;
		}
		const DummyMode answers[3] = {DummyMode::RollAway, DummyMode::RollThrough, DummyMode::AttackBack};
		return Answer(answers[NextRandom(dummy.random) % 3], self);
	}
	default:
		return 0;
	}
}

const char* DummyName(DummyMode mode)
{
	switch (mode)
	{
	case DummyMode::Human: return "Human";
	case DummyMode::Stand: return "Stands still";
	case DummyMode::Block: return "Blocks";
	case DummyMode::RollAway: return "Rolls away after a hit";
	case DummyMode::RollThrough: return "Rolls through after a hit";
	case DummyMode::AttackBack: return "Attacks back after a hit";
	case DummyMode::HeavyBack: return "Heavy back after a hit";
	case DummyMode::Swing: return "Keeps swinging";
	case DummyMode::SwingHeavy: return "Keeps swinging heavies";
	case DummyMode::JumpIn: return "Jumps at you";
	case DummyMode::JumpOver: return "Jumps over you";
	case DummyMode::DashIn: return "Dashes at you";
	case DummyMode::RollIn: return "Rolls at you";
	case DummyMode::CrouchAttack: return "Crouches and attacks low";
	case DummyMode::Retreat: return "Retreats in manual";
	case DummyMode::Mix: return "Random answer after a hit";
	case DummyMode::Count: break;
	}
	return "?";
}
} // namespace duel
