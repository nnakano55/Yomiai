#pragma once

#include "DuelDirect.h"
#include "DuelOnline.h"
#include "DuelTimeSync.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// One player's side of an online room: joining, agreeing on the settings, ready, the match and rematches.
//
// It turns text from the room server into state, and state into text to send. Someone else owns the
// connection (DuelConnection in the game, a plain socket in Tests/RoomBot.cpp), which makes it easy to test.
//
// Messages between a player and the server are in Server/room_server.py. These go between the two players,
// passed on by the server. `rev` is the offer they belong to, so late ones from an earlier match are ignored.
//   SET rev firstTo count numbers...   Host: play with these settings.
//   SAME rev fingerprint               Guest: what my game makes of them. Both games must agree.
//   READY rev 0|1
//   START rev delay                    Host: both are ready, so begin.
//   IN rev frame input                 One frame's buttons, when they cannot go over the direct link.
//   SUM rev frame checksum             Compared every second to catch the two games drifting apart.
//   ABORT rev                          This match cannot go on.
//   PING time, PONG time               Measures the ping between the players.
//
// Inputs go straight to the other player over UDP when that works. DuelDirect.h explains how. An input that
// is not confirmed in time also goes through the server, so a bad direct link cannot stop a match.

namespace duel
{
enum class RoomStage : int32_t
{
	Offline,
	Connecting, // To the server, or waiting for its first answer.
	Waiting,    // Alone in the room.
	Lobby,      // Both are here.
	Playing,
};

class DUELSIM_API Room
{
public:
	// Then open a connection to the server and call the On functions as things happen.
	void Create(const std::string& playerName);
	void Join(const std::string& code, const std::string& playerName);
	// Also close the connection. That is what tells the server.
	void Leave();

	void OnBytes(const char* data, size_t size);
	void OnDisconnected(const std::string& why);

	// Call often, with a clock in seconds that never goes back.
	void Tick(double now);
	// Text to send since the last call.
	std::string TakeOutgoing();

	// The UDP side, for the owner of a UDP socket. Without SetLocalEndpoint everything uses the server.
	// `local` is this computer's own address and the port of the socket.
	void SetLocalEndpoint(Endpoint local) { localEndpoint = local; }
	void OnDatagram(Endpoint from, const char* data, size_t size);
	// Datagrams to send since the last call. Endpoint explains the addresses with a 0.
	std::vector<Datagram> TakeDatagrams();

	// The host's tuning is used for the match. Changing it in the lobby makes a new offer.
	void SetMyParams(const Params& params) { myParams = params; }
	void SetReady(bool ready);
	void SetFirstTo(int32_t wins);

	// The match, or null. Feed it once per frame with Play, not directly.
	const OnlineMatch* Match() const { return match ? &*match : nullptr; }
	bool NeedsInput() const { return match && match->NeedsInput(); }
	void SetInput(Input input);
	// Plays one frame. False = not this time: the opponent's input is late, or this game is ahead and lets the
	// opponent catch up. Then try again a frame later.
	bool Advance();
	// Steps the confirmed fight by one frame. When it returns true, Match is still there to read.
	bool StepConfirmed();
	// Call after StepConfirmed has caught up. True once, when the match is decided.
	bool FinishIfOver();

	RoomStage Stage() const { return stage; }
	bool IsHost() const { return host; }
	bool IsReady(bool mine) const { return mine ? myReady : peerReady; }
	bool CanReady() const { return stage == RoomStage::Lobby && agreed; }
	int32_t FirstTo() const { return firstTo; }
	int32_t PingMs() const;
	// Inputs are going straight to the other player, not through the server.
	bool IsDirect() const { return link.IsUp(time); }

	// What time sync goes by, during a match. The frame the opponent was on when it sent its newest input that has
	// arrived. It was sent about PingMs() / 2 before it arrived, and arrived PeerFrameAge() seconds ago.
	// Compare with Match()->Current().frame.
	int32_t PeerFrame() const { return newestRemoteFrame - inputDelay; }
	double PeerFrameAge() const { return time - newestRemoteAt; }
	// About how many frames this game is ahead of the opponent's, and the frames it has held because of that.
	const TimeSync& Sync() const { return timeSync; }
	int32_t InputDelay() const { return inputDelay; }
	const std::string& Code() const { return code; }
	const std::string& MyName() const { return myName; }
	const std::string& PeerName() const { return peerName; }
	// The last thing the player should know: a result, a lost connection, or an error.
	const std::string& Notice() const { return notice; }

	static constexpr int32_t kMaxFirstTo = 10;

private:
	void OnServerLine(std::string_view line);
	void OnPeerLine(std::string_view line);
	void OnOffer(std::string_view line);
	void Send(const std::string& line);
	void Tell(const std::string& line);
	void MakeOffer();
	void EnterLobby(const std::string& name);
	void StartIfReady();
	void Begin(int32_t delay);
	void EndMatch(const std::string& why);
	void AddSum(bool mine, int32_t frame, uint32_t sum);
	int32_t DelayForPing() const;
	void AcceptRemoteInput(int32_t frame, Input input);
	void SendInputsByServer();
	void SendLateInputs();
	bool ShouldHold();

	static constexpr int32_t kSumInterval = 60;
	static constexpr int32_t kSums = 8;

	struct Sum
	{
		int32_t frame = 0;
		uint32_t value = 0;
	};

	RoomStage stage = RoomStage::Offline;
	std::string myName;
	std::string peerName;
	std::string code;
	std::string notice;
	std::string incoming; // The start of a line whose rest has not arrived.
	std::string outgoing;

	Params myParams;
	Params offered;             // The numbers of the current offer.
	uint32_t offeredPrint = 0;
	int32_t rev = 0;
	int32_t firstTo = 3;
	bool host = false;
	bool agreed = false;        // Both games gave the same fingerprint for the offer.
	bool myReady = false;
	bool peerReady = false;
	std::string laterOffer;     // The host finished the last match a little before us.

	std::optional<OnlineMatch> match;
	int32_t inputDelay = 0;
	Sum sums[2][kSums];

	struct SentInput
	{
		int32_t frame;
		Input input;
		double at;
		bool byServer; // Also sent through the server.
	};
	DirectLink link;
	Endpoint localEndpoint;
	std::vector<SentInput> unconfirmed; // My inputs that every datagram repeats, oldest first.
	bool newInput = false;
	bool peerStarted = false;           // The opponent's game has begun this match too.
	double serverUntil = 0.0;           // The direct link was too slow, so use the server until then.
	int32_t newestRemoteFrame = 0;
	double newestRemoteAt = 0.0;
	TimeSync timeSync;
	double syncedAt = 0.0;

	double time = 0.0;
	double lastHeard = 0.0;
	double nextServerPing = 0.0;
	double nextPeerPing = 0.0;
	PingMeter serverPing;
};
} // namespace duel
