#pragma once

#include "CoreMinimal.h"
#include "DuelSim.h"
#include "Framework/Application/IInputProcessor.h"
#include "GenericPlatform/ICursor.h"
#include "InputCoreTypes.h"

struct FDuelKeys;
struct FInputEvent;

/**
 * Turns the keyboard and up to two gamepads into the fight's inputs.
 *
 * It listens before Unreal hands keys to a player, so both people can share one screen
 * without a second local player. It never swallows a key.
 * The first gamepad to press something is player 1, and the second is player 2.
 */
class FDuelInput : public IInputProcessor
{
public:
	/** This player's buttons right now, including quick taps since the last ClearTaps. */
	duel::Input Sample(int32 Player, const FDuelKeys& Keys) const;

	/** Call after a fight step has used the samples. */
	void ClearTaps();

	/** True once per physical press. For the pause and restart keys. */
	bool TakePress(const FKey& Key);

	/** Forgets presses nobody took, so an old one cannot act on a later screen. */
	void ClearPresses();

	void ReleaseAll();

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override;

private:
	struct FDevice
	{
		int32 Id = 0;
		TSet<FKey> Held;
		TSet<FKey> Tapped;
		float StickX = 0.0f;
		float StickY = 0.0f; // Up is positive.

		bool Has(const FKey& Key) const { return Held.Contains(Key) || Tapped.Contains(Key); }
	};

	/** Null for a third gamepad. */
	FDevice* FindDevice(const FInputEvent& Event, const FKey& Key, bool bAdd);

	FDevice Keyboard;
	TArray<FDevice> Pads;
	TSet<FKey> NewPresses;
};
