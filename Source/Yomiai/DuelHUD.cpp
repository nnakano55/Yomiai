#include "DuelHUD.h"

#include "DuelGameMode.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

namespace
{
const FLinearColor BackgroundColor(0.015f, 0.018f, 0.025f);
const FLinearColor GroundColor(0.08f, 0.09f, 0.11f);
const FLinearColor TextColor(0.85f, 0.87f, 0.9f);
const FLinearColor QuietColor(0.4f, 0.43f, 0.48f);
const FLinearColor HealthColor(0.65f, 0.08f, 0.08f);
const FLinearColor StaminaColor(0.1f, 0.5f, 0.15f);
const FLinearColor HitboxColor(1.0f, 0.1f, 0.1f, 0.45f);
const FLinearColor GrabColor(1.0f, 0.75f, 0.1f, 0.55f);
const FLinearColor BodyBoxColor(1.0f, 1.0f, 1.0f, 0.06f);
const FLinearColor ArmBoxColor(0.1f, 0.9f, 0.35f, 0.3f);
const FLinearColor PunishColor(1.0f, 0.75f, 0.05f);
const FLinearColor ArmorColor(1.0f, 0.3f, 0.02f);
const FLinearColor StartupColor(1.0f, 0.62f, 0.05f);
const FLinearColor HitStunColor(0.9f, 0.05f, 0.05f);
const FLinearColor GuardStunColor(0.15f, 0.5f, 1.0f);
const FLinearColor PlayerColors[2] = {FLinearColor(0.1f, 0.3f, 0.85f), FLinearColor(0.9f, 0.4f, 0.05f)};

constexpr float GroundHeight = 0.74f; // Of the screen, from the top.
constexpr int32 CalloutSteps = 50; // How long PUNISH and ARMOR stay on screen.
constexpr int32 YouSteps = 240; // How long the large YOU stays at the start of an online match.
constexpr float CloseUpZoom = 0.7f; // How much larger a riposte or a backstab makes everything.

float Fraction(int32 Value, int32 Max)
{
	return Max > 0 ? FMath::Clamp(static_cast<float>(Value) / static_cast<float>(Max), 0.0f, 1.0f) : 0.0f;
}
}

void ADuelHUD::DrawHUD()
{
	Super::DrawHUD();

	const ADuelGameMode* Mode = GetWorld()->GetAuthGameMode<ADuelGameMode>();
	if (Mode == nullptr || Canvas == nullptr)
	{
		return;
	}
	const float Width = Canvas->ClipX;
	const float Height = Canvas->ClipY;
	const duel::Params& Params = Mode->GetParams();
	PixelsPerUnit = Width * 0.94f / static_cast<float>(2 * Params.stageHalfWidth);
	CenterX = Width * 0.5f;
	GroundY = Height * GroundHeight;
	UiScale = Height / 1080.0f;

	// Ripostes and backstabs move the camera in, shake it and color the background.
	const duelfigure::View View = duelfigure::GetView(Mode->GetFight(), Params);
	if (View.close > 0.0f)
	{
		const float Cm = static_cast<float>(duel::kUnitsPerCm);
		const float FocusX = CenterX + View.focus.x * Cm * PixelsPerUnit;
		const float FocusY = GroundY - View.focus.y * Cm * PixelsPerUnit;
		PixelsPerUnit *= 1.0f + CloseUpZoom * View.close;
		CenterX = FMath::Lerp(FocusX, Width * 0.5f, View.close * 0.7f) + (View.shake.x - View.focus.x) * Cm * PixelsPerUnit;
		GroundY = FMath::Lerp(FocusY, Height * 0.47f, View.close * 0.7f) + (View.shake.y + View.focus.y) * Cm * PixelsPerUnit;
	}

	const FLinearColor Tint(View.tint.r, View.tint.g, View.tint.b);
	DrawRect(FMath::Lerp(BackgroundColor, Tint, View.tintAmount), 0.0f, 0.0f, Width, Height);
	const float StageLeft = ToScreenX(-Params.stageHalfWidth);
	DrawRect(GroundColor, StageLeft, GroundY, ToPixels(2 * Params.stageHalfWidth), 12.0f * UiScale);

	for (int32 Player = 0; Player < 2 && Mode->ShowsHitboxes() && View.labels; ++Player)
	{
		DrawBoxes(*Mode, Player);
	}
	std::vector<duelfigure::Shape> Shapes;
	duelfigure::AddFight(Mode->GetFight(), Params, Mode->GetArmorHits(), Shapes);
	DrawShapes(Shapes);
	for (int32 Player = 0; Player < 2 && View.labels; ++Player)
	{
		DrawState(*Mode, Player);
		DrawLockMark(*Mode, Player);
	}
	if (View.labels)
	{
		DrawYou(*Mode);
	}
	for (int32 Player = 0; Player < 2; ++Player)
	{
		DrawCallout(*Mode, Player, TEXT("PUNISH"), PunishColor, Mode->GetStepsSincePunished(Player));
		DrawCallout(*Mode, Player, TEXT("ARMOR"), ArmorColor, Mode->GetArmorHits().since[Player]);
	}
	DrawBars(*Mode, 0);
	DrawBars(*Mode, 1);
	DrawHelp(*Mode);
	if (Mode->IsOnline())
	{
		DrawOnline(*Mode);
	}
}

void ADuelHUD::DrawBoxes(const ADuelGameMode& Mode, int32 Player)
{
	const auto DrawBox = [this](const FLinearColor& Color, const duel::Box& Box)
	{
		DrawRect(Color, ToScreenX(Box.left), GroundY - ToPixels(Box.top), ToPixels(Box.right - Box.left), ToPixels(Box.top - Box.bottom));
	};
	DrawBox(BodyBoxColor, duel::GetBody(Mode.GetFight().p[Player], Mode.GetParams()));

	// The sword arm can be hit while it is out. Green, so it stands out from the body.
	duel::Box Box;
	if (duel::GetArmBox(Mode.GetFight().p[Player], Mode.GetParams(), Box))
	{
		DrawBox(ArmBoxColor, Box);
	}
	// The backstab's grab is yellow, to tell it apart from the red of a normal hit.
	if (duel::GetGrabBox(Mode.GetFight(), Mode.GetParams(), Player, Box))
	{
		DrawBox(GrabColor, Box);
	}
	if (duel::GetHitbox(Mode.GetFight(), Mode.GetParams(), Player, Box))
	{
		DrawBox(HitboxColor, Box);
	}
}

void ADuelHUD::DrawShapes(const std::vector<duelfigure::Shape>& Shapes)
{
	const auto ToScreen = [this](const duelfigure::Vec& Point)
	{
		const float PixelsPerCm = PixelsPerUnit * static_cast<float>(duel::kUnitsPerCm);
		return FVector2D(CenterX + Point.x * PixelsPerCm, GroundY - Point.y * PixelsPerCm);
	};
	TArray<FCanvasUVTri> Triangles;
	for (const duelfigure::Shape& Shape : Shapes)
	{
		FCanvasUVTri Triangle;
		Triangle.V0_Color = Triangle.V1_Color = Triangle.V2_Color = FLinearColor(Shape.color.r, Shape.color.g, Shape.color.b);
		Triangle.V0_Pos = ToScreen(Shape.points[0]);
		for (int32 Index = 2; Index < Shape.count; ++Index)
		{
			Triangle.V1_Pos = ToScreen(Shape.points[Index - 1]);
			Triangle.V2_Pos = ToScreen(Shape.points[Index]);
			Triangles.Add(Triangle);
		}
	}
	if (!Triangles.IsEmpty())
	{
		Canvas->K2_DrawTriangle(nullptr, Triangles);
	}
}

void ADuelHUD::DrawState(const ADuelGameMode& Mode, int32 Player)
{
	const duel::Params& Params = Mode.GetParams();
	const duel::Fighter& F = Mode.GetFight().p[Player];
	const float X = ToScreenX(F.x);
	const float Head = GroundY - ToPixels(F.y + Params.bodyHeight);

	// Amber: winding up. White: can hit. Gray: recovering.
	const duelfigure::Swing Swing = duelfigure::GetSwing(F, Params);
	FString Label = ANSI_TO_TCHAR(duel::ActionName(F.action));
	Label += F.action == duel::Action::Dash && duel::IsGuarding(F) ? TEXT(", guarding") : TEXT("");
	FLinearColor LabelColor = TextColor;
	if (F.action == duel::Action::HeavyCharge)
	{
		Label += FString::Printf(TEXT(" %d%%"), duel::ChargePercent(F, Params));
		LabelColor = StartupColor;
	}
	else if (Swing.phase != duelfigure::Phase::None)
	{
		const bool bStartup = Swing.phase == duelfigure::Phase::Startup;
		const bool bActive = Swing.phase == duelfigure::Phase::Active;
		Label += bStartup ? TEXT(": startup") : bActive ? TEXT(": active") : TEXT(": recovery");
		LabelColor = bStartup ? StartupColor : bActive ? FLinearColor::White : QuietColor;
		if (Swing.length > 0)
		{
			Label += FString::Printf(TEXT(" %d/%d"), Swing.done, Swing.length);
		}
	}
	else if (F.duration > 0)
	{
		Label += FString::Printf(TEXT(" %d/%d"), F.frame, F.duration);
	}
	DrawLabel(Label, LabelColor, X, Head - 44.0f * UiScale, 1.3f, true);

	// A bar that runs out together with the stun.
	const bool bGuardStun = F.action == duel::Action::BlockStun;
	if (bGuardStun || F.action == duel::Action::HitStun || F.action == duel::Action::GuardBroken)
	{
		const float Width = 120.0f * UiScale;
		const float Height = 9.0f * UiScale;
		const float Y = Head - 60.0f * UiScale;
		DrawRect(GroundColor, X - Width * 0.5f, Y, Width, Height);
		DrawRect(bGuardStun ? GuardStunColor : HitStunColor, X - Width * 0.5f, Y, Width * Fraction(F.duration - F.frame, F.duration), Height);
	}
}

void ADuelHUD::DrawLockMark(const ADuelGameMode& Mode, int32 Player)
{
	const duel::State& Fight = Mode.GetFight();
	if (!Fight.p[Player].locked)
	{
		return;
	}
	// The mark sits on the opponent, in this player's color.
	const duel::Fighter& Opponent = Fight.p[1 - Player];
	const float Size = 14.0f * UiScale;
	const float Border = 3.0f * UiScale;
	const float X = ToScreenX(Opponent.x);
	const float Y = GroundY - ToPixels(Opponent.y) - ToPixels(Mode.GetParams().bodyHeight) * 0.65f;
	DrawRect(FLinearColor::White, X - Size * 0.5f - Border, Y - Size * 0.5f - Border, Size + 2.0f * Border, Size + 2.0f * Border);
	DrawRect(PlayerColors[Player], X - Size * 0.5f, Y - Size * 0.5f, Size, Size);
}

void ADuelHUD::DrawYou(const ADuelGameMode& Mode)
{
	const duel::OnlineMatch* Match = Mode.GetRoom().Match();
	if (Match == nullptr)
	{
		return;
	}
	const int32 Player = Match->LocalIndex();
	const duel::State& Fight = Mode.GetFight();
	const duel::Fighter& F = Fight.p[Player];
	const float X = ToScreenX(F.x);
	const auto DrawArrow = [&](float TipY, float Size, FLinearColor Color)
	{
		// Size below 0 points up.
		FCanvasUVTri Triangle;
		Triangle.V0_Color = Triangle.V1_Color = Triangle.V2_Color = Color;
		Triangle.V0_Pos = FVector2D(X, TipY);
		Triangle.V1_Pos = FVector2D(X - Size * 0.7f, TipY - Size);
		Triangle.V2_Pos = FVector2D(X + Size * 0.7f, TipY - Size);
		Canvas->K2_DrawTriangle(nullptr, {Triangle});
	};

	// Always under your feet, because fighters change sides.
	DrawArrow(GroundY + 16.0f * UiScale, -14.0f * UiScale, PlayerColors[Player]);
	DrawLabel(TEXT("YOU"), TextColor, X, GroundY + 31.0f * UiScale, 1.1f, true);

	// Large at the start, then fading out.
	if (Fight.frame < YouSteps)
	{
		const float Alpha = FMath::Min(1.0f, 4.0f * (1.0f - Fraction(Fight.frame, YouSteps)));
		const float Head = GroundY - ToPixels(F.y + Mode.GetParams().bodyHeight);
		FLinearColor Color = PlayerColors[Player];
		Color.A = Alpha;
		DrawArrow(Head - 70.0f * UiScale, 46.0f * UiScale, Color);
		FLinearColor Text = TextColor;
		Text.A = Alpha;
		DrawLabel(TEXT("YOU"), Text, X, Head - 200.0f * UiScale, 3.2f, true);
		DrawLabel(Player == 0 ? TEXT("You are blue, on the left") : TEXT("You are orange, on the right"), Text, Canvas->ClipX * 0.5f, 210.0f * UiScale, 2.4f, true);
	}
}

void ADuelHUD::DrawCallout(const ADuelGameMode& Mode, int32 Player, const TCHAR* Text, FLinearColor Color, int32 Steps)
{
	if (Steps >= CalloutSteps)
	{
		return;
	}
	// Above the player who was hit: it starts large, settles, then fades out.
	const float Pop = 1.0f - Fraction(Steps, 8);
	Color.A = FMath::Min(1.0f, 2.0f * (1.0f - Fraction(Steps, CalloutSteps)));
	const duel::Fighter& F = Mode.GetFight().p[Player];
	const float X = ToScreenX(F.x);
	const float Head = GroundY - ToPixels(F.y + Mode.GetParams().bodyHeight);
	DrawLabel(Text, Color, X, Head - (110.0f + 20.0f * Pop) * UiScale, 2.6f + 1.2f * Pop, true);
}

void ADuelHUD::DrawBars(const ADuelGameMode& Mode, int32 Player)
{
	const duel::State& Fight = Mode.GetFight();
	const duel::Params& Params = Mode.GetParams();
	const duel::Fighter& F = Fight.p[Player];
	const float Margin = 60.0f * UiScale;
	const float BarWidth = Canvas->ClipX * 0.4f;
	const float Left = Player == 0 ? Margin : Canvas->ClipX - Margin - BarWidth;

	const auto DrawBar = [&](const FLinearColor& Color, float Y, float Height, float Amount)
	{
		// Both bars keep what is left next to the middle of the screen, like a fighting game.
		const float Filled = BarWidth * Amount;
		DrawRect(GroundColor, Left, Y, BarWidth, Height);
		DrawRect(Color, Player == 0 ? Left + BarWidth - Filled : Left, Y, Filled, Height);
	};
	DrawBar(HealthColor, 60.0f * UiScale, 26.0f * UiScale, Fraction(F.health, Params.maxHealth));
	DrawBar(StaminaColor, 92.0f * UiScale, 14.0f * UiScale, Fraction(F.stamina, Params.maxStamina));

	FString Name = FString::Printf(TEXT("%s   %d wins"), *Mode.GetPlayerName(Player), Fight.wins[Player]);
	if (Mode.IsCpu(Player))
	{
		Name = FString::Printf(TEXT("CPU   %d wins"), Fight.wins[Player]);
	}
	else if (Player == 1 && Mode.GetDummyMode() != duel::DummyMode::Human)
	{
		Name = FString::Printf(TEXT("Dummy: %s   %d wins"), ANSI_TO_TCHAR(duel::DummyName(Mode.GetDummyMode())), Fight.wins[Player]);
	}
	Name += F.locked ? TEXT("   Locked") : TEXT("   Manual");
	Name += Mode.GetRoom().Match() != nullptr && Mode.GetRoom().Match()->LocalIndex() == Player ? TEXT("   (you)") : TEXT("");
	DrawLabel(Name, PlayerColors[Player], Left, 22.0f * UiScale, 1.3f);
}

void ADuelHUD::DrawHelp(const ADuelGameMode& Mode)
{
	const float Middle = Canvas->ClipX * 0.5f;
	DrawLabel(FString::Printf(TEXT("Round %d"), Mode.GetFight().round), TextColor, Middle, 60.0f * UiScale, 1.3f, true);
	if (Mode.IsFightPaused() || Mode.IsSlow())
	{
		DrawLabel(Mode.IsFightPaused() ? TEXT("Paused") : TEXT("Slow motion"), TextColor, Middle, 92.0f * UiScale, 1.3f, true);
	}
	DrawLabel(Mode.GetLastResult(), TextColor, Middle, 150.0f * UiScale, 1.5f, true);
	if (!Mode.IsOnline())
	{
		DrawControls(Mode);
	}
}

void ADuelHUD::DrawControls(const ADuelGameMode& Mode)
{
	const float Left = 60.0f * UiScale;
	const float Y = Canvas->ClipY * GroundHeight + 60.0f * UiScale;
	const float Line = 32.0f * UiScale;
	DrawLabel(TEXT("Player 1:  A D move   J light   K heavy   L roll, hold to dash   U block   I lock or manual   Space jump   W aim up   S crouch"), QuietColor, Left, Y, 1.2f);
	DrawLabel(TEXT("Player 2:  Arrows move   Numpad 1 light   2 heavy   3 roll, hold to dash   4 block   5 lock or manual   0 jump   Up arrow aim up   Down arrow crouch"), QuietColor, Left, Y + Line, 1.2f);
	DrawLabel(TEXT("Gamepad:  Stick or D-pad move   RB light   RT heavy   B roll, hold to dash   LB block   Click right stick lock or manual   A jump   Stick up aim up   Stick down crouch"), QuietColor, Left, Y + Line * 2.0f, 1.2f);
	DrawLabel(TEXT("Hold heavy to charge it, and forward on release to lunge. Manual holds up to aim upward. Orange outline: armor."), QuietColor, Left, Y + Line * 3.0f, 1.2f);
	DrawLabel(TEXT("Light and heavy change in a dash, in a jump, in a crouch and right after a roll. Jump attacks beat a crouch. You can block while you walk or dash."), QuietColor, Left, Y + Line * 4.0f, 1.2f);
	DrawLabel(TEXT("C fight the CPU, or watch two   T change dummy   R restart   P pause   N next frame   M slow motion   H hitboxes   O play online"), QuietColor, Left, Y + Line * 5.0f, 1.2f);
}

void ADuelHUD::DrawOnline(const ADuelGameMode& Mode)
{
	const duel::Room& Room = Mode.GetRoom();
	const float Middle = Canvas->ClipX * 0.5f;
	const FString Notice = UTF8_TO_TCHAR(Room.Notice().c_str());
	const TCHAR* const Link = Room.IsDirect() ? TEXT("direct") : TEXT("through the server");

	if (Room.Match() != nullptr)
	{
		const float Y = Canvas->ClipY * GroundHeight + 60.0f * UiScale;
		DrawLabel(FString::Printf(TEXT("First to %d   Ping %d ms, %s   Input delay %d frames"), Room.FirstTo(), Room.PingMs(), Link, Room.InputDelay()), QuietColor, Middle, Y, 1.2f, true);
		DrawLabel(Mode.IsAskingToLeave() ? TEXT("Press O again to leave the match") : TEXT("O leave   H hitboxes"), Mode.IsAskingToLeave() ? PunishColor : QuietColor, Middle, Y + 34.0f * UiScale, 1.2f, true);
		if (Mode.IsWaitingForOpponent())
		{
			DrawLabel(TEXT("Waiting for the opponent..."), TextColor, Middle, 210.0f * UiScale, 1.8f, true);
		}
		return;
	}

	DrawRect(FLinearColor(0.0f, 0.0f, 0.0f, 0.88f), 0.0f, 0.0f, Canvas->ClipX, Canvas->ClipY);
	float Y = Canvas->ClipY * 0.24f;
	const auto Write = [&](const FString& Text, const FLinearColor& Color, float Size)
	{
		DrawLabel(Text, Color, Middle, Y, Size, true);
		Y += 36.0f * Size * UiScale;
	};
	const FString Code = UTF8_TO_TCHAR(Room.Code().c_str());
	const FString FirstTo = FString::Printf(TEXT("First to %d"), Room.FirstTo());

	if (Mode.IsTypingCode())
	{
		Write(TEXT("Room code"), TextColor, 1.8f);
		Write(Mode.GetTypedCode() + TEXT("_"), PunishColor, 3.0f);
		Write(TEXT("Enter join   Backspace delete   O back"), QuietColor, 1.3f);
		return;
	}
	switch (Room.Stage())
	{
	case duel::RoomStage::Offline:
		Write(TEXT("Play online"), TextColor, 2.4f);
		Write(TEXT("1   Create a room"), TextColor, 1.6f);
		Write(TEXT("2   Join a room"), TextColor, 1.6f);
		Write(TEXT("O   Back"), TextColor, 1.6f);
		break;
	case duel::RoomStage::Connecting:
		Write(TEXT("Connecting..."), TextColor, 2.0f);
		Write(TEXT("O cancel"), QuietColor, 1.3f);
		break;
	case duel::RoomStage::Waiting:
		Write(TEXT("Give this code to your opponent"), TextColor, 1.6f);
		Write(Code, PunishColor, 3.0f);
		Write(FirstTo, TextColor, 1.6f);
		Write(TEXT("Left and Right change it   O leave"), QuietColor, 1.3f);
		break;
	default:
	{
		const auto Player = [&](const std::string& Name, bool bReady, bool bHost)
		{
			Write(FString::Printf(TEXT("%s%s   %s"), UTF8_TO_TCHAR(Name.c_str()), bHost ? TEXT(" (host)") : TEXT(""), bReady ? TEXT("Ready") : TEXT("Not ready")),
				bReady ? StaminaColor * 2.0f : TextColor, 1.8f);
		};
		Write(FString::Printf(TEXT("Room %s"), *Code), QuietColor, 1.6f);
		Player(Room.MyName(), Room.IsReady(true), Room.IsHost());
		Player(Room.PeerName(), Room.IsReady(false), !Room.IsHost());
		Write(FString::Printf(TEXT("%s   Ping %d ms, %s"), *FirstTo, Room.PingMs(), Link), TextColor, 1.6f);
		Write(Room.CanReady() ? TEXT("Enter or A ready   O leave") : TEXT("O leave"), QuietColor, 1.3f);
		Write(Room.IsHost() ? TEXT("Left and Right change the length. Your tuning is used.") : TEXT("The host chooses the length and the tuning."), QuietColor, 1.3f);
		break;
	}
	}
	if (!Notice.IsEmpty())
	{
		Y += 20.0f * UiScale;
		Write(Notice, PunishColor, 1.6f);
	}
}

void ADuelHUD::DrawLabel(const FString& Text, const FLinearColor& Color, float X, float Y, float Size, bool bCentered)
{
	UFont* Font = GEngine->GetMediumFont();
	const float Scale = Size * UiScale * 1.2f;
	if (bCentered)
	{
		float TextWidth = 0.0f;
		float TextHeight = 0.0f;
		GetTextSize(Text, TextWidth, TextHeight, Font, Scale);
		X -= TextWidth * 0.5f;
	}
	DrawText(Text, Color, X, Y, Font, Scale);
}

float ADuelHUD::ToScreenX(int32 Units) const
{
	return CenterX + ToPixels(Units);
}

float ADuelHUD::ToPixels(int32 Units) const
{
	return static_cast<float>(Units) * PixelsPerUnit;
}
