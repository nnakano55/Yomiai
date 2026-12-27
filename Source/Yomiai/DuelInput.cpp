#include "DuelInput.h"

#include "DuelSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Events.h"

namespace
{
constexpr float StickThreshold = 0.5f;
constexpr int32 MaxPads = 2;

duel::Input When(bool bPressed, duel::Input Bit)
{
	return bPressed ? Bit : duel::Input(0);
}
}

duel::Input FDuelInput::Sample(int32 Player, const FDuelKeys& Keys) const
{
	int32 Bits = 0;
	Bits |= When(Keyboard.Has(Keys.Left), duel::InLeft);
	Bits |= When(Keyboard.Has(Keys.Right), duel::InRight);
	Bits |= When(Keyboard.Has(Keys.Up), duel::InUp);
	Bits |= When(Keyboard.Has(Keys.Down), duel::InDown);
	Bits |= When(Keyboard.Has(Keys.Light), duel::InLight);
	Bits |= When(Keyboard.Has(Keys.Heavy), duel::InHeavy);
	Bits |= When(Keyboard.Has(Keys.Roll), duel::InRoll);
	Bits |= When(Keyboard.Has(Keys.Block), duel::InBlock);
	Bits |= When(Keyboard.Has(Keys.Lock), duel::InLock);
	Bits |= When(Keyboard.Has(Keys.Jump), duel::InJump);

	if (Pads.IsValidIndex(Player))
	{
		// Same buttons as Elden Ring's defaults on an Xbox pad.
		const FDevice& Pad = Pads[Player];
		Bits |= When(Pad.Has(EKeys::Gamepad_DPad_Left) || Pad.StickX < -StickThreshold, duel::InLeft);
		Bits |= When(Pad.Has(EKeys::Gamepad_DPad_Right) || Pad.StickX > StickThreshold, duel::InRight);
		Bits |= When(Pad.Has(EKeys::Gamepad_DPad_Up) || Pad.StickY > StickThreshold, duel::InUp);
		Bits |= When(Pad.Has(EKeys::Gamepad_DPad_Down) || Pad.StickY < -StickThreshold, duel::InDown);
		Bits |= When(Pad.Has(EKeys::Gamepad_RightShoulder), duel::InLight);
		Bits |= When(Pad.Has(EKeys::Gamepad_RightTrigger), duel::InHeavy);
		Bits |= When(Pad.Has(EKeys::Gamepad_FaceButton_Right), duel::InRoll);
		Bits |= When(Pad.Has(EKeys::Gamepad_LeftShoulder), duel::InBlock);
		Bits |= When(Pad.Has(EKeys::Gamepad_RightThumbstick), duel::InLock);
		Bits |= When(Pad.Has(EKeys::Gamepad_FaceButton_Bottom), duel::InJump);
	}
	return static_cast<duel::Input>(Bits);
}

void FDuelInput::ClearTaps()
{
	Keyboard.Tapped.Reset();
	for (FDevice& Pad : Pads)
	{
		Pad.Tapped.Reset();
	}
}

bool FDuelInput::TakePress(const FKey& Key)
{
	return NewPresses.Remove(Key) > 0;
}

void FDuelInput::ClearPresses()
{
	NewPresses.Reset();
}

void FDuelInput::ReleaseAll()
{
	Keyboard.Held.Reset();
	for (FDevice& Pad : Pads)
	{
		Pad.Held.Reset();
		Pad.StickX = 0.0f;
		Pad.StickY = 0.0f;
	}
	ClearTaps();
	NewPresses.Reset();
}

void FDuelInput::Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor)
{
	// Key releases are lost while another window has focus, so let go of everything.
	if (!SlateApp.IsActive())
	{
		ReleaseAll();
	}
}

bool FDuelInput::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	FDevice* Device = FindDevice(InKeyEvent, Key, true);
	if (Device != nullptr && !InKeyEvent.IsRepeat())
	{
		Device->Held.Add(Key);
		Device->Tapped.Add(Key);
		NewPresses.Add(Key);
	}
	return false;
}

bool FDuelInput::HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (FDevice* Device = FindDevice(InKeyEvent, Key, false))
	{
		Device->Held.Remove(Key);
	}
	return false;
}

bool FDuelInput::HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent)
{
	const FKey Key = InAnalogInputEvent.GetKey();
	if (Key == EKeys::Gamepad_LeftX || Key == EKeys::Gamepad_LeftY)
	{
		const float Value = InAnalogInputEvent.GetAnalogValue();
		// A resting stick still sends small values. Those must not claim a player slot.
		if (FDevice* Device = FindDevice(InAnalogInputEvent, Key, FMath::Abs(Value) > StickThreshold))
		{
			(Key == EKeys::Gamepad_LeftX ? Device->StickX : Device->StickY) = Value;
		}
	}
	return false;
}

FDuelInput::FDevice* FDuelInput::FindDevice(const FInputEvent& Event, const FKey& Key, bool bAdd)
{
	if (!Key.IsGamepadKey())
	{
		return &Keyboard;
	}
	const int32 Id = Event.GetInputDeviceId().GetId();
	if (FDevice* Known = Pads.FindByPredicate([Id](const FDevice& Pad) { return Pad.Id == Id; }))
	{
		return Known;
	}
	if (!bAdd || Pads.Num() >= MaxPads)
	{
		return nullptr;
	}
	FDevice& Added = Pads.AddDefaulted_GetRef();
	Added.Id = Id;
	return &Added;
}
