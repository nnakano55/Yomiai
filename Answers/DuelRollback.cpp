// SPOILER: a finished version of Source/DuelSim/Private/DuelRollback.cpp, to compare with your own.
//
// Nothing builds this file: Unreal only looks in Source/, and Tests/CMakeLists.txt does not name it.
// To run the rollback tests on this version instead of yours, from the project folder:
//   c++ -std=c++20 -O2 -ISource/DuelSim/Public -o /tmp/rollback_answer Tests/RollbackTests.cpp Answers/DuelRollback.cpp Source/DuelSim/Private/{DuelSim,DuelCpu}.cpp && /tmp/rollback_answer
//
// Yours does not have to look like this. If it passes the tests, it is right too.

#include "DuelRollback.h"

namespace duel
{
Session::Session(const Params& matchParams, int32_t localIndex)
	: params(matchParams), local(localIndex), current(MakeState(matchParams))
{
}

void Session::PlayFrame()
{
	const int32_t frame = current.frame;
	const int32_t slot = frame % kHistory;

	// This also runs while replaying, and it has to: the old saved states after a wrong guess are wrong too,
	// and the next rollback may need to load one of them.
	saved[slot] = current;

	// The slot can still hold the input of 64 frames ago, so check whose it is before using it.
	const bool isReal = remoteInputs[slot].frame == frame;
	const Input remote = isReal ? remoteInputs[slot].input : PredictRemote(frame);

	// A replay overwrites the old guess. Otherwise the real input would be compared with a guess that is
	// no longer part of the fight.
	usedRemote[slot] = {frame, remote};

	// Advance stored the local input before the first time this frame was played.
	const Input mine = localInputs[slot].input;
	if (local == 0)
	{
		Step(current, params, mine, remote);
	}
	else
	{
		Step(current, params, remote, mine);
	}
}

// People hold buttons for many frames, so "the same as before" is right most of the time.
// It is wrong exactly when a button goes down or up.
Input Session::PredictRemote(int32_t frame) const
{
	(void)frame;
	return lastConfirmed < 0 ? Input{0} : remoteInputs[lastConfirmed % kHistory].input;
}

void Session::AddRemoteInput(int32_t frame, Input input)
{
	// A duplicate. A very late one would also land in a slot that a newer frame uses by now.
	if (frame <= lastConfirmed)
	{
		return;
	}
	remoteInputs[frame % kHistory] = {frame, input};

	// A loop, because this input may fill a gap in front of others that came early.
	while (remoteInputs[(lastConfirmed + 1) % kHistory].frame == lastConfirmed + 1)
	{
		++lastConfirmed;
	}

	// Frames from current.frame on have not been played, so there is no guess to check yet.
	const bool wasPlayed = frame < current.frame;
	if (wasPlayed && usedRemote[frame % kHistory].input != input)
	{
		// Keep the earliest: replaying from there also corrects every later frame.
		firstWrong = firstWrong < 0 || frame < firstWrong ? frame : firstWrong;
	}
}

void Session::Synchronize()
{
	if (firstWrong < 0)
	{
		return;
	}
	// Loading the state also sets current.frame back, so remember where to stop.
	const int32_t present = current.frame;
	current = saved[firstWrong % kHistory];
	while (current.frame < present)
	{
		PlayFrame();
	}
	firstWrong = -1;
}

bool Session::Advance(Input localInput)
{
	// First, so that the new frame starts from a corrected present.
	Synchronize();

	const int32_t frame = current.frame;
	if (frame - lastConfirmed > kMaxPrediction)
	{
		return false;
	}
	localInputs[frame % kHistory] = {frame, localInput};
	PlayFrame();
	return true;
}
} // namespace duel
