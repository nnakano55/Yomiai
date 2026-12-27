#pragma once

#include "DuelLockstep.h"
#include "DuelRollback.h"
#include "DuelSim.h"

// One online match, from its first frame to its last. It knows nothing about the network or Unreal.

namespace duel
{
// The session that plays the frames.
// To go back to waiting for every input: write `using MatchSession = LockstepSession;`, and set
// kFixedInputDelay to -1.
using MatchSession = Session;

// Frames between a press and its effect, the same for both players. -1 = choose from the ping, which
// lockstep needs to run smoothly.
constexpr int32_t kFixedInputDelay = 2;
static_assert(kFixedInputDelay < kOpeningFrames, "A roll button held at the start of a match would come too late to dash");
constexpr int32_t kMaxInputDelay = 15;

class DUELSIM_API OnlineMatch
{
public:
	OnlineMatch(const Params& matchParams, int32_t localIndex, int32_t inputDelay, int32_t firstTo);

	// Each frame takes one local input, even if the frame then has to wait and be tried again.
	bool NeedsInput() const;
	void SetInput(Input input);
	// The input just set, on the frame that both players must use it for. Send exactly this.
	int32_t LastInputFrame() const { return nextInputFrame - 1; }

	// The opponent's real input. It can arrive twice or out of order.
	void AddRemoteInput(int32_t frame, Input input);
	// Every input of the opponent before this frame has arrived.
	int32_t NextRemoteFrame() const { return nextRemoteFrame; }

	// Plays one frame. False = waiting for the opponent.
	bool Advance();

	// What to draw. With rollback, this can still be wrong and be corrected later.
	const State& Current() const { return session.Current(); }

	// A second copy of the fight that only plays frames whose inputs are all real, so it never goes back.
	// Read anything that must be counted once from here: callouts, checksums and the end of the match.
	// Steps it by one frame. False = nothing new is certain.
	bool StepConfirmed();
	const State& Confirmed() const { return confirmed; }

	bool IsOver() const;
	int32_t Winner() const { return confirmed.wins[0] >= confirmed.wins[1] ? 0 : 1; }
	int32_t LocalIndex() const { return local; }
	const Params& MatchParams() const { return params; }

private:
	static constexpr int32_t kSlots = 128;

	struct InputSlot
	{
		int32_t frame = -1;
		Input input = 0;
	};

	Params params; // A copy: tuning changes wait until the next match.
	int32_t local;
	int32_t delay;
	int32_t winsNeeded;
	int32_t nextInputFrame;
	int32_t nextRemoteFrame = 0;
	MatchSession session;
	State confirmed;
	InputSlot inputs[2][kSlots];
};

// Plays scripted buttons with these numbers and returns the final checksum. Two games that disagree here
// have different rules or tuning and would drift apart.
DUELSIM_API uint32_t Fingerprint(const Params& params);
} // namespace duel
