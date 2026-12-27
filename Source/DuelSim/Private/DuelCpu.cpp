#include "DuelCpu.h"

namespace duel
{
namespace
{
int32_t Random(Cpu& cpu, int32_t count)
{
	uint32_t& r = cpu.random;
	r ^= r << 13;
	r ^= r >> 17;
	r ^= r << 5;
	return static_cast<int32_t>((r >> 8) % static_cast<uint32_t>(count));
}

int32_t Between(Cpu& cpu, int32_t low, int32_t high) { return low + Random(cpu, high - low + 1); }
bool Chance(Cpu& cpu, int32_t percent) { return Random(cpu, 100) < percent; }

// What the CPU knows on this frame.
struct View
{
	const Params& params;
	const Fighter& self;
	const Fighter& other;  // Now. Only used for where they stand, because people see movement coming.
	const Fighter& saw;    // Some frames ago: what they were doing.
	int32_t late;          // How many frames ago.
	int32_t gap;           // Between the two centers.
	Input forward;         // Toward the opponent.
	Input back;
};

int32_t RangeOf(const AttackParams& attack, const Params& params) { return attack.reach + attack.step + params.bodyHalfWidth; }

bool ShowsBack(const Fighter& f, const Fighter& to) { return (to.x - f.x) * f.facing < 0; }

void Choose(Cpu& cpu, CpuPlan plan, Input button = 0, int32_t delay = 0)
{
	cpu.plan = plan;
	cpu.button = button;
	cpu.delay = delay;
	cpu.timer = 0;
	cpu.pressed = 0;
	cpu.guards = Chance(cpu, 40) ? 1 : 0;
	if (plan == CpuPlan::RollThrough && Chance(cpu, 50))
	{
		cpu.button = InLight; // The quickest attack there is once it has turned around.
	}
}

Input LightOrHeavy(Cpu& cpu, int32_t heavyPercent) { return Chance(cpu, heavyPercent) ? InHeavy : InLight; }

// One of the choices, each as likely as its weight.
struct Option { int32_t weight; CpuPlan plan; Input button; int32_t delay; };
template <int32_t N>
void ChooseOne(Cpu& cpu, const Option (&options)[N])
{
	int32_t total = 0;
	for (const Option& option : options) total += option.weight;
	int32_t pick = Random(cpu, total);
	for (const Option& option : options)
	{
		if (pick < option.weight)
		{
			Choose(cpu, option.plan, option.button, option.delay);
			return;
		}
		pick -= option.weight;
	}
}

// Nobody has the turn: look for a way in, or wait for a mistake.
void ChooseNeutral(Cpu& cpu, const View& v)
{
	const bool tired = v.self.stamina * 100 < v.params.maxStamina * 35;
	if (tired)
	{
		ChooseOne(cpu, {{60, CpuPlan::Retreat, 0, 45}, {40, CpuPlan::Guard, 0, 40}});
		return;
	}
	const bool isFar = v.gap > 330 * kUnitsPerCm;
	const bool isNear = v.gap < 170 * kUnitsPerCm;
	const Input low = LightOrHeavy(cpu, 40);
	ChooseOne(cpu, {
		{isFar ? 30 : 10, CpuPlan::Approach, 0, Between(cpu, 15, 40)},
		{isFar ? 5 : isNear ? 20 : 18, CpuPlan::Retreat, 0, Between(cpu, 12, 35)},
		{isFar ? 5 : 14, CpuPlan::Guard, 0, Between(cpu, 15, 35)},
		{isFar ? 5 : 22, CpuPlan::Swing, LightOrHeavy(cpu, 30), Between(cpu, 0, 6)},
		{isFar ? 0 : 14, CpuPlan::LowSwing, low, Between(cpu, 0, 6)},
		{isFar ? 8 : 6, CpuPlan::Charge, InHeavy, Between(cpu, 14, 48)},
		{isFar ? 25 : isNear ? 0 : 5, CpuPlan::Dash, LightOrHeavy(cpu, 45), 0},
		{isFar ? 6 : isNear ? 3 : 12, CpuPlan::JumpIn, LightOrHeavy(cpu, 40), Between(cpu, 18, 34)},
		{isFar ? 10 : isNear ? 0 : 6, CpuPlan::RollIn, low, 0},
	});
}

// It hit them, or they blocked, and it can act first: the guess after a hit.
void ChooseAhead(Cpu& cpu, bool wasBlocked)
{
	ChooseOne(cpu, {
		{30, CpuPlan::Swing, InLight, 0},                          // Beats an answer.
		{15, CpuPlan::LowSwing, InLight, 0},
		{25, CpuPlan::Swing, InLight, Between(cpu, 12, 26)},       // Catches a roll.
		{10, CpuPlan::Swing, InHeavy, Between(cpu, 4, 16)},
		{wasBlocked ? 14 : 8, CpuPlan::Charge, InHeavy, Between(cpu, 18, 40)}, // Beats a block.
		{10, CpuPlan::Guard, 0, Between(cpu, 10, 25)},
		{10, CpuPlan::Retreat, 0, Between(cpu, 10, 25)},
	});
}

// It was hit, or it blocked, and they can act first. The more it expects another swing, the more it rolls
// through, and the less it swings back.
void ChooseBehind(Cpu& cpu, bool blocked)
{
	const int32_t expects = cpu.expects;
	const int32_t calm = 100 - expects;
	cpu.watching = 25;
	ChooseOne(cpu, {
		{blocked ? 35 : 25, CpuPlan::Guard, 0, Between(cpu, 12, 35)},
		{15, CpuPlan::RollAway, 0, 0},
		{expects * expects / 100, CpuPlan::RollThrough, 0, 0},
		{calm / 3, CpuPlan::Swing, InLight, 0},
		{calm / 6, CpuPlan::LowSwing, InLight, 0},
		{calm / 8, CpuPlan::Charge, InHeavy, Between(cpu, 14, 30)},
		{calm / 8, CpuPlan::JumpIn, InLight, 30},
	});
}

// Remembers whether they swung again after the last hit or block. The newest time counts for a quarter.
void Watch(Cpu& cpu, const View& v)
{
	// Someone who acts first may have started before the CPU could move.
	const AttackParams* attack = FindAttack(v.params, v.other.action);
	const bool swings = v.other.action == Action::HeavyCharge || (attack != nullptr && v.other.frame < attack->startup);
	if (cpu.watching > 0 && (swings || cpu.watching == 1))
	{
		cpu.expects = (cpu.expects * 3 + (swings ? 100 : 0)) / 4;
		cpu.watching = 0;
	}
	cpu.watching -= cpu.watching > 0 ? 1 : 0;
}

// They hold a heavy. Swinging into its armor is a bad trade, so roll it, block it or walk away.
void AnswerCharge(Cpu& cpu, const View& v)
{
	// A full charge swings by itself, so the roll can be timed. An earlier release is a guess.
	const int32_t lands = v.params.heavyCharge.fullFrames + v.params.heavy.startup - v.saw.frame - v.late;
	const int32_t full = lands - v.params.rollInvulnerable / 2;
	const bool armored = v.saw.frame + v.late >= v.params.heavyCharge.armorFrames;
	ChooseOne(cpu, {
		{45, CpuPlan::RollThrough, 0, full > 0 ? full : 0},
		{10, CpuPlan::RollThrough, 0, Between(cpu, 0, 15)},
		{20, CpuPlan::Guard, 0, lands > 0 ? lands + 5 : 20},
		{20, CpuPlan::Retreat, 0, 40},
		{armored ? 0 : 5, CpuPlan::Swing, InLight, 0},
	});
}

// Looks at what the opponent was doing a moment ago. True if it dropped its plan for that.
bool React(Cpu& cpu, const View& v, const CpuSkill& skill, int32_t now)
{
	const Fighter& saw = v.saw;
	const int32_t began = now - v.late - saw.frame;
	const AttackParams* attack = FindAttack(v.params, saw.action);
	const bool swingOver = attack != nullptr && saw.frame >= attack->startup + attack->active;
	const bool missed = swingOver && !saw.hasHit && saw.y == 0;
	const bool broken = saw.action == Action::GuardBroken;
	const bool openBack = ShowsBack(v.other, v.self) && !ShowsBack(v.self, v.other) && v.other.y == 0
		&& (saw.action == Action::Roll || saw.action == Action::Turn || missed);
	const bool jumping = saw.y > 0 && v.other.y > 0;
	const bool low = IsLow(saw.action) && v.gap > 180 * kUnitsPerCm && v.gap < 400 * kUnitsPerCm;
	const bool danger = attack != nullptr ? !swingOver && saw.y == 0 : saw.action == Action::HeavyCharge;
	if (!missed && !broken && !openBack && !jumping && !danger && !low)
	{
		return false;
	}
	// A swing is two things to think about: that it comes, and that it missed.
	const int32_t about = began * 4 + (openBack ? 3 : swingOver ? 1 : 0);
	if (about == cpu.answered)
	{
		return false;
	}
	cpu.answered = about;
	if (!Chance(cpu, skill.reactionPercent))
	{
		return false;
	}

	if (broken)
	{
		Choose(cpu, CpuPlan::Swing, InLight);
		return true;
	}
	if (openBack && v.gap <= v.params.backstab.tryRange + 60 * kUnitsPerCm)
	{
		Choose(cpu, CpuPlan::Backstab, InLight);
		return true;
	}
	if (missed)
	{
		// Only if walking there and swinging fits in what is left of their recovery.
		const int32_t left = saw.duration - saw.frame - v.late;
		const int32_t distance = v.gap - RangeOf(v.params.light, v.params);
		const int32_t walk = distance > 0 ? distance / (v.params.walkForward > 0 ? v.params.walkForward : 1) : 0;
		const int32_t heavy = v.params.heavyCharge.minFrames + v.params.heavy.startup;
		if (walk + v.params.light.startup > left)
		{
			return false;
		}
		Choose(cpu, CpuPlan::Swing, walk + heavy <= left ? InHeavy : InLight);
		cpu.guards = 0;
		return true;
	}
	if (low && Chance(cpu, 50))
	{
		Choose(cpu, CpuPlan::JumpIn, LightOrHeavy(cpu, 60), 26);
		return true;
	}
	if (jumping)
	{
		if (v.gap > 260 * kUnitsPerCm)
		{
			return false;
		}
		ChooseOne(cpu, {{45, CpuPlan::Swing, InLight, 0}, {35, CpuPlan::Guard, 0, 25}, {20, CpuPlan::RollThrough, 0, 0}});
		return true;
	}
	if (saw.action == Action::HeavyCharge)
	{
		if (v.gap > 420 * kUnitsPerCm)
		{
			return false;
		}
		AnswerCharge(cpu, v);
		return true;
	}
	const bool rollPlanned = cpu.plan == CpuPlan::RollThrough && !cpu.pressed;
	if (danger && !rollPlanned && v.gap <= 380 * kUnitsPerCm)
	{
		ChooseOne(cpu, {
			{45, CpuPlan::Guard, 0, 30},
			{20, CpuPlan::RollThrough, 0, 0},
			{15, CpuPlan::Retreat, 0, 25},
			{10, CpuPlan::JumpIn, InHeavy, 26},
			{10, CpuPlan::Swing, InLight, 0},
		});
		return true;
	}
	return false;
}

// The distance from which the plan's button reaches.
int32_t PlanRange(const Cpu& cpu, const Params& params)
{
	const bool heavy = cpu.button == InHeavy;
	switch (cpu.plan)
	{
	case CpuPlan::LowSwing: return RangeOf(heavy ? params.rollHeavy : params.rollLight, params);
	case CpuPlan::Dash: return RangeOf(heavy ? params.dashHeavy : params.dashLight, params);
	case CpuPlan::Backstab: return params.backstab.grabRange;
	default: return RangeOf(heavy ? params.heavy : params.light, params);
	}
}

// Carries out the plan for one frame. Clears it once there is nothing left to press.
Input Follow(Cpu& cpu, const View& v)
{
	const Fighter& self = v.self;
	const int32_t time = cpu.timer++;
	const bool ready = CanAct(self);
	const Input guard = cpu.guards ? InBlock : Input{0};
	// Leaves a little room, because the opponent moves too.
	const bool reaches = v.gap <= PlanRange(cpu, v.params) - 15 * kUnitsPerCm;
	const auto finish = [&cpu](Input last)
	{
		cpu.plan = CpuPlan::None;
		return last;
	};

	switch (cpu.plan)
	{
	case CpuPlan::Approach:
		return time >= cpu.delay || v.gap < 200 * kUnitsPerCm ? finish(0) : Input(v.forward | guard);
	case CpuPlan::Retreat:
		return time >= cpu.delay ? finish(0) : v.back;
	case CpuPlan::Guard:
		return time >= cpu.delay ? finish(0) : InBlock;

	case CpuPlan::Swing:
	case CpuPlan::LowSwing:
	case CpuPlan::Backstab:
	{
		const Input low = cpu.plan == CpuPlan::LowSwing ? InDown : Input{0};
		if (cpu.pressed)
		{
			// Holding forward makes a tapped heavy lunge.
			return ready || self.action != Action::HeavyCharge ? finish(low) : v.forward;
		}
		if (time > 75)
		{
			return finish(0); // They keep running away.
		}
		// A press during a locked turn would come out as a normal light.
		const bool turning = cpu.plan == CpuPlan::Backstab && ShowsBack(self, v.other);
		if (!ready || turning || time < cpu.delay)
		{
			return low;
		}
		if (!reaches)
		{
			return Input(v.forward | guard);
		}
		cpu.pressed = 1;
		return Input(cpu.button | low);
	}

	case CpuPlan::Charge:
		if (self.action == Action::HeavyCharge)
		{
			return self.frame < cpu.delay ? InHeavy : v.forward;
		}
		if (cpu.pressed || time > 20)
		{
			return finish(0);
		}
		cpu.pressed = ready ? 1 : 0;
		return ready ? InHeavy : Input{0};

	case CpuPlan::Dash:
		if (cpu.pressed || time > 90 || self.stamina <= 0)
		{
			return finish(0);
		}
		cpu.pressed = self.action == Action::Dash && reaches ? 1 : 0;
		return Input(InRoll | v.forward | guard | (cpu.pressed ? cpu.button : 0));

	case CpuPlan::JumpIn:
		if (self.action == Action::Jump)
		{
			return Input(v.forward | (self.frame >= cpu.delay ? cpu.button : 0));
		}
		if (self.action == Action::JumpStart)
		{
			return v.forward;
		}
		if (cpu.pressed || time > 40)
		{
			return finish(0);
		}
		if (!ready || v.gap > v.params.jumpForwardDistance + 90 * kUnitsPerCm)
		{
			return v.forward;
		}
		cpu.pressed = 1;
		return Input(InJump | v.forward);

	case CpuPlan::RollIn:
	case CpuPlan::RollAway:
	case CpuPlan::RollThrough:
	{
		// Pressed for one frame: letting go starts the roll.
		const Input way = cpu.plan == CpuPlan::RollAway ? v.back : v.forward;
		if (self.action == Action::Roll)
		{
			const bool attack = cpu.button != 0 && self.frame >= v.params.rollFrames - 5;
			return attack ? finish(cpu.button) : Input{0};
		}
		if (!cpu.pressed && time < cpu.delay)
		{
			return InBlock;
		}
		if (cpu.pressed && time > 3 && cpu.plan == CpuPlan::RollThrough && Chance(cpu, 60))
		{
			// Now behind them. Turns around and goes for the back.
			Choose(cpu, CpuPlan::Backstab, InLight);
			return 0;
		}
		if (time > cpu.delay + 30 || (cpu.pressed && time > 3))
		{
			return finish(0);
		}
		if (!ready || cpu.pressed)
		{
			return way;
		}
		cpu.pressed = 1;
		cpu.timer = 0;
		return Input(InRoll | way);
	}

	default:
		return finish(0);
	}
}
} // namespace

Input CpuInput(Cpu& cpu, const State& state, const Params& params, const CpuSkill& skill, int32_t player)
{
	const Fighter& self = state.p[player];
	const Fighter& other = state.p[1 - player];
	if (state.hitStop > 0)
	{
		// Keeps holding what it held. The freeze does not give it more time to react.
		return Input(self.lastInput & ~InRoll);
	}
	if (cpu.round != state.round || state.roundOver > 0)
	{
		cpu.round = state.round;
		cpu.frames = 0;
		cpu.answered = 0;
		cpu.plan = CpuPlan::None;
		if (state.roundOver > 0)
		{
			return 0;
		}
	}

	constexpr int32_t kRing = kCpuMemory + 1;
	const int32_t now = cpu.frames++;
	cpu.seen[now % kRing] = other;
	const int32_t wanted = skill.reactionFrames < 0 ? 0 : skill.reactionFrames > kCpuMemory ? kCpuMemory : skill.reactionFrames;
	const int32_t late = wanted < now ? wanted : now;
	const int32_t distance = other.x - self.x;
	const bool right = distance != 0 ? distance > 0 : self.facing > 0;
	const View v = {params, self, other, cpu.seen[(now - late) % kRing], late, distance < 0 ? -distance : distance,
		right ? InRight : InLeft, right ? InLeft : InRight};

	// It always plays locked.
	if (!self.locked)
	{
		return (self.lastInput & InLock) ? Input{0} : InLock;
	}

	Watch(cpu, v);

	// The answer to being hit or blocking comes out on the first frame it can act.
	const bool stunned = self.action == Action::HitStun || self.action == Action::BlockStun || self.action == Action::Down;
	if (stunned)
	{
		if (FramesUntilFree(self, params) > 0)
		{
			cpu.plan = CpuPlan::None;
			return self.action == Action::BlockStun ? InBlock : Input{0};
		}
		ChooseBehind(cpu, self.action == Action::BlockStun);
		return Follow(cpu, v);
	}

	if (CanAct(self) || FramesUntilFree(self, params) == 1)
	{
		const bool ahead = other.action == Action::HitStun || other.action == Action::BlockStun;
		const bool reacted = !ahead && React(cpu, v, skill, now);
		if (!reacted && cpu.plan == CpuPlan::None)
		{
			if (ahead)
			{
				ChooseAhead(cpu, other.action == Action::BlockStun);
			}
			else if (v.saw.action == Action::HeavyCharge && other.action == Action::HeavyCharge && v.gap < 420 * kUnitsPerCm)
			{
				AnswerCharge(cpu, v);
			}
			else
			{
				ChooseNeutral(cpu, v);
			}
		}
	}
	return cpu.plan == CpuPlan::None ? Input{0} : Follow(cpu, v);
}
} // namespace duel
