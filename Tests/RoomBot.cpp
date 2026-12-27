#include "DuelCpu.h"
#include "DuelRoom.h"

#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

// An opponent for trying online play alone: the CPU, joining your room over a real connection.
//
//   room_bot CODE              Joins that room on this computer's server.
//   room_bot new               Creates a room and prints its code.
//   room_bot CODE host port
//
// It is always ready for another match. Ctrl+C stops it. Linux and Mac only.

using Clock = std::chrono::steady_clock;

int main(int argc, char** argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "Usage: room_bot CODE|new [host] [port]\n");
		return 2;
	}
	addrinfo hints{};
	hints.ai_socktype = SOCK_STREAM;
	addrinfo* found = nullptr;
	if (getaddrinfo(argc > 2 ? argv[2] : "127.0.0.1", argc > 3 ? argv[3] : "47800", &hints, &found) != 0)
	{
		std::fprintf(stderr, "Unknown host.\n");
		return 1;
	}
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
	if (link < 0)
	{
		std::fprintf(stderr, "Could not reach the room server.\n");
		return 1;
	}
	const int on = 1;
	setsockopt(link, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));

	duel::Room room;
	duel::Cpu cpu;
	cpu.random = static_cast<uint32_t>(getpid());
	const std::string code = argv[1];
	if (code == "new") room.Create("CPU");
	else room.Join(code, "CPU");

	std::string shown;
	duel::RoomStage before = duel::RoomStage::Connecting;
	const Clock::time_point start = Clock::now();
	Clock::time_point next = start;
	while (room.Stage() != duel::RoomStage::Offline)
	{
		pollfd ready{link, POLLIN, 0};
		while (room.Stage() != duel::RoomStage::Offline && poll(&ready, 1, 0) > 0)
		{
			char data[4096];
			const ssize_t size = recv(link, data, sizeof(data), 0);
			if (size <= 0) room.OnDisconnected("The room server closed the connection.");
			else room.OnBytes(data, static_cast<size_t>(size));
		}
		room.Tick(std::chrono::duration<double>(Clock::now() - start).count());
		room.SetReady(true);
		if (room.NeedsInput())
		{
			const duel::OnlineMatch& match = *room.Match();
			room.SetInput(duel::CpuInput(cpu, match.Current(), match.MatchParams(), duel::CpuSkill{}, match.LocalIndex()));
		}
		room.Advance();
		while (room.StepConfirmed()) {}
		room.FinishIfOver();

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
			if (before == duel::RoomStage::Playing) std::printf("Playing %s, input delay %d, ping %d ms\n", room.PeerName().c_str(), room.InputDelay(), room.PingMs());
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
