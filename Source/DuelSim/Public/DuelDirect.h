#pragma once

#include "DuelSim.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// The direct path between two players: UDP datagrams that skip the room server.
//
// Datagrams can get lost, arrive twice or in another order, and home routers often block them. So every
// one repeats all inputs the other player has not confirmed yet, and Room falls back to the room server
// for as long as this link is not up.
//
// How two players behind routers find each other:
//   1. The server gives each a token (UDP line). Each sends it from its game socket to the server's UDP port.
//      That shows the server the address the router uses for that socket.
//   2. The server tells both the other's addresses and a shared key (DIRECT line).
//   3. Both send to all of them until something arrives. Sending first is also what makes a router let the
//      other player's datagrams in.
//
// Like Room, it owns no socket. It turns datagrams into inputs and inputs into datagrams.

namespace duel
{
struct Endpoint
{
	uint32_t ip = 0;   // IPv4, so 127.0.0.1 is 0x7F000001. 0 = the computer the room server is on.
	uint16_t port = 0; // 0 = the room server's own port.

	bool operator==(const Endpoint& other) const { return ip == other.ip && port == other.port; }
};

struct Datagram
{
	Endpoint to;
	std::string bytes;
};

// The inputs of one match, as one datagram carries them.
struct InputPacket
{
	static constexpr int32_t kMaxInputs = 64;

	int32_t rev = 0;   // The match they belong to. See Room.
	int32_t ack = 0;   // I have all of your inputs before this frame.
	int32_t first = 0; // The frame of inputs[0].
	int32_t count = 0;
	Input inputs[kMaxInputs] = {};
};

// Remembers the latest few round trips.
class PingMeter
{
public:
	void Add(int32_t ms) { samples[count++ % kSamples] = ms; }
	bool IsEmpty() const { return count == 0; }
	// The worst of them: a delay that is too short shows as stutter.
	int32_t Worst() const;

private:
	static constexpr int32_t kSamples = 5;
	int32_t samples[kSamples] = {};
	int32_t count = 0;
};

class DUELSIM_API DirectLink
{
public:
	// The room server offers to introduce the players. Starts sending it the token.
	void OnToken(std::string_view token, double now);
	// The rest of the server's DIRECT line. `side` is 0 for the host and 1 for the guest.
	void OnAddresses(std::string_view line, int32_t side, double now);

	// Both directions work.
	bool IsUp(double now) const;
	int32_t PingMs() const { return ping.Worst(); }

	// Time for another datagram, even without a new input.
	bool IsDue(double now, bool playing) const;
	// `local` is this computer's own address, for an opponent in the same home.
	void Send(double now, Endpoint local, const InputPacket& packet, std::vector<Datagram>& out);
	// False = not from the opponent, so ignore it.
	bool Receive(double now, Endpoint from, const char* data, size_t size, InputPacket& out);

private:
	enum class Phase : int32_t
	{
		Off,
		Introducing, // Sending the token to the server.
		Open,        // Sending to the opponent, whether it arrives or not.
	};

	Phase phase = Phase::Off;
	std::string token;
	uint64_t key = 0;
	int32_t mySide = 0;
	std::vector<Endpoint> paths; // Where the opponent may be. Datagrams call them 1, 2 and so on.

	double searchingSince = 0.0;
	double lastSent = -1.0;
	double lastHeard = -1.0;
	int32_t heardPath = 0;   // The opponent's datagram arrived through this one of its paths. 0 = none did.
	int32_t workingPath = 0; // The opponent says it hears me through this one of mine. 0 = it hears nothing.
	uint32_t newestSent = 0; // The opponent's clock in its newest datagram.

	PingMeter ping;
	double nextPing = 0.0;
};
} // namespace duel
