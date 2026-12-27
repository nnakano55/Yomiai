#pragma once

#include "CoreMinimal.h"
#include "DuelParams.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"

#include "DuelSettings.generated.h"

/** One attack's numbers. Times are in frames at 60 per second. */
USTRUCT()
struct FDuelAttackTuning
{
	GENERATED_BODY()

	/** Frames from the button press until the hit can land. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "1", ClampMax = "120"))
	int32 Startup = 1;

	/** Frames the hitbox stays out. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "1", ClampMax = "120"))
	int32 Active = 1;

	/** Frames the attacker is stuck after the hitbox ends. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "240"))
	int32 Recovery = 0;

	/** Distance from the attacker's center to the sword's tip. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 Reach = 0;

	/** How far the attacker moves forward. During startup, except for the light, which has its own timing. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 StepForward = 0;

	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 Damage = 0;

	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 StaminaCost = 0;

	/** Frames the attacker can act before the defender after a hit. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "-60", ClampMax = "60"))
	int32 AdvantageOnHit = 0;

	/** The same after a block. Negative means the defender acts first. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "-60", ClampMax = "60"))
	int32 AdvantageOnBlock = 0;

	/** Stamina the defender loses by blocking. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 BlockStamina = 0;

	/** How far the defender is pushed when the attack hits. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 Pushback = 0;

	/** How far the defender is pushed when they block it. A guard break pushes nobody. */
	UPROPERTY(EditAnywhere, Category = "Attack", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 PushbackOnBlock = 0;

	void FromParams(const duel::AttackParams& In);
	duel::AttackParams ToParams() const;
};

/** The backstab: a grab that turns into a stab when it misses. Times are in frames. */
USTRUCT()
struct FDuelBackstabTuning
{
	GENERATED_BODY()

	/** Pressing light within this distance of the opponent's back starts a backstab. */
	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 TryRange = 0;

	/** Frames from the press until the grab reaches out. */
	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "1", ClampMax = "120"))
	int32 GrabStartup = 1;

	/** Frames in which the grab can catch the opponent. */
	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "1", ClampMax = "120"))
	int32 GrabActive = 1;

	/** How far the grab reaches. Keep it below Try Range to make spacing matter. */
	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 GrabRange = 0;

	/** Frames both fighters are locked together after a successful grab. */
	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "1", ClampMax = "600"))
	int32 CriticalFrames = 1;

	/** When in that time the damage lands. */
	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "1", ClampMax = "600"))
	int32 CriticalDamageFrame = 1;

	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 CriticalDamage = 0;

	UPROPERTY(EditAnywhere, Category = "Backstab", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 CriticalPushback = 0;

	/** The stab after a missed grab. Its startup counts from the press, so keep it above Grab Startup + Grab Active. */
	UPROPERTY(EditAnywhere, Category = "Backstab")
	FDuelAttackTuning Stab;

	void FromParams(const duel::BackstabParams& In);
	duel::BackstabParams ToParams() const;
};

/** Keyboard keys for one player. */
USTRUCT()
struct FDuelKeys
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Left;

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Right;

	/** In manual, hold it to aim a light or a heavy upward. */
	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Up;

	/** Hold it to crouch. */
	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Down;

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Light;

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Heavy;

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Roll;

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Block;

	/** Switches between lock and manual. */
	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Lock;

	UPROPERTY(EditAnywhere, Category = "Keys")
	FKey Jump;
};

/**
 * Project Settings > Game > Duel Tuning.
 * Changes apply at once, even while playing, and are saved to Config/DefaultGame.ini.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Duel Tuning"))
class UDuelSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UDuelSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	duel::Params ToParams() const;

	/** Holds the whole engine to Max Frames Per Second, the editor window included. */
	static void ApplyFrameCap();

	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning LightAttack;

	/** The light's Step Forward starts this many frames after the sword is out. It never changes the range. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "120"))
	int32 LightStepDelayFrames;

	/** How many frames the light's Step Forward takes. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "1", ClampMax = "120"))
	int32 LightStepFrames;

	/** Frames added to the light's Recovery when it touches nobody. Higher gives more time to punish the miss. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "120"))
	int32 LightWhiffRecovery;

	/** How far from the attacker's center the arm of a light can be hit. 0 = only the body. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 LightArmReach;

	/** Frames the arm of a light can still be hit after the sword stops hitting. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "120"))
	int32 LightArmLinger;

	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning HeavyAttack;

	/** Frames a heavy winds up before it can be released. The heavy's own Startup counts from the release. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "240"))
	int32 HeavyMinChargeFrames;

	/** Frames of holding for a full charge. The swing then starts by itself. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "1", ClampMax = "600"))
	int32 HeavyFullChargeFrames;

	/** Damage at full charge. A tap does the heavy's own Damage, and it grows evenly in between. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 HeavyFullChargeDamage;

	/**
	 * Hyper armor: hold a heavy this many frames from the press, and hits no longer interrupt it until
	 * the swing is over. They still do damage. A quick tap stays below this and gets no armor.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "600"))
	int32 HeavyArmorFrames;

	/** Frames added to the heavy's Recovery when it touches nobody. Higher gives more time to punish the miss. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "120"))
	int32 HeavyWhiffRecovery;

	/** How far from the attacker's center the arm of a heavy can be hit. 0 = only the body. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 HeavyArmReach;

	/** Frames the arm of a heavy can still be hit after the sword stops hitting. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "120"))
	int32 HeavyArmLinger;

	/**
	 * Light during a dash. Step Forward carries the dash on during the startup. A miss costs the same
	 * Whiff Recovery as a normal light.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning DashLightAttack;

	/** Heavy during a dash. It cannot be charged. A miss costs the same Whiff Recovery as a normal heavy. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning DashHeavyAttack;

	/**
	 * Light right after a roll, or while crouching. It cannot hit a jumping opponent. A miss costs the
	 * same Whiff Recovery as a normal light.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning RollingLightAttack;

	/**
	 * Heavy right after a roll, or while crouching. It cannot be charged or hit a jumping opponent. A
	 * miss costs the same Whiff Recovery as a normal heavy.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning RollingHeavyAttack;

	/** An attack pressed up to this many frames after a roll still comes out as a rolling attack. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "1", ClampMax = "120"))
	int32 RollingAttackFrames;

	/**
	 * Light during a jump. Recovery counts from the landing, or from the end of the swing if that is
	 * later. The advantages shrink by one for every frame from the hit until then, so hitting low
	 * keeps you ahead. Step Forward is not used.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning AirLightAttack;

	/** Heavy during a jump. It cannot be charged. The numbers work like the air light's. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning AirHeavyAttack;

	/** How far forward an upward swing reaches, in percent of the attack's own reach. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks", meta = (ClampMin = "0", ClampMax = "200"))
	int32 UpwardSwingReach;

	/** Light attack close to the opponent's back. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelBackstabTuning BackstabGrab;

	/** Light attack against an opponent whose guard was broken. */
	UPROPERTY(Config, EditAnywhere, Category = "Attacks")
	FDuelAttackTuning Riposte;

	/**
	 * Locked: frames to turn around by itself. A backstab has to be pressed after it, so higher makes
	 * it harder to catch a roll while locked. Manual is not affected.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Turning", meta = (ClampMin = "1", ClampMax = "120"))
	int32 TurnFrames;

	/** Locked: the same, right after your own roll. Higher leaves your back open for longer, to everyone. */
	UPROPERTY(Config, EditAnywhere, Category = "Turning", meta = (ClampMin = "1", ClampMax = "120"))
	int32 RollTurnFrames;

	/** Manual: frames to turn to the direction you hold. */
	UPROPERTY(Config, EditAnywhere, Category = "Turning", meta = (ClampMin = "1", ClampMax = "120"))
	int32 ManualTurnFrames;

	UPROPERTY(Config, EditAnywhere, Category = "Roll", meta = (ClampMin = "1", ClampMax = "240"))
	int32 RollFrames;

	/** Frames of invulnerability, from the start of the roll. */
	UPROPERTY(Config, EditAnywhere, Category = "Roll", meta = (ClampMin = "0", ClampMax = "240"))
	int32 RollInvulnerableFrames;

	/** The roll covers its distance in this many frames, then recovers in place. */
	UPROPERTY(Config, EditAnywhere, Category = "Roll", meta = (ClampMin = "1", ClampMax = "240"))
	int32 RollMoveFrames;

	UPROPERTY(Config, EditAnywhere, Category = "Roll", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 RollForwardDistance;

	UPROPERTY(Config, EditAnywhere, Category = "Roll", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 RollBackDistance;

	UPROPERTY(Config, EditAnywhere, Category = "Roll", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 RollStamina;

	/** Holding the roll button for longer than this many frames dashes. Letting go sooner rolls. */
	UPROPERTY(Config, EditAnywhere, Category = "Dash", meta = (ClampMin = "1", ClampMax = "60"))
	int32 DashHoldFrames;

	/** Centimeters per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Dash", meta = (ClampMin = "0", ClampMax = "3000"))
	int32 DashSpeed;

	/** At zero stamina the dash ends, until you press the button again. */
	UPROPERTY(Config, EditAnywhere, Category = "Dash", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 DashStaminaPerSecond;

	/** A forward jump while dashing. */
	UPROPERTY(Config, EditAnywhere, Category = "Dash", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 DashJumpDistance;

	/** Frames on the ground before takeoff. The direction held at the end picks the path. */
	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "1", ClampMax = "60"))
	int32 JumpStartup;

	/** Frames from takeoff to landing. */
	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "2", ClampMax = "240"))
	int32 JumpAirFrames;

	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 JumpHeight;

	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 JumpForwardDistance;

	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 JumpBackDistance;

	/** The most a whole jump can drift. Manual steers it. Locked drifts toward the opponent. */
	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "1000", Units = "cm"))
	int32 JumpDrift;

	/** Frames from the press in which attacks at leg height miss. */
	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "240"))
	int32 JumpLegSafeFrames;

	/** Frames stuck after landing. */
	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "120"))
	int32 JumpLandingFrames;

	UPROPERTY(Config, EditAnywhere, Category = "Jump", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 JumpStamina;

	/** After a backstab, a riposte or a hit in the air, frames the attacker can act before the opponent is standing. */
	UPROPERTY(Config, EditAnywhere, Category = "Knockdown", meta = (ClampMin = "0", ClampMax = "240"))
	int32 KnockdownAdvantage;

	/** Frames after getting up in which a backstab cannot start or catch. Prevents backstab loops. */
	UPROPERTY(Config, EditAnywhere, Category = "Knockdown", meta = (ClampMin = "0", ClampMax = "240"))
	int32 WakeUpGrabSafety;

	/** Frames of stun when a block uses up the last stamina. The opponent can riposte during it. */
	UPROPERTY(Config, EditAnywhere, Category = "Stamina and health", meta = (ClampMin = "1", ClampMax = "240"))
	int32 GuardBreakStun;

	UPROPERTY(Config, EditAnywhere, Category = "Stamina and health", meta = (ClampMin = "1", ClampMax = "10000"))
	int32 MaxHealth;

	UPROPERTY(Config, EditAnywhere, Category = "Stamina and health", meta = (ClampMin = "1", ClampMax = "10000"))
	int32 MaxStamina;

	UPROPERTY(Config, EditAnywhere, Category = "Stamina and health", meta = (ClampMin = "0", ClampMax = "10000"))
	int32 StaminaRegenPerSecond;

	UPROPERTY(Config, EditAnywhere, Category = "Stamina and health", meta = (ClampMin = "0", ClampMax = "10000"))
	int32 StaminaRegenPerSecondBlocking;

	/** Frames without regeneration after spending stamina. */
	UPROPERTY(Config, EditAnywhere, Category = "Stamina and health", meta = (ClampMin = "0", ClampMax = "600"))
	int32 StaminaRegenDelay;

	/** Centimeters per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0", ClampMax = "2000"))
	int32 WalkForwardSpeed;

	/** Centimeters per second. Only when locked: in manual you turn around and walk forward. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0", ClampMax = "2000"))
	int32 WalkBackSpeed;

	/** Walking speed while blocking, as a percentage of the two speeds above. 0 = blocking roots you. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0", ClampMax = "100", Units = "Percent"))
	int32 BlockWalkPercent;

	/** The same while crouching. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0", ClampMax = "100", Units = "Percent"))
	int32 CrouchWalkPercent;

	/** Both fighters freeze this many frames when a light hits. Nobody gains or loses frames. 0 = no freeze. */
	UPROPERTY(Config, EditAnywhere, Category = "Hitstop", meta = (ClampMin = "0", ClampMax = "60"))
	int32 HitStopLightFrames;

	/** The same for a heavy. */
	UPROPERTY(Config, EditAnywhere, Category = "Hitstop", meta = (ClampMin = "0", ClampMax = "60"))
	int32 HitStopHeavyFrames;

	/** The same for a block or a guard break. */
	UPROPERTY(Config, EditAnywhere, Category = "Hitstop", meta = (ClampMin = "0", ClampMax = "60"))
	int32 HitStopBlockFrames;

	/** A button pressed this many frames early still comes out. */
	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "0", ClampMax = "60"))
	int32 InputBufferFrames;

	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "200", ClampMax = "5000", Units = "cm"))
	int32 StageWidth;

	UPROPERTY(Config, EditAnywhere, Category = "Movement", meta = (ClampMin = "60", ClampMax = "5000", Units = "cm"))
	int32 StartDistance;

	/** How late the CPU sees what you do, in frames. About 16 is a person. Lower is harder. */
	UPROPERTY(Config, EditAnywhere, Category = "CPU", meta = (ClampMin = "0", ClampMax = "60"))
	int32 CpuReactionFrames;

	/** How often the CPU answers what it sees, such as a miss, a jump or an open back. Higher is harder. */
	UPROPERTY(Config, EditAnywhere, Category = "CPU", meta = (ClampMin = "0", ClampMax = "100", Units = "Percent"))
	int32 CpuReactionPercent;

	/**
	 * Keeps the graphics card from drawing more than needed, in the duel and in the editor. The fight
	 * itself always runs at 60. 0 = no cap. In the editor, a change applies the next time you press Play.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Performance", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 MaxFramesPerSecond = 60;

	/** What the other player sees. At most 16 letters. */
	UPROPERTY(Config, EditAnywhere, Category = "Online")
	FString OnlineName = TEXT("Player");

	/** The computer that runs Server/room_server.py. Add :port if it is not 47800. */
	UPROPERTY(Config, EditAnywhere, Category = "Online")
	FString OnlineServer = TEXT("127.0.0.1");

	/** Player 1's keys are also yours online, on either side. */
	UPROPERTY(Config, EditAnywhere, Category = "Keyboard")
	FDuelKeys Player1Keys;

	UPROPERTY(Config, EditAnywhere, Category = "Keyboard")
	FDuelKeys Player2Keys;
};
