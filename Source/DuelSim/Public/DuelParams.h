#pragma once

#include <cstdint>

// Every number that shapes how the fight feels.
//
// Time is in frames, 60 per second. Distance is in units, 100 per centimeter.
// In Unreal, change these in Project Settings > Game > Duel Tuning instead of here:
// these are only the starting values.

namespace duel
{
constexpr int32_t kUnitsPerCm = 100;

struct AttackParams
{
	int32_t startup;         // The hit can first land this many frames after the button press.
	int32_t active;          // How many frames the hitbox stays out.
	int32_t recovery;        // Frames after the hitbox ends in which the attacker is stuck.
	int32_t reach;           // From the attacker's center to the tip of the sword.
	int32_t step;            // How far the attacker moves forward. During startup, except for light.
	int32_t damage;
	int32_t staminaCost;
	int32_t hitAdvantage;    // Frames the attacker can act before the defender, after a hit.
	int32_t blockAdvantage;  // The same after a block. Negative: the defender acts first.
	int32_t blockStamina;    // Stamina the defender loses by blocking it.
	int32_t pushback;        // How far the defender is pushed on hit.
	int32_t blockPushback;   // The same on block. A guard break pushes nobody.
};

// What makes a missed swing punishable. Its recovery grows if it touched nobody, and its sword arm can
// be hit while it is out. Together they leave time to see the miss and answer it.
struct WhiffParams
{
	int32_t recovery;        // Added to the attack's recovery after a miss.
	int32_t armReach;        // From the attacker's center to where the arm can be hit. 0 = only the body.
	int32_t armLinger;       // Frames the arm can still be hit after the sword stops hitting.
};

// Holding heavy charges it. It swings on release, or by itself at full charge.
// Holding forward at that moment lunges by AttackParams::step. Otherwise it swings in place.
// Winding up does not stop you from turning, at the usual speed. When locked, only until the release.
struct ChargeParams
{
	int32_t minFrames;           // Even a quick tap winds up this long.
	int32_t fullFrames;          // Full charge, counted from the press.
	int32_t fullDamage;          // A tap does AttackParams::damage. In between, it grows evenly.
	int32_t armorFrames;         // Held this long from the press: hits no longer interrupt it, until the
	                             // swing is over. They still do damage, and a backstab still works.
};

// A backstab is a grab, not a normal attack. It can only be started close behind the opponent.
//   1. Pulling the sword back is the grab. If it reaches their back, the critical is locked in.
//   2. If it misses, the motion carries on into a stab, which hits like any other attack.
struct BackstabParams
{
	int32_t tryRange;            // Light becomes a backstab attempt within this distance of their back.
	int32_t grabStartup;         // The grab first reaches out this many frames after the press.
	int32_t grabActive;          // How many frames the grab can catch them.
	int32_t grabRange;
	int32_t criticalFrames;      // How long both fighters are locked together after a grab.
	int32_t criticalDamageFrame; // When in that time the damage lands.
	int32_t criticalDamage;
	int32_t criticalPushback;
	AttackParams stab;           // Startup counts from the press, so it includes the grab.
};

struct Params
{
	// Light: slower than a jab, so that a hit starts a guess and not a combo.
	AttackParams light{12, 3, 16, 17000, 6000, 18, 1800, 4, 3, 2000, 2000, 6000};
	// The sword goes out first and the body follows, so the startup stays at a safe distance and
	// the recovery does not. The sword covers the step from the start: moving it changes no range.
	int32_t lightStepDelay = 0;        // The step starts this many frames after the sword is out.
	int32_t lightStepFrames = 6;       // The step takes this long.
	WhiffParams lightWhiff{12, 9000, 10};

	// Heavy: its startup counts from the release, so a tap lands after minFrames + startup.
	AttackParams heavy{12, 4, 24, 19000, 10000, 28, 3000, 6, 5, 4000, 4000, 11000};
	ChargeParams heavyCharge{12, 48, 55, 18};
	WhiffParams heavyWhiff{18, 9500, 12};

	BackstabParams backstab{
		18000, 8, 2, 15000,
		60, 24, 45, 15000,
		{20, 3, 24, 17000, 4000, 20, 1800, 2, 1, 2000, 2000, 6000}};

	// Against an opponent whose guard was broken. Only startup, recovery, reach, damage and pushback matter.
	// It cannot be blocked.
	AttackParams riposte{8, 1, 45, 20000, 0, 45, 0, 10, 0, 0, 15000, 0};

	// Attacks out of a dash. The step carries the dash on during the startup. A miss costs the same
	// extra recovery as a light or a heavy.
	AttackParams dashLight{14, 4, 20, 19000, 10000, 20, 2000, 6, 1, 2000, 3000, 7000};
	AttackParams dashHeavy{24, 5, 26, 20000, 20000, 38, 3200, 10, 4, 4500, 5000, 13000};

	// Low attacks: out of a roll, and the same ones out of a crouch. Quicker than standing ones and better
	// on hit and on block, but too low for a jumping opponent.
	// Never charged. A miss costs the same extra recovery as a light or a heavy.
	AttackParams rollLight{11, 3, 20, 17000, 5000, 18, 1800, 10, 4, 2000, 2000, 5000};
	AttackParams rollHeavy{20, 4, 24, 21000, 9000, 32, 3000, 11, 6, 4000, 4000, 10000};

	// Air attacks: one per jump, started at any point of it. Near the ground they still come out
	// after landing. Recovery counts from the landing, or from the end of the swing if that is later.
	// The advantages shrink by one for every frame from the hit until then: hit low to stay ahead.
	// A low jump heavy guarantees a crouching light, as the reward for a hard read.
	AttackParams airLight{8, 6, 10, 15000, 0, 16, 1800, 12, 8, 2000, 2000, 6000};
	AttackParams airHeavy{14, 5, 14, 17000, 0, 30, 3000, 17, 8, 4000, 4000, 10000};

	int32_t rollFrames = 32;
	int32_t rollInvulnerable = 14;     // Counted from the first frame of the roll.
	int32_t rollMoveFrames = 24;       // The roll covers its distance in this many frames.
	int32_t rollThroughDistance = 21000; // Rolling toward the way you face.
	int32_t rollAwayDistance = 15000;    // Rolling backward.
	int32_t rollStamina = 2200;
	int32_t rollAttackFrames = 6;      // Pressed this late after a roll, an attack is still a rolling one.

	// Catching someone who rolled past you: rollTurnFrames is how long their back stays open after the
	// roll, and turnFrames is how much of that a locked player loses. Manual loses very little.
	int32_t turnFrames = 14;           // Locked: turning by itself.
	int32_t rollTurnFrames = 12;       // Locked: the same, right after your own roll.
	int32_t manualTurnFrames = 4;      // Manual: turning to the direction you hold.

	// A backstab or a riposte knocks down. Nothing can hit a fighter on the ground.
	int32_t knockdownAdvantage = 25;   // Frames the attacker can act before the defender is up.
	int32_t wakeUpGrabSafety = 20;     // No backstab for this long after getting up, so they cannot loop.

	int32_t guardBreakStun = 50;       // How long a broken guard is open to a riposte.

	int32_t walkForward = 300;         // Units per frame.
	int32_t walkBack = 180;            // Only when locked. Manual turns around and walks forward.
	int32_t blockWalkPercent = 100;    // Of both speeds, while blocking.
	int32_t crouchWalkPercent = 50;    // Of both speeds, while crouching.

	// Dash: hold the roll button and a direction. Letting go sooner rolls instead.
	// Already holding it when a round starts dashes at once, and with no direction toward the opponent.
	int32_t dashHoldFrames = 10;       // The longest press that still counts as a roll.
	int32_t dashSpeed = 1100;          // Units per frame.
	int32_t dashStamina = 25;          // Per frame. At zero the dash ends, until the next press.
	int32_t dashJumpDistance = 42000;  // A forward jump out of a dash.

	// Jump: the path is fixed at takeoff, apart from a little drift.
	int32_t jumpStartup = 4;           // Frames on the ground before takeoff.
	int32_t jumpAirFrames = 40;
	int32_t jumpHeight = 20000;
	int32_t jumpForwardDistance = 30000; // Holding the way you face at takeoff.
	int32_t jumpBackDistance = 24000;
	int32_t jumpDrift = 4000;          // The most a whole jump can drift. Locked: toward the opponent.
	int32_t jumpLegSafeFrames = 10;    // Counted from the press. Low attacks miss until the legs are up.
	int32_t jumpLanding = 3;           // Stuck for this long after landing.
	int32_t jumpStamina = 1500;

	int32_t maxHealth = 100;
	int32_t maxStamina = 10000;
	int32_t staminaRegen = 60;         // Per frame.
	int32_t staminaRegenBlocking = 15;
	int32_t staminaRegenDelay = 30;    // Frames without regeneration after spending stamina.

	// Both fighters freeze this long when an attack connects, so nobody gains or loses frames.
	int32_t hitStopLight = 7;
	int32_t hitStopHeavy = 11;
	int32_t hitStopBlock = 5;

	int32_t inputBuffer = 12;          // A press this many frames early still comes out.

	int32_t bodyHalfWidth = 3000;
	int32_t bodyHeight = 18000;
	int32_t legHeight = 9000;          // The part of the body that a jump keeps safe at first.
	int32_t swingHeight = 9000;        // A normal swing reaches this high above the attacker's feet.
	int32_t lowSwingHeight = 6000;     // The same for a low attack.
	int32_t upSwingHeight = 17000;     // An upward swing covers this much above the attacker's head.
	int32_t upSwingReach = 70;         // How far forward it reaches, in percent of the attack's reach.
	int32_t airSwingBelow = 3000;      // An air attack reaches this far below the attacker's feet.
	int32_t passHeight = 10000;        // Feet this high pass over the opponent's body.
	int32_t stageHalfWidth = 60000;
	int32_t startDistance = 45000;
	int32_t roundOverFrames = 150;
};
} // namespace duel
