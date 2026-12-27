#include "DuelGameMode.h"

#include "DuelHUD.h"
#include "DuelInput.h"
#include "DuelSettings.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogDuelOnline, Log, All);

namespace
{
constexpr double StepSeconds = 1.0 / 60.0;
constexpr double SlowSpeed = 0.2;
constexpr double FrameJitter = 0.0015;
constexpr int32 MaxStepsPerTick = 5; // After a long hitch, drop time instead of rushing.
constexpr double LeaveSeconds = 2.0; // How long the leave key waits for its second press.
constexpr int32 WaitingSteps = 20; // Shorter waits are not worth a message.
constexpr int32 CodeLength = 5;

struct FCodeKey
{
	FKey Key;
	TCHAR Letter;
};

// The letters a room code can have. Server/room_server.py leaves out the ones that look alike.
const TArray<FCodeKey>& CodeKeys()
{
	static const TArray<FCodeKey> Keys = []
	{
		TArray<FCodeKey> Out;
		for (const TCHAR Letter : FString(TEXT("ABCDEFGHJKMNPQRSTUVWXYZ")))
		{
			Out.Add({FKey(FName(*FString::Chr(Letter))), Letter});
		}
		const FKey Digits[][2] = {{EKeys::Two, EKeys::NumPadTwo}, {EKeys::Three, EKeys::NumPadThree}, {EKeys::Four, EKeys::NumPadFour},
			{EKeys::Five, EKeys::NumPadFive}, {EKeys::Six, EKeys::NumPadSix}, {EKeys::Seven, EKeys::NumPadSeven},
			{EKeys::Eight, EKeys::NumPadEight}, {EKeys::Nine, EKeys::NumPadNine}};
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Digits); ++Index)
		{
			Out.Add({Digits[Index][0], static_cast<TCHAR>(TEXT('2') + Index)});
			Out.Add({Digits[Index][1], static_cast<TCHAR>(TEXT('2') + Index)});
		}
		return Out;
	}();
	return Keys;
}

// A setting that the command line can replace, for two copies of the game on one computer.
FString SettingOr(const TCHAR* Argument, const FString& Setting)
{
	FString Value = Setting;
	FParse::Value(FCommandLine::Get(), Argument, Value);
	return Value;
}

std::string ToUtf8(const FString& Text)
{
	const FTCHARToUTF8 Converted(*Text);
	return std::string(Converted.Get(), static_cast<size_t>(Converted.Length()));
}
}

ADuelGameMode::ADuelGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	HUDClass = ADuelHUD::StaticClass();
	Fight = duel::MakeState(Params);
}

void ADuelGameMode::BeginPlay()
{
	Super::BeginPlay();

	ApplySettings();
	Fight = duel::MakeState(Params);

	PlayerInput = MakeShared<FDuelInput>();
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().RegisterInputPreProcessor(PlayerInput);
	}

	// -DuelRoom=new or -DuelRoom=CODE goes straight into a room.
	const FString StartRoom = SettingOr(TEXT("DuelRoom="), FString());
	if (!StartRoom.IsEmpty())
	{
		SetOnline(true);
		if (StartRoom == TEXT("new"))
		{
			CreateRoom();
		}
		else
		{
			JoinRoom(StartRoom);
		}
		bAlwaysReady = true;
	}
}

void ADuelGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PlayerInput.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(PlayerInput);
	}
	PlayerInput.Reset();
	LeaveRoom();

	Super::EndPlay(EndPlayReason);
}

void ADuelGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!PlayerInput.IsValid())
	{
		return;
	}
	if (bOnline)
	{
		UpdateConnection();
	}
	ApplySettings();
	if (bOnline)
	{
		HandleOnlineKeys();
	}
	else
	{
		HandleToolKeys();
	}
	PlayerInput->ClearPresses();

	if (bPaused)
	{
		UnusedTime = 0.0;
		if (bStepOnce)
		{
			AdvanceFight();
		}
		bStepOnce = false;
		return;
	}

	// At the 60 fps cap, a frame takes almost exactly one step. Counting it as one keeps small timing
	// differences from turning into a frame with no step followed by a frame with two.
	const double Elapsed = FMath::IsNearlyEqual(DeltaSeconds, StepSeconds, FrameJitter) ? StepSeconds : DeltaSeconds;
	UnusedTime += Elapsed * (bSlow ? SlowSpeed : 1.0);
	int32 Steps = 0;
	while (UnusedTime >= StepSeconds)
	{
		if (Steps++ == MaxStepsPerTick)
		{
			UnusedTime = 0.0;
			break;
		}
		UnusedTime -= StepSeconds;
		if (!AdvanceFight())
		{
			UnusedTime = 0.0; // Try again on the next tick.
		}
	}
	if (bOnline)
	{
		UpdateConnection(); // Send this tick's input now, not a frame later.
	}
}

void ADuelGameMode::ApplySettings()
{
	// Read every tick, so a change in Project Settings shows at once.
	// An online match keeps the numbers both players agreed on. A change then waits for the next match.
	const duel::Params Live = GetDefault<UDuelSettings>()->ToParams();
	Room.SetMyParams(Live);
	Params = Room.Match() != nullptr ? Room.Match()->MatchParams() : Live;
	UDuelSettings::ApplyFrameCap();
}

void ADuelGameMode::HandleToolKeys()
{
	if (PlayerInput->TakePress(EKeys::R))
	{
		ResetFight();
	}
	if (PlayerInput->TakePress(EKeys::O))
	{
		SetOnline(true);
	}
	if (PlayerInput->TakePress(EKeys::T))
	{
		const int32 Next = (static_cast<int32>(Dummy.mode) + 1) % static_cast<int32>(duel::DummyMode::Count);
		Dummy = duel::Dummy();
		Dummy.mode = static_cast<duel::DummyMode>(CpuPlayers > 0 ? 0 : Next);
		CpuPlayers = 0;
	}
	if (PlayerInput->TakePress(EKeys::C))
	{
		// Off, then player 2, then both.
		CpuPlayers = (CpuPlayers + 1) % 3;
		Dummy = duel::Dummy();
		ResetCpus();
	}
	if (PlayerInput->TakePress(EKeys::P))
	{
		bPaused = !bPaused;
	}
	if (PlayerInput->TakePress(EKeys::N))
	{
		bPaused = true;
		bStepOnce = true;
	}
	if (PlayerInput->TakePress(EKeys::M))
	{
		bSlow = !bSlow;
	}
	if (PlayerInput->TakePress(EKeys::H))
	{
		bShowHitboxes = !bShowHitboxes;
	}
}

void ADuelGameMode::ResetFight()
{
	Fight = duel::MakeState(Params);
	ResetCpus();
	LastResult.Reset();
	StepsSincePunished[0] = StepsSincePunished[1] = MAX_int32;
	ArmorHits = duelfigure::ArmorHits();
}

void ADuelGameMode::SetOnline(bool bNewOnline)
{
	LeaveRoom();
	Room.Tick(FPlatformTime::Seconds()); // The room needs the time before it connects, or its first tick looks like a timeout.
	bOnline = bNewOnline;
	bPaused = bSlow = bStepOnce = false;
	CpuPlayers = 0;
	Dummy = duel::Dummy();
	ResetFight();
}

void ADuelGameMode::CreateRoom()
{
	const UDuelSettings* Settings = GetDefault<UDuelSettings>();
	Room.Create(ToUtf8(SettingOr(TEXT("DuelName="), Settings->OnlineName)));
	Connection.Open(SettingOr(TEXT("DuelServer="), Settings->OnlineServer));
}

void ADuelGameMode::JoinRoom(const FString& Code)
{
	const UDuelSettings* Settings = GetDefault<UDuelSettings>();
	Room.Join(ToUtf8(Code), ToUtf8(SettingOr(TEXT("DuelName="), Settings->OnlineName)));
	Connection.Open(SettingOr(TEXT("DuelServer="), Settings->OnlineServer));
}

void ADuelGameMode::LeaveRoom()
{
	Room.Leave();
	bAlwaysReady = false;
	Connection.Close();
	bTypingCode = false;
	bWasPlaying = false;
	LeaveAskedAt = -100.0;
}

void ADuelGameMode::HandleOnlineKeys()
{
	const duel::RoomStage Stage = Room.Stage();
	// H is also a letter for a code.
	if (!bTypingCode && PlayerInput->TakePress(EKeys::H))
	{
		bShowHitboxes = !bShowHitboxes;
	}
	if (PlayerInput->TakePress(EKeys::O))
	{
		if (bTypingCode)
		{
			bTypingCode = false;
		}
		else if (Stage == duel::RoomStage::Offline)
		{
			SetOnline(false);
		}
		else if (Stage == duel::RoomStage::Playing && !IsAskingToLeave())
		{
			LeaveAskedAt = FPlatformTime::Seconds();
		}
		else
		{
			LeaveRoom();
			ResetFight();
		}
		return;
	}

	if (bTypingCode)
	{
		TypeCode();
	}
	else if (Stage == duel::RoomStage::Offline)
	{
		if (PlayerInput->TakePress(EKeys::One) || PlayerInput->TakePress(EKeys::NumPadOne))
		{
			CreateRoom();
		}
		else if (PlayerInput->TakePress(EKeys::Two) || PlayerInput->TakePress(EKeys::NumPadTwo))
		{
			bTypingCode = true;
			TypedCode.Reset();
		}
	}
	else if (Stage == duel::RoomStage::Lobby)
	{
		if (PlayerInput->TakePress(EKeys::Enter) || PlayerInput->TakePress(EKeys::Gamepad_FaceButton_Bottom))
		{
			Room.SetReady(!Room.IsReady(true));
		}
	}
	if (Stage == duel::RoomStage::Lobby || Stage == duel::RoomStage::Waiting)
	{
		const int32 Change = (PlayerInput->TakePress(EKeys::Right) ? 1 : 0) - (PlayerInput->TakePress(EKeys::Left) ? 1 : 0);
		Room.SetFirstTo(Room.FirstTo() + Change);
	}
}

void ADuelGameMode::TypeCode()
{
	if (PlayerInput->TakePress(EKeys::BackSpace))
	{
		TypedCode.LeftChopInline(1);
	}
	for (const FCodeKey& Each : CodeKeys())
	{
		if (TypedCode.Len() < CodeLength && PlayerInput->TakePress(Each.Key))
		{
			TypedCode += Each.Letter;
		}
	}
	if (PlayerInput->TakePress(EKeys::Enter) && TypedCode.Len() == CodeLength)
	{
		bTypingCode = false;
		JoinRoom(TypedCode);
	}
}

void ADuelGameMode::UpdateConnection()
{
	Room.Tick(FPlatformTime::Seconds());
	const FString Problem = Connection.Update(Room.TakeOutgoing(), [this](const char* Data, size_t Size) { Room.OnBytes(Data, Size); });
	if (!Problem.IsEmpty())
	{
		Room.OnDisconnected(ToUtf8(Problem)); // Does nothing if the server already said why.
	}
	if (Room.Stage() == duel::RoomStage::Offline)
	{
		Connection.Close();
	}
	Room.SetLocalEndpoint(Connection.GetLocalEndpoint());
	Connection.UpdateDirect(Room.TakeDatagrams(), [this](duel::Endpoint From, const char* Data, size_t Size) { Room.OnDatagram(From, Data, Size); });
	if (Room.IsDirect() != bLoggedDirect)
	{
		bLoggedDirect = Room.IsDirect();
		UE_LOG(LogDuelOnline, Display, TEXT("%s. Ping %d ms."), bLoggedDirect ? TEXT("Direct link") : TEXT("No direct link"), Room.PingMs());
	}
	bWasPlaying = bWasPlaying && Room.Match() != nullptr;
	if (bAlwaysReady)
	{
		Room.SetReady(true);
	}
	if (Room.Stage() != LoggedStage)
	{
		LoggedStage = Room.Stage();
		static const TCHAR* const Names[] = {TEXT("Offline"), TEXT("Connecting"), TEXT("Waiting"), TEXT("Lobby"), TEXT("Playing")};
		UE_LOG(LogDuelOnline, Display, TEXT("%s. Room %s. %s"), Names[static_cast<int32>(LoggedStage)], UTF8_TO_TCHAR(Room.Code().c_str()), UTF8_TO_TCHAR(Room.Notice().c_str()));
	}
}

bool ADuelGameMode::IsWaitingForOpponent() const
{
	return Room.Match() != nullptr && WaitedSteps >= WaitingSteps;
}

bool ADuelGameMode::IsAskingToLeave() const
{
	return FPlatformTime::Seconds() - LeaveAskedAt < LeaveSeconds;
}

FString ADuelGameMode::GetPlayerName(int32 Player) const
{
	if (const duel::OnlineMatch* Match = Room.Match())
	{
		return UTF8_TO_TCHAR((Player == Match->LocalIndex() ? Room.MyName() : Room.PeerName()).c_str());
	}
	return FString::Printf(TEXT("Player %d"), Player + 1);
}

bool ADuelGameMode::AdvanceOnline()
{
	if (Room.Match() == nullptr)
	{
		return false;
	}
	if (!bWasPlaying)
	{
		bWasPlaying = true;
		Params = Room.Match()->MatchParams();
		ResetFight();
		WaitedSteps = 0;
		LeaveAskedAt = -100.0;
	}
	if (Room.NeedsInput())
	{
		// You are always player 1's keys and the first gamepad, on either side.
		Room.SetInput(PlayerInput->Sample(0, GetDefault<UDuelSettings>()->Player1Keys));
		PlayerInput->ClearTaps();
	}
	const bool bPlayed = Room.Advance();
	WaitedSteps = bPlayed ? 0 : WaitedSteps + 1;

	while (Room.StepConfirmed())
	{
		DescribeResult(Room.Match()->Confirmed());
	}
	if (const duel::OnlineMatch* Match = Room.Match())
	{
		Fight = Match->IsOver() ? Match->Confirmed() : Match->Current();
	}
	Room.FinishIfOver();
	bWasPlaying = Room.Match() != nullptr;
	return bPlayed;
}

bool ADuelGameMode::AdvanceFight()
{
	if (bOnline)
	{
		return AdvanceOnline();
	}
	const UDuelSettings* Settings = GetDefault<UDuelSettings>();
	const duel::CpuSkill Skill = {Settings->CpuReactionFrames, Settings->CpuReactionPercent};
	const duel::Input Input0 = IsCpu(0)
		? duel::CpuInput(Cpus[0], Fight, Params, Skill, 0)
		: PlayerInput->Sample(0, Settings->Player1Keys);
	const duel::Input Input1 = IsCpu(1) ? duel::CpuInput(Cpus[1], Fight, Params, Skill, 1)
		: Dummy.mode != duel::DummyMode::Human ? duel::DummyInput(Dummy, Fight, Params, 1)
		: PlayerInput->Sample(1, Settings->Player2Keys);
	PlayerInput->ClearTaps();

	duel::Step(Fight, Params, Input0, Input1);
	DescribeResult(Fight);
	return true;
}

void ADuelGameMode::ResetCpus()
{
	for (duel::Cpu& Cpu : Cpus)
	{
		Cpu = duel::Cpu();
		Cpu.random = static_cast<uint32>(FMath::RandRange(1, MAX_int32));
	}
}

void ADuelGameMode::DescribeResult(const duel::State& Now)
{
	for (int32 Player = 0; Player < 2; ++Player)
	{
		const uint32 Events = Now.p[Player].events;
		const uint32 OtherEvents = Now.p[1 - Player].events;
		if (Events & duel::EvPunished)
		{
			StepsSincePunished[Player] = 0;
		}
		else if (StepsSincePunished[Player] < MAX_int32)
		{
			++StepsSincePunished[Player];
		}

		// Armor does not help against the last hit of a round.
		const bool bTanked = (Events & duel::EvArmored) && Now.p[Player].health > 0;
		ArmorHits.since[Player] = bTanked ? 0 : FMath::Min(ArmorHits.since[Player] + 1, 1000);
		if (bTanked)
		{
			LastResult = FString::Printf(TEXT("%s took a hit, but armor kept the heavy going."), *GetPlayerName(Player));
			continue;
		}

		const TCHAR* What = nullptr;
		if (Events & duel::EvGuardBreak) { What = TEXT("guard broken"); }
		else if (OtherEvents & duel::EvBackstab) { What = TEXT("backstabbed"); }
		else if (OtherEvents & duel::EvRiposte) { What = TEXT("riposted"); }
		else if (Events & duel::EvHit)
		{
			What = Now.p[Player].action == duel::Action::Falling ? TEXT("hit out of the air") : TEXT("hit");
		}
		else if (Events & duel::EvBlocked) { What = TEXT("blocked"); }
		else if (Events & duel::EvAvoided)
		{
			What = Now.p[Player].action == duel::Action::Roll ? TEXT("rolled through an attack") : TEXT("jumped over an attack");
		}
		else if (OtherEvents & duel::EvGrabMissed) { What = TEXT("escaped the backstab grab"); }
		if (What == nullptr)
		{
			continue;
		}

		// How much sooner the other player can act.
		const int32 Lead = duel::FramesUntilFree(Now.p[Player], Params) - duel::FramesUntilFree(Now.p[1 - Player], Params);
		LastResult = FString::Printf(TEXT("%s %s%s. %s acts %d frames %s."),
			*GetPlayerName(Player), What, Events & duel::EvPunished ? TEXT(" during recovery") : TEXT(""), *GetPlayerName(1 - Player), FMath::Abs(Lead), Lead >= 0 ? TEXT("sooner") : TEXT("later"));
	}
}
