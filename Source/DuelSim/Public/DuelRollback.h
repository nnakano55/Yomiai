#pragma once

#include "DuelSim.h"

// Runs one player's copy of an online fight.
//
// Your own input is always known, but the opponent's arrives late. The session guesses it, plays on, and
// when the real one turns out different, goes back to that frame and plays forward again.
//
// It knows nothing about the network or Unreal. Whoever owns it delivers the opponent's inputs.
//
// Frame numbers: the inputs of frame f turn the state of frame f into the state of frame f + 1.
// State::frame already counts this way, so current.frame is the next frame to play.

namespace duel
{
// How far to play past the last confirmed input before waiting.
constexpr int32_t kMaxPrediction = 8;

// How many frames to remember. Frame f lives in slot f % kHistory, over the frame that was there before.
// Must stay well above 2 * kMaxPrediction, because the opponent can also be ahead of you.
constexpr int32_t kHistory = 64;

class DUELSIM_API Session
{
public:
	// `localIndex` is 0 or 1: which fighter this computer controls.
	Session(const Params& matchParams, int32_t localIndex);

	// The opponent's real input for a frame. It can be for a frame already played or one still to come.
	// Over UDP, it can also arrive twice or out of order.
	void AddRemoteInput(int32_t frame, Input input);

	// Plays one frame. Returns false, and plays nothing, when it has to wait for the opponent.
	// Then call it again later with a fresh local input.
	bool Advance(Input localInput);

	// Corrects the past, if a wrong guess has been found. Advance calls this first.
	// It never moves on to a new frame.
	void Synchronize();

	const State& Current() const { return current; }

private:
	Input PredictRemote(int32_t frame) const;
	void PlayFrame();

	// One remembered input. `frame` says which frame the slot holds now. -1 = nothing yet.
	struct InputSlot
	{
		int32_t frame = -1;
		Input input = 0;
	};

	Params params; // A copy, so the numbers cannot change during a match.
	int32_t local;
	State current;

	State saved[kHistory] = {};     // The state before each frame was played.
	InputSlot localInputs[kHistory];
	InputSlot remoteInputs[kHistory]; // Only real ones.
	InputSlot usedRemote[kHistory];   // What was played for the opponent, real or guessed.

	int32_t lastConfirmed = -1; // Every remote input up to and including this frame has arrived.
	int32_t firstWrong = -1;    // The earliest frame played with a wrong guess. -1 = none.
};
} // namespace duel
