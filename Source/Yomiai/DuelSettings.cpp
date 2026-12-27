#include "DuelSettings.h"

#include "DuelCpu.h"
#include "Engine/Engine.h"
#include "Misc/DelayedAutoRegister.h"

namespace
{
// The engine resets its cap from the saved user settings while it starts, so ours goes in after that.
const FDelayedAutoRegisterHelper CapAfterStartup(EDelayedRegisterRunPhase::EndOfEngineInit, &UDuelSettings::ApplyFrameCap);

// Settings use whole stamina points and speeds per second. The fight uses 1/100 points and frames.
constexpr int32 StaminaUnits = 100;
constexpr int32 FramesPerSecond = 60;

int32 PerSecond(int32 UnitsPerFrame, int32 Units) { return UnitsPerFrame * FramesPerSecond / Units; }
int32 PerFrame(int32 AmountPerSecond, int32 Units) { return AmountPerSecond * Units / FramesPerSecond; }
}

void FDuelAttackTuning::FromParams(const duel::AttackParams& In)
{
	Startup = In.startup;
	Active = In.active;
	Recovery = In.recovery;
	Reach = In.reach / duel::kUnitsPerCm;
	StepForward = In.step / duel::kUnitsPerCm;
	Damage = In.damage;
	StaminaCost = In.staminaCost / StaminaUnits;
	AdvantageOnHit = In.hitAdvantage;
	AdvantageOnBlock = In.blockAdvantage;
	BlockStamina = In.blockStamina / StaminaUnits;
	Pushback = In.pushback / duel::kUnitsPerCm;
	PushbackOnBlock = In.blockPushback / duel::kUnitsPerCm;
}

duel::AttackParams FDuelAttackTuning::ToParams() const
{
	duel::AttackParams Out;
	Out.startup = Startup;
	Out.active = Active;
	Out.recovery = Recovery;
	Out.reach = Reach * duel::kUnitsPerCm;
	Out.step = StepForward * duel::kUnitsPerCm;
	Out.damage = Damage;
	Out.staminaCost = StaminaCost * StaminaUnits;
	Out.hitAdvantage = AdvantageOnHit;
	Out.blockAdvantage = AdvantageOnBlock;
	Out.blockStamina = BlockStamina * StaminaUnits;
	Out.pushback = Pushback * duel::kUnitsPerCm;
	Out.blockPushback = PushbackOnBlock * duel::kUnitsPerCm;
	return Out;
}

void FDuelBackstabTuning::FromParams(const duel::BackstabParams& In)
{
	TryRange = In.tryRange / duel::kUnitsPerCm;
	GrabStartup = In.grabStartup;
	GrabActive = In.grabActive;
	GrabRange = In.grabRange / duel::kUnitsPerCm;
	CriticalFrames = In.criticalFrames;
	CriticalDamageFrame = In.criticalDamageFrame;
	CriticalDamage = In.criticalDamage;
	CriticalPushback = In.criticalPushback / duel::kUnitsPerCm;
	Stab.FromParams(In.stab);
}

duel::BackstabParams FDuelBackstabTuning::ToParams() const
{
	duel::BackstabParams Out;
	Out.tryRange = TryRange * duel::kUnitsPerCm;
	Out.grabStartup = GrabStartup;
	Out.grabActive = GrabActive;
	Out.grabRange = GrabRange * duel::kUnitsPerCm;
	Out.criticalFrames = CriticalFrames;
	Out.criticalDamageFrame = CriticalDamageFrame;
	Out.criticalDamage = CriticalDamage;
	Out.criticalPushback = CriticalPushback * duel::kUnitsPerCm;
	Out.stab = Stab.ToParams();
	return Out;
}

UDuelSettings::UDuelSettings()
{
	// Starting values come from DuelParams.h. DefaultGame.ini then overrides the ones you changed.
	const duel::Params Defaults;

	LightAttack.FromParams(Defaults.light);
	LightStepDelayFrames = Defaults.lightStepDelay;
	LightStepFrames = Defaults.lightStepFrames;
	LightWhiffRecovery = Defaults.lightWhiff.recovery;
	LightArmReach = Defaults.lightWhiff.armReach / duel::kUnitsPerCm;
	LightArmLinger = Defaults.lightWhiff.armLinger;
	HeavyAttack.FromParams(Defaults.heavy);
	HeavyMinChargeFrames = Defaults.heavyCharge.minFrames;
	HeavyFullChargeFrames = Defaults.heavyCharge.fullFrames;
	HeavyFullChargeDamage = Defaults.heavyCharge.fullDamage;
	HeavyArmorFrames = Defaults.heavyCharge.armorFrames;
	HeavyWhiffRecovery = Defaults.heavyWhiff.recovery;
	HeavyArmReach = Defaults.heavyWhiff.armReach / duel::kUnitsPerCm;
	HeavyArmLinger = Defaults.heavyWhiff.armLinger;
	DashLightAttack.FromParams(Defaults.dashLight);
	DashHeavyAttack.FromParams(Defaults.dashHeavy);
	RollingLightAttack.FromParams(Defaults.rollLight);
	RollingHeavyAttack.FromParams(Defaults.rollHeavy);
	RollingAttackFrames = Defaults.rollAttackFrames;
	AirLightAttack.FromParams(Defaults.airLight);
	AirHeavyAttack.FromParams(Defaults.airHeavy);
	UpwardSwingReach = Defaults.upSwingReach;
	BackstabGrab.FromParams(Defaults.backstab);
	Riposte.FromParams(Defaults.riposte);

	TurnFrames = Defaults.turnFrames;
	RollTurnFrames = Defaults.rollTurnFrames;
	ManualTurnFrames = Defaults.manualTurnFrames;

	RollFrames = Defaults.rollFrames;
	RollInvulnerableFrames = Defaults.rollInvulnerable;
	RollMoveFrames = Defaults.rollMoveFrames;
	RollForwardDistance = Defaults.rollThroughDistance / duel::kUnitsPerCm;
	RollBackDistance = Defaults.rollAwayDistance / duel::kUnitsPerCm;
	RollStamina = Defaults.rollStamina / StaminaUnits;

	DashHoldFrames = Defaults.dashHoldFrames;
	DashSpeed = PerSecond(Defaults.dashSpeed, duel::kUnitsPerCm);
	DashStaminaPerSecond = PerSecond(Defaults.dashStamina, StaminaUnits);
	DashJumpDistance = Defaults.dashJumpDistance / duel::kUnitsPerCm;

	JumpStartup = Defaults.jumpStartup;
	JumpAirFrames = Defaults.jumpAirFrames;
	JumpHeight = Defaults.jumpHeight / duel::kUnitsPerCm;
	JumpForwardDistance = Defaults.jumpForwardDistance / duel::kUnitsPerCm;
	JumpBackDistance = Defaults.jumpBackDistance / duel::kUnitsPerCm;
	JumpDrift = Defaults.jumpDrift / duel::kUnitsPerCm;
	JumpLegSafeFrames = Defaults.jumpLegSafeFrames;
	JumpLandingFrames = Defaults.jumpLanding;
	JumpStamina = Defaults.jumpStamina / StaminaUnits;

	KnockdownAdvantage = Defaults.knockdownAdvantage;
	WakeUpGrabSafety = Defaults.wakeUpGrabSafety;
	GuardBreakStun = Defaults.guardBreakStun;
	MaxHealth = Defaults.maxHealth;
	MaxStamina = Defaults.maxStamina / StaminaUnits;
	StaminaRegenPerSecond = PerSecond(Defaults.staminaRegen, StaminaUnits);
	StaminaRegenPerSecondBlocking = PerSecond(Defaults.staminaRegenBlocking, StaminaUnits);
	StaminaRegenDelay = Defaults.staminaRegenDelay;

	WalkForwardSpeed = PerSecond(Defaults.walkForward, duel::kUnitsPerCm);
	WalkBackSpeed = PerSecond(Defaults.walkBack, duel::kUnitsPerCm);
	BlockWalkPercent = Defaults.blockWalkPercent;
	CrouchWalkPercent = Defaults.crouchWalkPercent;
	HitStopLightFrames = Defaults.hitStopLight;
	HitStopHeavyFrames = Defaults.hitStopHeavy;
	HitStopBlockFrames = Defaults.hitStopBlock;
	InputBufferFrames = Defaults.inputBuffer;
	StageWidth = 2 * Defaults.stageHalfWidth / duel::kUnitsPerCm;
	StartDistance = Defaults.startDistance / duel::kUnitsPerCm;

	const duel::CpuSkill Skill;
	CpuReactionFrames = Skill.reactionFrames;
	CpuReactionPercent = Skill.reactionPercent;

	Player1Keys.Left = EKeys::A;
	Player1Keys.Right = EKeys::D;
	Player1Keys.Up = EKeys::W;
	Player1Keys.Down = EKeys::S;
	Player1Keys.Light = EKeys::J;
	Player1Keys.Heavy = EKeys::K;
	Player1Keys.Roll = EKeys::L;
	Player1Keys.Block = EKeys::U;
	Player1Keys.Lock = EKeys::I;
	Player1Keys.Jump = EKeys::SpaceBar;

	Player2Keys.Left = EKeys::Left;
	Player2Keys.Right = EKeys::Right;
	Player2Keys.Up = EKeys::Up;
	Player2Keys.Down = EKeys::Down;
	Player2Keys.Light = EKeys::NumPadOne;
	Player2Keys.Heavy = EKeys::NumPadTwo;
	Player2Keys.Roll = EKeys::NumPadThree;
	Player2Keys.Block = EKeys::NumPadFour;
	Player2Keys.Lock = EKeys::NumPadFive;
	Player2Keys.Jump = EKeys::NumPadZero;
}

void UDuelSettings::ApplyFrameCap()
{
	const float Cap = static_cast<float>(GetDefault<UDuelSettings>()->MaxFramesPerSecond);
	if (GEngine != nullptr && GEngine->GetMaxFPS() != Cap)
	{
		GEngine->SetMaxFPS(Cap);
	}
}

duel::Params UDuelSettings::ToParams() const
{
	duel::Params Out;

	Out.light = LightAttack.ToParams();
	Out.lightStepDelay = LightStepDelayFrames;
	Out.lightStepFrames = LightStepFrames;
	Out.lightWhiff.recovery = LightWhiffRecovery;
	Out.lightWhiff.armReach = LightArmReach * duel::kUnitsPerCm;
	Out.lightWhiff.armLinger = LightArmLinger;
	Out.heavy = HeavyAttack.ToParams();
	Out.heavyCharge.minFrames = HeavyMinChargeFrames;
	Out.heavyCharge.fullFrames = HeavyFullChargeFrames;
	Out.heavyCharge.fullDamage = HeavyFullChargeDamage;
	Out.heavyCharge.armorFrames = HeavyArmorFrames;
	Out.heavyWhiff.recovery = HeavyWhiffRecovery;
	Out.heavyWhiff.armReach = HeavyArmReach * duel::kUnitsPerCm;
	Out.heavyWhiff.armLinger = HeavyArmLinger;
	Out.dashLight = DashLightAttack.ToParams();
	Out.dashHeavy = DashHeavyAttack.ToParams();
	Out.rollLight = RollingLightAttack.ToParams();
	Out.rollHeavy = RollingHeavyAttack.ToParams();
	Out.rollAttackFrames = RollingAttackFrames;
	Out.airLight = AirLightAttack.ToParams();
	Out.airHeavy = AirHeavyAttack.ToParams();
	Out.upSwingReach = UpwardSwingReach;
	Out.backstab = BackstabGrab.ToParams();
	Out.riposte = Riposte.ToParams();

	Out.turnFrames = TurnFrames;
	Out.rollTurnFrames = RollTurnFrames;
	Out.manualTurnFrames = ManualTurnFrames;

	Out.rollFrames = RollFrames;
	Out.rollInvulnerable = RollInvulnerableFrames;
	Out.rollMoveFrames = RollMoveFrames;
	Out.rollThroughDistance = RollForwardDistance * duel::kUnitsPerCm;
	Out.rollAwayDistance = RollBackDistance * duel::kUnitsPerCm;
	Out.rollStamina = RollStamina * StaminaUnits;

	Out.dashHoldFrames = DashHoldFrames;
	Out.dashSpeed = PerFrame(DashSpeed, duel::kUnitsPerCm);
	Out.dashStamina = PerFrame(DashStaminaPerSecond, StaminaUnits);
	Out.dashJumpDistance = DashJumpDistance * duel::kUnitsPerCm;

	Out.jumpStartup = JumpStartup;
	Out.jumpAirFrames = JumpAirFrames;
	Out.jumpHeight = JumpHeight * duel::kUnitsPerCm;
	Out.jumpForwardDistance = JumpForwardDistance * duel::kUnitsPerCm;
	Out.jumpBackDistance = JumpBackDistance * duel::kUnitsPerCm;
	Out.jumpDrift = JumpDrift * duel::kUnitsPerCm;
	Out.jumpLegSafeFrames = JumpLegSafeFrames;
	Out.jumpLanding = JumpLandingFrames;
	Out.jumpStamina = JumpStamina * StaminaUnits;

	Out.knockdownAdvantage = KnockdownAdvantage;
	Out.wakeUpGrabSafety = WakeUpGrabSafety;
	Out.guardBreakStun = GuardBreakStun;
	Out.maxHealth = MaxHealth;
	Out.maxStamina = MaxStamina * StaminaUnits;
	Out.staminaRegen = PerFrame(StaminaRegenPerSecond, StaminaUnits);
	Out.staminaRegenBlocking = PerFrame(StaminaRegenPerSecondBlocking, StaminaUnits);
	Out.staminaRegenDelay = StaminaRegenDelay;

	Out.walkForward = PerFrame(WalkForwardSpeed, duel::kUnitsPerCm);
	Out.walkBack = PerFrame(WalkBackSpeed, duel::kUnitsPerCm);
	Out.blockWalkPercent = BlockWalkPercent;
	Out.crouchWalkPercent = CrouchWalkPercent;
	Out.hitStopLight = HitStopLightFrames;
	Out.hitStopHeavy = HitStopHeavyFrames;
	Out.hitStopBlock = HitStopBlockFrames;
	Out.inputBuffer = InputBufferFrames;
	Out.stageHalfWidth = StageWidth * duel::kUnitsPerCm / 2;
	Out.startDistance = FMath::Min(StartDistance, StageWidth) * duel::kUnitsPerCm;
	return Out;
}
