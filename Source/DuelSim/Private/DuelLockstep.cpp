#include "DuelLockstep.h"

namespace duel
{
LockstepSession::LockstepSession(const Params& matchParams, int32_t localIndex)
	: params(matchParams), local(localIndex), current(MakeState(matchParams))
{
}

void LockstepSession::AddRemoteInput(int32_t frame, Input input)
{
	if (frame >= current.frame && frame < current.frame + kSlots)
	{
		remoteInputs[frame % kSlots] = {frame, input};
	}
}

bool LockstepSession::Advance(Input localInput)
{
	const InputSlot& remote = remoteInputs[current.frame % kSlots];
	if (remote.frame != current.frame)
	{
		return false;
	}
	Step(current, params, local == 0 ? localInput : remote.input, local == 0 ? remote.input : localInput);
	return true;
}
} // namespace duel
