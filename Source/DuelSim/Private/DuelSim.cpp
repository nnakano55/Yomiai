#include "DuelSim.h"

namespace duel
{
namespace
{
constexpr int32_t kActionButtons = InLight | InHeavy | InJump; // The roll button acts on its release.

int32_t Abs(int32_t v) { return v < 0 ? -v : v; }
int32_t Min(int32_t a, int32_t b) { return a < b ? a : b; }
int32_t Max(int32_t a, int32_t b) { return a > b ? a : b; }
int32_t Clamp(int32_t v, int32_t lo, int32_t hi) { return Max(lo, Min(v, hi)); }

const AttackParams* GetAttack(const Params& params, Action action)
{
	switch (action)
	{
	case Action::Light: return &params.light;
	case Action::Heavy: return &params.heavy;
	case Action::Backstab: return &params.backstab.stab;
	case Action::Riposte: return &params.riposte;
	case Action::DashLight: return &params.dashLight;
	case Action::DashHeavy: return &params.dashHeavy;
	case Action::RollLight: return &params.rollLight;
	case Action::RollHeavy: return &params.rollHeavy;
	case Action::AirLight: return &params.airLight;
	case Action::AirHeavy: return &params.airHeavy;
	default: return nullptr;
	}
}

bool IsAirAttack(Action action) { return action == Action::AirLight || action == Action::AirHeavy; }

int32_t SwingHeight(const Fighter& f, const Params& params)
{
	return IsLow(f.action) ? params.lowSwingHeight : params.swingHeight;
}

int32_t AttackLength(const AttackParams& attack)
{
	return attack.startup + attack.active + attack.recovery;
}

int32_t GrabEnd(const Params& params) { return params.backstab.grabStartup + params.backstab.grabActive; }

void Enter(Fighter& f, Action action, int32_t duration)
{
	f.action = action;
	f.frame = 0;
	f.duration = duration;
	f.moveTotal = 0;
	f.hasHit = 0;
	f.moved = 0;
	f.charge = 0;
	f.chargeTurn = 0;
	f.actionLocked = f.locked;
	f.aim = 0;
	f.airFrame = 0;
	f.airTotal = 0;
}

void SpendStamina(Fighter& f, const Params& params, int32_t amount)
{
	if (amount <= 0)
	{
		return;
	}
	f.stamina = Max(0, f.stamina - amount);
	f.regenDelay = params.staminaRegenDelay;
}

int32_t HeldDirection(Input input)
{
	return ((input & InRight) ? 1 : 0) - ((input & InLeft) ? 1 : 0);
}

bool IsBehind(const Fighter& self, const Fighter& other)
{
	return (other.x - self.x) * self.facing < 0;
}

// Within `range` of the opponent's back, and facing it.
bool IsAtTheirBack(const Fighter& self, const Fighter& other, int32_t range)
{
	return !IsBehind(self, other) && IsBehind(other, self)
		&& Abs(other.x - self.x) <= range && other.y == 0 && other.grabSafe == 0
		&& other.action != Action::CriticalHit && other.action != Action::Down && other.action != Action::Dead;
}

bool CanRiposte(const Fighter& self, const Fighter& other, const Params& params)
{
	return !IsBehind(self, other) && other.action == Action::GuardBroken
		&& Abs(other.x - self.x) <= params.riposte.reach;
}

void StartAttack(Fighter& f, const Params& params, Action action)
{
	const AttackParams& attack = *GetAttack(params, action);
	Enter(f, action, AttackLength(attack));
	f.moveTotal = attack.step * f.facing;
	SpendStamina(f, params, attack.staminaCost);
	f.events |= EvSwing;
}

// How many frames a heavy can be held beyond a tap.
int32_t ChargeRange(const Params& params)
{
	return Max(1, params.heavyCharge.fullFrames - params.heavyCharge.minFrames);
}

int32_t DamageOf(const Fighter& attacker, const AttackParams& attack, const Params& params)
{
	if (attacker.action != Action::Heavy)
	{
		return attack.damage;
	}
	return attack.damage + (params.heavyCharge.fullDamage - attack.damage) * attacker.charge / ChargeRange(params);
}

// Locked: the opponent is behind you. Manual: you hold the other way, or have started a turn and
// not changed your mind.
bool WantsToTurn(const Fighter& f, const Fighter& other, Input input, bool locked, bool turning)
{
	if (locked)
	{
		return IsBehind(f, other);
	}
	const int32_t held = HeldDirection(input);
	return held != 0 ? held != f.facing : turning;
}

// Heavies and locked jumps turn with the same timing as Action::Turn. If the swing starts first, it
// goes the old way.
void TurnDuringAction(Fighter& f, const Fighter& other, const Params& params, Input input)
{
	if (!WantsToTurn(f, other, input, f.actionLocked != 0, f.chargeTurn > 0))
	{
		f.chargeTurn = 0;
	}
	else if (f.chargeTurn >= TurnLength(params, f.actionLocked != 0))
	{
		f.facing = -f.facing;
		f.chargeTurn = 0;
		// What is left of a lunge goes the new way.
		f.moveTotal = -f.moveTotal;
		f.moved = -f.moved;
	}
	else
	{
		++f.chargeTurn;
	}
}

void UpdateCharge(Fighter& f, const Fighter& other, const Params& params, Input input)
{
	TurnDuringAction(f, other, params, input);

	const ChargeParams& charge = params.heavyCharge;
	const bool full = f.frame >= Max(charge.minFrames, charge.fullFrames);
	if (f.frame < charge.minFrames || ((input & InHeavy) && !full))
	{
		return;
	}
	const int32_t held = Clamp(f.frame - charge.minFrames, 0, ChargeRange(params));
	const Input forward = f.facing > 0 ? InRight : InLeft;
	const Input back = f.facing > 0 ? InLeft : InRight;
	const bool lunge = (input & forward) && !(input & back);

	const int32_t locked = f.actionLocked;
	Enter(f, Action::Heavy, AttackLength(params.heavy));
	f.actionLocked = locked;
	f.charge = held;
	f.moveTotal = lunge ? params.heavy.step * f.facing : 0;
	f.events |= EvSwing;
}

// Blocking stands up.
bool WantsToCrouch(Input input) { return (input & InDown) && !(input & InBlock); }

bool AttacksLow(const Fighter& f, Input input) { return WantsToCrouch(input) || f.afterRoll > 0; }

// Starts the action for a button. Returns false if there is no stamina for it.
bool StartFromButton(Fighter& f, const Fighter& other, const Params& params, int32_t button, Input input)
{
	if (f.stamina <= 0)
	{
		return false;
	}
	// Locked never swings away from the opponent, and manual can still change direction.
	const bool dashing = f.action == Action::Dash && !WantsToTurn(f, other, input, f.locked != 0, false);
	switch (button)
	{
	case InLight:
		if (CanRiposte(f, other, params))
		{
			StartAttack(f, params, Action::Riposte);
		}
		else if (dashing)
		{
			StartAttack(f, params, Action::DashLight);
		}
		else if (!f.waited && IsAtTheirBack(f, other, params.backstab.tryRange))
		{
			StartAttack(f, params, Action::Backstab);
		}
		else
		{
			StartAttack(f, params, AttacksLow(f, input) ? Action::RollLight : Action::Light);
		}
		return true;
	case InHeavy:
	{
		if (dashing || AttacksLow(f, input))
		{
			StartAttack(f, params, dashing ? Action::DashHeavy : Action::RollHeavy);
			return true;
		}
		// A turn that has already started carries on into the charge.
		const bool turning = f.action == Action::Turn;
		const int32_t turned = turning ? f.frame : 0;
		const bool turn = WantsToTurn(f, other, input, f.locked != 0, turning);
		Enter(f, Action::HeavyCharge, 0);
		f.chargeTurn = turn ? turned + 1 : 0;
		SpendStamina(f, params, params.heavy.staminaCost);
		return true;
	}
	case InRoll:
	{
		// With no direction held now or during the press, roll backward.
		const int32_t held = HeldDirection(input) != 0 ? HeldDirection(input) : f.rollDirection;
		const int32_t direction = held != 0 ? held : -f.facing;
		Enter(f, Action::Roll, params.rollFrames);
		f.moveTotal = direction * (direction == f.facing ? params.rollThroughDistance : params.rollAwayDistance);
		SpendStamina(f, params, params.rollStamina);
		return true;
	}
	case InJump:
		Enter(f, Action::JumpStart, Max(1, params.jumpStartup));
		SpendStamina(f, params, params.jumpStamina);
		return true;
	default:
		return false;
	}
}

// The direction held at takeoff picks the path: forward, back, or straight up.
void TakeOff(Fighter& f, const Params& params, Input input)
{
	const int32_t held = HeldDirection(input);
	const int32_t forward = f.dashHeld > params.dashHoldFrames ? params.dashJumpDistance : params.jumpForwardDistance;
	f.airTotal = held * (held == f.facing ? forward : params.jumpBackDistance);
}

// One attack per jump: it lasts until the landing.
void StartAirAttack(Fighter& f, const Params& params, Action action)
{
	const Fighter jump = f;
	StartAttack(f, params, action);
	f.duration = 0;
	f.moveTotal = 0;
	f.airFrame = jump.airFrame;
	f.airTotal = jump.airTotal;
	f.chargeTurn = jump.chargeTurn;
}

void ActInAir(Fighter& f, const Fighter& other, const Params& params, Input input)
{
	if (f.action == Action::Jump)
	{
		if (f.frame == 0)
		{
			TakeOff(f, params, input);
		}
		f.actionLocked = f.locked;
		if ((f.buffered == InLight || f.buffered == InHeavy) && f.stamina > 0)
		{
			StartAirAttack(f, params, f.buffered == InLight ? Action::AirLight : Action::AirHeavy);
			f.buffered = 0;
			f.bufferFrames = 0;
		}
	}
	// The sword comes out the way you face, so a swing cannot turn once it does.
	const AttackParams* attack = GetAttack(params, f.action);
	if (attack == nullptr || f.frame < attack->startup)
	{
		TurnDuringAction(f, other, params, input);
	}
}

// Whether a normal swing would go under a jumping opponent.
bool IsAboveSwing(const Fighter& other, const Params& params)
{
	return other.y >= params.swingHeight || (other.y > 0 && AreLegsSafe(other, params));
}

// Until the sword comes out, locked aims at the opponent, and manual goes up while up is held.
void Aim(Fighter& f, const Fighter& other, const Params& params, Input input)
{
	if ((f.action == Action::Light && f.frame < params.light.startup)
		|| (f.action == Action::Heavy && f.frame < params.heavy.startup))
	{
		f.aim = (f.actionLocked ? IsAboveSwing(other, params) : (input & InUp) != 0) ? 1 : 0;
	}
}

// Ends finished actions. Runs for both players before either one acts.
void FinishAction(Fighter& f, const Fighter& other, const Params& params)
{
	if (IsAirAttack(f.action))
	{
		const AttackParams& attack = *GetAttack(params, f.action);
		if (f.airFrame == 0 && f.frame >= attack.startup + attack.active)
		{
			Enter(f, attack.recovery > 0 ? Action::Land : Action::Free, attack.recovery);
		}
		return;
	}
	// A fall ends on the ground, not after a set time.
	if (f.duration == 0 || f.frame < f.duration || f.action == Action::Falling)
	{
		return;
	}
	const Action ended = f.action;
	if (ended == Action::Turn)
	{
		f.facing = -f.facing;
	}
	// Getting up faces the opponent. A roll does not: rolling past someone leaves your back open
	// until you turn.
	if (ended == Action::Down)
	{
		f.facing = IsBehind(f, other) ? -f.facing : f.facing;
		f.grabSafe = params.wakeUpGrabSafety;
	}
	if (ended == Action::JumpStart)
	{
		Enter(f, Action::Jump, Max(1, params.jumpAirFrames));
		f.airFrame = 1;
		return;
	}
	if (ended == Action::Jump && params.jumpLanding > 0)
	{
		Enter(f, Action::Land, params.jumpLanding);
		return;
	}
	if (ended == Action::Roll)
	{
		f.afterRoll = params.rollAttackFrames;
		if (f.locked && IsBehind(f, other))
		{
			// The attack has to wait for this turn, so its time starts after it.
			f.afterRoll += Max(1, params.rollTurnFrames);
			Enter(f, Action::Turn, Max(1, params.rollTurnFrames));
			return;
		}
	}
	Enter(f, Action::Free, 0);
}

// The roll button was already down when the round started: dash without the usual wait.
void OpenWithDash(Fighter& f, const Params& params)
{
	f.lastInput |= InRoll;
	f.dashHeld = params.dashHoldFrames + 1;
	f.openingDash = 1;
}

// A short press of the roll button rolls when it is let go. A longer one dashes. Returns the roll.
int32_t HoldRollButton(Fighter& f, const Params& params, Input input)
{
	if (!(input & InRoll) || HeldDirection(input) != 0 || !CanAct(f))
	{
		f.openingDash = 0; // From here on, the button works as usual.
	}
	if (input & InRoll)
	{
		const bool pressed = (f.lastInput & InRoll) == 0;
		f.rollDirection = pressed ? 0 : f.rollDirection;
		f.dashHeld = pressed ? 1 : f.dashHeld > 0 ? Min(f.dashHeld, params.dashHoldFrames) + 1 : 0;
		f.rollDirection = HeldDirection(input) != 0 ? HeldDirection(input) : f.rollDirection;
		return 0;
	}
	const bool tapped = f.dashHeld > 0 && f.dashHeld <= params.dashHoldFrames;
	f.dashHeld = 0;
	return tapped ? InRoll : 0;
}

bool WantsToDash(const Fighter& f, const Fighter& other, const Params& params, Input input)
{
	const bool opening = f.openingDash && !IsBehind(f, other);
	const int32_t held = HeldDirection(input) != 0 ? HeldDirection(input) : opening ? f.facing : 0;
	if (!CanAct(f) || held == 0 || f.dashHeld <= params.dashHoldFrames || f.stamina <= 0)
	{
		return false;
	}
	// Locked, an attack is always for the opponent: it does not wait for you to run somewhere else first.
	const bool attacks = f.buffered == InLight || f.buffered == InHeavy;
	return !(f.locked && attacks && (IsBehind(f, other) || held != f.facing));
}

// Remembers the newest press for a few frames, so a slightly early press still counts.
void ReadButtons(Fighter& f, const Params& params, Input input)
{
	const int32_t newButtons = input & ~f.lastInput;
	const int32_t pressed = (newButtons & kActionButtons) | HoldRollButton(f, params, input);
	f.lastInput = input;
	if (pressed != 0)
	{
		f.buffered = pressed & -pressed; // Lowest bit: one button at a time.
		f.bufferFrames = params.inputBuffer + 1;
		f.waited = 0;
	}

	// Lock and manual can be switched at any time. An attack keeps the mode it started in.
	if (newButtons & InLock)
	{
		f.locked = f.locked ? 0 : 1;
		if (f.action == Action::Turn)
		{
			Enter(f, Action::Free, 0); // The two modes turn at different speeds.
		}
	}
}

void Act(Fighter& f, const Fighter& other, const Params& params, Input input)
{
	ReadButtons(f, params, input);

	// A light waits for the turn and then comes out the new way. Otherwise, pressing light
	// repeatedly would restart the turn every time. Rolls and jumps come out at once, and a heavy
	// turns while it winds up. A low heavy has no wind-up to turn in, so it waits too.
	// A dash goes the way you hold, even when locked. Away from the opponent, that shows your back.
	const bool dash = WantsToDash(f, other, params, input);
	const bool turn = WantsToTurn(f, other, input, f.locked && !dash, f.action == Action::Turn);
	const bool waiting = CanAct(f) && turn && (f.buffered == InLight || (f.buffered == InHeavy && AttacksLow(f, input)));
	if (waiting && f.locked)
	{
		// The lock turned you around, not you: a backstab needs a new press once you face their back.
		f.waited = 1;
	}

	if (f.action == Action::HeavyCharge)
	{
		UpdateCharge(f, other, params, input);
	}
	else if (f.action == Action::Heavy && !f.actionLocked && f.frame < params.heavy.startup)
	{
		TurnDuringAction(f, other, params, input);
	}
	else if (f.action == Action::Jump || IsAirAttack(f.action))
	{
		ActInAir(f, other, params, input);
	}
	else if (CanAct(f))
	{
		if (f.buffered != 0 && !waiting && StartFromButton(f, other, params, f.buffered, input))
		{
			f.buffered = 0;
			f.bufferFrames = 0;
		}
		else if (turn)
		{
			// A turn restarts if another action interrupts it.
			// It comes before blocking, because a block cannot cover your back anyway.
			if (f.action != Action::Turn)
			{
				// Turning back to the opponent is no faster with a dash.
				const bool slow = f.locked && (!dash || IsBehind(f, other));
				Enter(f, Action::Turn, TurnLength(params, slow));
			}
		}
		else if (dash)
		{
			if (f.action != Action::Dash)
			{
				Enter(f, Action::Dash, 0);
			}
		}
		else if (input & InBlock)
		{
			if (f.action != Action::Block)
			{
				Enter(f, Action::Block, 0);
			}
		}
		else if (WantsToCrouch(input))
		{
			if (f.action != Action::Crouch)
			{
				Enter(f, Action::Crouch, 0);
			}
		}
		else if (f.action != Action::Free)
		{
			Enter(f, Action::Free, 0);
		}
	}
	Aim(f, other, params, input);

	if (!waiting && f.bufferFrames > 0 && --f.bufferFrames == 0)
	{
		f.buffered = 0;
	}
}

// Distance covered on this frame when `total` is spread evenly over `frames` frames.
int32_t MoveOnFrame(int32_t total, int32_t frame, int32_t frames)
{
	if (frames <= 0 || frame < 0 || frame >= frames)
	{
		return 0;
	}
	return total * (frame + 1) / frames - total * frame / frames;
}

// Height after `frame` frames in the air. The jump lands exactly on its last frame.
int32_t JumpHeight(const Params& params, int32_t frame)
{
	const int64_t frames = Max(1, params.jumpAirFrames);
	return static_cast<int32_t>(4 * int64_t{params.jumpHeight} * frame * (frames - frame) / (frames * frames));
}

// Drift is steered in manual, and goes toward the opponent when locked.
int32_t JumpDrift(const Fighter& f, const Fighter& other, const Params& params, Input input)
{
	const int32_t perFrame = params.jumpDrift / Max(1, params.jumpAirFrames);
	return f.actionLocked ? Clamp(other.x - f.x, -perFrame, perFrame) : HeldDirection(input) * perFrame;
}

// Hit out of the air, or dead in it: straight down, as fast as a jump comes down from its top.
void Fall(Fighter& f, const Params& params)
{
	const int64_t frames = Max(1, params.jumpAirFrames);
	const int64_t drop = 4 * int64_t{params.jumpHeight} * (2 * f.frame + 1) / (frames * frames);
	f.y = drop < f.y ? f.y - Max(1, static_cast<int32_t>(drop)) : 0;
	if (f.y == 0 && f.action == Action::Falling)
	{
		Enter(f, Action::Down, Max(1, f.duration - f.frame));
	}
}

void Move(Fighter& f, const Fighter& other, const Params& params, Input input)
{
	int32_t moved = 0;
	if (f.action == Action::Free || f.action == Action::Block || f.action == Action::Crouch)
	{
		const int32_t held = HeldDirection(input);
		const int32_t speed = held == f.facing ? params.walkForward : params.walkBack;
		const int32_t percent = f.action == Action::Block ? params.blockWalkPercent
			: f.action == Action::Crouch ? params.crouchWalkPercent : 100;
		f.x += held * (speed * percent / 100);
	}
	else if (f.action == Action::Dash)
	{
		f.x += f.facing * params.dashSpeed;
	}
	else if (f.action == Action::Roll)
	{
		moved = MoveOnFrame(f.moveTotal, f.frame, params.rollMoveFrames);
	}
	else if (f.airFrame > 0)
	{
		const int32_t frames = Max(1, params.jumpAirFrames);
		f.x += MoveOnFrame(f.airTotal, f.airFrame - 1, frames) + JumpDrift(f, other, params, input);
		f.y = JumpHeight(params, Min(f.airFrame, frames));
		if (f.airFrame >= frames)
		{
			f.airFrame = 0; // Landed.
		}
	}
	else if (f.y > 0)
	{
		Fall(f, params);
	}
	else if (f.action == Action::Backstab)
	{
		// The grab stays in place. Only the stab after it steps forward.
		const int32_t grabEnd = GrabEnd(params);
		moved = MoveOnFrame(f.moveTotal, f.frame - grabEnd, params.backstab.stab.startup - grabEnd);
	}
	else if (f.action == Action::Light || f.action == Action::RollLight)
	{
		const int32_t start = GetAttack(params, f.action)->startup + params.lightStepDelay;
		moved = MoveOnFrame(f.moveTotal, f.frame - start, params.lightStepFrames);
	}
	else if (const AttackParams* attack = IsAirAttack(f.action) ? nullptr : GetAttack(params, f.action))
	{
		moved = MoveOnFrame(f.moveTotal, f.frame, attack->startup);
	}
	f.x += moved;
	f.moved += moved;
}

void KeepOnStage(Fighter& f, const Params& params)
{
	const int32_t limit = params.stageHalfWidth - params.bodyHalfWidth;
	f.x = Clamp(f.x, -limit, limit);
}

// Which side of `a` to put `b` on: 1 = right. The slots matter only if all of this is equal.
int32_t SideOf(const Fighter& a, const Fighter& b)
{
	if (a.x != b.x)
	{
		return b.x > a.x ? 1 : -1;
	}
	// On the exact same spot, as when landing on someone in a corner, they end up facing each other.
	if (a.facing != b.facing)
	{
		return a.facing;
	}
	// Facing the same way, the newcomer gives way toward the middle of the stage: the higher one, or
	// the one whose action started later, or the one who is free if both started at once.
	const bool aGivesWay = a.y != b.y ? a.y > b.y : a.frame != b.frame ? a.frame < b.frame : a.action <= b.action;
	return aGivesWay == (a.x > 0) ? 1 : -1;
}

void KeepApart(State& s, const Params& params)
{
	Fighter& a = s.p[0];
	Fighter& b = s.p[1];
	KeepOnStage(a, params);
	KeepOnStage(b, params);

	// Rolls pass through bodies.
	if (a.action == Action::Roll || b.action == Action::Roll)
	{
		return;
	}
	// So do feet that are high enough. Landing on someone pushes you off to the nearer side.
	if (Abs(a.y - b.y) >= params.passHeight)
	{
		return;
	}
	const int32_t overlap = 2 * params.bodyHalfWidth - Abs(b.x - a.x);
	if (overlap <= 0)
	{
		return;
	}
	const int32_t side = SideOf(a, b);
	const int32_t half = (overlap + 1) / 2; // Rounded the same way for both, so sides stay fair.
	a.x -= side * half;
	b.x += side * half;
	KeepOnStage(a, params);
	KeepOnStage(b, params);

	// Against a wall, the other player has to give way.
	const int32_t left = 2 * params.bodyHalfWidth - Abs(b.x - a.x);
	if (left > 0)
	{
		const int32_t wall = params.stageHalfWidth - params.bodyHalfWidth;
		if (Abs(a.x) == wall)
		{
			b.x += side * left;
		}
		else
		{
			a.x -= side * left;
		}
	}
}

bool Overlaps(const Box& a, const Box& b)
{
	return a.left <= b.right && a.right >= b.left && a.bottom < b.top && a.top > b.bottom;
}

enum class Outcome { None, Avoided, Hit, Blocked, Grabbed, Critical };

Outcome ResolveAttack(const State& s, const Params& params, int32_t attackerIndex)
{
	const Fighter& attacker = s.p[attackerIndex];
	const Fighter& defender = s.p[1 - attackerIndex];
	Box grab;
	if (GetGrabBox(s, params, attackerIndex, grab))
	{
		// Their back must still be there when the grab reaches it, not only at the press.
		const bool caught = IsAtTheirBack(attacker, defender, params.backstab.grabRange)
			&& !IsInvulnerable(defender, params);
		return caught ? Outcome::Grabbed : Outcome::None;
	}

	Box hitbox;
	if (attacker.hasHit || !GetHitbox(s, params, attackerIndex, hitbox))
	{
		return Outcome::None;
	}
	if (defender.action == Action::Dead || defender.action == Action::CriticalHit
		|| defender.action == Action::Down || defender.action == Action::Falling)
	{
		return Outcome::None;
	}

	if (attacker.action == Action::Riposte)
	{
		// The opening must still be there when the blow lands.
		return CanRiposte(attacker, defender, params) ? Outcome::Critical : Outcome::None;
	}

	const Box body = GetBody(defender, params);
	// An upward swing also catches someone who is just crossing over.
	Box arm;
	const bool touching = (attacker.aim || !IsBehind(attacker, defender))
		&& (Overlaps(hitbox, body) || (GetArmBox(defender, params, arm) && Overlaps(hitbox, arm)));
	if (!touching)
	{
		return Outcome::None;
	}
	const bool underLegs = AreLegsSafe(defender, params) && hitbox.top <= body.bottom + params.legHeight;
	if (underLegs || IsInvulnerable(defender, params))
	{
		return Outcome::Avoided;
	}
	// Blocking only covers the front.
	if (!IsBehind(defender, attacker) && IsGuarding(defender))
	{
		return Outcome::Blocked;
	}
	return Outcome::Hit;
}

void TakeDamage(Fighter& f, int32_t damage)
{
	f.health = Max(0, f.health - damage);
	f.buffered = 0;
	f.bufferFrames = 0;
}

bool IsHeavyAttack(Action action)
{
	return action == Action::Heavy || action == Action::DashHeavy || action == Action::RollHeavy || action == Action::AirHeavy;
}

// `before` is the state both attacks were judged on, so a trade treats both players the same.
void ApplyOutcome(State& s, const State& before, const Params& params, int32_t attackerIndex, Outcome outcome)
{
	Fighter& attacker = s.p[attackerIndex];
	Fighter& defender = s.p[1 - attackerIndex];
	const Fighter& was = before.p[attackerIndex];
	const AttackParams* attack = GetAttack(params, was.action);
	if (outcome == Outcome::None || attack == nullptr)
	{
		return;
	}
	if (outcome == Outcome::Avoided)
	{
		defender.events |= EvAvoided;
		return;
	}

	attacker.hasHit = 1;
	if ((outcome == Outcome::Hit || outcome == Outcome::Grabbed)
		&& IsRecovering(before.p[1 - attackerIndex], params))
	{
		defender.events |= EvPunished;
	}
	const int32_t attackerLeft = FramesUntilFree(was, params);
	// An air attack stuns for a fixed time, so hitting early in the fall leaves less of it.
	const int32_t stun = IsAirAttack(was.action) ? attack->recovery : attackerLeft;

	switch (outcome)
	{
	case Outcome::Blocked:
		s.hitStop = Max(s.hitStop, params.hitStopBlock);
		SpendStamina(defender, params, attack->blockStamina);
		if (defender.stamina <= 0)
		{
			// No pushback, so the attacker stays close enough for a riposte.
			Enter(defender, Action::GuardBroken, Max(1, params.guardBreakStun));
			defender.events |= EvGuardBreak;
		}
		else
		{
			defender.x += was.facing * attack->blockPushback;
			Enter(defender, Action::BlockStun, Max(1, stun + attack->blockAdvantage));
			defender.events |= EvBlocked;
		}
		break;

	case Outcome::Hit:
	{
		s.hitStop = Max(s.hitStop, IsHeavyAttack(was.action) ? params.hitStopHeavy : params.hitStopLight);
		TakeDamage(defender, DamageOf(was, *attack, params));
		if (HasArmor(before.p[1 - attackerIndex], params))
		{
			defender.events |= EvHit | EvArmored;
			break;
		}
		defender.x += was.facing * attack->pushback;
		// Being hit from behind spins you around, so it does not set up a backstab.
		defender.facing = -was.facing;
		if (defender.y > 0)
		{
			Enter(defender, Action::Falling, Max(1, attackerLeft + params.knockdownAdvantage));
		}
		else
		{
			Enter(defender, Action::HitStun, Max(1, stun + attack->hitAdvantage));
		}
		defender.events |= EvHit;
		break;
	}

	case Outcome::Grabbed:
	{
		// Both are locked together from here. The damage comes later, in LandCritical.
		const BackstabParams& backstab = params.backstab;
		const int32_t length = Max(1, backstab.criticalFrames);
		Enter(attacker, Action::Critical, length);
		Enter(defender, Action::CriticalHit, Max(1, length + params.knockdownAdvantage));
		defender.buffered = 0;
		defender.bufferFrames = 0;
		attacker.events |= EvBackstab;
		break;
	}

	case Outcome::Critical:
		TakeDamage(defender, attack->damage);
		defender.x += was.facing * attack->pushback;
		Enter(defender, Action::Down, Max(1, attackerLeft + params.knockdownAdvantage));
		defender.events |= EvHit;
		attacker.events |= EvRiposte;
		break;

	default:
		break;
	}
}

// The blow of a backstab, some time after the grab.
void LandCritical(State& s, const Params& params, int32_t attackerIndex)
{
	Fighter& attacker = s.p[attackerIndex];
	Fighter& defender = s.p[1 - attackerIndex];
	const int32_t lastFrame = Max(1, params.backstab.criticalFrames) - 1;
	if (attacker.action != Action::Critical || attacker.hasHit
		|| attacker.frame < Min(params.backstab.criticalDamageFrame, lastFrame))
	{
		return;
	}
	attacker.hasHit = 1;
	TakeDamage(defender, params.backstab.criticalDamage);
	defender.x += attacker.facing * params.backstab.criticalPushback;
	defender.events |= EvCriticalDamage;
	Enter(defender, Action::Down, Max(1, attacker.duration - attacker.frame + params.knockdownAdvantage));
}

void RegenStamina(Fighter& f, const Params& params)
{
	if (f.action == Action::Dash)
	{
		f.stamina = Max(0, f.stamina - params.dashStamina);
		f.dashHeld = f.stamina > 0 ? f.dashHeld : 0;
		return;
	}
	if (f.regenDelay > 0)
	{
		--f.regenDelay;
		return;
	}
	const bool resting = f.action == Action::Free || f.action == Action::Crouch || f.action == Action::Turn || f.action == Action::HitStun
		|| f.action == Action::Down || f.action == Action::Falling;
	const bool blocking = f.action == Action::Block || f.action == Action::BlockStun;
	const int32_t regen = resting ? params.staminaRegen : blocking ? params.staminaRegenBlocking : 0;
	f.stamina = Min(params.maxStamina, f.stamina + regen);
}

void PlaceFighters(State& s, const Params& params)
{
	for (int32_t i = 0; i < 2; ++i)
	{
		Fighter& f = s.p[i];
		const int32_t heldButtons = f.lastInput; // A held button must not count as a new press.
		const int32_t locked = f.locked;
		f = Fighter{};
		f.lastInput = heldButtons;
		f.locked = locked;
		f.facing = i == 0 ? 1 : -1;
		f.x = -f.facing * (params.startDistance / 2);
		f.action = Action::Free;
		f.health = params.maxHealth;
		f.stamina = params.maxStamina;
		if (heldButtons & InRoll)
		{
			OpenWithDash(f, params);
		}
	}
}

void CheckRoundOver(State& s, const Params& params)
{
	if (s.roundOver > 0)
	{
		if (--s.roundOver == 0)
		{
			++s.round;
			PlaceFighters(s, params);
		}
		return;
	}
	const bool dead0 = s.p[0].health <= 0;
	const bool dead1 = s.p[1].health <= 0;
	if (!dead0 && !dead1)
	{
		return;
	}
	for (int32_t i = 0; i < 2; ++i)
	{
		if (s.p[i].health <= 0)
		{
			Enter(s.p[i], Action::Dead, 0);
			s.p[i].events |= EvDeath;
		}
	}
	// A double knockout counts for nobody.
	if (dead0 != dead1)
	{
		++s.wins[dead0 ? 1 : 0];
	}
	s.roundOver = Max(1, params.roundOverFrames);
}
} // namespace

State MakeState(const Params& params)
{
	State s{};
	s.round = 1;
	s.p[0].locked = s.p[1].locked = 1;
	PlaceFighters(s, params);
	return s;
}

void Step(State& s, const Params& params, Input input0, Input input1)
{
	const Input inputs[2] = {input0, input1};

	for (Fighter& f : s.p)
	{
		f.events = 0;
	}

	if (s.hitStop > 0)
	{
		--s.hitStop;
		for (int32_t i = 0; i < 2 && s.roundOver == 0; ++i)
		{
			ReadButtons(s.p[i], params, inputs[i]);
		}
		s.p[0].lastInput = input0;
		s.p[1].lastInput = input1;
		++s.frame;
		return;
	}

	// Both players decide from the same moment, so neither slot has an edge.
	{
		const State before = s;
		FinishAction(s.p[0], before.p[1], params);
		FinishAction(s.p[1], before.p[0], params);
	}
	{
		const State before = s;
		for (int32_t i = 0; i < 2; ++i)
		{
			// The round is over: finish what was started, but take no new orders.
			s.p[i].dashHeld = s.roundOver > 0 ? 0 : s.p[i].dashHeld;
			if (s.frame < kOpeningFrames && (inputs[i] & ~s.p[i].lastInput & InRoll))
			{
				OpenWithDash(s.p[i], params);
			}
			Act(s.p[i], before.p[1 - i], params, s.roundOver > 0 ? Input{0} : inputs[i]);
			s.p[i].lastInput = inputs[i];
		}
	}

	{
		const State before = s;
		for (int32_t i = 0; i < 2; ++i)
		{
			Move(s.p[i], before.p[1 - i], params, s.roundOver > 0 ? Input{0} : inputs[i]);
		}
	}
	KeepApart(s, params);

	{
		const State before = s;
		const Outcome outcomes[2] = {ResolveAttack(before, params, 0), ResolveAttack(before, params, 1)};
		ApplyOutcome(s, before, params, 0, outcomes[0]);
		ApplyOutcome(s, before, params, 1, outcomes[1]);
	}
	for (int32_t i = 0; i < 2; ++i)
	{
		LandCritical(s, params, i);
		if (s.p[i].action == Action::Backstab && s.p[i].frame == GrabEnd(params))
		{
			s.p[i].events |= EvGrabMissed;
		}
		const WhiffParams* whiff = FindWhiff(params, s.p[i].action);
		if (whiff != nullptr && !s.p[i].hasHit)
		{
			const AttackParams& attack = *GetAttack(params, s.p[i].action);
			s.p[i].duration += s.p[i].frame == attack.startup + attack.active - 1 ? whiff->recovery : 0;
		}
	}
	KeepApart(s, params);

	for (Fighter& f : s.p)
	{
		RegenStamina(f, params);
		f.grabSafe = Max(0, f.grabSafe - 1);
		f.afterRoll = Max(0, f.afterRoll - 1);
		f.airFrame += f.airFrame > 0 ? 1 : 0;
		++f.frame;
	}
	CheckRoundOver(s, params);
	++s.frame;
}

uint32_t Checksum(const State& s)
{
	// FNV-1a over every field, one 32-bit value at a time.
	uint32_t hash = 2166136261u;
	const auto add = [&hash](int32_t value)
	{
		hash = (hash ^ static_cast<uint32_t>(value)) * 16777619u;
		hash ^= hash >> 15;
	};
	add(s.frame);
	add(s.round);
	add(s.roundOver);
	add(s.hitStop);
	add(s.wins[0]);
	add(s.wins[1]);
	for (const Fighter& f : s.p)
	{
		add(f.x);
		add(f.y);
		add(f.facing);
		add(static_cast<int32_t>(f.action));
		add(f.frame);
		add(f.duration);
		add(f.moveTotal);
		add(f.moved);
		add(f.hasHit);
		add(f.charge);
		add(f.chargeTurn);
		add(f.locked);
		add(f.actionLocked);
		add(f.aim);
		add(f.airFrame);
		add(f.airTotal);
		add(f.grabSafe);
		add(f.health);
		add(f.stamina);
		add(f.regenDelay);
		add(f.lastInput);
		add(f.dashHeld);
		add(f.openingDash);
		add(f.rollDirection);
		add(f.afterRoll);
		add(f.buffered);
		add(f.bufferFrames);
		add(f.waited);
		add(static_cast<int32_t>(f.events));
	}
	return hash;
}

const AttackParams* FindAttack(const Params& params, Action action)
{
	return GetAttack(params, action);
}

const WhiffParams* FindWhiff(const Params& params, Action action)
{
	switch (action)
	{
	case Action::Light:
	case Action::RollLight:
	case Action::DashLight: return &params.lightWhiff;
	case Action::Heavy:
	case Action::RollHeavy:
	case Action::DashHeavy: return &params.heavyWhiff;
	default: return nullptr;
	}
}

bool GetHitbox(const State& state, const Params& params, int32_t player, Box& out)
{
	const Fighter& f = state.p[player];
	const AttackParams* attack = GetAttack(params, f.action);
	if (attack == nullptr || f.frame < attack->startup || f.frame >= attack->startup + attack->active)
	{
		return false;
	}
	// A step that is still to come counts already: the sword reaches where the body will bring it.
	const int32_t reach = f.aim ? attack->reach * params.upSwingReach / 100 : attack->reach;
	const int32_t tip = f.x + f.facing * reach + f.moveTotal - f.moved;
	out.left = Min(f.x, tip);
	out.right = Max(f.x, tip);
	out.bottom = f.y;
	out.top = f.y + SwingHeight(f, params);
	if (f.aim)
	{
		// Above the head: it passes over anyone standing on the ground.
		out.bottom = f.y + params.bodyHeight;
		out.top = out.bottom + params.upSwingHeight;
	}
	else if (IsAirAttack(f.action))
	{
		out.bottom = f.y - params.airSwingBelow;
	}
	return true;
}

bool GetGrabBox(const State& state, const Params& params, int32_t player, Box& out)
{
	const Fighter& f = state.p[player];
	if (f.action != Action::Backstab || f.frame < params.backstab.grabStartup || f.frame >= GrabEnd(params))
	{
		return false;
	}
	const int32_t tip = f.x + f.facing * params.backstab.grabRange;
	out.left = Min(f.x, tip);
	out.right = Max(f.x, tip);
	out.bottom = f.y;
	out.top = f.y + params.bodyHeight;
	return true;
}

Box GetBody(const Fighter& f, const Params& params)
{
	return {f.x - params.bodyHalfWidth, f.x + params.bodyHalfWidth, f.y, f.y + params.bodyHeight};
}

bool IsGuarding(const Fighter& f)
{
	return f.action == Action::Block || f.action == Action::BlockStun
		|| (f.action == Action::Dash && (f.lastInput & InBlock));
}

bool IsLow(Action action)
{
	return action == Action::Crouch || action == Action::RollLight || action == Action::RollHeavy;
}

bool GetArmBox(const Fighter& f, const Params& params, Box& out)
{
	const WhiffParams* whiff = FindWhiff(params, f.action);
	if (whiff == nullptr || f.aim || whiff->armReach <= 0)
	{
		return false;
	}
	const AttackParams& attack = *GetAttack(params, f.action);
	const int32_t sinceOut = f.frame - attack.startup;
	if (sinceOut < 0 || sinceOut >= attack.active + whiff->armLinger)
	{
		return false;
	}
	const int32_t hand = f.x + f.facing * whiff->armReach;
	out = {Min(f.x, hand), Max(f.x, hand), f.y, f.y + SwingHeight(f, params)};
	return true;
}

bool AreLegsSafe(const Fighter& f, const Params& params)
{
	const int32_t sincePress = f.action == Action::JumpStart ? f.frame
		: f.airFrame > 0 ? Max(1, params.jumpStartup) + f.airFrame - 1 : params.jumpLegSafeFrames;
	return sincePress < params.jumpLegSafeFrames;
}

bool IsInvulnerable(const Fighter& f, const Params& params)
{
	return (f.action == Action::Roll && f.frame < params.rollInvulnerable)
		|| f.action == Action::Critical || f.action == Action::CriticalHit
		|| f.action == Action::Down || f.action == Action::Falling || f.action == Action::Dead;
}

bool HasArmor(const Fighter& f, const Params& params)
{
	const ChargeParams& charge = params.heavyCharge;
	if (f.action == Action::HeavyCharge)
	{
		return f.frame >= charge.armorFrames;
	}
	return f.action == Action::Heavy && charge.minFrames + f.charge >= charge.armorFrames
		&& f.frame < params.heavy.startup + params.heavy.active;
}

bool IsRecovering(const Fighter& f, const Params& params)
{
	if (const AttackParams* attack = GetAttack(params, f.action))
	{
		return f.frame >= attack->startup + attack->active;
	}
	return f.action == Action::Land || (f.action == Action::Roll && f.frame >= params.rollInvulnerable);
}

bool IsOpponentBehind(const State& state, int32_t player)
{
	return IsBehind(state.p[player], state.p[1 - player]);
}

int32_t TurnLength(const Params& params, bool locked)
{
	return Max(1, locked ? params.turnFrames : params.manualTurnFrames);
}

bool CanAct(const Fighter& f)
{
	return f.action == Action::Free || f.action == Action::Turn || f.action == Action::Block
		|| f.action == Action::Crouch || f.action == Action::Dash;
}

int32_t ChargePercent(const Fighter& f, const Params& params)
{
	const int32_t held = f.action == Action::HeavyCharge ? f.frame - params.heavyCharge.minFrames
		: f.action == Action::Heavy ? f.charge : 0;
	return 100 * Clamp(held, 0, ChargeRange(params)) / ChargeRange(params);
}

int32_t FramesUntilFree(const Fighter& f, const Params& params)
{
	const int32_t airLeft = f.airFrame > 0 ? Max(1, params.jumpAirFrames) + 1 - f.airFrame : 0;
	if (IsAirAttack(f.action))
	{
		const AttackParams& attack = *GetAttack(params, f.action);
		return Max(airLeft, attack.startup + attack.active - f.frame) + attack.recovery;
	}
	if (f.action == Action::Jump)
	{
		return airLeft + params.jumpLanding;
	}
	return CanAct(f) || f.duration == 0 ? 0 : Max(0, f.duration - f.frame);
}

const char* ActionName(Action action)
{
	switch (action)
	{
	case Action::Free: return "Free";
	case Action::Turn: return "Turning";
	case Action::Light: return "Light";
	case Action::HeavyCharge: return "Charging";
	case Action::Heavy: return "Heavy";
	case Action::Backstab: return "Backstab";
	case Action::Critical: return "Backstab critical";
	case Action::Riposte: return "Riposte";
	case Action::Roll: return "Roll";
	case Action::Block: return "Block";
	case Action::BlockStun: return "Block stun";
	case Action::HitStun: return "Hit stun";
	case Action::GuardBroken: return "Guard broken";
	case Action::CriticalHit: return "Critical hit";
	case Action::Down: return "Down";
	case Action::Dead: return "Dead";
	case Action::JumpStart: return "Jump startup";
	case Action::Jump: return "Jump";
	case Action::Land: return "Landing";
	case Action::Falling: return "Falling";
	case Action::AirLight: return "Jump light";
	case Action::AirHeavy: return "Jump heavy";
	case Action::Dash: return "Dash";
	case Action::DashLight: return "Dash light";
	case Action::DashHeavy: return "Dash heavy";
	case Action::Crouch: return "Crouch";
	case Action::RollLight: return "Rolling light";
	case Action::RollHeavy: return "Rolling heavy";
	}
	return "?";
}
} // namespace duel
