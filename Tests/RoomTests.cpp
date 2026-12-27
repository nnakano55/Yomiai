#include "DuelCpu.h"
#include "DuelRoom.h"

#include <cstdio>
#include <deque>
#include <functional>
#include <string>

// Two rooms talking through a pretend server, without a network or Unreal.

using namespace duel;

namespace
{
int failures = 0;

void Check(bool ok, const char* what)
{
	if (!ok)
	{
		++failures;
		std::printf("  FAILED: %s\n", what);
	}
}

// What Server/room_server.py does, for one room, with a delay counted in ticks.
struct World
{
	Room room[2];
	Cpu cpus[2];
	bool linked[2] = {false, false};
	int32_t delay = 0;
	int32_t tick = 0;
	int32_t split = 0; // Hands bytes over in pieces this small. 0 = whole.
	std::string partial[2];
	std::deque<std::pair<int32_t, std::string>> mail[2]; // For player i, and the tick it arrives.
	std::function<std::string(int, std::string)> tamper;

	World() { cpus[1].random = 999; }

	void Deliver(int to, const std::string& text)
	{
		const size_t step = split > 0 ? static_cast<size_t>(split) : text.size();
		for (size_t at = 0; at < text.size(); at += step)
		{
			const std::string piece = text.substr(at, step);
			room[to].OnBytes(piece.data(), piece.size());
		}
	}

	void Route(int from, const std::string& line)
	{
		const int other = 1 - from;
		if (line.rfind("CREATE 1 ", 0) == 0)
		{
			linked[from] = true;
			Deliver(from, "ROOM ABCDE\n");
		}
		else if (line.rfind("JOIN 1 ", 0) == 0)
		{
			linked[from] = true;
			Deliver(from, "JOINED ABCDE " + room[other].MyName() + "\n");
			Deliver(other, "PEER " + room[from].MyName() + "\n");
		}
		else if (line.rfind("TELL ", 0) == 0 && linked[other])
		{
			std::string text = line.substr(5);
			if (tamper) text = tamper(from, text);
			if (!text.empty()) mail[other].push_back({tick + delay, "FROM " + text + "\n"});
		}
	}

	void Drop(int who)
	{
		linked[who] = false;
		mail[0].clear();
		mail[1].clear();
		if (linked[1 - who]) Deliver(1 - who, "LEFT\n");
	}

	void Tick()
	{
		++tick;
		for (int i = 0; i < 2; ++i)
		{
			room[i].Tick(tick / 60.0);
			partial[i] += room[i].TakeOutgoing();
			for (size_t end; (end = partial[i].find('\n')) != std::string::npos;)
			{
				const std::string line = partial[i].substr(0, end);
				partial[i].erase(0, end + 1);
				if (line == "PING") Deliver(i, "PONG\n");
				else Route(i, line);
			}
		}
		for (int i = 0; i < 2; ++i)
		{
			while (!mail[i].empty() && mail[i].front().first <= tick)
			{
				const std::string text = mail[i].front().second;
				mail[i].pop_front();
				Deliver(i, text);
			}
		}
	}

	void PlayFrame(int i)
	{
		if (room[i].Match() == nullptr) return;
		if (room[i].NeedsInput())
		{
			const OnlineMatch& match = *room[i].Match();
			room[i].SetInput(CpuInput(cpus[i], match.Current(), match.MatchParams(), CpuSkill{}, match.LocalIndex()));
		}
		room[i].Advance();
		while (room[i].StepConfirmed()) {}
		room[i].FinishIfOver();
	}

	void Run(int ticks)
	{
		for (int t = 0; t < ticks; ++t)
		{
			Tick();
			PlayFrame(0);
			PlayFrame(1);
		}
	}

	void Meet()
	{
		room[0].Create("Host");
		Run(2);
		room[1].Join("ABCDE", "Guest");
		Run(2 * delay + 10);
	}

	void ReadyUp()
	{
		room[0].SetReady(true);
		room[1].SetReady(true);
		Run(2 * delay + 5);
	}

	bool BothAt(RoomStage stage) const { return room[0].Stage() == stage && room[1].Stage() == stage; }

	void PlayOut()
	{
		for (int i = 0; i < 60 * 60 * 20 && !BothAt(RoomStage::Lobby); ++i) Run(1);
	}
};

void TestWholeMatch()
{
	for (int32_t delay : {0, 1, 4, 12, 40})
	{
		World w;
		w.delay = delay;
		w.split = delay % 3; // Also cut the text in odd places.
		Params hostParams;
		hostParams.maxHealth = 60;
		w.room[0].SetMyParams(hostParams);
		w.Meet();
		Check(w.BothAt(RoomStage::Lobby) && w.room[0].CanReady() && w.room[1].CanReady(), "both agree in the lobby");
		w.room[0].SetFirstTo(2);
		w.Run(2 * delay + 5);
		Check(w.room[1].FirstTo() == 2, "the guest sees the host's choice");
		for (int32_t rematch = 0; rematch < 2; ++rematch)
		{
			w.ReadyUp();
			Check(w.BothAt(RoomStage::Playing), "the match starts");
			if (!w.BothAt(RoomStage::Playing)) return;
			Check(w.room[1].Match()->MatchParams().maxHealth == 60, "the host's tuning is used");
			Check(w.room[0].InputDelay() == w.room[1].InputDelay(), "both use the same input delay");
			w.PlayOut();
			Check(w.BothAt(RoomStage::Lobby), "the match ends");
			Check(w.room[0].Notice() == w.room[1].Notice() && w.room[0].Notice().find(" won 2 to ") != std::string::npos, "both see the same result");
			w.Run(2 * delay + 10);
			Check(w.room[0].CanReady() && w.room[1].CanReady(), "a rematch is possible");
			Check(!w.room[0].IsReady(true) && !w.room[0].IsReady(false), "nobody is ready yet");
		}
	}
}

void TestSmooth()
{
	World w;
	w.delay = 4;
	w.Meet();
	w.Run(200);
	w.ReadyUp();
	w.Run(30);
	const int32_t before = w.room[0].Match()->Current().frame;
	w.Run(300);
	Check(w.room[0].Match() && w.room[0].Match()->Current().frame - before == 300, "the chosen delay hides the ping");
}

void TestFrozenTuning()
{
	World w;
	w.Meet();
	w.ReadyUp();
	Params changed;
	changed.walkForward = 999;
	w.room[0].SetMyParams(changed);
	w.Run(30);
	Check(w.room[0].Match() && w.room[0].Match()->MatchParams().walkForward == 300, "tuning cannot change in a match");
	w.PlayOut();
	w.Run(10);
	w.ReadyUp();
	Check(w.room[1].Match() && w.room[1].Match()->MatchParams().walkForward == 999, "the next match uses the change");
	w.PlayOut();
	w.Run(10);
	w.room[1].SetReady(true);
	w.Run(5);
	Check(w.room[0].IsReady(false), "the host sees that the guest is ready");
	changed.walkForward = 500;
	w.room[0].SetMyParams(changed);
	w.Run(5);
	Check(!w.room[0].IsReady(false) && !w.room[1].IsReady(true), "a change in the lobby asks again");
}

void TestLeaving()
{
	World w;
	w.Meet();
	w.ReadyUp();
	w.Run(100);
	w.room[0].Leave();
	w.Drop(0);
	Check(w.room[0].Stage() == RoomStage::Offline, "leaving is immediate");
	Check(w.room[1].Stage() == RoomStage::Waiting && w.room[1].Match() == nullptr, "the other player is told");
	Check(w.room[1].IsHost() && w.room[1].Code() == "ABCDE", "and keeps the room");
	w.room[0].Join("ABCDE", "Back");
	w.Run(10);
	Check(w.BothAt(RoomStage::Lobby) && w.room[1].PeerName() == "Back", "they can come back");
	w.ReadyUp();
	Check(w.BothAt(RoomStage::Playing) && w.room[1].Match()->LocalIndex() == 0, "and play, with the sides swapped");
	w.room[0].OnDisconnected("Lost");
	Check(w.room[0].Stage() == RoomStage::Offline && w.room[0].Notice() == "Lost", "a lost connection says why");
}

void TestSilence()
{
	World w;
	w.Meet();
	for (int32_t i = 0; i < 11 * 60; ++i)
	{
		w.room[0].Tick(1000.0 / 60.0 + i / 60.0);
		w.room[0].TakeOutgoing();
	}
	Check(w.room[0].Stage() == RoomStage::Offline, "a silent server ends the room");
}

void TestDifferentRules()
{
	World w;
	w.tamper = [](int, std::string text) { return text.rfind("SAME", 0) == 0 ? text + "1" : text; };
	w.Meet();
	Check(!w.room[0].CanReady() && !w.room[1].CanReady(), "different rules cannot play");
	Check(!w.room[0].Notice().empty() && !w.room[1].Notice().empty(), "and both are told");

	World old;
	old.tamper = [](int, std::string text) { return text.rfind("SET", 0) == 0 ? text.substr(0, text.size() / 2) : text; };
	old.Meet();
	Check(!old.room[0].CanReady() && !old.room[1].CanReady(), "a cut offer is refused");
	Check(!old.room[0].Notice().empty() && !old.room[1].Notice().empty(), "and both are told about that too");
}

void TestDrift()
{
	World w;
	w.Meet();
	w.ReadyUp();
	// Some inputs arrive changed, as a bug in the netcode would do.
	int32_t changed = 0;
	w.tamper = [&](int from, std::string text)
	{
		if (changed < 60 && from == 1 && text.rfind("IN", 0) == 0 && w.tick > 200)
		{
			++changed;
			return text.substr(0, text.rfind(' ')) + " 512";
		}
		return text;
	};
	w.Run(1200);
	Check(w.BothAt(RoomStage::Lobby), "drifting apart stops the match");
	Check(w.room[0].Notice().find("out of sync") != std::string::npos && w.room[1].Notice().find("out of sync") != std::string::npos, "and says so");
	w.tamper = nullptr;
	w.ReadyUp();
	Check(w.BothAt(RoomStage::Playing), "a new match can start");
}

void TestGarbage()
{
	// Broken lines from the other player must never crash the game or get it stuck.
	uint32_t random = 77;
	const auto next = [&random](uint32_t limit)
	{
		random ^= random << 13;
		random ^= random >> 17;
		random ^= random << 5;
		return random % limit;
	};
	for (int32_t round = 0; round < 300; ++round)
	{
		World w;
		w.tamper = [&](int, std::string text)
		{
			if (next(20) == 0)
			{
				for (uint32_t i = 0; i <= next(3); ++i) text[next(static_cast<uint32_t>(text.size()))] = static_cast<char>(next(5) == 0 ? next(256) : '0' + next(10));
			}
			for (char& c : text) c = c == '\n' ? ' ' : c;
			return text;
		};
		w.Meet();
		for (int32_t i = 0; i < 4; ++i)
		{
			w.ReadyUp();
			w.Run(200);
		}
	}
	Room room;
	room.Create("x\ny");
	Check(room.TakeOutgoing() == "CREATE 1 x y\n", "a name cannot add a line");
	const std::string flood(20000, 'a');
	room.OnBytes(flood.data(), flood.size());
	Check(room.Stage() == RoomStage::Offline, "an endless line is refused");
}

void Run(const char* name, void (*test)())
{
	const int before = failures;
	std::printf("%s\n", name);
	test();
	std::printf(before == failures ? "  ok\n" : "  %d failed\n", failures - before);
}
} // namespace

int main()
{
	Run("Whole matches and rematches, at several pings", TestWholeMatch);
	Run("No stutter at a steady ping", TestSmooth);
	Run("Tuning is frozen during a match", TestFrozenTuning);
	Run("Leaving and coming back", TestLeaving);
	Run("A silent server", TestSilence);
	Run("Different rules or versions", TestDifferentRules);
	Run("Drifting apart", TestDrift);
	Run("Broken messages", TestGarbage);
	std::printf("%d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
