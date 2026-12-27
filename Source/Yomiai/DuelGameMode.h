#pragma once

#include "CoreMinimal.h"
#include "DuelConnection.h"
#include "DuelCpu.h"
#include "DuelDummy.h"
#include "DuelFigure.h"
#include "DuelRoom.h"
#include "DuelSim.h"
#include "GameFramework/GameModeBase.h"

#include "DuelGameMode.generated.h"

class FDuelInput;

/**
 * Runs the duel, on one screen or online: reads both players' buttons and advances the fight 60 times per second.
 * ADuelHUD draws the result.
 *
 * Online, duel::Room holds the match and FDuelConnection carries its messages. The session that plays the
 * frames is chosen in DuelOnline.h.
 */
UCLASS()
class ADuelGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADuelGameMode();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	const duel::State& GetFight() const { return Fight; }
	const duel::Params& GetParams() const { return Params; }
	duel::DummyMode GetDummyMode() const { return Dummy.mode; }
	/** The CPU plays player 2, or both. */
	bool IsCpu(int32 Player) const { return Player >= 2 - CpuPlayers; }
	/** Steps since this player was hit during recovery, or a large number. */
	int32 GetStepsSincePunished(int32 Player) const { return StepsSincePunished[Player]; }
	/** Steps since each player's armor took a hit, or a large number. */
	const duelfigure::ArmorHits& GetArmorHits() const { return ArmorHits; }
	const FString& GetLastResult() const { return LastResult; }
	/** The online screens are open, or an online match is being played. */
	bool IsOnline() const { return bOnline; }
	const duel::Room& GetRoom() const { return Room; }
	bool IsTypingCode() const { return bTypingCode; }
	const FString& GetTypedCode() const { return TypedCode; }
	/** The match stands still because the opponent's input is late. */
	bool IsWaitingForOpponent() const;
	/** One more press of the leave key leaves the match. */
	bool IsAskingToLeave() const;
	/** A name online, and "Player 1" or "Player 2" otherwise. */
	FString GetPlayerName(int32 Player) const;
	bool IsFightPaused() const { return bPaused; }
	bool IsSlow() const { return bSlow; }
	bool ShowsHitboxes() const { return bShowHitboxes; }

private:
	void HandleToolKeys();
	void HandleOnlineKeys();
	void TypeCode();
	void UpdateConnection();
	void SetOnline(bool bNewOnline);
	void CreateRoom();
	void JoinRoom(const FString& Code);
	void LeaveRoom();
	void ResetFight();
	void ApplySettings();
	/** Returns false when there is nothing to play yet. */
	bool AdvanceFight();
	bool AdvanceOnline();
	/** Counts callouts, so give it each frame once and only when it is final. */
	void DescribeResult(const duel::State& Now);
	void ResetCpus();

	duel::Params Params;
	duel::State Fight;
	duel::Dummy Dummy;
	duel::Cpu Cpus[2];
	int32 CpuPlayers = 0;

	duel::Room Room;
	FDuelConnection Connection;
	FString TypedCode;
	double LeaveAskedAt = -100.0;
	int32 WaitedSteps = 0;
	bool bOnline = false;
	bool bTypingCode = false;
	bool bWasPlaying = false;
	bool bAlwaysReady = false; // Started with -DuelRoom, for tests without a person.
	duel::RoomStage LoggedStage = duel::RoomStage::Offline;
	bool bLoggedDirect = false;

	TSharedPtr<FDuelInput> PlayerInput;
	FString LastResult;
	int32 StepsSincePunished[2] = {MAX_int32, MAX_int32};
	duelfigure::ArmorHits ArmorHits;
	double UnusedTime = 0.0;
	bool bPaused = false;
	bool bSlow = false;
	bool bShowHitboxes = true;
	bool bStepOnce = false;
};
