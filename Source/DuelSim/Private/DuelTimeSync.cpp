#include "DuelTimeSync.h"

namespace duel
{
namespace
{
// One measurement is off by a frame or more when the ping jumps around, so average about a second of them.
constexpr int32_t kAverageOver = 60;
// Do not trust the average before it has this many.
constexpr int32_t kMinSamples = 20;
// Holding moves this game back by exactly 1 frame. Doing that when less than 1 ahead could put it behind by
// more than it was ahead, and then the two games would take turns holding forever.
constexpr double kHoldFrom = 1.0;
// Spreads the holds out. A lead of 6 frames is gone after about a second and a half, at most 8% slower.
constexpr int32_t kFramesBetweenHolds = 12;
} // namespace

bool TimeSync::ShouldHold(double framesAhead)
{
	// A plain average at first, and later one in which old measurements fade out.
	samples = samples < kAverageOver ? samples + 1 : kAverageOver;
	average += (framesAhead - average) / samples;

	++sinceHold;
	if (samples < kMinSamples || sinceHold <= kFramesBetweenHolds || average < kHoldFrom)
	{
		return false;
	}
	sinceHold = 0;
	++held;
	OnWaited();
	return true;
}

void TimeSync::OnWaited()
{
	// The old measurements were made before this wait. Without moving them too, the average would take a
	// second to notice, and this game would hold too often.
	if (samples > 0)
	{
		average -= 1.0;
	}
}
} // namespace duel
