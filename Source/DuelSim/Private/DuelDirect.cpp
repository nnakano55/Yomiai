#include "DuelDirect.h"

#include <charconv>

namespace duel
{
namespace
{
constexpr double kTimeout = 2.0;       // This long without a datagram means the link is down.
constexpr double kSearchSeconds = 5.0; // Then search slowly.
constexpr double kSearchEvery = 0.1;
constexpr double kSearchSlowlyEvery = 1.0;
constexpr double kKeepAliveEvery = 0.2;
constexpr double kRepeatEvery = 0.03;  // In a match, when no new input is sent because the fight is waiting.
constexpr double kPingEvery = 0.5;
constexpr size_t kMaxPaths = 8;
constexpr uint32_t kHeldTooLong = 0xFFFF;
constexpr size_t kHeaderSize = 37;

// Datagrams are binary, with the lowest byte of each number first:
//   "DU" version side   key 8   path 1   heard path 1   my clock 4   your clock 4   held 2
//   rev 4   ack 4   first frame 4   count 1   inputs 2 each
// Clocks are in milliseconds. "Your clock" is the newest one I got, and "held" is how long ago that was,
// so the receiver can tell the ping.
constexpr char kMagic[3] = {'D', 'U', 1};

void Put(std::string& out, uint64_t value, int32_t bytes)
{
	for (int32_t i = 0; i < bytes; ++i)
	{
		out += static_cast<char>((value >> (8 * i)) & 0xFF);
	}
}

struct Reader
{
	const char* at;

	uint64_t Take(int32_t bytes)
	{
		uint64_t value = 0;
		for (int32_t i = 0; i < bytes; ++i)
		{
			value |= static_cast<uint64_t>(static_cast<unsigned char>(*at++)) << (8 * i);
		}
		return value;
	}
	int32_t Int() { return static_cast<int32_t>(static_cast<uint32_t>(Take(4))); }
};

uint32_t Milliseconds(double now) { return static_cast<uint32_t>(static_cast<int64_t>(now * 1000.0)); }

template <typename T>
bool ParseAll(std::string_view text, T& out, int base = 10)
{
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out, base);
	return !text.empty() && error == std::errc() && end == text.data() + text.size();
}

// "1.2.3.4:5678", or "*:5678" for the room server's computer.
bool ParseEndpoint(std::string_view text, Endpoint& out)
{
	const size_t colon = text.find(':');
	if (colon == std::string_view::npos || !ParseAll(text.substr(colon + 1), out.port) || out.port == 0)
	{
		return false;
	}
	std::string_view host = text.substr(0, colon);
	out.ip = 0;
	if (host == "*")
	{
		return true;
	}
	for (int32_t part = 0; part < 4; ++part)
	{
		const size_t dot = host.find('.');
		uint8_t number = 0;
		if ((dot == std::string_view::npos) != (part == 3) || !ParseAll(host.substr(0, dot), number))
		{
			return false;
		}
		out.ip = out.ip << 8 | number;
		host = part == 3 ? std::string_view() : host.substr(dot + 1);
	}
	return out.ip != 0;
}

std::string ToText(Endpoint endpoint)
{
	std::string text;
	for (int32_t shift = 24; shift >= 0; shift -= 8)
	{
		text += std::to_string((endpoint.ip >> shift) & 0xFF);
		text += shift > 0 ? '.' : ':';
	}
	return text + std::to_string(endpoint.port);
}
} // namespace

int32_t PingMeter::Worst() const
{
	int32_t worst = 0;
	for (int32_t i = 0; i < kSamples && i < count; ++i)
	{
		worst = samples[i] > worst ? samples[i] : worst;
	}
	return worst;
}

void DirectLink::OnToken(std::string_view newToken, double now)
{
	*this = DirectLink();
	phase = Phase::Introducing;
	token = newToken;
	searchingSince = now;
}

void DirectLink::OnAddresses(std::string_view line, int32_t side, double now)
{
	const size_t end = line.find(' ');
	uint64_t newKey = 0;
	if (phase != Phase::Introducing || !ParseAll(line.substr(0, end), newKey, 16))
	{
		return;
	}
	key = newKey;
	mySide = side;
	std::string_view rest = end == std::string_view::npos ? std::string_view() : line.substr(end + 1);
	while (!rest.empty() && paths.size() < kMaxPaths)
	{
		const size_t space = rest.find(' ');
		Endpoint path;
		if (ParseEndpoint(rest.substr(0, space), path))
		{
			paths.push_back(path);
		}
		rest = space == std::string_view::npos ? std::string_view() : rest.substr(space + 1);
	}
	phase = Phase::Open;
	searchingSince = now;
	lastSent = -1.0;
}

bool DirectLink::IsUp(double now) const
{
	return phase == Phase::Open && workingPath != 0 && lastHeard >= 0.0 && now - lastHeard < kTimeout;
}

bool DirectLink::IsDue(double now, bool playing) const
{
	if (phase == Phase::Off)
	{
		return false;
	}
	const bool searching = !IsUp(now);
	const bool justStarted = now - searchingSince < kSearchSeconds;
	if (phase == Phase::Introducing && !justStarted)
	{
		return false; // The token does not get through, or the other player has no UDP.
	}
	const double every = !searching ? (playing ? kRepeatEvery : kKeepAliveEvery) : justStarted ? kSearchEvery : kSearchSlowlyEvery;
	return lastSent < 0.0 || now - lastSent >= every;
}

void DirectLink::Send(double now, Endpoint local, const InputPacket& packet, std::vector<Datagram>& out)
{
	if (phase == Phase::Off)
	{
		return;
	}
	lastSent = now;
	if (phase == Phase::Introducing)
	{
		out.push_back({Endpoint(), "DUEL HELLO " + token + " " + ToText(local)});
		return;
	}

	const bool up = IsUp(now);
	if (up)
	{
		searchingSince = now; // When it breaks, search quickly again.
	}
	const bool hearing = heardPath != 0 && now - lastHeard < kTimeout;
	const double held = hearing ? (now - lastHeard) * 1000.0 : kHeldTooLong;
	const int32_t count = packet.count < InputPacket::kMaxInputs ? packet.count : InputPacket::kMaxInputs;
	for (size_t i = 0; i < paths.size(); ++i)
	{
		const int32_t path = static_cast<int32_t>(i) + 1;
		if (up && path != workingPath)
		{
			continue;
		}
		std::string bytes(kMagic, sizeof(kMagic));
		Put(bytes, static_cast<uint64_t>(mySide), 1);
		Put(bytes, key, 8);
		Put(bytes, static_cast<uint64_t>(path), 1);
		Put(bytes, static_cast<uint64_t>(hearing ? heardPath : 0), 1);
		Put(bytes, Milliseconds(now), 4);
		Put(bytes, newestSent, 4);
		Put(bytes, static_cast<uint64_t>(held), 2);
		Put(bytes, static_cast<uint32_t>(packet.rev), 4);
		Put(bytes, static_cast<uint32_t>(packet.ack), 4);
		Put(bytes, static_cast<uint32_t>(packet.first), 4);
		Put(bytes, static_cast<uint64_t>(count), 1);
		for (int32_t input = 0; input < count; ++input)
		{
			Put(bytes, packet.inputs[input], 2);
		}
		out.push_back({paths[i], std::move(bytes)});
	}
}

bool DirectLink::Receive(double now, Endpoint from, const char* data, size_t size, InputPacket& out)
{
	if (phase != Phase::Open || size < kHeaderSize || std::string_view(data, sizeof(kMagic)) != std::string_view(kMagic, sizeof(kMagic)))
	{
		return false;
	}
	Reader reader{data + sizeof(kMagic)};
	const int32_t side = static_cast<int32_t>(reader.Take(1));
	if (side != 1 - mySide || reader.Take(8) != key)
	{
		return false;
	}
	const int32_t path = static_cast<int32_t>(reader.Take(1));
	const int32_t itsHeardPath = static_cast<int32_t>(reader.Take(1));
	const uint32_t itsClock = static_cast<uint32_t>(reader.Take(4));
	const uint32_t myClock = static_cast<uint32_t>(reader.Take(4));
	const uint32_t held = static_cast<uint32_t>(reader.Take(2));
	out.rev = reader.Int();
	out.ack = reader.Int();
	out.first = reader.Int();
	out.count = static_cast<int32_t>(reader.Take(1));
	if (out.count > InputPacket::kMaxInputs || size != kHeaderSize + 2 * static_cast<size_t>(out.count) || path == 0
		|| itsHeardPath > static_cast<int32_t>(paths.size()))
	{
		return false;
	}
	for (int32_t i = 0; i < out.count; ++i)
	{
		out.inputs[i] = static_cast<Input>(reader.Take(2));
	}

	// A router can show another address here than it showed the server. It knows the key, so answer there too.
	bool known = false;
	for (const Endpoint& each : paths)
	{
		known = known || each == from;
	}
	if (!known && paths.size() < kMaxPaths)
	{
		paths.push_back(from);
	}

	// An old datagram that comes late still has good inputs, but its news about the link is out of date.
	if (lastHeard >= 0.0 && static_cast<int32_t>(itsClock - newestSent) < 0)
	{
		return true;
	}
	const bool wasUp = IsUp(now);
	newestSent = itsClock;
	lastHeard = now;
	heardPath = path;
	if (!wasUp || itsHeardPath == 0)
	{
		workingPath = itsHeardPath; // While it works, stay with one path.
	}
	const int32_t trip = static_cast<int32_t>(Milliseconds(now) - myClock - held);
	if (itsHeardPath != 0 && held != kHeldTooLong && trip >= 0 && trip < 10000 && now >= nextPing)
	{
		nextPing = now + kPingEvery;
		ping.Add(trip);
	}
	return true;
}
} // namespace duel
