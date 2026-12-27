#include "DuelConnection.h"

#include "Algo/Reverse.h"
#include "Async/Async.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "Sockets.h"

namespace
{
constexpr int32 DefaultPort = 47800; // Also in Server/room_server.py.
constexpr double ConnectSeconds = 5.0;
constexpr size_t MaxPending = 256 * 1024;
const TCHAR* const NoAnswer = TEXT("Could not reach the room server.");
const TCHAR* const Lost = TEXT("Lost the connection to the room server.");
}

FDuelConnection::~FDuelConnection()
{
	Close();
}

void FDuelConnection::Open(const FString& Address)
{
	Close();

	FString Host = Address.TrimStartAndEnd();
	FString PortText;
	Port = DefaultPort;
	if (Host.Split(TEXT(":"), &Host, &PortText))
	{
		Port = FCString::Atoi(*PortText);
	}

	// Looking up a name can take seconds, so it runs on another thread.
	State = EState::FindingAddress;
	Deadline = FPlatformTime::Seconds() + ConnectSeconds;
	Lookup = Async(EAsyncExecution::ThreadPool, [Host]()
	{
		return ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetAddressInfo(*Host, nullptr, EAddressInfoFlags::Default, NAME_None, ESocketType::SOCKTYPE_Streaming);
	});
}

void FDuelConnection::Close()
{
	DestroySocket();
	Lookup = TFuture<FAddressInfoResult>();
	Addresses.Reset();
	Pending.clear();
	State = EState::Closed;
}

void FDuelConnection::DestroySocket()
{
	if (Socket != nullptr)
	{
		Socket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Socket);
		Socket = nullptr;
	}
}

FString FDuelConnection::Update(const std::string& Outgoing, TFunctionRef<void(const char*, size_t)> OnBytes)
{
	if (State == EState::Closed)
	{
		return FString();
	}
	Pending += Outgoing;
	const FString Problem = State == EState::Connected ? UpdateConnected(OnBytes) : UpdateConnecting();
	if (!Problem.IsEmpty())
	{
		Close();
	}
	return Problem;
}

FString FDuelConnection::UpdateConnecting()
{
	if (State == EState::FindingAddress && Lookup.IsReady())
	{
		Addresses = Lookup.Get().Results;
		Algo::Reverse(Addresses);
		ConnectToNext();
	}
	else if (State == EState::Connecting && Socket->Wait(ESocketWaitConditions::WaitForWrite, FTimespan::Zero()))
	{
		// Writable means the attempt is over, not that it worked. Look for the error after that, never before.
		if (Socket->GetConnectionState() == SCS_Connected)
		{
			State = EState::Connected;
			return FString();
		}
		ConnectToNext();
	}
	return State == EState::Closed || FPlatformTime::Seconds() > Deadline ? NoAnswer : FString();
}

void FDuelConnection::ConnectToNext()
{
	ISocketSubsystem* Subsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	State = EState::Closed;
	while (State == EState::Closed && !Addresses.IsEmpty())
	{
		DestroySocket();
		const TSharedRef<FInternetAddr> Address = Addresses.Pop().Address->Clone();
		Address->SetPort(Port);
		Socket = Subsystem->CreateSocket(NAME_Stream, TEXT("Duel room"), Address->GetProtocolType());
		if (Socket != nullptr)
		{
			Socket->SetNonBlocking(true);
			Socket->SetNoDelay(true); // Send each input at once instead of collecting a few.
			if (Socket->Connect(*Address) || Subsystem->GetLastErrorCode() == SE_EINPROGRESS)
			{
				State = EState::Connecting;
			}
		}
	}
}

FString FDuelConnection::UpdateConnected(TFunctionRef<void(const char*, size_t)> OnBytes)
{
	uint8 Data[4096];
	int32 Size = 0;
	do
	{
		// False means closed or broken. Nothing to read is true with no bytes.
		if (!Socket->Recv(Data, sizeof(Data), Size))
		{
			return Lost;
		}
		if (Size > 0)
		{
			OnBytes(reinterpret_cast<const char*>(Data), static_cast<size_t>(Size));
		}
	} while (Size > 0 && State == EState::Connected);

	while (State == EState::Connected && !Pending.empty())
	{
		int32 Sent = 0;
		if (!Socket->Send(reinterpret_cast<const uint8*>(Pending.data()), static_cast<int32>(Pending.size()), Sent) || Sent <= 0)
		{
			break; // Full for now. If it is broken, the next Recv says so.
		}
		Pending.erase(0, static_cast<size_t>(Sent));
	}
	return Pending.size() > MaxPending ? Lost : FString();
}
