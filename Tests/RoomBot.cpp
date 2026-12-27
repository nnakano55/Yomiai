#include "DuelCpu.h"
#include "DuelRoom.h"

#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

// An opponent for trying online play alone: the CPU, joining your room over a real connection.
//
//   room_bot CODE              Joins that room on this computer's server.
//   room_bot new               Creates a room and prints its code. Once you join, it leaves and comes back, which
//                              makes you the host. So the match uses your tuning, which this program cannot know.
//   room_bot CODE host port
//   room_bot CODE host port delay jitter loss
//                              Makes its direct link worse, both ways: ms of delay, up to this many ms more at
//                              random, and percent lost. The server has its own options for its part.
//
// It is always ready for another match. Ctrl+C stops it. Linux and Mac only.

using Clock = std::chrono::steady_clock;

namespace
{
// The UDP socket, with a bad network in front of it.
class Datagrams
{
public:
	Datagrams(int serverLink, double delayMs, double jitterMs, double lossPercent)
		: delay(delayMs / 1000.0), jitter(jitterMs / 1000.0), loss(lossPercent / 100.0), random(std::random_device{}())
	{
		sockaddr_storage mine{}, its{};
		socklen_t mineSize = sizeof(mine), itsSize = sizeof(its);
		getsockname(serverLink, reinterpret_cast<sockaddr*>(&mine), &mineSize);
		getpeername(serverLink, reinterpret_cast<sockaddr*>(&its), &itsSize);
		if (mine.ss_family != AF_INET || its.ss_family != AF_INET) return;
		server = ToEndpoint(reinterpret_cast<const sockaddr_in&>(its));
		link = socket(AF_INET, SOCK_DGRAM, 0);
		sockaddr_in any{};
		any.sin_family = AF_INET;
		socklen_t anySize = sizeof(any);
		if (link < 0 || bind(link, reinterpret_cast<sockaddr*>(&any), sizeof(any)) != 0
			|| getsockname(link, reinterpret_cast<sockaddr*>(&any), &anySize) != 0) return;
		local = {ntohl(reinterpret_cast<const sockaddr_in&>(mine).sin_addr.s_addr), ntohs(any.sin_port)};
	}
	~Datagrams() { if (link >= 0) close(link); }

	void Update(duel::Room& room, double now)
	{
		room.SetLocalEndpoint(local);
		if (local.port == 0) return;
		for (const duel::Datagram& each : room.TakeDatagrams()) Delay(sending, each.to, each.bytes, now);
		for (const Waiting& each : Due(sending, now))
		{
			sockaddr_in to{};
			to.sin_family = AF_INET;
			to.sin_addr.s_addr = htonl(each.other.ip != 0 ? each.other.ip : server.ip);
			to.sin_port = htons(each.other.port != 0 ? each.other.port : server.port);
			sendto(link, each.bytes.data(), each.bytes.size(), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
		}
		char data[2048];
		sockaddr_in from{};
		socklen_t fromSize = sizeof(from);
		for (ssize_t size; (size = recvfrom(link, data, sizeof(data), MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&from), &fromSize)) >= 0;)
		{
			Delay(receiving, ToEndpoint(from), std::string(data, static_cast<size_t>(size)), now);
		}
		for (const Waiting& each : Due(receiving, now)) room.OnDatagram(each.other, each.bytes.data(), each.bytes.size());
	}

private:
	struct Waiting
	{
		double at;
		duel::Endpoint other;
		std::string bytes;
	};

	static duel::Endpoint ToEndpoint(const sockaddr_in& address) { return {ntohl(address.sin_addr.s_addr), ntohs(address.sin_port)}; }

	void Delay(std::vector<Waiting>& queue, duel::Endpoint other, std::string bytes, double now)
	{
		std::uniform_real_distribution<double> chance(0.0, 1.0);
		if (chance(random) >= loss) queue.push_back({now + delay + jitter * chance(random), other, std::move(bytes)});
	}

	static std::vector<Waiting> Due(std::vector<Waiting>& queue, double now)
	{
		const auto split = std::stable_partition(queue.begin(), queue.end(), [now](const Waiting& each) { return each.at > now; });
		std::vector<Waiting> due(split, queue.end());
		queue.erase(split, queue.end());
		std::stable_sort(due.begin(), due.end(), [](const Waiting& a, const Waiting& b) { return a.at < b.at; });
		return due;
	}

	double delay, jitter, loss;
	std::mt19937 random;
	int link = -1;
	duel::Endpoint local, server;
	std::vector<Waiting> sending, receiving;
};

// Returns the socket, or -1.
int Connect(const char* host, const char* port)
{
	addrinfo hints{};
	hints.ai_socktype = SOCK_STREAM;
	addrinfo* found = nullptr;
	if (getaddrinfo(host, port, &hints, &found) != 0) return -1;
	int link = -1;
	for (addrinfo* each = found; each != nullptr && link < 0; each = each->ai_next)
	{
		link = socket(each->ai_family, each->ai_socktype, each->ai_protocol);
		if (link >= 0 && connect(link, each->ai_addr, each->ai_addrlen) != 0)
		{
			close(link);
			link = -1;
		}
	}
	freeaddrinfo(found);
	const int on = 1;
	if (link >= 0) setsockopt(link, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
	return link;
}
} // namespace

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "Usage: room_bot CODE|new [host] [port] [delay ms] [jitter ms] [loss percent]\n");
		return 2;
	}
	const char* const serverHost = argc > 2 ? argv[2] : "127.0.0.1";
	const char* const serverPort = argc > 3 ? argv[3] : "47800";
	int link = Connect(serverHost, serverPort);
	if (link < 0)
	{
		std::fprintf(stderr, "Could not reach the room server.\n");
		return 1;
	}

	const auto option = [&](int index) { return argc > index ? std::atof(argv[index]) : 0.0; };
	std::optional<Datagrams> datagrams;
	datagrams.emplace(link, option(4), option(5), option(6));

	duel::Room room;
	bool direct = false;
	duel::Cpu cpu;
	cpu.random = static_cast<uint32_t>(getpid());
	const std::string code = argv[1];
	const bool givesAway = code == "new"; // Never plays as the host.
	if (givesAway) room.Create("CPU");
	else room.Join(code, "CPU");
	std::string rejoining; // The room it left to make the player the host.
	int tries = 0;

	std::string shown;
	duel::RoomStage before = duel::RoomStage::Connecting;
	const Clock::time_point start = Clock::now();
	Clock::time_point next = start;
	while (room.Stage() != duel::RoomStage::Offline || !rejoining.empty())
	{
		pollfd ready{link, POLLIN, 0};
		while (room.Stage() != duel::RoomStage::Offline && poll(&ready, 1, 0) > 0)
		{
			char data[4096];
			const ssize_t size = recv(link, data, sizeof(data), 0);
			if (size <= 0) room.OnDisconnected("The room server closed the connection.");
			else room.OnBytes(data, static_cast<size_t>(size));
		}
		const double now = std::chrono::duration<double>(Clock::now() - start).count();
		room.Tick(now);
		// Right after leaving, the server may still count the old connection, so a refused return is tried again.
		const bool refused = !rejoining.empty() && room.Stage() == duel::RoomStage::Offline;
		if (givesAway && ((room.Stage() == duel::RoomStage::Lobby && room.IsHost()) || refused))
		{
			if (!refused) rejoining = room.Code();
			tries = refused ? tries + 1 : 0;
			datagrams.reset();
			close(link);
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			link = Connect(serverHost, serverPort);
			if (link < 0) break;
			datagrams.emplace(link, option(4), option(5), option(6));
			if (tries < 5) room.Join(rejoining, "CPU");
			else
			{
				room.Create("CPU"); // The player left in the meantime, and the room with them.
				rejoining.clear();
			}
			next = Clock::now();
		}
		if (room.Stage() == duel::RoomStage::Lobby) rejoining.clear();
		datagrams->Update(room, now);
		room.SetReady(true);
		if (room.NeedsInput())
		{
			const duel::OnlineMatch& match = *room.Match();
			room.SetInput(duel::CpuInput(cpu, match.Current(), match.MatchParams(), duel::CpuSkill{}, match.LocalIndex()));
		}
		room.Advance();
		while (room.StepConfirmed()) {}
		room.FinishIfOver();

		datagrams->Update(room, now);
		const std::string text = room.TakeOutgoing();
		for (size_t sent = 0; sent < text.size();)
		{
			const ssize_t size = send(link, text.data() + sent, text.size() - sent, MSG_NOSIGNAL);
			if (size <= 0) break;
			sent += static_cast<size_t>(size);
		}

		if (room.Stage() != before)
		{
			before = room.Stage();
			if (before == duel::RoomStage::Waiting) std::printf("Room code: %s\n", room.Code().c_str());
			if (before == duel::RoomStage::Lobby && room.Sync().Held() > 0) std::printf("Time sync held %d frames\n", room.Sync().Held());
			if (before == duel::RoomStage::Playing) std::printf("Playing %s, input delay %d, ping %d ms\n", room.PeerName().c_str(), room.InputDelay(), room.PingMs());
		}
		if (room.IsDirect() != direct)
		{
			direct = room.IsDirect();
			std::printf(direct ? "Direct link, ping %d ms\n" : "No direct link, ping %d ms\n", room.PingMs());
		}
		if (room.Notice() != shown)
		{
			shown = room.Notice();
			if (!shown.empty()) std::printf("%s\n", shown.c_str());
		}
		std::fflush(stdout);
		next += std::chrono::microseconds(16667);
		std::this_thread::sleep_until(next);
	}
	close(link);
	return 0;
}
