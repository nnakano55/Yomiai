#include "DuelCpu.h"
#include "DuelDummy.h"
#include "DuelSim.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <vector>

using namespace duel;

namespace
{
int failures = 0;

#define CHECK(condition) \
	do { if (!(condition)) { ++failures; std::printf("  FAILED line %d: %s\n", __LINE__, #condition); } } while (0)

constexpr Input kNone = 0;

// Most tests count frames, so they play without the freeze on impact.
Params WithoutHitStop()
{
	Params p;
	p.hitStopLight = p.hitStopHeavy = p.hitStopBlock = 0;
	return p;
}

// Past the first frames, in which a held roll button dashes at once. See TestOpeningDash.
State Running(const Params& params)
{
	State s = MakeState(params);
	s.frame = kOpeningFrames;
	return s;
}

struct Fight
{
	Params params = WithoutHitStop();
	State s = Running(params);

	void Place(int32_t cmApart)
	{
		s.p[0].x = -cmApart * kUnitsPerCm / 2;
		s.p[1].x = cmApart * kUnitsPerCm / 2;
	}
	void Do(Input a, Input b) { Step(s, params, a, b); }
	void Wait(int32_t frames) { for (int32_t i = 0; i < frames; ++i) Do(kNone, kNone); }
	// Player 0 lands a light. Stops just before the frame on which player 0 can act again.
	void LandLight()
	{
		Place(130);
		Do(InLight, kNone);
		while (!CanAct(s.p[0]) && s.p[0].frame < s.p[0].duration) Do(kNone, kNone);
	}
};

// Plays both sides' choices after a hit. Delays are counted from each side's first free frame.
struct Result { int32_t attackerLost; int32_t defenderLost; bool backstabbed; };
// `forward` holds the stick toward the defender after the press, which makes a heavy lunge.
Result AfterHit(int32_t attackDelay, Input attack, Input defense, bool holdDefense = false, bool forward = false)
{
	Fight f;
	f.LandLight();
	const int32_t advantage = f.params.light.hitAdvantage;
	const int32_t health0 = f.s.p[0].health;
	const int32_t health1 = f.s.p[1].health;
	bool backstabbed = false;
	for (int32_t t = 0; t < 60; ++t)
	{
		const bool aiming = forward && t > attackDelay && t <= attackDelay + f.params.heavyCharge.minFrames;
		const Input a = t == attackDelay ? attack : aiming ? InRight : kNone;
		const Input d = t == advantage || (holdDefense && t > advantage) ? defense : kNone;
		f.Do(a, d);
		backstabbed |= (f.s.p[1].events & EvBackstab) != 0;
	}
	return {health0 - f.s.p[0].health, health1 - f.s.p[1].health, backstabbed};
}

void TestLightTiming()
{
	Fight f;
	f.Place(130);
	f.Do(InLight, kNone);
	int32_t frames = 0;
	while (f.s.p[1].health == f.params.maxHealth && frames < 100) { f.Do(kNone, kNone); ++frames; }
	CHECK(frames == f.params.light.startup);
	int32_t free0 = 0, free1 = 0;
	for (int32_t t = 1; t < 100 && (!free0 || !free1); ++t)
	{
		f.Do(kNone, kNone);
		if (!free0 && CanAct(f.s.p[0])) free0 = t;
		if (!free1 && CanAct(f.s.p[1])) free1 = t;
	}
	CHECK(free1 - free0 == f.params.light.hitAdvantage);
}

// A press up to `inputBuffer` frames early comes out on the first free frame. Earlier ones are lost.
void TestInputBuffer()
{
	const Params p;
	const struct { Input button; Action action; } cases[] = {
		{InLight, Action::Light}, {InHeavy, Action::HeavyCharge}, {InRoll, Action::Roll}};
	for (const auto& c : cases)
	{
		for (int32_t early = 0; early <= p.inputBuffer + 1; ++early)
		{
			Fight f;
			f.Place(600);
			f.Do(InLight, kNone);
			const int32_t firstFree = p.light.startup + p.light.active + p.light.recovery + p.lightWhiff.recovery;
			Action onFirstFree = Action::Free;
			for (int32_t t = 1; t <= firstFree; ++t)
			{
				// A roll counts from the release, one frame after the press.
				f.Do(t == firstFree - early - (c.button == InRoll ? 1 : 0) ? c.button : kNone, kNone);
				if (t == firstFree) onFirstFree = f.s.p[0].action;
			}
			CHECK((onFirstFree == c.action) == (early <= p.inputBuffer));
		}
	}
}

// The light's body stays put until the sword is out, and the lunge changes no range.
void TestLightStep()
{
	for (int32_t delay : {0, 3, 8})
	{
		Fight f;
		f.params.lightStepDelay = delay;
		f.Place(600);
		const int32_t start = f.s.p[0].x;
		const int32_t firstStep = f.params.light.startup + delay;
		for (int32_t t = 0; t < 60; ++t)
		{
			f.Do(t == 0 ? InLight : kNone, kNone);
			CHECK((f.s.p[0].x == start) == (t < firstStep));
		}
		CHECK(f.s.p[0].x == start + f.params.light.step);

		int32_t farthest = 0;
		for (int32_t cm = 70; cm < 400; ++cm)
		{
			Fight g;
			g.params.lightStepDelay = delay;
			g.Place(cm);
			g.Do(InLight, kNone);
			g.Wait(40);
			if (g.s.p[1].health < g.params.maxHealth) farthest = cm;
		}
		const int32_t range = f.params.light.reach + f.params.light.step + f.params.bodyHalfWidth;
		CHECK(farthest == range / kUnitsPerCm);
	}
}

// Player 0 misses with a light or a tapped heavy from `cmTooFar` out of range. Player 1 stands still until
// `reaction` frames after the sword is out, then walks in and presses light. True if any amount of walking works.
bool PunishesWhiff(const Params& params, Input button, int32_t cmTooFar, int32_t reaction)
{
	// A tapped heavy stays in place.
	const bool isLight = button == InLight;
	const int32_t reach = isLight ? params.light.reach + params.light.step : params.heavy.reach;
	const int32_t range = (reach + params.bodyHalfWidth) / kUnitsPerCm;
	const int32_t start = reaction + (isLight ? params.light.startup : params.heavyCharge.minFrames + params.heavy.startup);
	for (int32_t walk = 0; walk < 20; ++walk)
	{
		Fight f;
		f.params = params;
		f.Place(range + cmTooFar);
		for (int32_t t = 0; t < 90; ++t)
		{
			const Input b = t >= start && t < start + walk ? InLeft : t == start + walk ? InLight : kNone;
			f.Do(t == 0 ? button : InBlock, b);
		}
		if (f.s.p[0].health < params.maxHealth) return true;
	}
	return false;
}

void TestWhiffPunish()
{
	Params p;
	p.heavy.reach = 25000; // Outranges the light, so the light has to walk in.
	p.walkForward = 600;
	for (int32_t cm : {5, 20, 40})
	{
		for (Input button : {InLight, InHeavy})
		{
			CHECK(PunishesWhiff(p, button, cm, 15));
			Params old = p;
			old.lightWhiff = old.heavyWhiff = {0, 0, 0};
			CHECK(!PunishesWhiff(old, button, cm, 15));
		}
	}
	int32_t light = 0, heavy = 0;
	while (PunishesWhiff(p, InLight, 20, light + 1)) ++light;
	while (PunishesWhiff(p, InHeavy, 20, heavy + 1)) ++heavy;
	std::printf("  latest reaction that punishes a miss, after the sword is out: light %d frames, heavy %d\n", light, heavy);

	const struct { Input button; Action action; const AttackParams& attack; const WhiffParams& whiff; } cases[] = {
		{InLight, Action::Light, p.light, p.lightWhiff}, {InHeavy, Action::Heavy, p.heavy, p.heavyWhiff}};
	for (const auto& c : cases)
	{
		// The arm can be hit while the sword is out and shortly after, and then only the body.
		Fight arm;
		arm.Place(600);
		int32_t hittable = 0;
		for (int32_t t = 0; t < 90; ++t)
		{
			arm.Do(t == 0 ? c.button : kNone, kNone);
			Box box;
			hittable += GetArmBox(arm.s.p[0], p, box);
		}
		CHECK(hittable == c.attack.active + c.whiff.armLinger);

		// Only a miss costs the extra time.
		const int32_t normal = c.attack.startup + c.attack.active + c.attack.recovery;
		for (Input guard : {kNone, InBlock})
		{
			Fight f;
			f.Place(130);
			int32_t longest = 0;
			for (int32_t t = 0; t < 90; ++t)
			{
				f.Do(t == 0 ? c.button : kNone, guard);
				if (f.s.p[0].action == c.action) longest = f.s.p[0].duration;
			}
			CHECK(longest == normal);
		}
	}
}

// Guarding slows walking down, still covers the front, and never turns you around when locked.
void TestBlockWalk()
{
	const Params p;
	for (Input direction : {InRight, InLeft})
	{
		Fight f;
		f.Place(400);
		f.Do(InBlock, kNone);
		const int32_t start = f.s.p[0].x;
		for (int32_t t = 0; t < 20; ++t) f.Do(InBlock | direction, kNone);
		const int32_t speed = direction == InRight ? p.walkForward : -p.walkBack;
		CHECK(f.s.p[0].x - start == 20 * (speed * p.blockWalkPercent / 100));
		CHECK(f.s.p[0].action == Action::Block && f.s.p[0].facing == 1);
	}
	for (Input direction : {InRight, InLeft})
	{
		Fight f;
		f.Place(130);
		for (int32_t t = 0; t < 30; ++t) f.Do(InBlock | direction, t == 0 ? InLight : kNone);
		CHECK(f.s.p[0].health == p.maxHealth && f.s.p[0].stamina < p.maxStamina);
	}
}

// The roll button: letting go early rolls, and holding it with a direction dashes.
void TestDash()
{
	const Params p;
	for (int32_t held = 1; held <= p.dashHoldFrames + 1; ++held)
	{
		Fight f;
		f.Place(600);
		for (int32_t t = 0; t < held; ++t)
		{
			f.Do(InRoll | InRight, kNone);
			CHECK(f.s.p[0].action == (t < p.dashHoldFrames ? Action::Free : Action::Dash));
		}
		f.Do(kNone, kNone);
		const bool rolls = held <= p.dashHoldFrames;
		CHECK(f.s.p[0].action == (rolls ? Action::Roll : Action::Free));
		CHECK(!rolls || f.s.p[0].moveTotal == p.rollThroughDistance); // Toward the direction held during the press.
	}

	// Runs at its own speed until the stamina is gone, and starts again only with a new press.
	Fight run;
	run.params.stageHalfWidth = 1000000;
	run.Place(10000);
	for (int32_t t = 0; t < p.dashHoldFrames; ++t) run.Do(InRoll, kNone);
	const int32_t start = run.s.p[0].x;
	for (int32_t t = 0; t < 20; ++t) run.Do(InRoll | InRight, kNone);
	CHECK(run.s.p[0].x - start == 20 * p.dashSpeed && p.dashSpeed > p.walkForward);
	CHECK(run.s.p[0].stamina == p.maxStamina - 20 * p.dashStamina);
	int32_t frames = 20;
	while (run.s.p[0].stamina > 0 && frames < 2000) { run.Do(InRoll | InRight, kNone); ++frames; }
	std::printf("  a full stamina bar dashes for %d frames\n", frames);
	for (int32_t t = 0; t < 60; ++t)
	{
		run.Do(InRoll | InRight, kNone);
		CHECK(run.s.p[0].action == Action::Free);
	}

	// Locked, running away shows your back, and the slow turn follows.
	Fight away;
	away.Place(300);
	for (int32_t t = 0; t < 30; ++t) away.Do(InRoll | InLeft, kNone);
	CHECK(away.s.p[0].action == Action::Dash && away.s.p[0].facing == -1);
	int32_t turning = 0;
	while (away.s.p[0].facing == -1 && turning < 100) { away.Do(kNone, kNone); ++turning; }
	CHECK(turning == p.turnFrames + 1);

	// Attacking while you run away locked turns around first, and is a normal light.
	Fight back;
	back.Place(300);
	for (int32_t t = 0; t < 30; ++t) back.Do(InRoll | InLeft, kNone);
	for (int32_t t = 0; t < p.turnFrames + 1; ++t) back.Do(InRoll | InLeft | InLight, kNone);
	CHECK(back.s.p[0].action == Action::Light && back.s.p[0].facing == 1);

	// A jump out of a dash goes farther.
	int32_t landed[2] = {};
	for (int32_t dash : {0, 1})
	{
		Fight f = Fight();
		f.Place(1000);
		const Input hold = InRight | (dash ? InRoll : kNone);
		while (dash && f.s.p[0].action != Action::Dash) f.Do(hold, kNone);
		const int32_t from = f.s.p[0].x;
		for (int32_t t = 0; t < p.jumpStartup + p.jumpAirFrames; ++t) f.Do(hold | (t == 0 ? InJump : kNone), kNone);
		landed[dash] = f.s.p[0].x - from;
	}
	CHECK(landed[1] - landed[0] == p.dashJumpDistance - p.jumpForwardDistance);
}

// Holding the roll button when a round starts dashes at once: the way you hold, or else at the opponent.
void TestOpeningDash()
{
	const Params p;
	for (int32_t round : {1, 2})
	{
		// Online, the first inputs of a match are empty.
		for (int32_t late = 0; late < (round == 1 ? kOpeningFrames : 1); ++late)
		{
			for (int32_t player : {0, 1})
			{
				const Input toward = player == 0 ? InRight : InLeft;
				const Input away = player == 0 ? InLeft : InRight;
				for (Input way : {kNone, toward, away})
				{
					Fight f;
					f.s = MakeState(p);
					const Fighter& me = f.s.p[player];
					const auto hold = [&](Input input) { player == 0 ? f.Do(input, kNone) : f.Do(kNone, input); };
					if (round == 2)
					{
						f.s.p[1 - player].health = 0;
						while (f.s.round == 1) hold(InRoll | way);
					}
					f.Wait(late);
					const int32_t facing = me.facing;
					hold(InRoll | way);
					if (way == away)
					{
						CHECK(me.action == Action::Turn);
						for (int32_t t = 0; t < p.manualTurnFrames; ++t) hold(InRoll | way);
					}
					CHECK(me.action == Action::Dash && me.facing == (way == away ? -facing : facing));
					hold(InRoll | way);
					CHECK(me.action == Action::Dash);
					hold(kNone); // Letting go stops, and does not roll.
					CHECK(me.action != Action::Dash && me.action != Action::Roll);
					for (int32_t t = 0; t < 30; ++t) hold(kNone);
					hold(InRoll);
					CHECK(me.action == Action::Free); // A later press waits as usual.
					hold(kNone);
					CHECK(me.action == Action::Roll);
				}
			}
		}
	}

	// Let go before the round starts: nothing happens.
	Fight early;
	early.s.p[1].health = 0;
	while (early.s.round == 1) early.Do(early.s.roundOver > 1 || early.s.roundOver == 0 ? InRoll : kNone, kNone);
	early.Do(kNone, kNone);
	CHECK(early.s.p[0].action == Action::Free);

	// An attack out of it is a dash attack. After it, the button alone no longer dashes.
	Fight attack;
	attack.s = MakeState(p);
	attack.Do(InRoll, kNone);
	attack.Do(InRoll | InLight, kNone);
	CHECK(attack.s.p[0].action == Action::DashLight);
	for (int32_t t = 0; t < 90; ++t) attack.Do(InRoll, kNone);
	CHECK(attack.s.p[0].action == Action::Free);
}

// Each attack pushes a blocker by its own distance, apart from the one for a hit.
void TestBlockPushback()
{
	for (Input guard : {kNone, InBlock})
	{
		Fight f;
		f.params.light.pushback = 1500;
		f.params.light.blockPushback = 7700;
		f.Place(130);
		const int32_t start = f.s.p[1].x;
		f.Do(InLight, guard);
		while (f.s.p[1].action != Action::HitStun && f.s.p[1].action != Action::BlockStun) f.Do(kNone, guard);
		CHECK(f.s.p[1].x - start == (guard ? 7700 : 1500));
	}
	const Params p;
	for (const AttackParams* a : {&p.light, &p.heavy, &p.dashLight, &p.dashHeavy, &p.rollLight, &p.rollHeavy, &p.airLight, &p.airHeavy, &p.backstab.stab})
	{
		CHECK(a->blockPushback > a->pushback);
	}
}

// A light or a heavy right after a roll, or from a crouch, is a low attack.
void TestLowAttacks()
{
	const Params p;
	const struct { Input button; Action low; const AttackParams& attack; int32_t standing; } cases[] = {
		{InLight, Action::RollLight, p.rollLight, p.light.startup},
		{InHeavy, Action::RollHeavy, p.rollHeavy, p.heavyCharge.minFrames + p.heavy.startup}};
	for (const auto& c : cases)
	{
		// From a crouch: quicker than standing, and never charged.
		Fight f;
		f.Place(130);
		f.Wait(1);
		f.Do(InDown, kNone);
		CHECK(f.s.p[0].action == Action::Crouch);
		f.Do(Input(InDown | c.button), kNone);
		CHECK(f.s.p[0].action == c.low);
		int32_t frames = 0;
		while (f.s.p[1].health == p.maxHealth && frames < 100) { f.Do(Input(InDown | c.button), kNone); ++frames; }
		CHECK(frames == c.attack.startup && frames < c.standing);
		CHECK(p.maxHealth - f.s.p[1].health == c.attack.damage);

		// Out of a roll: pressed a little before its end, up to a few frames after it.
		for (int32_t late = -p.inputBuffer; late <= p.rollAttackFrames; ++late)
		{
			Fight roll;
			roll.params.stageHalfWidth = 200000;
			roll.Place(1500);
			roll.Do(InRoll, kNone);
			for (int32_t t = 0; t <= p.rollFrames + p.rollAttackFrames; ++t)
			{
				roll.Do(t == p.rollFrames + late ? c.button : kNone, kNone);
				CHECK(t >= p.rollFrames || roll.s.p[0].action == Action::Roll);
				if (t == p.rollFrames + (late > 0 ? late : 0))
				{
					CHECK((roll.s.p[0].action == c.low) == (late < p.rollAttackFrames));
				}
			}
		}

		// Rolled past them while locked: the turn comes first.
		Fight past;
		past.Place(100);
		past.Do(InRoll | InRight, kNone);
		for (int32_t t = 0; t < p.rollFrames - 4; ++t) past.Do(kNone, kNone);
		past.Do(c.button, kNone);
		for (int32_t t = 0; t < 3 + p.rollTurnFrames; ++t) past.Do(kNone, kNone);
		CHECK(past.s.p[0].action == Action::Turn);
		past.Do(kNone, kNone);
		CHECK(past.s.p[0].action == c.low && past.s.p[0].facing == -1);
	}

	// Crouching walks slowly, and blocking stands up.
	Fight walk;
	walk.Place(600);
	walk.Do(InDown, kNone);
	const int32_t start = walk.s.p[0].x;
	for (int32_t t = 0; t < 10; ++t) walk.Do(InDown | InRight, kNone);
	CHECK(walk.s.p[0].action == Action::Crouch);
	CHECK(walk.s.p[0].x - start == 10 * (p.walkForward * p.crouchWalkPercent / 100));
	walk.Do(InDown | InBlock, kNone);
	CHECK(walk.s.p[0].action == Action::Block);
}

// Counts jump-ins from many distances and with many timings, against someone who presses `button` once.
struct JumpIns { int32_t won; int32_t lost; };
JumpIns CountJumpIns(Input hold, Input button)
{
	JumpIns r{};
	for (int32_t cm = 200; cm <= 340; cm += 20)
	for (int32_t attack = 1; attack < 40; attack += 2)
	for (int32_t press = 0; press < 44; press += 3)
	{
		Fight f;
		f.Place(cm);
		for (int32_t t = 0; t < 75; ++t)
		{
			const Input a = Input((t < 6 ? InRight : 0) | (t == 0 ? InJump : 0) | (t == f.params.jumpStartup + attack ? InLight : 0));
			f.Do(a, Input(hold | (t == press ? button : kNone)));
		}
		const bool hurt0 = f.s.p[0].health < f.params.maxHealth, hurt1 = f.s.p[1].health < f.params.maxHealth;
		r.won += hurt1 && !hurt0;
		r.lost += hurt0 && !hurt1;
	}
	return r;
}

// The price of the low attacks: they lose to a jump.
void TestJumpInBeatsLow()
{
	const Params p;
	for (Input hold : {kNone, InDown})
	{
		Fight f;
		f.Place(420);
		for (int32_t t = 0; t < p.jumpStartup + 28; ++t) f.Do(Input(InRight | (t == 0 ? InJump : 0)), hold);
		f.Do(InLight, hold);
		while (f.s.p[1].health == p.maxHealth && f.s.p[0].action == Action::AirLight) f.Do(kNone, hold);
		CHECK(p.maxHealth - f.s.p[1].health == p.airLight.damage);
		CHECK(f.s.p[1].action == Action::HitStun);
	}
	const struct { const char* name; Input button; } cases[] = {{"light", InLight}, {"heavy", InHeavy}};
	for (const auto& c : cases)
	{
		const JumpIns standing = CountJumpIns(kNone, c.button), low = CountJumpIns(InDown, c.button);
		std::printf("  jump-ins on a standing %s: %d won, %d lost. On a low one: %d won, %d lost\n",
			c.name, standing.won, standing.lost, low.won, low.lost);
		CHECK(low.won * standing.lost > 2 * standing.won * low.lost);
	}
}

// No hit may guarantee the next one, not even the quickest: blocking on the first free frame always works.
// The one exception is meant to be there: a jump heavy that hits low guarantees a crouching light.
void TestNoCombos()
{
	int32_t jumpHeavyHits = 0, jumpHeavyCombos = 0;
	for (Input button : {InLight, InHeavy})
	for (int32_t kind = 0; kind < 4; ++kind) // Standing, low, out of a dash, out of a jump.
	for (int32_t timing = 0; timing < (kind == 3 ? 44 : 1); ++timing)
	{
		Fight f;
		f.Place(kind == 2 ? 600 : 130);
		const Input hold = kind == 1 ? InDown : kind == 2 ? Input(InRoll | InRight) : kNone;
		while (kind == 2 && f.s.p[1].x - f.s.p[0].x > 200 * kUnitsPerCm) f.Do(hold, kNone);
		for (int32_t t = 0; kind == 3 && t < timing; ++t) f.Do(t == 0 ? InJump : kNone, kNone);
		f.Do(Input(hold | button), kNone);
		int32_t health = f.params.maxHealth;
		bool wasHit = false;
		for (int32_t t = 0; t < 140; ++t)
		{
			// Mashes low lights, and the other side only blocks.
			f.Do(CanAct(f.s.p[0]) || f.s.p[0].duration - f.s.p[0].frame < 4 ? Input(InDown | (t % 2 ? InLight : 0)) : kNone, wasHit ? InBlock : kNone);
			const bool hitAgain = wasHit && f.s.p[1].stamina > 0 && f.s.p[1].health < health;
			CHECK(!hitAgain || (kind == 3 && button == InHeavy));
			jumpHeavyCombos += hitAgain;
			wasHit |= f.s.p[1].health < health;
			health = f.s.p[1].health;
		}
		jumpHeavyHits += kind == 3 && button == InHeavy && wasHit;
	}
	std::printf("  jump heavy into crouching light: guaranteed after %d of %d hits\n", jumpHeavyCombos, jumpHeavyHits);
	CHECK(jumpHeavyCombos > 0 && jumpHeavyCombos < jumpHeavyHits);
}

// Block held in a dash: the same speed, the front is covered, the back is not, and the dash carries on.
void TestDashGuard()
{
	const Params p;
	for (Input guard : {kNone, InBlock})
	{
		Fight f;
		f.Place(350);
		const Input run = Input(InRoll | InRight | guard);
		while (f.s.p[0].action != Action::Dash) f.Do(run, kNone);
		const int32_t start = f.s.p[0].x;
		f.Do(run, InLight);
		CHECK(f.s.p[0].x - start == p.dashSpeed && f.s.p[0].stamina > 0);
		bool blocked = false, hit = false, dashedAgain = false;
		for (int32_t t = 0; t < 60; ++t)
		{
			f.Do(run, kNone);
			blocked |= (f.s.p[0].events & EvBlocked) != 0;
			hit |= (f.s.p[0].events & EvHit) != 0;
			dashedAgain |= blocked && f.s.p[0].action == Action::Dash;
		}
		CHECK(guard ? blocked && !hit && dashedAgain : hit && !blocked);
	}

	// Running away locked shows your back, so the shield does not help.
	Fight away;
	away.Place(150);
	const Input run = InRoll | InLeft | InBlock;
	while (away.s.p[0].action != Action::Dash) away.Do(run, kNone);
	away.s.p[1].x = away.s.p[0].x + 100 * kUnitsPerCm;
	away.s.p[1].action = Action::Light;
	away.s.p[1].duration = 40;
	away.s.p[1].frame = p.light.startup;
	away.Do(run, kNone);
	CHECK(away.s.p[0].health == p.maxHealth - p.light.damage);
}

// Dash attacks reach far, hit for their own numbers, and leave a miss open.
void TestDashAttacks()
{
	const Params p;
	const struct { Input button; Action action; const AttackParams& attack; const WhiffParams& whiff; } cases[] = {
		{InLight, Action::DashLight, p.dashLight, p.lightWhiff}, {InHeavy, Action::DashHeavy, p.dashHeavy, p.heavyWhiff}};
	for (const auto& c : cases)
	{
		const int32_t reach = (c.attack.reach + c.attack.step + p.bodyHalfWidth) / kUnitsPerCm;
		for (int32_t cm : {120, reach, reach + 1})
		for (Input guard : {kNone, InBlock})
		{
			Fight f;
			f.Place(900);
			while (f.s.p[0].action != Action::Dash) f.Do(InRoll | InRight, guard);
			f.s.p[1].x = f.s.p[0].x + cm * kUnitsPerCm;
			f.Do(InRoll | InRight | c.button, guard);
			CHECK(f.s.p[0].action == c.action);
			int32_t free0 = 0, free1 = 0, longest = 0;
			for (int32_t t = 1; t < 120 && (!free0 || !free1); ++t)
			{
				f.Do(kNone, guard);
				longest = f.s.p[0].action == c.action ? f.s.p[0].duration : longest;
				if (!free0 && CanAct(f.s.p[0])) free0 = t;
				if (t > c.attack.startup && !free1 && CanAct(f.s.p[1])) free1 = t;
			}
			const int32_t lost = p.maxHealth - f.s.p[1].health;
			const int32_t normal = c.attack.startup + c.attack.active + c.attack.recovery;
			if (cm > reach)
			{
				CHECK(lost == 0 && longest == normal + c.whiff.recovery);
			}
			else
			{
				CHECK(lost == (guard ? 0 : c.attack.damage) && longest == normal);
				CHECK(free1 - free0 == (guard ? c.attack.blockAdvantage : c.attack.hitAdvantage));
			}
		}
	}
}

// Blocking gives up the turn: the attacker can act first.
void TestBlockedAttackerActsFirst()
{
	const Params p;
	const struct { Input button; const AttackParams& attack; } cases[] = {{InLight, p.light}, {InHeavy, p.heavy}};
	for (const auto& c : cases)
	{
		Fight f;
		f.Place(130);
		int32_t free0 = 0, free1 = 0;
		bool blocked = false;
		for (int32_t t = 0; t < 120 && (!free0 || !free1); ++t)
		{
			f.Do(t == 0 ? c.button : kNone, InBlock);
			blocked |= (f.s.p[1].events & EvBlocked) != 0;
			if (blocked && !free0 && CanAct(f.s.p[0])) free0 = t;
			if (blocked && !free1 && CanAct(f.s.p[1])) free1 = t;
		}
		CHECK(blocked && free1 - free0 == c.attack.blockAdvantage && free1 > free0);
	}
}

void TestAfterHitGuess()
{
	// Attack back: loses to an immediate light, beats a delayed one.
	Result r = AfterHit(0, InLight, InLight);
	CHECK(r.attackerLost == 0 && r.defenderLost > 0);
	r = AfterHit(12, InLight, InLight);
	CHECK(r.attackerLost > 0 && r.defenderLost == 0);

	// Roll away: avoids an immediate light, is caught by a delayed one.
	r = AfterHit(0, InLight, InRoll);
	CHECK(r.defenderLost == 0);
	int32_t caught = 0;
	for (int32_t delay = 0; delay < 30; ++delay)
	{
		caught += AfterHit(delay, InLight, InRoll).defenderLost > 0;
	}
	std::printf("  light catches a roll away on %d of 30 delays\n", caught);
	CHECK(caught >= 5);
	int32_t caughtHeavy = 0, caughtInPlace = 0;
	for (int32_t delay = 0; delay < 30; ++delay)
	{
		caughtHeavy += AfterHit(delay, InHeavy, InRoll, false, true).defenderLost > 0;
		caughtInPlace += AfterHit(delay, InHeavy, InRoll).defenderLost > 0;
	}
	std::printf("  tapped heavy catches a roll away on %d of 30 delays lunging, %d in place\n",
		caughtHeavy, caughtInPlace);
	CHECK(caughtHeavy >= 5);

	// Block: takes no damage from either.
	CHECK(AfterHit(0, InLight, InBlock, true).defenderLost == 0);
	CHECK(AfterHit(12, InLight, InBlock, true).defenderLost == 0);
}

// Player 1 rolls through player 0, turns around, then presses light at once.
bool RollThroughBackstab(int32_t cmApart, int32_t swingAt, bool block = false, Input swing = InLight)
{
	Fight f;
	f.Place(cmApart);
	for (int32_t t = 0; t < 90; ++t)
	{
		Input a = t == swingAt ? swing : kNone;
		if (block) a = InBlock;
		Input b = t == 0 ? static_cast<Input>(InRoll | InLeft) : kNone;
		if (t == 1 + f.params.rollFrames + f.params.rollTurnFrames) b = InLight; // The roll starts on the release.
		f.Do(a, b);
		if (f.s.p[1].events & EvBackstab) return true;
	}
	return false;
}

void TestBackstab()
{
	int32_t idle = 0, swinging = 0, heavy = 0, blocking = 0;
	for (int32_t cm = 70; cm <= 200; cm += 10)
	{
		idle += RollThroughBackstab(cm, -1);
		blocking += RollThroughBackstab(cm, -1, true);
		swinging += RollThroughBackstab(cm, 2);
		heavy += RollThroughBackstab(cm, 2, false, InHeavy);
	}
	std::printf("  backstab after rolling through, 14 distances: idle %d, blocking %d, light %d, heavy %d\n",
		idle, blocking, swinging, heavy);
	CHECK(idle == 0);
	CHECK(blocking == 0);
	CHECK(heavy >= 5);
}

// Player 0 lands a light, player 1 rolls through at once, player 0 turns and goes for the back.
void TestBackstabAfterTheyRollThrough()
{
	int32_t caught = 0;
	for (int32_t press = 0; press < 70; ++press)
	{
		Fight f;
		f.LandLight();
		bool grabbed = false;
		for (int32_t t = 0; t < 90; ++t)
		{
			const Input roll = t == f.params.light.hitAdvantage ? Input{InRoll | InLeft} : kNone;
			f.Do(t == press ? InLight : kNone, roll);
			grabbed |= (f.s.p[0].events & EvBackstab) != 0;
		}
		if (grabbed)
		{
			if (caught == 0) std::printf("  first press that works: %d frames after the light ends\n", press);
			++caught;
		}
	}
	std::printf("  presses that backstab a roll through: %d frames wide\n", caught);
	CHECK(caught >= 5);
}

// How many frames there are to press light and backstab someone who rolls past from `cmApart` away.
// Manual turns with the same press.
int32_t RollCatchWindow(const Params& params, int32_t cmApart, bool locked)
{
	int32_t caught = 0;
	for (int32_t press = 0; press < 70; ++press)
	{
		Fight f;
		f.params = params;
		f.Place(cmApart);
		f.s.p[0].locked = locked ? 1 : 0;
		bool grabbed = false;
		for (int32_t t = 0; t < 90; ++t)
		{
			const Input toward = f.s.p[1].x < f.s.p[0].x ? InLeft : InRight;
			const Input a = (t == press ? InLight : kNone) | (!locked && t >= press ? toward : kNone);
			f.Do(a, t == 0 ? Input{InRoll | InLeft} : kNone);
			grabbed |= (f.s.p[0].events & EvBackstab) != 0;
		}
		caught += grabbed ? 1 : 0;
	}
	return caught;
}

// Catching a roll is tight when locked and comfortable in manual, and each setting moves what it says.
void TestRollCatchLockedAndManual()
{
	Params p;
	p.turnFrames = 12;
	p.rollInvulnerable = 24;
	for (int32_t cm : {100, 130, 160})
	{
		const int32_t locked = RollCatchWindow(p, cm, true), manual = RollCatchWindow(p, cm, false);
		std::printf("  from %d cm: %d frames locked, %d in manual\n", cm, locked, manual);
		CHECK(locked >= 3 && manual >= locked + 8);

		Params slowLock = p;
		slowLock.turnFrames += 2;
		CHECK(RollCatchWindow(slowLock, cm, true) == locked - 2 && RollCatchWindow(slowLock, cm, false) == manual);
		Params openRoll = p;
		openRoll.rollTurnFrames += 2;
		CHECK(RollCatchWindow(openRoll, cm, true) == locked + 2 && RollCatchWindow(openRoll, cm, false) == manual + 2);
	}
}

// Rolling past someone does not turn you around by itself.
void TestRollEndsWithBackTurned()
{
	Fight f;
	f.Place(130);
	int32_t turned = 0;
	for (int32_t t = 0; t < 80 && !turned; ++t)
	{
		f.Do(kNone, t == 0 ? Input{InRoll | InLeft} : kNone);
		if (f.s.p[1].facing == 1) turned = t;
	}
	CHECK(turned == 1 + f.params.rollFrames + f.params.rollTurnFrames); // The roll starts on the release.
}

// Player 0 stands behind player 1 and presses light. Player 1 answers with `defense`.
struct GrabResult { bool caught; bool missed; int32_t lost; int32_t damageFrame; };
GrabResult TryGrab(int32_t cmApart, int32_t defenseAt, Input defense)
{
	Fight f;
	f.Place(cmApart);
	f.s.p[1].facing = 1; // Back turned to player 0.
	GrabResult r{false, false, 0, 0};
	for (int32_t t = 0; t < 60; ++t)
	{
		f.Do(t == 0 ? InLight : kNone, t == defenseAt ? defense : kNone);
		r.caught |= (f.s.p[0].events & EvBackstab) != 0;
		r.missed |= (f.s.p[0].events & EvGrabMissed) != 0;
		if (!r.damageFrame && f.s.p[1].health < f.params.maxHealth) r.damageFrame = t;
	}
	r.lost = f.params.maxHealth - f.s.p[1].health;
	return r;
}

void TestBackstabIsAGrab()
{
	const BackstabParams b = Params{}.backstab;

	// In range when the grab reaches out: locked in, with the damage later.
	GrabResult r = TryGrab(100, -1, kNone);
	CHECK(r.caught && !r.missed && r.lost == b.criticalDamage);
	CHECK(r.damageFrame == b.grabStartup + b.criticalDamageFrame);

	// Close enough to try, too far for the grab: the stab follows and hits normally.
	r = TryGrab(170, -1, kNone);
	CHECK(!r.caught && r.missed && r.lost == b.stab.damage);
	CHECK(r.damageFrame == b.stab.startup);

	// Rolling away dodges the grab.
	r = TryGrab(100, 2, InRoll | InRight);
	std::printf("  rolled out of the grab, then lost %d health\n", r.lost);
	CHECK(!r.caught && r.missed && r.lost < b.criticalDamage);

	// Too far even to try: a normal light attack.
	r = TryGrab(190, -1, kNone);
	CHECK(!r.caught && !r.missed && r.lost == Params{}.light.damage);

	// Never from the front.
	Fight f;
	f.Place(100);
	f.Do(InLight, kNone);
	CHECK(f.s.p[0].action == Action::Light);
}

// Backstabs and ripostes knock down: safe on the ground, up in time, and no backstab loop.
void TestKnockdown()
{
	const Params p;
	for (bool riposte : {false, true})
	{
		Fight f;
		f.Place(100);
		if (riposte)
		{
			f.s.p[1].action = Action::GuardBroken;
			f.s.p[1].duration = p.guardBreakStun;
		}
		else
		{
			f.s.p[1].facing = 1; // Back turned.
			f.params.turnFrames = 100;
		}
		int32_t down = -1, attackerFree = -1, up = -1, healthWhenDown = 0;
		for (int32_t t = 0; t < 200 && up < 0; ++t)
		{
			// Light at every chance: nothing may hit them on the ground.
			f.Do(t == 0 || (attackerFree >= 0 && t % 2 == 0) ? InLight : kNone, kNone);
			const Fighter& target = f.s.p[1];
			if (down < 0 && target.action == Action::Down)
			{
				down = t;
				healthWhenDown = target.health;
			}
			if (down >= 0 && attackerFree < 0 && CanAct(f.s.p[0])) attackerFree = t;
			if (down >= 0 && up < 0 && target.action != Action::Down) up = t;
			if (up < 0 && down >= 0) CHECK(target.health == healthWhenDown);
		}
		CHECK(down > 0 && up - attackerFree == p.knockdownAdvantage);
		CHECK(!IsOpponentBehind(f.s, 1));
	}

	// Behind someone who has just stood up: a grab cannot catch until the safety runs out.
	for (int32_t safe : {30, 0})
	{
		Fight f;
		f.Place(100);
		f.params.turnFrames = 100;
		f.s.p[1].facing = 1;
		f.s.p[1].grabSafe = safe;
		bool caught = false;
		for (int32_t t = 0; t < 25; ++t)
		{
			f.Do(t == 0 ? InLight : kNone, kNone);
			caught |= (f.s.p[0].events & EvBackstab) != 0;
		}
		CHECK(caught == (safe == 0));
	}
}

// Holds heavy for `held` frames, with `direction` held the whole time.
struct HeavyResult { int32_t hitFrame; int32_t lost; int32_t moved; };
HeavyResult HoldHeavy(int32_t cmApart, int32_t held, Input direction)
{
	Fight f;
	f.Place(cmApart);
	const int32_t start = f.s.p[0].x;
	HeavyResult r{0, 0, 0};
	for (int32_t t = 0; t < 120; ++t)
	{
		const bool charging = t < held;
		const Input buttons = charging ? InHeavy : kNone;
		// Stop walking once the swing is over, so only the lunge counts.
		const bool over = t > held + f.params.heavy.startup;
		f.Do(buttons | (over || t > f.params.heavyCharge.fullFrames ? kNone : direction), kNone);
		if (!r.hitFrame && f.s.p[1].health < f.params.maxHealth) r.hitFrame = t;
	}
	r.lost = f.params.maxHealth - f.s.p[1].health;
	r.moved = f.s.p[0].x - start;
	return r;
}

void TestChargedHeavy()
{
	const Params p;
	const ChargeParams c = p.heavyCharge;

	const HeavyResult tap = HoldHeavy(130, 1, kNone);
	CHECK(tap.hitFrame == c.minFrames + p.heavy.startup && tap.lost == p.heavy.damage);

	const HeavyResult half = HoldHeavy(130, (c.minFrames + c.fullFrames) / 2, kNone);
	CHECK(half.hitFrame > tap.hitFrame && half.lost > tap.lost && half.lost < c.fullDamage);

	// Held forever: swings by itself at full charge.
	const HeavyResult full = HoldHeavy(130, 110, kNone);
	CHECK(full.hitFrame == c.fullFrames + p.heavy.startup && full.lost == c.fullDamage);
	std::printf("  tap: frame %d for %d, half: frame %d for %d, full: frame %d for %d\n",
		tap.hitFrame, tap.lost, half.hitFrame, half.lost, full.hitFrame, full.lost);

	// Forward lunges, neutral and back stay in place.
	CHECK(HoldHeavy(600, 1, InRight).moved == p.heavy.step);
	CHECK(HoldHeavy(600, 30, InRight).moved == p.heavy.step);
	CHECK(HoldHeavy(600, 110, InRight).moved == p.heavy.step);
	CHECK(HoldHeavy(600, 30, kNone).moved == 0);
	CHECK(HoldHeavy(600, 30, InLeft).moved == 0);

	// The lunge reaches an opponent that swinging in place does not.
	CHECK(HoldHeavy(280, 20, InRight).lost > 0 && HoldHeavy(280, 20, kNone).lost == 0);

	// Turning works while charging, at the usual speed. Releasing too early swings the old way.
	for (int32_t held : {p.turnFrames - 2, p.turnFrames - 1})
	{
		Fight behind;
		behind.Place(130);
		behind.s.p[0].facing = -1;
		for (int32_t t = 0; t < 60; ++t) behind.Do(t <= held ? InHeavy : kNone, kNone);
		const bool hit = behind.s.p[1].health < p.maxHealth;
		CHECK(hit == (held == p.turnFrames - 1));
	}

	// A light interrupts the charge.
	Fight f;
	f.Place(130);
	for (int32_t t = 0; t < 40; ++t) f.Do(InHeavy, t == 5 ? InLight : kNone);
	CHECK(f.s.p[0].health < p.maxHealth && f.s.p[1].health == p.maxHealth);
	CHECK(f.s.p[0].action == Action::HitStun);
}

// Player 0's attack connects while player 1 is on `frame` of `action`. Returns player 1's events.
uint32_t EventsWhenCaught(Action attack, Action action, int32_t frame)
{
	Fight f;
	f.Place(100);
	Fighter& attacker = f.s.p[0];
	attacker.action = attack;
	attacker.frame = attack == Action::Backstab ? f.params.backstab.grabStartup : f.params.light.startup;
	attacker.duration = 100;
	Fighter& target = f.s.p[1];
	target.action = action;
	target.frame = frame;
	target.duration = action == Action::Free ? 0 : 100;
	if (attack == Action::Backstab) target.facing = 1; // Back turned.
	f.Do(kNone, kNone);
	return f.s.p[1].events;
}

void TestPunish()
{
	const Params p;
	const struct { Action action; int32_t recovery; } cases[] = {
		{Action::Light, p.light.startup + p.light.active},
		{Action::Heavy, p.heavy.startup + p.heavy.active},
		{Action::Backstab, p.backstab.stab.startup + p.backstab.stab.active},
		{Action::Roll, p.rollInvulnerable},
	};
	for (const auto& c : cases)
	{
		for (int32_t frame = 0; frame < c.recovery + 5; ++frame)
		{
			const uint32_t events = EventsWhenCaught(Action::Light, c.action, frame);
			CHECK(((events & EvPunished) != 0) == (frame >= c.recovery));
			CHECK((events & EvHit) || !(events & EvPunished));
		}
		CHECK(EventsWhenCaught(Action::Backstab, c.action, c.recovery) & EvPunished);
		CHECK(!(EventsWhenCaught(Action::Backstab, c.action, 0) & EvPunished));
	}
	// Standing, charging, turning or already being hit is not a recovery.
	for (Action action : {Action::Free, Action::HeavyCharge, Action::Turn, Action::HitStun, Action::GuardBroken})
	{
		const uint32_t events = EventsWhenCaught(Action::Light, action, 5);
		CHECK((events & EvHit) && !(events & EvPunished));
	}
}

void TestTurnTakesTime()
{
	Fight f;
	f.Place(100);
	f.s.p[0].facing = -1; // Player 1 is now behind player 0.
	int32_t frames = 0;
	while (f.s.p[0].facing == -1 && frames < 100) { f.Do(kNone, kNone); ++frames; }
	CHECK(frames == f.params.turnFrames + 1);
}

// With the opponent behind you, a light waits for the turn. A roll does not.
void TestAttackWaitsForTurn()
{
	const Params p;
	for (int32_t press = 0; press <= p.turnFrames; ++press)
	{
		Fight f;
		f.Place(130);
		f.s.p[0].facing = -1;
		int32_t started = -1;
		for (int32_t t = 0; t < 40 && started < 0; ++t)
		{
			f.Do(t == press ? InLight : kNone, kNone);
			if (!CanAct(f.s.p[0])) started = t;
		}
		CHECK(started == p.turnFrames && f.s.p[0].facing == 1);
	}

	Fight roll;
	roll.Place(130);
	roll.s.p[0].facing = -1;
	roll.Do(InRoll, kNone);
	roll.Do(kNone, kNone);
	CHECK(roll.s.p[0].action == Action::Roll);

	// Pressing light over and over still turns, and every light goes toward the opponent.
	for (int32_t every = 2; every <= 12; ++every)
	{
		Fight f;
		f.Place(130);
		f.s.p[0].facing = -1;
		int32_t wrongWay = 0;
		for (int32_t t = 0; t < 60; ++t)
		{
			f.Do(t % every == 0 ? InLight : kNone, kNone);
			wrongWay += (f.s.p[0].events & EvSwing) && IsOpponentBehind(f.s, 0);
		}
		CHECK(wrongWay == 0 && f.s.p[1].health < p.maxHealth);
	}

	// A light that is already under way does not turn when the opponent gets behind it.
	Fight late;
	late.Place(130);
	late.Do(InLight, kNone);
	late.s.p[1].x = late.s.p[0].x - 13000;
	late.Wait(p.light.startup + p.light.active + p.light.recovery - 1);
	CHECK(late.s.p[0].facing == 1 && late.s.p[1].health == p.maxHealth);
}

// Player 0 in manual, facing right, with player 1 on the right.
Fight ManualFight(int32_t cmApart)
{
	Fight f;
	f.Place(cmApart);
	f.s.p[0].locked = 0;
	return f;
}

void TestManual()
{
	const Params p;

	// Walking away: manual turns first, then goes at full speed. Locked backs off slowly.
	Fight away = ManualFight(200);
	Fight locked;
	locked.Place(200);
	const int32_t start = away.s.p[0].x;
	for (int32_t t = 0; t < 30; ++t)
	{
		away.Do(InLeft, kNone);
		locked.Do(InLeft, kNone);
	}
	CHECK(away.s.p[0].facing == -1 && locked.s.p[0].facing == 1);
	CHECK(start - away.s.p[0].x == (30 - p.manualTurnFrames) * p.walkForward);
	CHECK(start - locked.s.p[0].x == 30 * p.walkBack);
	std::printf("  30 frames of retreat: manual %d cm, locked %d cm\n",
		(start - away.s.p[0].x) / kUnitsPerCm, (start - locked.s.p[0].x) / kUnitsPerCm);

	// Without a direction, manual never turns by itself.
	Fight idle = ManualFight(130);
	idle.s.p[0].facing = -1;
	idle.Wait(60);
	CHECK(idle.s.p[0].facing == -1);

	// Blocking with your back turned does not help. Turning toward the attack does.
	for (bool faceThem : {false, true})
	{
		Fight f = ManualFight(130);
		f.s.p[0].facing = -1;
		for (int32_t t = 0; t < 60; ++t) f.Do(InBlock | (faceThem && t < 8 ? InRight : kNone), t == 0 ? InLight : kNone);
		CHECK((f.s.p[0].health == p.maxHealth) == faceThem);
	}

	// Locking while facing away takes the full turn time.
	Fight lock = ManualFight(130);
	lock.s.p[0].facing = -1;
	int32_t frames = 0;
	while (lock.s.p[0].facing == -1 && frames < 100) lock.Do(frames++ == 0 ? InLock : kNone, kNone);
	CHECK(lock.s.p[0].locked == 1 && frames == p.turnFrames + 1);

	// A light pressed together with the other direction waits for the quick turn.
	Fight flick = ManualFight(130);
	flick.s.p[0].facing = -1;
	flick.Do(InLight | InRight, kNone);
	flick.Wait(p.manualTurnFrames + p.light.startup);
	CHECK(flick.s.p[1].health < p.maxHealth);
}

// Taps heavy facing away from player 1, then holds the direction of player 1 from frame `turnAt`.
bool HeavyTurnsAndHits(bool locked, int32_t turnAt)
{
	Fight f = ManualFight(130);
	f.s.p[0].locked = locked ? 1 : 0;
	f.params.turnFrames = 100; // Locked must not get there by itself.
	f.s.p[0].facing = -1;
	for (int32_t t = 0; t < 60; ++t) f.Do(t == 0 ? InHeavy : t >= turnAt ? InRight : kNone, kNone);
	return f.s.p[1].health < f.params.maxHealth;
}

void TestManualHeavy()
{
	// A tapped heavy can be turned until the sword comes out, also after the release.
	const Params p;
	const int32_t swordOut = p.heavyCharge.minFrames + p.heavy.startup;
	for (int32_t turnAt = 1; turnAt < swordOut + 6; ++turnAt)
	{
		CHECK(HeavyTurnsAndHits(false, turnAt) == (turnAt + p.manualTurnFrames < swordOut));
		CHECK(!HeavyTurnsAndHits(true, turnAt));
	}

	// Turning in the middle of a lunge sends the rest of it the other way.
	Fight f = ManualFight(800);
	const int32_t start = f.s.p[0].x;
	const int32_t turnAt = p.heavyCharge.minFrames + 2;
	int32_t farthest = start;
	for (int32_t t = 0; t < 90; ++t)
	{
		const Input direction = t < turnAt ? InRight : t < swordOut ? InLeft : kNone;
		f.Do((t == 0 ? InHeavy : kNone) | direction, kNone);
		farthest = f.s.p[0].x > farthest ? f.s.p[0].x : farthest;
	}
	CHECK(f.s.p[0].facing == -1 && farthest > start && f.s.p[0].x < farthest);
	CHECK(f.s.p[0].moveTotal == 0);

	// Switching modes during the heavy changes nothing until the next action.
	Fight keep = ManualFight(130);
	keep.s.p[0].facing = -1;
	for (int32_t t = 0; t < 40; ++t) keep.Do(t == 0 ? InHeavy : t == 2 ? InLock : kNone, kNone);
	CHECK(keep.s.p[1].health == p.maxHealth && keep.s.p[0].locked == 1);
}

// Player 0 holds heavy for `hold` frames. Player 1's light lands on frame `hitAt` after that press.
// Returns whether the heavy still came out and hit.
bool HeavySurvivesLight(int32_t hold, int32_t hitAt)
{
	Fight f;
	f.Place(130);
	const Params& p = f.params;
	const int32_t start = p.light.startup; // Early enough for player 1 to press before player 0.
	for (int32_t t = 0; t < 140; ++t)
	{
		f.Do(t >= start && t < start + hold ? InHeavy : kNone, t == start + hitAt - p.light.startup ? InLight : kNone);
		if (f.s.p[0].events & EvHit)
		{
			CHECK(t == start + hitAt && f.s.p[0].health == p.maxHealth - p.light.damage);
			CHECK(((f.s.p[0].events & EvArmored) != 0) == (f.s.p[0].action != Action::HitStun));
		}
	}
	CHECK(f.s.p[0].health == p.maxHealth - p.light.damage);
	return f.s.p[1].health < p.maxHealth;
}

void TestHeavyArmor()
{
	const Params p;
	const int32_t armor = p.heavyCharge.armorFrames;

	// Any heavy held past the armor point keeps it until the swing, also when released early.
	for (int32_t hold : {armor + 1, armor + 8, p.heavyCharge.fullFrames})
	{
		const int32_t swordOut = hold + p.heavy.startup;
		for (int32_t hitAt = 1; hitAt < swordOut; ++hitAt) CHECK(HeavySurvivesLight(hold, hitAt) == (hitAt >= armor));
	}
	// A tap never has it.
	for (int32_t hitAt = 1; hitAt < p.heavyCharge.minFrames + p.heavy.startup; ++hitAt) CHECK(!HeavySurvivesLight(1, hitAt));
	// So a heavy pressed when a light has already started is always too late.
	CHECK(armor > p.light.startup);

	// Armor does not stop a backstab, or death.
	Fight back;
	back.Place(130);
	back.s.p[1].facing = 1;
	back.s.p[1].action = Action::HeavyCharge;
	back.s.p[1].frame = armor;
	back.params.turnFrames = 100;
	bool grabbed = false;
	for (int32_t t = 0; t < 20; ++t)
	{
		back.Do(t == 0 ? InLight : kNone, InHeavy);
		grabbed |= (back.s.p[0].events & EvBackstab) != 0;
	}
	CHECK(grabbed);

	Fight weak;
	weak.Place(130);
	weak.s.p[1].health = 1;
	for (int32_t t = 0; t < 40; ++t) weak.Do(t == 20 ? InLight : kNone, InHeavy);
	CHECK(weak.s.p[1].action == Action::Dead && weak.s.p[0].health == p.maxHealth);
}

// Player 0 swings a light at 130 cm and player 1 jumps `jumpAt` frames after the press.
// Returns whether player 1 was hit, and by the end is on the ground again.
// In manual the light is a normal swing. Locked aims at the jumper.
bool LightCatchesJump(int32_t jumpAt, bool locked = false)
{
	Fight f = ManualFight(130);
	f.s.p[0].locked = locked ? 1 : 0;
	for (int32_t t = jumpAt < 0 ? jumpAt : 0; t < 120; ++t) f.Do(t == 0 ? InLight : kNone, t == jumpAt ? InJump : kNone);
	CHECK(f.s.p[1].y == 0 && CanAct(f.s.p[1]));
	return f.s.p[1].health < f.params.maxHealth;
}

void TestJumpOverLight()
{
	// Good timing avoids the light. Too late or landing on it gets hit.
	const Params p;
	const int32_t swordOut = p.light.startup;
	int32_t earliest = 0;
	while (earliest > -60 && !LightCatchesJump(earliest - 1)) --earliest;
	for (int32_t jumpAt = earliest; jumpAt <= swordOut; ++jumpAt) CHECK(!LightCatchesJump(jumpAt));
	CHECK(LightCatchesJump(swordOut + 1));
	CHECK(LightCatchesJump(swordOut - p.jumpStartup - p.jumpAirFrames)); // Swings as they land.
	std::printf("  avoids a light when jumping %d frames before the sword is out, down to 0\n", swordOut - earliest);
}

void TestJumpPath()
{
	const Params p;
	const int32_t onGround = p.jumpStartup + p.jumpAirFrames;

	// Straight up: lands on the same spot, after rising to the full height.
	Fight up = ManualFight(400);
	const int32_t start = up.s.p[0].x;
	int32_t top = 0;
	for (int32_t t = 0; t < onGround; ++t)
	{
		up.Do(t == 0 ? InJump : kNone, kNone);
		top = up.s.p[0].y > top ? up.s.p[0].y : top;
	}
	CHECK(top == p.jumpHeight && up.s.p[0].y == 0 && up.s.p[0].x == start);
	up.Wait(p.jumpLanding);
	CHECK(!CanAct(up.s.p[0]));
	up.Wait(1);
	CHECK(CanAct(up.s.p[0]));

	// Manual steers a little and turns to the direction held. Locked drifts toward the opponent, whatever is held.
	for (bool locked : {false, true})
	{
		Fight f = ManualFight(400);
		f.s.p[0].locked = locked ? 1 : 0;
		for (int32_t t = 0; t < onGround; ++t) f.Do(t == 0 ? InJump : t > p.jumpStartup ? InLeft : kNone, kNone);
		const int32_t drift = f.s.p[0].x - start;
		CHECK(locked ? drift > 0 && drift <= p.jumpDrift : drift < 0 && -drift <= p.jumpDrift);
		CHECK(f.s.p[0].facing == (locked ? 1 : -1));
	}

	// Over an opponent: by the landing, both locked fighters have turned around. Manual only turns if you do.
	for (int32_t apart = 100; apart <= 200; apart += 20)
	for (bool locked : {false, true})
	{
		Fight f = ManualFight(apart);
		f.s.p[0].locked = locked ? 1 : 0;
		for (int32_t t = 0; t < onGround; ++t) f.Do((t == 0 ? InJump : kNone) | InRight, kNone);
		CHECK(f.s.p[0].x >= f.s.p[1].x + 2 * p.bodyHalfWidth);
		CHECK(f.s.p[0].facing == (locked ? -1 : 1) && f.s.p[1].facing == 1);
	}

	// Into a corner, the one who jumped in has to give way.
	for (int32_t jumper : {0, 1})
	{
		Fight f;
		const int32_t side = jumper == 0 ? 1 : -1;
		const int32_t wall = side * (p.stageHalfWidth - p.bodyHalfWidth);
		f.s.p[1 - jumper].x = wall;
		f.s.p[jumper].x = wall - side * 15000;
		for (int32_t t = 0; t < 60; ++t)
		{
			const Input in = (t == 0 ? InJump : kNone) | (t < onGround ? (side > 0 ? InRight : InLeft) : kNone);
			f.Do(jumper == 0 ? in : kNone, jumper == 0 ? kNone : in);
		}
		CHECK(f.s.p[1 - jumper].x == wall && (wall - f.s.p[jumper].x) * side >= 2 * p.bodyHalfWidth);
	}
}

void TestHitInTheAir()
{
	// Caught while coming down: falls, is knocked down, and the attacker moves first.
	const Params p;
	Fight f;
	f.Place(130);
	const int32_t press = p.jumpStartup + p.jumpAirFrames - p.light.startup - p.light.active;
	int32_t free0 = 0, free1 = 0;
	bool fell = false, down = false;
	for (int32_t t = 0; t < 150; ++t)
	{
		f.Do(t == press ? InLight : kNone, t == 0 ? InJump : kNone);
		fell |= f.s.p[1].action == Action::Falling;
		down |= f.s.p[1].action == Action::Down && f.s.p[1].y == 0;
		if (down && !free0 && CanAct(f.s.p[0])) free0 = t;
		if (down && !free1 && CanAct(f.s.p[1])) free1 = t;
	}
	CHECK(fell && down && f.s.p[1].health == p.maxHealth - p.light.damage);
	CHECK(free1 - free0 == p.knockdownAdvantage);

	// Killed at the top of a jump: the body still comes down.
	Fight dead;
	dead.Do(kNone, InJump);
	dead.Wait(p.jumpStartup + p.jumpAirFrames / 2);
	dead.s.p[1].health = 0;
	dead.Wait(40);
	CHECK(dead.s.p[1].action == Action::Dead && dead.s.p[1].y == 0);
}

// Player 1 jumps straight up at 130 cm, and player 0 presses `button` that many frames later.
bool HitsJump(bool locked, Input button, Input held, int32_t pressAt)
{
	Fight f;
	f.Place(130);
	f.s.p[0].locked = locked ? 1 : 0;
	for (int32_t t = 0; t < 100; ++t) f.Do((t == pressAt ? button : kNone) | held, t == 0 ? InJump : kNone);
	return f.s.p[1].health < f.params.maxHealth;
}

// How many different press times hit.
int32_t CountHits(bool locked, Input button, Input held)
{
	int32_t hits = 0;
	for (int32_t pressAt = 0; pressAt < 40; ++pressAt) hits += HitsJump(locked, button, held, pressAt) ? 1 : 0;
	return hits;
}

void TestAntiAir()
{
	const Params p;
	const int32_t lockedHits = CountHits(true, InLight, kNone);
	const int32_t manualUp = CountHits(false, InLight, InUp);
	const int32_t manualLow = CountHits(false, InLight, kNone);
	CHECK(lockedHits >= manualUp && manualUp >= 20 && manualLow < manualUp);
	CHECK(CountHits(true, InHeavy, kNone) >= 12);
	std::printf("  press times out of 40 that hit a jump: locked %d, manual up %d, manual without up %d\n", lockedHits, manualUp, manualLow);

	// An upward swing goes over anyone on the ground. Locked never makes that mistake.
	for (bool locked : {false, true})
	{
		Fight f = ManualFight(130);
		f.s.p[0].locked = locked ? 1 : 0;
		for (int32_t t = 0; t < 60; ++t) f.Do((t == 0 ? InLight : kNone) | InUp, kNone);
		CHECK((f.s.p[1].health < p.maxHealth) == locked);
	}

	// A jump at the last moment beats a locked light, because the aim is already fixed.
	int32_t escapes = 0, last = -1;
	for (int32_t jumpAt = -30; jumpAt <= p.light.startup + p.light.active; ++jumpAt)
	{
		if (!LightCatchesJump(jumpAt, true)) { ++escapes; last = jumpAt; }
	}
	CHECK(escapes >= 2 && escapes <= 8 && last == p.light.startup);
	std::printf("  jump timings that escape a locked light: %d\n", escapes);
}

struct AirHit { bool hit; int32_t lead; int32_t height; };
// Player 0 jumps at player 1 and attacks on air frame `attackAt`.
AirHit JumpAttack(Input button, int32_t attackAt, Input defense)
{
	Fight f;
	f.Place(260);
	const int32_t press = f.params.jumpStartup + attackAt - 1;
	AirHit result{false, 0, 0};
	int32_t free0 = 0, free1 = 0;
	for (int32_t t = 0; t < 150; ++t)
	{
		f.Do((t == 0 ? InJump : kNone) | (t < press ? InRight : kNone) | (t == press ? button : kNone), defense);
		if (f.s.p[1].events & (EvHit | EvBlocked))
		{
			result.hit = true;
			result.height = f.s.p[0].y / kUnitsPerCm;
		}
		if (result.hit && !free0 && CanAct(f.s.p[0])) free0 = t;
		if (result.hit && !free1 && CanAct(f.s.p[1])) free1 = t;
	}
	result.lead = free1 - free0;
	return result;
}

void TestAirAttacks()
{
	// A low hit leaves the attacker ahead, a high one does not.
	const Params p;
	for (Input button : {InLight, InHeavy})
	{
		for (Input defense : {kNone, InBlock})
		{
			int32_t best = -100, worst = 100;
			std::printf("  %s, %s:", button == InLight ? "air light" : "air heavy", defense ? "blocked" : "hit");
			for (int32_t at = 10; at <= p.jumpAirFrames; at += 3)
			{
				const AirHit h = JumpAttack(button, at, defense);
				if (!h.hit) continue;
				std::printf(" %d@%dcm", h.lead, h.height);
				best = h.lead > best ? h.lead : best;
				worst = h.lead < worst ? h.lead : worst;
			}
			std::printf("\n");
			CHECK(best > 0 && worst <= 0);
		}
	}

	// Pressed on the last frame in the air, it still comes out on the ground.
	CHECK(JumpAttack(InLight, p.jumpAirFrames, kNone).hit);

	// One attack per jump, and the jump's path does not change.
	Fight twice = ManualFight(800);
	Fight plain = ManualFight(800);
	int32_t swings = 0;
	for (int32_t t = 0; t < p.jumpStartup + p.jumpAirFrames; ++t)
	{
		const Input jump = (t == 0 ? InJump : kNone) | (t <= p.jumpStartup ? InRight : kNone);
		twice.Do(jump | (t % 6 == 5 ? InLight : kNone), kNone);
		plain.Do(jump, kNone);
		swings += (twice.s.p[0].events & EvSwing) ? 1 : 0;
		CHECK(twice.s.p[0].x == plain.s.p[0].x && twice.s.p[0].y == plain.s.p[0].y);
	}
	CHECK(swings == 1);

	// Over an opponent in manual: turning around in the air makes the attack hit, and not turning makes it miss.
	for (bool turns : {false, true})
	{
		Fight f = ManualFight(160);
		for (int32_t t = 0; t < p.jumpStartup + p.jumpAirFrames + 10; ++t)
		{
			const bool past = f.s.p[0].x > f.s.p[1].x + p.bodyHalfWidth;
			const Input direction = !past ? InRight : turns ? InLeft : kNone;
			f.Do(direction | (t == 0 ? InJump : past ? InLight : kNone), kNone);
		}
		CHECK((f.s.p[1].health < p.maxHealth) == turns);
	}

	// Whiffed and landed: open to a punish.
	Fight whiff = ManualFight(800);
	for (int32_t t = 0; t < p.jumpStartup + p.jumpAirFrames + 1; ++t) whiff.Do(t == 0 ? InJump : t == 10 ? InLight : kNone, kNone);
	CHECK(whiff.s.p[0].action == Action::Land && IsRecovering(whiff.s.p[0], p));
	CHECK(FramesUntilFree(whiff.s.p[0], p) == p.airLight.recovery - 1);
}

void TestGuardBreak()
{
	// A block without enough stamina breaks, and leaves time for a riposte after a light or a heavy.
	for (Input breaker : {InLight, InHeavy})
	{
		Fight f;
		f.s.p[1].stamina = 100;
		f.Place(130);
		bool broken = false, riposte = false;
		for (int32_t t = 0; t < 90; ++t)
		{
			const Input again = broken && t % 4 == 0 ? InLight : kNone;
			f.Do(t == 0 ? breaker : again, broken ? kNone : InBlock);
			broken |= (f.s.p[1].events & EvGuardBreak) != 0;
			if (f.s.p[0].events & EvRiposte)
			{
				riposte = true;
				CHECK(f.s.p[1].health == f.params.maxHealth - f.params.riposte.damage);
			}
			CHECK(riposte || f.s.p[1].health == f.params.maxHealth);
		}
		CHECK(broken && riposte);
	}
}

void TestTradeAndDoubleKnockout()
{
	Fight f;
	f.Place(130);
	f.s.p[0].health = f.s.p[1].health = 1;
	f.Do(InLight, InLight);
	f.Wait(20);
	CHECK(f.s.p[0].action == Action::Dead && f.s.p[1].action == Action::Dead);
	CHECK(f.s.wins[0] == 0 && f.s.wins[1] == 0);
	f.Wait(f.params.roundOverFrames);
	CHECK(f.s.round == 2 && f.s.p[0].health == f.params.maxHealth);
}

uint32_t NextRandom(uint32_t& r) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; }

// Buttons are held for a while, like a person would.
Input RandomInput(uint32_t& r, Input last)
{
	if (NextRandom(r) % 5 != 0) return last;
	if ((last & InRoll) && NextRandom(r) % 4 != 0)
	{
		// Keeps running for a while, and presses other buttons during it.
		const Input run = last & (InRoll | InLeft | InRight);
		return NextRandom(r) % 2 ? Input(run | (InLight << ((NextRandom(r) >> 8) % 8))) : run;
	}
	Input in = 0;
	const uint32_t direction = NextRandom(r) % 3;
	if (direction == 1) in |= InLeft;
	if (direction == 2) in |= InRight;
	if (NextRandom(r) % 2) in |= static_cast<Input>(InLight << (NextRandom(r) % 7));
	if (NextRandom(r) % 4 == 0) in |= InDown;
	return in;
}

// Ten minutes of random play: the rules hold, and loading an old state and
// playing the same inputs again always gives the same result.
void TestRandomPlayAndReplay()
{
	const Params params;
	State s = MakeState(params);
	uint32_t r = 2463534242u;
	Input a = 0, b = 0;
	std::vector<State> states;
	std::vector<Input> ins0, ins1;
	int32_t actions[28] = {};
	bool valid = true, replays = true;
	for (int32_t t = 0; t < 36000; ++t)
	{
		a = RandomInput(r, a);
		b = RandomInput(r, b);
		states.push_back(s);
		ins0.push_back(a);
		ins1.push_back(b);
		Step(s, params, a, b);
		for (const Fighter& f : s.p)
		{
			++actions[static_cast<int32_t>(f.action)];
			valid &= f.stamina >= 0 && f.stamina <= params.maxStamina && f.health >= 0;
			valid &= f.x >= -params.stageHalfWidth && f.x <= params.stageHalfWidth;
			valid &= f.y >= 0 && f.y <= params.jumpHeight;
			valid &= f.facing == 1 || f.facing == -1;
		}
		const int32_t above = s.p[1].y - s.p[0].y;
		const bool passing = (above < 0 ? -above : above) >= params.passHeight;
		if (!passing && s.p[0].action != Action::Roll && s.p[1].action != Action::Roll)
		{
			const int32_t gap = s.p[1].x - s.p[0].x;
			valid &= (gap < 0 ? -gap : gap) >= 2 * params.bodyHalfWidth;
		}
		if (t >= 8)
		{
			State again = states[static_cast<size_t>(t - 7)];
			for (int32_t k = t - 7; k <= t; ++k)
			{
				Step(again, params, ins0[static_cast<size_t>(k)], ins1[static_cast<size_t>(k)]);
			}
			replays &= Checksum(again) == Checksum(s);
		}
	}
	CHECK(valid);
	CHECK(replays);
	std::printf("  random play: %d rounds, final checksum %08x\n", s.round, Checksum(s));
	for (int32_t i = 0; i < 28; ++i)
	{
		if (actions[i] == 0) std::printf("  never seen: %s\n", ActionName(static_cast<Action>(i)));
	}
	// The same number must come out of every compiler and platform. It changes when you
	// change a rule or a value in DuelParams.h: then copy the printed checksum here.
	CHECK(Checksum(s) == 0xf17c922eu);
}

// Swapping the players must mirror the fight exactly.
void TestSidesAreFair()
{
	const Params params;
	State s = MakeState(params), m = MakeState(params);
	uint32_t r = 987654321u;
	Input a = 0, b = 0;
	const auto mirror = [](Input in)
	{
		Input out = in & static_cast<Input>(~(InLeft | InRight));
		if (in & InLeft) out |= InRight;
		if (in & InRight) out |= InLeft;
		return out;
	};
	bool fair = true;
	for (int32_t t = 0; t < 36000 && fair; ++t)
	{
		a = RandomInput(r, a);
		b = RandomInput(r, b);
		Step(s, params, a, b);
		Step(m, params, mirror(b), mirror(a));
		for (int32_t i = 0; i < 2; ++i)
		{
			fair &= s.p[i].x == -m.p[1 - i].x && s.p[i].y == m.p[1 - i].y && s.p[i].action == m.p[1 - i].action
				&& s.p[i].health == m.p[1 - i].health && s.p[i].stamina == m.p[1 - i].stamina;
		}
		if (!fair) std::printf("  sides differ at frame %d: %d/%d %s/%s\n", t, s.p[0].x, -m.p[1].x, ActionName(s.p[0].action), ActionName(m.p[1].action));
	}
	CHECK(fair);
}

void TestDummies()
{
	for (int32_t mode = 0; mode < static_cast<int32_t>(DummyMode::Count); ++mode)
	{
		Fight f;
		f.Place(130);
		Dummy dummy;
		dummy.mode = static_cast<DummyMode>(mode);
		bool rolled = false, swung = false;
		for (int32_t t = 0; t < 90; ++t)
		{
			f.Do(t == 0 ? InLight : kNone, DummyInput(dummy, f.s, f.params, 1));
			rolled |= f.s.p[1].action == Action::Roll;
			swung |= f.s.p[1].action == Action::Light;
		}
		if (dummy.mode == DummyMode::RollAway || dummy.mode == DummyMode::RollThrough) CHECK(rolled);
		if (dummy.mode == DummyMode::AttackBack || dummy.mode == DummyMode::Swing) CHECK(swung);
		if (dummy.mode == DummyMode::Mix) CHECK(rolled || swung);
	}

	// One heavy after a hit.
	{
		Fight f;
		f.Place(130);
		Dummy dummy;
		dummy.mode = DummyMode::HeavyBack;
		int32_t heavies = 0;
		for (int32_t t = 0; t < 300; ++t)
		{
			f.Do(t == 0 ? InLight : kNone, DummyInput(dummy, f.s, f.params, 1));
			heavies += f.s.p[1].action == Action::Heavy && f.s.p[1].frame == 1;
		}
		CHECK(heavies == 1 && f.s.p[0].health < f.params.maxHealth);
	}
	// Tapped and fully charged heavies in turn, for as long as you like.
	{
		Fight f;
		f.Place(600);
		Dummy dummy;
		dummy.mode = DummyMode::SwingHeavy;
		int32_t heavies = 0;
		for (int32_t t = 0; t < 3000; ++t)
		{
			f.Do(kNone, DummyInput(dummy, f.s, f.params, 1));
			if (f.s.p[1].action == Action::Heavy && f.s.p[1].frame == 1)
			{
				CHECK(ChargePercent(f.s.p[1], f.params) == (heavies % 2 == 0 ? 0 : 100));
				++heavies;
			}
		}
		std::printf("  %s: %d heavies in 50 seconds\n", DummyName(dummy.mode), heavies);
		CHECK(heavies >= 25);
	}

	// Player 0 only stands there: the jumping dummies must hit, and the other one must keep away.
	for (DummyMode mode : {DummyMode::JumpIn, DummyMode::JumpOver, DummyMode::DashIn, DummyMode::RollIn, DummyMode::CrouchAttack, DummyMode::Retreat})
	{
		Fight f;
		f.Place(120);
		Dummy dummy;
		dummy.mode = mode;
		int32_t lowLights = 0, lowHeavies = 0;
		int32_t jumps = 0, sides = 0, dashLights = 0, dashHeavies = 0;
		bool wasLeft = true;
		for (int32_t t = 0; t < 1200 && f.s.round == 1 && f.s.roundOver == 0; ++t)
		{
			f.Do(kNone, DummyInput(dummy, f.s, f.params, 1));
			jumps += f.s.p[1].action == Action::JumpStart && f.s.p[1].frame == 1;
			dashLights += f.s.p[1].action == Action::DashLight && f.s.p[1].frame == 1;
			dashHeavies += f.s.p[1].action == Action::DashHeavy && f.s.p[1].frame == 1;
			lowLights += f.s.p[1].action == Action::RollLight && f.s.p[1].frame == 1;
			lowHeavies += f.s.p[1].action == Action::RollHeavy && f.s.p[1].frame == 1;
			const bool isLeft = f.s.p[0].x < f.s.p[1].x;
			sides += isLeft != wasLeft;
			wasLeft = isLeft;
		}
		std::printf("  %s: %d jumps, %d side changes, %d damage\n", DummyName(mode), jumps, sides, f.params.maxHealth - f.s.p[0].health);
		if (mode == DummyMode::Retreat)
		{
			CHECK(jumps == 0 && !f.s.p[1].locked && f.s.p[1].facing == -1);
			CHECK(f.s.p[1].x - f.s.p[0].x >= 200 * kUnitsPerCm);
			continue;
		}
		CHECK(f.s.p[0].health < f.params.maxHealth);
		if (mode == DummyMode::DashIn)
		{
			CHECK(dashLights >= 1 && dashHeavies >= 1);
			continue;
		}
		if (mode == DummyMode::RollIn || mode == DummyMode::CrouchAttack)
		{
			CHECK(lowLights >= 1 && lowHeavies >= 1);
			continue;
		}
		CHECK(jumps >= 3);
		CHECK(mode == DummyMode::JumpIn || sides >= 3);
	}
}
// An impact freezes both fighters. Afterwards everything goes on as if it had not.
void TestHitStop()
{
	const Params p;
	const struct { Input attack; Input defense; int32_t frames; } cases[] = {
		{InLight, kNone, p.hitStopLight}, {InHeavy, kNone, p.hitStopHeavy}, {InLight, InBlock, p.hitStopBlock}};
	for (const auto& c : cases)
	{
		Fight frozen, plain;
		frozen.params = p;
		frozen.Place(130);
		plain.Place(130);
		int32_t t = 0;
		for (; t < 100 && frozen.s.hitStop == 0; ++t)
		{
			frozen.Do(t == 0 ? c.attack : kNone, c.defense);
			plain.Do(t == 0 ? c.attack : kNone, c.defense);
		}
		CHECK(frozen.s.hitStop == c.frames);
		const Fighter hit = frozen.s.p[1];
		CHECK((hit.events & (EvHit | EvBlocked)) != 0);
		for (int32_t i = 0; i < c.frames; ++i)
		{
			frozen.Do(kNone, c.defense);
			CHECK(frozen.s.p[1].frame == hit.frame && frozen.s.p[1].x == hit.x && frozen.s.p[1].events == 0);
		}
		CHECK(frozen.s.hitStop == 0);
		for (int32_t i = 0; i < 60; ++i)
		{
			frozen.Do(kNone, c.defense);
			plain.Do(kNone, c.defense);
			for (int32_t k = 0; k < 2; ++k)
			{
				CHECK(std::memcmp(&frozen.s.p[k], &plain.s.p[k], sizeof(Fighter)) == 0);
			}
		}
	}

	// A press during the freeze is not lost.
	Fight f;
	f.params = p;
	f.params.light.recovery = p.inputBuffer - p.light.active;
	f.Place(130);
	f.Do(InLight, kNone);
	while (f.s.hitStop == 0) f.Do(kNone, kNone);
	f.Do(InHeavy, kNone);
	int32_t wait = 0;
	while (f.s.p[0].action != Action::HeavyCharge && ++wait < 60) f.Do(kNone, kNone);
	CHECK(wait < 60);
}

// Plays rounds between two CPUs. Returns how many the second one wins.
int32_t PlayCpus(const CpuSkill& skill0, const CpuSkill& skill1, int32_t rounds, bool (&seen)[28])
{
	Fight f;
	f.params = Params();
	Cpu cpus[2];
	cpus[0].random = 111;
	cpus[1].random = 99991;
	int32_t frames = 0;
	while (f.s.wins[0] + f.s.wins[1] < rounds && frames < rounds * 60 * 60)
	{
		const Input a = CpuInput(cpus[0], f.s, f.params, skill0, 0);
		const Input b = CpuInput(cpus[1], f.s, f.params, skill1, 1);
		f.Do(a, b);
		++frames;
		seen[static_cast<int32_t>(f.s.p[0].action)] = true;
	}
	CHECK(f.s.wins[0] + f.s.wins[1] == rounds); // Nobody just stands there.
	std::printf("  reactions of %d against %d frames: %d of %d wins, %d seconds per round\n", skill1.reactionFrames, skill0.reactionFrames,
		f.s.wins[1], rounds, (frames / rounds - f.params.roundOverFrames) / 60);
	return f.s.wins[1];
}

void TestCpu()
{
	bool seen[28] = {};
	CpuSkill normal, slow;
	slow.reactionFrames = 40;
	slow.reactionPercent = 30;
	const int32_t even = PlayCpus(normal, normal, 400, seen);
	CHECK(even > 160 && even < 240);
	CHECK(PlayCpus(normal, slow, 400, seen) < even);
	for (int32_t i = 0; i < 28; ++i)
	{
		if (!seen[i]) std::printf("  never seen: %s\n", ActionName(static_cast<Action>(i)));
		CHECK(seen[i]); // It knows the whole game.
	}

	// It gets through someone who only stands, and someone who only blocks.
	for (Input hold : {kNone, InBlock})
	{
		Fight f;
		Cpu cpu;
		for (int32_t t = 0; t < 60 * 60 && f.s.wins[1] == 0; ++t) f.Do(hold, CpuInput(cpu, f.s, f.params, normal, 1));
		CHECK(f.s.wins[0] == 0 && f.s.wins[1] == 1);
	}
}
} // namespace

int main()
{
	const struct { const char* name; void (*run)(); } tests[] = {
		{"light attack timing", TestLightTiming},
		{"light steps in late", TestLightStep},
		{"input buffer", TestInputBuffer},
		{"whiff punish", TestWhiffPunish},
		{"walking while blocking", TestBlockWalk},
		{"dash and roll share a button", TestDash},
		{"opening a round with a dash", TestOpeningDash},
		{"pushback on block", TestBlockPushback},
		{"guarding in a dash", TestDashGuard},
		{"dash attacks", TestDashAttacks},
		{"rolling and crouching attacks", TestLowAttacks},
		{"jump-ins beat low attacks", TestJumpInBeatsLow},
		{"no hit guarantees the next", TestNoCombos},
		{"blocking gives up the turn", TestBlockedAttackerActsFirst},
		{"guess after a hit", TestAfterHitGuess},
		{"backstab punishes commitment", TestBackstab},
		{"backstab a roll through", TestBackstabAfterTheyRollThrough},
		{"catching a roll, locked and manual", TestRollCatchLockedAndManual},
		{"roll ends with back turned", TestRollEndsWithBackTurned},
		{"backstab is a grab", TestBackstabIsAGrab},
		{"knockdown", TestKnockdown},
		{"charged heavy", TestChargedHeavy},
		{"heavy armor", TestHeavyArmor},
		{"punish", TestPunish},
		{"turning takes time", TestTurnTakesTime},
		{"attacks wait for the turn", TestAttackWaitsForTurn},
		{"manual facing", TestManual},
		{"manual heavy", TestManualHeavy},
		{"jump over a light", TestJumpOverLight},
		{"jump path", TestJumpPath},
		{"hit in the air", TestHitInTheAir},
		{"aiming upward", TestAntiAir},
		{"air attacks", TestAirAttacks},
		{"guard break and riposte", TestGuardBreak},
		{"trade and double knockout", TestTradeAndDoubleKnockout},
		{"random play and replay", TestRandomPlayAndReplay},
		{"both sides are fair", TestSidesAreFair},
		{"training dummies", TestDummies},
		{"freeze on impact", TestHitStop},
		{"computer opponent", TestCpu},
	};
	for (const auto& test : tests)
	{
		const int before = failures;
		std::printf("%s\n", test.name);
		test.run();
		std::printf("  %s\n", failures == before ? "ok" : "FAILED");
	}
	std::printf("%d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}

