#include "DuelRoom.h"

#include <charconv>
#include <cstring>

namespace duel
{
namespace
{
constexpr const char* kDifferentGames = "Your games are different versions, so you cannot play each other.";
constexpr const char* kOutOfSync = "The two games went out of sync, so the match was stopped.";
constexpr size_t kMaxLine = 8192;
constexpr double kServerTimeout = 10.0;
constexpr double kServerPingEvery = 2.0;
constexpr double kPeerPingEvery = 0.5;
constexpr double kLateSeconds = 0.15;   // On top of the ping. Room for several lost datagrams in a row.
constexpr double kServerSeconds = 1.0;
constexpr double kSilentSeconds = 0.25; // After this long without an input, the opponent may be waiting too.
constexpr int32_t kParamCount = sizeof(Params) / sizeof(int32_t);
constexpr int32_t kParamLimit = 1000000; // Far above any real setting, and small enough not to overflow.
constexpr Input kAllButtons = InLeft | InRight | InLight | InHeavy | InRoll | InBlock | InLock | InJump | InUp | InDown;

static_assert(std::is_trivially_copyable_v<Params>, "Params are sent as plain numbers");
static_assert(sizeof(Params) % sizeof(int32_t) == 0, "Params must hold only 32-bit integers");

// Takes the next word off the front of `rest`. Empty at the end.
std::string_view Word(std::string_view& rest)
{
	const size_t end = rest.find(' ');
	const std::string_view word = rest.substr(0, end);
	rest = end == std::string_view::npos ? std::string_view() : rest.substr(end + 1);
	return word;
}

// The other player's game wrote this, so anything can be in it.
template <typename T>
bool Number(std::string_view& rest, T& out)
{
	const std::string_view word = Word(rest);
	const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), out);
	return !word.empty() && error == std::errc() && end == word.data() + word.size();
}

template <typename... T>
std::string Line(const char* verb, T... numbers)
{
	std::string line = verb;
	((line += ' ', line += std::to_string(numbers)), ...);
	return line;
}

// A name is the rest of its line.
std::string CleanName(std::string name)
{
	for (char& c : name) c = static_cast<unsigned char>(c) < ' ' ? ' ' : c;
	return name.find_first_not_of(' ') == std::string::npos ? "Player" : name;
}

bool SameParams(const Params& a, const Params& b) { return std::memcmp(&a, &b, sizeof(Params)) == 0; }

bool ReadParams(std::string_view& rest, Params& out)
{
	int32_t count = 0;
	if (!Number(rest, count) || count != kParamCount)
	{
		return false;
	}
	int32_t numbers[kParamCount];
	for (int32_t& number : numbers)
	{
		if (!Number(rest, number) || number < -kParamLimit || number > kParamLimit)
		{
			return false;
		}
	}
	std::memcpy(&out, numbers, sizeof(Params));
	return out.maxHealth > 0 && out.maxStamina > 0 && out.stageHalfWidth > out.bodyHalfWidth && out.bodyHalfWidth > 0;
}
} // namespace

void Room::Create(const std::string& playerName)
{
	Leave();
	stage = RoomStage::Connecting;
	myName = CleanName(playerName);
	host = true;
	Send("CREATE 1 " + myName);
}

void Room::Join(const std::string& roomCode, const std::string& playerName)
{
	Leave();
	stage = RoomStage::Connecting;
	myName = CleanName(playerName);
	host = false;
	Send("JOIN 1 " + roomCode + " " + myName);
}

void Room::Leave()
{
	const Params params = myParams;
	const int32_t wins = host ? firstTo : 3;
	const double now = time;
	*this = Room();
	myParams = params;
	firstTo = wins;
	time = lastHeard = now;
}

void Room::OnDisconnected(const std::string& why)
{
	if (stage != RoomStage::Offline)
	{
		Leave();
		notice = why;
	}
}

void Room::Tick(double now)
{
	time = now;
	if (stage == RoomStage::Offline)
	{
		lastHeard = now;
		return;
	}
	if (now - lastHeard > kServerTimeout)
	{
		OnDisconnected("The room server stopped answering.");
		return;
	}
	if (stage == RoomStage::Connecting)
	{
		return;
	}
	if (now >= nextServerPing)
	{
		nextServerPing = now + kServerPingEvery;
		Send("PING");
	}
	if (stage != RoomStage::Waiting && now >= nextPeerPing)
	{
		nextPeerPing = now + kPeerPingEvery;
		Tell(Line("PING", static_cast<int64_t>(now * 1000.0)));
	}
	SendLateInputs();
	if (stage == RoomStage::Lobby && host && !SameParams(offered, myParams))
	{
		MakeOffer();
	}
}

std::string Room::TakeOutgoing()
{
	std::string out;
	out.swap(outgoing);
	return out;
}

void Room::Send(const std::string& line)
{
	outgoing += line;
	outgoing += '\n';
}

std::vector<Datagram> Room::TakeDatagrams()
{
	std::vector<Datagram> out;
	if (localEndpoint.port != 0 && ((newInput && link.IsUp(time)) || link.IsDue(time, match.has_value())))
	{
		InputPacket packet;
		if (match)
		{
			packet.rev = rev;
			packet.ack = match->NextRemoteFrame();
			packet.first = unconfirmed.empty() ? 0 : unconfirmed.front().frame;
			for (const SentInput& each : unconfirmed)
			{
				if (packet.count < InputPacket::kMaxInputs)
				{
					packet.inputs[packet.count++] = each.input;
				}
			}
		}
		link.Send(time, localEndpoint, packet, out);
	}
	newInput = false;
	return out;
}

void Room::OnDatagram(Endpoint from, const char* data, size_t size)
{
	InputPacket packet;
	if (!link.Receive(time, from, data, size, packet) || !match || packet.rev != rev)
	{
		return;
	}
	if (!peerStarted)
	{
		peerStarted = true;
		for (SentInput& each : unconfirmed) each.at = time; // Earlier copies came before START and were ignored.
	}
	size_t confirmed = 0;
	while (confirmed < unconfirmed.size() && unconfirmed[confirmed].frame < packet.ack)
	{
		++confirmed;
	}
	unconfirmed.erase(unconfirmed.begin(), unconfirmed.begin() + static_cast<std::ptrdiff_t>(confirmed));
	if (packet.first >= 0 && packet.first <= INT32_MAX - InputPacket::kMaxInputs)
	{
		for (int32_t i = 0; i < packet.count; ++i)
		{
			AcceptRemoteInput(packet.first + i, packet.inputs[i]);
		}
	}
}

void Room::AcceptRemoteInput(int32_t frame, Input input)
{
	const int32_t before = match->NextRemoteFrame();
	match->AddRemoteInput(frame, input & kAllButtons);
	// Counting only inputs without a gap before them keeps a nonsense frame number out of PeerFrame.
	if (match->NextRemoteFrame() > before)
	{
		newestRemoteFrame = match->NextRemoteFrame() - 1;
		newestRemoteAt = time;
	}
}

void Room::SendInputsByServer()
{
	for (SentInput& each : unconfirmed)
	{
		if (!each.byServer)
		{
			each.byServer = true;
			Tell(Line("IN", rev, each.frame, each.input));
		}
	}
}

void Room::SendLateInputs()
{
	if (!link.IsUp(time))
	{
		SendInputsByServer();
		unconfirmed.clear(); // The server's connection loses nothing, so they need no repeating.
		return;
	}
	// Nothing can be confirmed before START has reached the opponent, and that goes through the server.
	const int32_t trip = PingMs() + (peerStarted ? 0 : serverPing.Worst());
	for (const SentInput& each : unconfirmed)
	{
		if (!each.byServer && time - each.at > trip / 1000.0 + kLateSeconds)
		{
			serverUntil = time + kServerSeconds;
			break;
		}
	}
	if (time < serverUntil)
	{
		SendInputsByServer(); // And directly, whichever is faster.
	}
}

void Room::Tell(const std::string& line) { Send("TELL " + line); }

void Room::OnBytes(const char* data, size_t size)
{
	lastHeard = time;
	incoming.append(data, size);
	size_t start = 0;
	for (size_t end; stage != RoomStage::Offline && (end = incoming.find('\n', start)) != std::string::npos; start = end + 1)
	{
		// A copy: handling a line can clear `incoming`.
		const std::string line = incoming.substr(start, end - start);
		OnServerLine(line);
	}
	if (stage == RoomStage::Offline)
	{
		incoming.clear();
		return;
	}
	incoming.erase(0, start);
	if (incoming.size() > kMaxLine)
	{
		OnDisconnected("The room server sent something this game does not understand.");
	}
}

void Room::OnServerLine(std::string_view line)
{
	const std::string_view verb = Word(line);
	if (verb == "FROM")
	{
		if (stage == RoomStage::Lobby || stage == RoomStage::Playing)
		{
			OnPeerLine(line);
		}
	}
	else if (verb == "ROOM")
	{
		code = line;
		stage = RoomStage::Waiting;
	}
	else if (verb == "JOINED")
	{
		code = Word(line);
		EnterLobby(std::string(line));
	}
	else if (verb == "PEER")
	{
		EnterLobby(std::string(line));
	}
	else if (verb == "LEFT")
	{
		// Whoever stays keeps the room and becomes its host.
		notice = peerName + (match ? " left during the match." : " left the room.");
		match.reset();
		unconfirmed.clear();
		link = DirectLink();
		laterOffer.clear();
		peerName.clear();
		host = true;
		agreed = myReady = peerReady = false;
		stage = RoomStage::Waiting;
	}
	else if (verb == "UDP")
	{
		if (stage == RoomStage::Lobby)
		{
			link.OnToken(line, time);
		}
	}
	else if (verb == "DIRECT")
	{
		link.OnAddresses(line, host ? 0 : 1, time);
	}
	else if (verb == "SORRY")
	{
		OnDisconnected(std::string(line));
	}
}

void Room::EnterLobby(const std::string& name)
{
	peerName = name;
	notice.clear();
	stage = RoomStage::Lobby;
	agreed = myReady = peerReady = false;
	serverPing = PingMeter();
	link = DirectLink();
	nextPeerPing = time;
	if (host)
	{
		MakeOffer();
	}
}

void Room::MakeOffer()
{
	++rev;
	offered = myParams;
	offeredPrint = Fingerprint(offered);
	agreed = myReady = peerReady = false;

	int32_t numbers[kParamCount];
	std::memcpy(numbers, &offered, sizeof(Params));
	std::string line = Line("SET", rev, firstTo, kParamCount);
	for (const int32_t number : numbers)
	{
		line += ' ';
		line += std::to_string(number);
	}
	Tell(line);
}

void Room::OnOffer(std::string_view line)
{
	int32_t newRev = 0;
	int32_t wins = 0;
	Params params;
	agreed = myReady = peerReady = false;
	if (!Number(line, newRev) || !Number(line, wins) || wins < 1 || wins > kMaxFirstTo || !ReadParams(line, params))
	{
		notice = kDifferentGames;
		Tell(Line("ABORT", newRev));
		return;
	}
	rev = newRev;
	firstTo = wins;
	offered = params;
	offeredPrint = Fingerprint(offered);
	agreed = true; // The host has the last word, with START.
	Tell(Line("SAME", rev, offeredPrint));
}

void Room::OnPeerLine(std::string_view line)
{
	const std::string_view verb = Word(line);
	if (verb == "PING")
	{
		int64_t sent = 0;
		if (Number(line, sent))
		{
			Tell(Line("PONG", sent));
		}
		return;
	}
	if (verb == "PONG")
	{
		int64_t sent = 0;
		const int64_t now = static_cast<int64_t>(time * 1000.0);
		if (Number(line, sent) && sent <= now && now - sent < 10000)
		{
			serverPing.Add(static_cast<int32_t>(now - sent));
		}
		return;
	}
	if (verb == "SET")
	{
		if (!host && match)
		{
			laterOffer = line;
		}
		else if (!host)
		{
			OnOffer(line);
		}
		return;
	}

	int32_t itsRev = 0;
	if (!Number(line, itsRev) || itsRev != rev)
	{
		return;
	}
	if (verb == "SAME")
	{
		uint32_t print = 0;
		if (host && !match)
		{
			agreed = Number(line, print) && print == offeredPrint;
			if (!agreed)
			{
				Tell(Line("ABORT", rev));
				notice = kDifferentGames;
			}
		}
	}
	else if (verb == "READY")
	{
		int32_t ready = 0;
		if (!match && Number(line, ready))
		{
			peerReady = ready != 0;
		}
	}
	else if (verb == "START")
	{
		int32_t delay = 0;
		if (!host && !match && agreed && Number(line, delay) && delay >= 0 && delay <= kMaxInputDelay)
		{
			Begin(delay);
		}
	}
	else if (verb == "IN")
	{
		int32_t frame = 0;
		Input input = 0;
		if (match && Number(line, frame) && Number(line, input))
		{
			AcceptRemoteInput(frame, input);
		}
	}
	else if (verb == "SUM")
	{
		int32_t frame = 0;
		uint32_t sum = 0;
		if (match && Number(line, frame) && Number(line, sum))
		{
			AddSum(false, frame, sum);
		}
	}
	else if (verb == "ABORT")
	{
		if (match)
		{
			EndMatch(kOutOfSync);
		}
		else if (host || agreed)
		{
			agreed = myReady = peerReady = false;
			notice = kDifferentGames;
		}
	}
	StartIfReady();
}

void Room::SetReady(bool ready)
{
	if (!CanReady() || ready == myReady)
	{
		return;
	}
	myReady = ready;
	Tell(Line("READY", rev, ready ? 1 : 0));
	StartIfReady();
}

void Room::StartIfReady()
{
	if (host && !match && agreed && myReady && peerReady)
	{
		const int32_t delay = DelayForPing();
		Tell(Line("START", rev, delay));
		Begin(delay);
	}
}

void Room::SetFirstTo(int32_t wins)
{
	if (host && !match && wins >= 1 && wins <= kMaxFirstTo && wins != firstTo)
	{
		firstTo = wins;
		if (stage == RoomStage::Lobby)
		{
			MakeOffer();
		}
	}
}

void Room::Begin(int32_t delay)
{
	notice.clear();
	inputDelay = delay;
	unconfirmed.clear();
	serverUntil = 0.0;
	peerStarted = false;
	newestRemoteFrame = delay;
	newestRemoteAt = time;
	timeSync = TimeSync();
	syncedAt = time;
	for (Sum& sum : sums[0]) sum = Sum();
	for (Sum& sum : sums[1]) sum = Sum();
	match.emplace(offered, host ? 0 : 1, delay, firstTo);
	stage = RoomStage::Playing;
}

void Room::SetInput(Input input)
{
	match->SetInput(input);
	unconfirmed.push_back({match->LastInputFrame(), input, time, false});
	newInput = true;
	SendLateInputs();
}

bool Room::Advance()
{
	if (!match || ShouldHold())
	{
		return false;
	}
	if (!match->Advance())
	{
		timeSync.OnWaited();
		return false;
	}
	return true;
}

bool Room::ShouldHold()
{
	// Frames that catch up after a hitch are played at the same moment, so only the first tells anything.
	// Before the opponent's second input, PeerFrame is only where the match starts.
	if (time <= syncedAt || PeerFrame() <= 0)
	{
		return false;
	}
	syncedAt = time;
	if (PeerFrameAge() > kSilentSeconds)
	{
		timeSync.Forget();
		return false;
	}
	// PingMs is on the high side when the ping varies. Then both games believe they are a bit behind, so
	// neither slows down for nothing.
	const double peerNow = PeerFrame() + 60.0 * (PeerFrameAge() + PingMs() / 2000.0);
	return timeSync.ShouldHold(match->Current().frame - peerNow);
}

bool Room::StepConfirmed()
{
	if (!match || !match->StepConfirmed())
	{
		return false;
	}
	const State& state = match->Confirmed();
	if (state.frame % kSumInterval == 0)
	{
		const uint32_t sum = Checksum(state);
		Tell(Line("SUM", rev, state.frame, sum));
		AddSum(true, state.frame, sum);
	}
	return match.has_value(); // A different checksum just ended it.
}

void Room::AddSum(bool mine, int32_t frame, uint32_t sum)
{
	if (frame <= 0 || frame % kSumInterval != 0)
	{
		return;
	}
	const int32_t slot = frame / kSumInterval % kSums;
	sums[mine ? 0 : 1][slot] = {frame, sum};
	const Sum& other = sums[mine ? 1 : 0][slot];
	if (other.frame == frame && other.value != sum)
	{
		Tell(Line("ABORT", rev));
		EndMatch(kOutOfSync);
	}
}

bool Room::FinishIfOver()
{
	if (!match || !match->IsOver())
	{
		return false;
	}
	const int32_t winner = match->Winner();
	const State& state = match->Confirmed();
	EndMatch((winner == match->LocalIndex() ? myName : peerName) + " won "
		+ std::to_string(state.wins[winner]) + " to " + std::to_string(state.wins[1 - winner]) + ".");
	return true;
}

void Room::EndMatch(const std::string& why)
{
	SendInputsByServer(); // The other game may still need my last inputs to finish.
	unconfirmed.clear();
	match.reset();
	notice = why;
	stage = RoomStage::Lobby;
	agreed = myReady = peerReady = false;
	if (host)
	{
		MakeOffer();
	}
	else if (!laterOffer.empty())
	{
		const std::string offer = std::move(laterOffer);
		laterOffer.clear();
		OnOffer(offer);
	}
}

int32_t Room::PingMs() const
{
	return link.IsUp(time) ? link.PingMs() : serverPing.Worst();
}

int32_t Room::DelayForPing() const
{
	if (kFixedInputDelay >= 0)
	{
		return kFixedInputDelay;
	}
	// One way, in frames, rounded up, and one more for uneven arrival.
	const int32_t frames = (PingMs() * 60 + 1999) / 2000 + 1;
	return frames < kMaxInputDelay ? frames : kMaxInputDelay;
}
} // namespace duel
