#pragma once

#include "DuelSim.h"

// Keeps both games on the same frame at the same moment, so that both players guess equally often.
//
// One game always starts a little earlier or runs a little faster. Without this, that player would guess
// far more than the other, and stutter once it is kMaxPrediction frames past the opponent's inputs.
//
// The game that is ahead stands still for one frame now and then until the other has caught up. The one
// behind does nothing: it cannot play faster, and if both moved they would overshoot.
//
// This decides only when a frame is played, never what happens in it. So it may use fractions and the clock,
// which the fight itself must not.

namespace duel
{
class DUELSIM_API TimeSync
{
public:
	// Call before each frame, with how many frames this game is ahead now. True = do not play this time.
	bool ShouldHold(double framesAhead);

	// The frame was not played for another reason, so the opponent came one frame closer.
	void OnWaited();

	// The opponent has been silent for too long to tell where it is. Starts measuring again.
	void Forget() { samples = 0; average = 0.0; }

	// How many frames this game is ahead, averaged. Below 0 = behind.
	double FramesAhead() const { return average; }
	// Frames held since the match began.
	int32_t Held() const { return held; }

private:
	double average = 0.0;
	int32_t samples = 0;
	int32_t sinceHold = 0;
	int32_t held = 0;
};
} // namespace duel
