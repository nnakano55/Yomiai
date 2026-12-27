#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "SocketSubsystem.h"

#include <string>

class FSocket;

/**
 * The TCP connection to the room server. It never blocks the game: call Update every tick.
 * It moves text and knows nothing about what it means. That is duel::Room's job.
 */
class FDuelConnection
{
public:
	~FDuelConnection();

	/** "host" or "host:port". */
	void Open(const FString& Address);
	void Close();

	/** Sends `Outgoing` and hands over whatever arrived. Returns why the connection is lost, or an empty text. */
	FString Update(const std::string& Outgoing, TFunctionRef<void(const char*, size_t)> OnBytes);

private:
	void ConnectToNext();
	FString UpdateConnecting();
	FString UpdateConnected(TFunctionRef<void(const char*, size_t)> OnBytes);
	void DestroySocket();

	enum class EState : uint8
	{
		Closed,
		FindingAddress,
		Connecting,
		Connected,
	};

	EState State = EState::Closed;
	TFuture<FAddressInfoResult> Lookup;
	TArray<FAddressInfoResultData> Addresses; // Still to try, last first.
	int32 Port = 0;
	FSocket* Socket = nullptr;
	double Deadline = 0.0;
	std::string Pending; // Not sent yet.
};
