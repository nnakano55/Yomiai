#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "DuelDirect.h"
#include "SocketSubsystem.h"

#include <string>
#include <vector>

class FSocket;

/**
 * The TCP connection to the room server, and the UDP socket for reaching the opponent directly.
 * It never blocks the game: call Update and UpdateDirect every tick.
 * It moves bytes and knows nothing about what they mean. That is duel::Room's job.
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

	/** Where the UDP socket is on this computer. All zeros until the server is connected, or if there is no UDP. */
	duel::Endpoint GetLocalEndpoint() const { return LocalEndpoint; }
	/** Sends `Outgoing` and hands over whatever arrived. Nothing here can end the connection. */
	void UpdateDirect(const std::vector<duel::Datagram>& Outgoing, TFunctionRef<void(duel::Endpoint, const char*, size_t)> OnDatagram);

private:
	void OpenDirect();
	void ConnectToNext();
	FString UpdateConnecting();
	FString UpdateConnected(TFunctionRef<void(const char*, size_t)> OnBytes);
	void DestroySocket(FSocket*& Old);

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
	FSocket* DirectSocket = nullptr;
	duel::Endpoint LocalEndpoint;
	duel::Endpoint ServerEndpoint;
	double Deadline = 0.0;
	std::string Pending; // Not sent yet.
};
