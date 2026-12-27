#pragma once

#include "DuelSim.h"

// The simplest way to play online: a frame waits until both players' real inputs are here.
//
// It has the same functions as duel::Session in DuelRollback.h, so the two can replace each other in
// DuelOnline.h. It never guesses, so a late input freezes the fight for both players.

namespace duel
{
class DUELSIM_API LockstepSession
{
public:
	LockstepSession(const Params& matchParams, int32_t localIndex);

	void AddRemoteInput(int32_t frame, Input input);

	// Plays one frame. Returns false, and plays nothing, while the opponent's input is missing.
	bool Advance(Input localInput);

	const State& Current() const { return current; }

private:
	static constexpr int32_t kSlots = 128;

	struct InputSlot
	{
		int32_t frame = -1;
		Input input = 0;
	};

	Params params;
	int32_t local;
	State current;
	InputSlot remoteInputs[kSlots]; // Frame f lives in slot f % kSlots.
};
} // namespace duel
