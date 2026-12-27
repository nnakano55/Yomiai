#include "DuelCpu.h"
#include "DuelRoom.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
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

// The network between two sockets, with a home router in front of each.
enum class Router
{
	Open,      // Lets everything in.
	Normal,    // Lets in only answers: datagrams from an address this player has sent to.
	Symmetric, // Also shows a different port to everyone it sends to, so nobody can be told the right one.
	Blocked,   // No UDP at all.
};

struct Net
{
	static constexpr uint32_t kServer = 0x05050505;
	Router router[2] = {Router::Normal, Router::Normal};
	bool oneHome = false; // Both behind one router, which does not send its own address back inside.
	bool on = false;
	int32_t delay = 2;
	int32_t jitter = 0;   // Up to this many ticks more, which also mixes up the order.
	int32_t lossPercent = 0;
	int32_t twicePercent = 0;
	bool cut[2] = {false, false}; // Datagrams from player i disappear.
	int32_t carried = 0;  // Datagrams that arrived.
	uint32_t random = 4242;
	std::vector<Endpoint> sentTo[2];

	uint32_t Next(uint32_t limit)
	{
		random ^= random << 13;
		random ^= random >> 17;
		random ^= random << 5;
		return random % limit;
	}
	uint32_t HomeIp(int who) const { return oneHome ? 0x0A000001u : 0x0A000001u + static_cast<uint32_t>(who); }
	Endpoint Local(int who) const { return {0xC0A80102u + static_cast<uint32_t>(who), static_cast<uint16_t>(4000 + who)}; }
	// How `to` sees datagrams from `who`.
	Endpoint Outside(int who, Endpoint to) const
	{
		const uint16_t port = static_cast<uint16_t>(router[who] == Router::Symmetric ? 9000 + (to.ip * 31 + to.port) % 1000 : 7000 + who);
		return {HomeIp(who), port};
	}
};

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

	struct Flying
	{
		int32_t at;
		Endpoint from;
		std::string bytes;
	};
	Net net;
	std::vector<Flying> flying[2]; // For player i.
	Endpoint seen[2];
	int32_t inputsByServer = 0;
	int32_t skipEvery[2] = {0, 0}; // Player i's computer is slower: it misses every one of this many frames.

	void Introduce()
	{
		seen[0] = seen[1] = Endpoint();
		net.sentTo[0].clear();
		net.sentTo[1].clear();
		for (int i = 0; net.on && i < 2; ++i) Deliver(i, "UDP token" + std::to_string(i) + "\n");
	}

	static std::string Text(Endpoint e)
	{
		return std::to_string(e.ip >> 24) + "." + std::to_string(e.ip >> 16 & 255) + "." + std::to_string(e.ip >> 8 & 255) + "." + std::to_string(e.ip & 255) + ":" + std::to_string(e.port);
	}

	void SendUdp(int from, const Datagram& datagram)
	{
		if (!net.on || net.router[from] == Router::Blocked) return;
		if (datagram.to == Endpoint())
		{
			Check(datagram.bytes == "DUEL HELLO token" + std::to_string(from) + " " + Text(net.Local(from)), "the token goes to the server");
			const bool first = seen[from] == Endpoint();
			seen[from] = net.Outside(from, {Net::kServer, 47800});
			if (first && !(seen[1 - from] == Endpoint()))
			{
				for (int i = 0; i < 2; ++i)
				{
					Deliver(i, "DIRECT 00ff12340000beef " + Text(seen[1 - i]) + (net.oneHome ? " " + Text(net.Local(1 - i)) : "") + "\n");
				}
			}
			return;
		}
		const int to = 1 - from;
		Endpoint source;
		if (net.oneHome && datagram.to == net.Local(to)) source = net.Local(from);
		else
		{
			net.sentTo[from].push_back(datagram.to);
			source = net.Outside(from, datagram.to);
			if (net.oneHome || net.router[to] == Router::Blocked) return;
			// The port must be the one that the receiver's router uses, and the router must be expecting this.
			if (!(datagram.to == net.Outside(to, net.router[to] == Router::Open ? Endpoint{Net::kServer, 47800} : source))) return;
			bool expected = net.router[to] == Router::Open;
			for (const Endpoint& each : net.sentTo[to]) expected = expected || each == source;
			if (!expected) return;
		}
		if (net.cut[from] || static_cast<int32_t>(net.Next(100)) < net.lossPercent) return;
		const int32_t copies = static_cast<int32_t>(net.Next(100)) < net.twicePercent ? 2 : 1;
		for (int32_t i = 0; i < copies; ++i)
		{
			flying[to].push_back({tick + net.delay + static_cast<int32_t>(net.Next(static_cast<uint32_t>(net.jitter) + 1)), source, datagram.bytes});
		}
	}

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
			Introduce();
		}
		else if (line.rfind("TELL ", 0) == 0 && linked[other])
		{
			std::string text = line.substr(5);
			inputsByServer += text.rfind("IN ", 0) == 0;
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
			if (net.on) room[i].SetLocalEndpoint(net.Local(i));
			for (const Datagram& each : room[i].TakeDatagrams()) SendUdp(i, each);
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
			for (size_t at = 0; at < flying[i].size();)
			{
				if (flying[i][at].at > tick)
				{
					++at;
					continue;
				}
				const Flying each = flying[i][at];
				flying[i].erase(flying[i].begin() + static_cast<std::ptrdiff_t>(at));
				++net.carried;
				room[i].OnDatagram(each.from, each.bytes.data(), each.bytes.size());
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
			for (int i = 0; i < 2; ++i)
			{
				if (skipEvery[i] == 0 || tick % skipEvery[i] != 0) PlayFrame(i);
			}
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
	w.Run(200); // Time sync settles first.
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

bool Finished(World& w)
{
	w.PlayOut();
	return w.BothAt(RoomStage::Lobby) && w.room[0].Notice() == w.room[1].Notice() && w.room[0].Notice().find(" won ") != std::string::npos;
}

void TestRouters()
{
	struct Case
	{
		Router a, b;
		bool oneHome, direct;
	};
	for (const Case& c : {Case{Router::Open, Router::Open, false, true}, Case{Router::Normal, Router::Normal, false, true},
		Case{Router::Normal, Router::Normal, true, true}, Case{Router::Symmetric, Router::Open, false, true},
		Case{Router::Symmetric, Router::Normal, false, false}, Case{Router::Symmetric, Router::Symmetric, false, false},
		Case{Router::Blocked, Router::Normal, false, false}, Case{Router::Normal, Router::Blocked, false, false}})
	{
		World w;
		w.net.on = true;
		w.net.router[0] = c.a;
		w.net.router[1] = c.b;
		w.net.oneHome = c.oneHome;
		w.delay = 6;
		w.Meet();
		w.Run(120);
		Check(w.room[0].IsDirect() == c.direct && w.room[1].IsDirect() == c.direct, c.direct ? "these routers let the players connect" : "these routers do not, and both know");
		w.ReadyUp();
		Check(Finished(w), "the match works either way");
		Check(c.direct == (w.inputsByServer < 40), "inputs take the direct link exactly when it works");
	}
}

void TestDirectIsFaster()
{
	World w;
	w.net.on = true;
	w.delay = 9; // 150 ms each way through the server, and 33 ms directly.
	w.Meet();
	w.Run(200);
	Check(w.room[0].PingMs() >= 60 && w.room[0].PingMs() <= 110, "the ping is the direct one");
	w.ReadyUp();
	Check(w.room[0].InputDelay() <= 5, "so the input delay is short");
	w.Run(200); // Time sync settles first.
	const int32_t before = w.room[0].Match()->Current().frame;
	w.Run(300);
	Check(w.room[0].Match()->Current().frame - before == 300, "and the match does not stutter");
	Check(w.inputsByServer == 0, "without help from the server");
	// Against where the opponent really is.
	const int32_t behind = w.room[1].Match()->Current().frame - w.room[0].PeerFrame();
	Check(behind >= 0 && behind <= 5 && w.room[0].PeerFrameAge() < 0.05, "PeerFrame follows the opponent");
}

// How the two games compare over some ticks of a match.
struct Fairness
{
	double lead = 0.0;       // Frames the host is ahead, on average.
	double guesses[2] = {0.0, 0.0}; // Frames each player plays past the last real input, on average.
	int32_t played[2] = {0, 0};
	int32_t held[2] = {0, 0};
	bool ok = false;         // The match lasted long enough.
};

Fairness Measure(World& w, int32_t ticks)
{
	Fairness out;
	int32_t frames[2], held[2];
	for (int i = 0; i < 2; ++i)
	{
		if (!w.room[i].Match()) return out;
		frames[i] = w.room[i].Match()->Current().frame;
		held[i] = w.room[i].Sync().Held();
	}
	for (int32_t t = 0; t < ticks; ++t)
	{
		w.Run(1);
		if (!w.room[0].Match() || !w.room[1].Match()) return out;
		out.lead += static_cast<double>(w.room[0].Match()->Current().frame - w.room[1].Match()->Current().frame) / ticks;
		for (int i = 0; i < 2; ++i)
		{
			out.guesses[i] += static_cast<double>(std::max(0, w.room[i].Match()->Current().frame - w.room[i].Match()->NextRemoteFrame())) / ticks;
		}
	}
	for (int i = 0; i < 2; ++i)
	{
		out.played[i] = w.room[i].Match()->Current().frame - frames[i];
		out.held[i] = w.room[i].Sync().Held() - held[i];
	}
	out.ok = true;
	return out;
}

// A match that is too long to end during a test.
void StartLongMatch(World& w)
{
	Params params;
	params.maxHealth = 100000;
	w.room[0].SetMyParams(params);
	w.Meet();
	w.Run(200);
	w.ReadyUp();
}

void TestTimeSync()
{
	struct Case
	{
		bool direct;
		int32_t delay, jitter, loss; // In ticks each way, and percent.
	};
	for (const Case& c : {Case{true, 1, 0, 0}, Case{true, 3, 0, 0}, Case{true, 6, 0, 0}, Case{true, 6, 1, 5}, Case{true, 4, 3, 10}, Case{false, 3, 0, 0}, Case{false, 6, 0, 0}})
	{
		World w;
		w.net.on = c.direct;
		w.net.delay = c.delay;
		w.net.jitter = c.jitter;
		w.net.lossPercent = c.loss;
		w.delay = c.direct ? c.delay + 1 : c.delay;
		StartLongMatch(w);
		Check(w.room[0].IsDirect() == c.direct, "the inputs take the path to test");
		w.Run(180);
		const Fairness f = Measure(w, 1200);
		Check(f.ok && f.lead > -1.5 && f.lead < 1.5, "both games are on about the same frame");
		Check(f.guesses[0] - f.guesses[1] < 1.5 && f.guesses[1] - f.guesses[0] < 1.5, "and both players guess equally often");
		Check(f.held[0] + f.held[1] <= 3, "and then nobody is slowed down any more");
	}
}

void TestSlowComputer()
{
	for (int32_t slow = 0; slow < 2; ++slow)
	{
		World w;
		w.net.on = true;
		w.net.delay = 3;
		w.skipEvery[slow] = 100; // 59.4 frames per second.
		StartLongMatch(w);
		w.Run(180);
		const Fairness f = Measure(w, 3000);
		Check(f.ok && f.lead > -1.5 && f.lead < 1.5, "the faster game stays with the slower one");
		Check(f.held[slow] == 0 && f.held[1 - slow] >= 28 && f.held[1 - slow] <= 32, "by holding as many frames as the slower one misses");
	}
}

void TestPingJumps()
{
	World w;
	w.net.on = true;
	w.net.delay = 2;
	StartLongMatch(w);
	w.Run(180);
	w.net.delay = 5;
	const Fairness worse = Measure(w, 300);
	Check(worse.ok && worse.held[0] <= 3 && worse.held[1] <= 3, "a sudden higher ping costs at most a few frames");
	w.net.delay = 2;
	const Fairness better = Measure(w, 600);
	Check(better.ok && better.lead > -1.5 && better.lead < 1.5, "and the games stay together");
	w.net.on = false; // Not even this, for a moment.
	w.Run(30);
	w.net.on = true;
	w.Run(300);
	const Fairness after = Measure(w, 300);
	Check(after.ok && after.lead > -1.5 && after.lead < 1.5 && after.held[0] + after.held[1] <= 1, "also after a short silence");
}

void TestBadNetwork()
{
	for (int32_t loss : {5, 20, 60})
	{
		World w;
		w.net.on = true;
		w.net.lossPercent = loss;
		w.net.twicePercent = 20;
		w.net.jitter = 5;
		w.delay = 6;
		w.Meet();
		w.Run(200);
		for (int32_t rematch = 0; rematch < 3; ++rematch)
		{
			w.ReadyUp();
			Check(w.BothAt(RoomStage::Playing), "the match starts");
			Check(Finished(w), "lost, repeated and mixed up datagrams do not change the match");
			w.Run(30);
		}
		Check(w.net.carried > 1000, "and it was played directly");
	}
}

void TestLinkBreaks()
{
	for (int32_t which = 1; which <= 3; ++which) // One direction, the other, or both.
	{
		World w;
		w.net.on = true;
		w.delay = 4;
		w.Meet();
		w.Run(100);
		w.ReadyUp();
		w.Run(100);
		Check(w.room[0].IsDirect() && w.room[1].IsDirect(), "it starts directly");
		w.net.cut[0] = (which & 1) != 0;
		w.net.cut[1] = (which & 2) != 0;
		const int32_t before = w.room[0].Match()->Current().frame;
		w.Run(60);
		Check(w.room[0].Match() && w.room[0].Match()->Current().frame - before > 30, "a break costs less than half a second");
		w.Run(300);
		Check(!w.room[0].IsDirect() && !w.room[1].IsDirect(), "both notice");
		w.net.cut[0] = w.net.cut[1] = false;
		w.Run(150);
		Check(w.room[0].IsDirect() && w.room[1].IsDirect(), "it comes back by itself");
		Check(Finished(w), "and the match ends normally");
	}
}

void TestDirectAfterLeaving()
{
	World w;
	w.net.on = true;
	w.Meet();
	w.Run(60);
	w.ReadyUp();
	w.Run(60);
	w.room[0].Leave();
	w.Drop(0);
	Check(!w.room[1].IsDirect(), "the link ends with the pair");
	w.room[0].Join("ABCDE", "Back");
	w.Run(60);
	Check(w.room[0].IsDirect() && w.room[1].IsDirect(), "and a new pair gets a new one");
	w.ReadyUp();
	Check(Finished(w), "which works");
}

void TestBadDatagrams()
{
	Net random;
	for (int32_t round = 0; round < 40; ++round)
	{
		World w;
		w.net.on = true;
		w.net.random += static_cast<uint32_t>(round);
		w.Meet();
		w.Run(60);
		w.ReadyUp();
		std::string real;
		for (int32_t t = 0; t < 200; ++t)
		{
			w.Run(1);
			if (!w.flying[0].empty()) real = w.flying[0].back().bytes;
			std::string bytes = real;
			// Strangers do not know the key. Everything after it is from a broken or cheating game.
			if (!bytes.empty()) bytes[12 + random.Next(static_cast<uint32_t>(bytes.size()) - 12)] = static_cast<char>(random.Next(256));
			bytes.resize(random.Next(4) == 0 ? random.Next(200) : bytes.size());
			w.room[0].OnDatagram({random.Next(1000), 5}, bytes.data(), bytes.size());
		}
	}

	World w;
	w.net.on = true;
	w.Meet();
	w.Run(60);
	w.ReadyUp();
	w.Run(60);
	std::string forged = w.flying[0].empty() ? std::string() : w.flying[0].back().bytes;
	Check(forged.size() > 12, "there is a datagram to copy");
	if (forged.size() <= 12) return;
	const int32_t peerFrame = w.room[0].PeerFrame();
	forged[5] = static_cast<char>(forged[5] ^ 1); // In the key.
	w.room[0].OnDatagram({1, 1}, forged.data(), forged.size());
	Check(w.room[0].PeerFrame() == peerFrame, "a datagram without the key is ignored");
	Check(Finished(w), "and the match goes on");
	w.net.on = false; // The lines below are not from the pretend server.
	for (const char* line : {"DIRECT\n", "DIRECT zz 1.2.3.4:5\n", "UDP\n", "UDP x\nDIRECT 1 1.2.3:4 1.2.3.4.5:6 256.1.1.1:1 1.2.3.4:0 *: :\n"})
	{
		w.room[0].OnBytes(line, std::char_traits<char>::length(line));
		w.Run(5);
	}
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
	Run("Direct links through home routers", TestRouters);
	Run("A direct link is faster", TestDirectIsFaster);
	Run("Time sync", TestTimeSync);
	Run("Time sync with a slower computer", TestSlowComputer);
	Run("Time sync when the ping jumps", TestPingJumps);
	Run("Lost, repeated and mixed up datagrams", TestBadNetwork);
	Run("A direct link that breaks and comes back", TestLinkBreaks);
	Run("A direct link after leaving", TestDirectAfterLeaving);
	Run("Broken datagrams", TestBadDatagrams);
	std::printf("%d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
