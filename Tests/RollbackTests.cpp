#include "DuelCpu.h"
#include "DuelRollback.h"
#include "DuelSim.h"

#include <cstdio>
#include <vector>

// Plays recorded fights through a Session, with an opponent whose inputs arrive late.
// After all inputs have arrived, the session must match a plain run of the same inputs.
// Work from the top: the first failure is the one to fix.

using namespace duel;

namespace
{
int failures = 0;
int failuresHere = 0;

constexpr int32_t kLength = 300; // Matches of every length from 1 to this, so the shortest failure shows.
constexpr int32_t kLongMatch = 20000;

struct Random
{
	uint32_t value;
	int32_t Below(int32_t limit)
	{
		value ^= value << 13;
		value ^= value >> 17;
		value ^= value << 5;
		return static_cast<int32_t>(value % static_cast<uint32_t>(limit));
	}
};

struct Recording
{
	Params params;
	std::vector<Input> inputs[2];
	std::vector<State> states; // states[f] is the state before frame f.
};

// Two CPUs play like people. Mashing changes buttons far more often, so more guesses are wrong.
Recording Record(int32_t frames, bool mash, uint32_t seed)
{
	Recording r;
	State s = MakeState(r.params);
	Cpu cpus[2];
	cpus[0].random = seed;
	cpus[1].random = seed + 1000;
	Random random{seed};
	Input held[2] = {0, 0};
	r.states.push_back(s);
	for (int32_t f = 0; f < frames; ++f)
	{
		for (int32_t i = 0; i < 2; ++i)
		{
			if (!mash)
			{
				held[i] = CpuInput(cpus[i], s, r.params, CpuSkill{}, i);
			}
			else if (random.Below(6) == 0)
			{
				held[i] = static_cast<Input>(random.Below(1024));
			}
			r.inputs[i].push_back(held[i]);
		}
		Step(s, r.params, held[0], held[1]);
		r.states.push_back(s);
	}
	return r;
}

void Fail(const char* what, int32_t local, int32_t frames)
{
	++failures;
	if (++failuresHere == 1) // One report per test is enough to work on.
	{
		std::printf("  FAILED: %s (you are player %d, match of %d frames)\n", what, local, frames);
	}
}

void Compare(const State& got, const State& want, int32_t local, int32_t frames)
{
	if (got.frame == want.frame && Checksum(got) == Checksum(want))
	{
		return;
	}
	Fail("the result differs from a plain run", local, frames);
	if (failuresHere == 1)
	{
		std::printf("    session:  frame %d", got.frame);
		for (const Fighter& f : got.p) std::printf(" | x %d, %s, health %d", f.x, ActionName(f.action), f.health);
		std::printf("\n    expected: frame %d", want.frame);
		for (const Fighter& f : want.p) std::printf(" | x %d, %s, health %d", f.x, ActionName(f.action), f.health);
		std::printf("\n");
	}
}

struct Delivery
{
	int32_t minDelay; // Input f arrives just before the session plays frame f + delay. Negative: early.
	int32_t maxDelay; // Different delays for each input also mix up the order.
	bool duplicates;
};

void Play(const Recording& r, int32_t local, int32_t frames, const Delivery& delivery, uint32_t seed)
{
	Session session(r.params, local);
	const std::vector<Input>& mine = r.inputs[local];
	const std::vector<Input>& theirs = r.inputs[1 - local];

	// arrivals[f] = the frames whose input arrives before frame f. The last entry is after the match.
	std::vector<std::vector<int32_t>> arrivals(static_cast<size_t>(frames) + 1);
	Random random{seed};
	const auto arrive = [&](int32_t frame)
	{
		const int32_t delay = delivery.minDelay + random.Below(delivery.maxDelay - delivery.minDelay + 1);
		const int32_t at = frame + delay;
		arrivals[static_cast<size_t>(at < 0 ? 0 : at > frames ? frames : at)].push_back(frame);
	};
	for (int32_t f = 0; f < frames; ++f)
	{
		arrive(f);
		if (delivery.duplicates && random.Below(3) == 0) arrive(f);
	}

	for (int32_t f = 0; f <= frames; ++f)
	{
		for (int32_t frame : arrivals[static_cast<size_t>(f)])
		{
			session.AddRemoteInput(frame, theirs[static_cast<size_t>(frame)]);
		}
		if (f == frames) break;
		if (delivery.duplicates && f >= kHistory)
		{
			// A very late copy, which belongs in the slot that frame f uses now.
			session.AddRemoteInput(f - kHistory, theirs[static_cast<size_t>(f - kHistory)]);
		}
		if (!session.Advance(mine[static_cast<size_t>(f)]))
		{
			Fail("Advance returned false, but it did not have to wait", local, frames);
			return;
		}
		if (session.Current().frame != f + 1)
		{
			Fail("Advance must move exactly one frame forward", local, frames);
			return;
		}
	}
	session.Synchronize();
	Compare(session.Current(), r.states[static_cast<size_t>(frames)], local, frames);
}

void PlayAll(const Delivery& delivery)
{
	for (int32_t mash = 0; mash < 2; ++mash)
	{
		const Recording r = Record(kLongMatch, mash != 0, 7);
		for (int32_t frames = 1; frames <= kLength; ++frames)
		{
			for (int32_t local = 0; local < 2; ++local) Play(r, local, frames, delivery, static_cast<uint32_t>(frames));
		}
		for (int32_t local = 0; local < 2; ++local) Play(r, local, kLongMatch, delivery, 99);
	}
}

void TestNoDelay() { PlayAll({0, 0, false}); }
void TestOpponentAhead() { PlayAll({-8, -8, false}); }
void TestFixedDelay()
{
	for (int32_t delay = 1; delay <= kMaxPrediction; ++delay) PlayAll({delay, delay, false});
}
void TestMixedDelay() { PlayAll({-4, kMaxPrediction, true}); }

// With no news from the opponent, it plays kMaxPrediction frames and then waits.
void TestWaiting()
{
	const Recording r = Record(kLength, true, 7);
	for (int32_t local = 0; local < 2; ++local)
	{
		Session session(r.params, local);
		int32_t played = 0;
		while (played < kLength && session.Advance(r.inputs[local][static_cast<size_t>(played)])) ++played;
		if (played != kMaxPrediction)
		{
			Fail("it must play exactly kMaxPrediction frames without the opponent, then wait", local, played);
			continue;
		}
		const uint32_t before = Checksum(session.Current());
		if (session.Advance(InLight) || Checksum(session.Current()) != before)
		{
			Fail("waiting must not change the fight", local, played);
		}
		// Each input that arrives allows one more frame.
		for (int32_t f = 0; played < kLength; ++f)
		{
			session.AddRemoteInput(f, r.inputs[1 - local][static_cast<size_t>(f)]);
			if (!session.Advance(r.inputs[local][static_cast<size_t>(played)]))
			{
				Fail("it must go on once an input arrives", local, played);
				break;
			}
			++played;
			if (played < kLength && session.Advance(InLight))
			{
				Fail("it must wait again after one frame", local, played);
				break;
			}
		}
		for (int32_t f = kLength - kMaxPrediction; f < kLength; ++f)
		{
			session.AddRemoteInput(f, r.inputs[1 - local][static_cast<size_t>(f)]);
		}
		session.Synchronize();
		Compare(session.Current(), r.states.back(), local, kLength);
	}
}

void Run(const char* name, void (*test)())
{
	std::printf("%s\n", name);
	failuresHere = 0;
	test();
	std::printf(failuresHere == 0 ? "  ok\n" : "  %d failed\n", failuresHere);
}
} // namespace

int main()
{
	Run("1. Inputs arrive in time", TestNoDelay);
	Run("2. The opponent is 8 frames ahead", TestOpponentAhead);
	Run("3. Inputs arrive 1 to 8 frames late", TestFixedDelay);
	Run("4. Inputs arrive late, twice and out of order", TestMixedDelay);
	Run("5. Waiting for the opponent", TestWaiting);
	std::printf("%d failure(s)\n", failures);
	return failures == 0 ? 0 : 1;
}
