#include "DuelOnline.h"

namespace duel
{
OnlineMatch::OnlineMatch(const Params& matchParams, int32_t localIndex, int32_t inputDelay, int32_t firstTo)
	: params(matchParams), local(localIndex), delay(inputDelay), winsNeeded(firstTo), nextInputFrame(inputDelay),
	  session(matchParams, localIndex), confirmed(MakeState(matchParams))
{
	// Nobody can have pressed anything for the first frames.
	for (int32_t frame = 0; frame < delay; ++frame)
	{
		inputs[local][frame] = {frame, 0};
		AddRemoteInput(frame, 0);
	}
}

bool OnlineMatch::NeedsInput() const
{
	return nextInputFrame <= session.Current().frame + delay;
}

void OnlineMatch::SetInput(Input input)
{
	inputs[local][nextInputFrame % kSlots] = {nextInputFrame, input};
	++nextInputFrame;
}

void OnlineMatch::AddRemoteInput(int32_t frame, Input input)
{
	// Past frames are settled, and far future ones would overwrite slots still in use.
	if (frame < confirmed.frame || frame >= confirmed.frame + kSlots)
	{
		return;
	}
	InputSlot& slot = inputs[1 - local][frame % kSlots];
	if (slot.frame != frame)
	{
		slot = {frame, input};
		session.AddRemoteInput(frame, input);
	}
	while (inputs[1 - local][nextRemoteFrame % kSlots].frame == nextRemoteFrame)
	{
		++nextRemoteFrame;
	}
}

bool OnlineMatch::Advance()
{
	const int32_t frame = session.Current().frame;
	const InputSlot& mine = inputs[local][frame % kSlots];
	return mine.frame == frame && session.Advance(mine.input);
}

bool OnlineMatch::StepConfirmed()
{
	const int32_t frame = confirmed.frame;
	const InputSlot& first = inputs[0][frame % kSlots];
	const InputSlot& second = inputs[1][frame % kSlots];
	// Never ahead of what is on screen.
	if (IsOver() || frame >= session.Current().frame || first.frame != frame || second.frame != frame)
	{
		return false;
	}
	Step(confirmed, params, first.input, second.input);
	return true;
}

bool OnlineMatch::IsOver() const
{
	// Let the knockout play out. At 0 the next round would start.
	return confirmed.roundOver <= 1 && (confirmed.wins[0] >= winsNeeded || confirmed.wins[1] >= winsNeeded);
}

uint32_t Fingerprint(const Params& params)
{
	State state = MakeState(params);
	uint32_t random = 2463534242u;
	Input held[2] = {0, 0};
	for (int32_t frame = 0; frame < 6000; ++frame)
	{
		for (Input& input : held)
		{
			random ^= random << 13;
			random ^= random >> 17;
			random ^= random << 5;
			if (random % 8 == 0)
			{
				input = static_cast<Input>((random >> 8) & 1023);
			}
		}
		Step(state, params, held[0], held[1]);
	}
	return Checksum(state);
}
} // namespace duel
