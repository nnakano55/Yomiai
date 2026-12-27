#include "DuelRollback.h"
#include "DuelSim.h"
#include <ios>
#include <utility>

// Fill in the TODOs in this order. Tests/RollbackTests.cpp runs in the same order.
//   1. PlayFrame, then Advance without the waiting part
//   2. AddRemoteInput and PredictRemote
//   3. Synchronize
//   4. The waiting part of Advance

namespace duel
{
Session::Session(const Params& matchParams, int32_t localIndex)
	: params(matchParams), local(localIndex), current(MakeState(matchParams))
{
}

// Plays current.frame. Both Advance and Synchronize use this, so new and replayed frames work the same.
void Session::PlayFrame()
{
	// TODO:
	// - Save `current` in its slot. Do it before stepping.
	// - Take the local input for this frame from localInputs.
	// - Take the remote input from remoteInputs if the real one is there (check the slot's frame number).
	//   Otherwise ask PredictRemote.
	// - Remember the remote input you used in usedRemote.
	// - Step, with the two inputs in the right order: player 0 always comes first. `local` says who you are.
	//   Both computers must call Step with the same order.
	int32_t frame = current.frame;
	saved[frame] = std::move(current);
	if (remoteInputs[frame].input != 0) {
		localInputs[frame].input = remoteInputs[frame].input;
		usedRemote[frame].input = remoteInputs[frame].input;
	}
	else {
		localInputs[frame].input = PredictRemote(frame);
	}
}

// The guess for a frame whose real input has not arrived.
Input Session::PredictRemote(int32_t frame) const
{
	// TODO: repeat the input of lastConfirmed. Before anything has arrived, guess no buttons.
	// `frame` is not needed for that. It is here for smarter guesses later.
	(void)frame;

	// this for now
	return lastConfirmed;
}

void Session::AddRemoteInput(int32_t frame, Input input)
{
	// TODO:
	// - Ignore a frame that is already confirmed. A late duplicate must not overwrite a newer slot.
	// - Store the input in remoteInputs, with its frame number.
	// - Move lastConfirmed forward while the next frame's input is there. After a gap is filled, this can
	//   be several frames at once.
	// - If this frame was already played, compare with usedRemote. On a difference, lower firstWrong to
	//   this frame, unless an earlier one is already wrong.
	// Do not replay here: several inputs can arrive at once, and one replay should fix them all.
	(void)frame;
	(void)input;
}

void Session::Synchronize()
{
	// TODO:
	// - Nothing to do if firstWrong is -1.
	// - Remember which frame you are on, load the state saved for firstWrong, and call PlayFrame until you
	//   are back on that frame. PlayFrame saves the corrected states and guesses again on the way.
	// - Clear firstWrong.
}

bool Session::Advance(Input localInput)
{
	Synchronize();

	// TODO:
	// - Return false if playing this frame would go more than kMaxPrediction frames past lastConfirmed.
	//   Do it before storing the local input, so a frame that was not played leaves no trace.
	// - Store the local input for this frame, with its frame number.
	// - PlayFrame, and return true.
	(void)localInput;
	return false;
}
} // namespace duel
