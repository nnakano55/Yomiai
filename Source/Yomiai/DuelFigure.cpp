#include "DuelFigure.h"

#include <algorithm>
#include <cmath>

namespace duelfigure
{
// Joints in centimeters from the point between the feet. x is forward, y is up.
// Angles are in degrees: 0 points forward, 90 up, 180 back.
struct Pose
{
	Vec hip, chest, head;
	Vec swordHand;
	float swordAngle;
	Vec shieldHand;
	float shieldAngle; // The direction the shield faces.
	Vec frontFoot, backFoot;
	float headAngle = 0.0f; // Above 0 looks up.
};

//                          hip         chest       head        sword hand, angle    shield hand, angle  front foot  back foot   head angle
const Pose Stand        = {{0, 88},    {4, 134},   {10, 161},  {16, 92},    38,     {34, 108},  0,      {22, 0},    {-24, 0}};
const Pose Guard        = {{-6, 80},   {0, 126},   {5, 152},   {-26, 92},   120,    {42, 116},  0,      {28, 0},    {-32, 0}};
const Pose GuardHit     = {{-20, 72},  {-22, 116}, {-14, 141}, {-54, 84},   150,    {20, 122},  20,     {24, 0},    {-54, 0},   -10};
const Pose GuardOpen    = {{-10, 62},  {-4, 104},  {14, 124},  {38, 60},    -70,    {-58, 96},  170,    {26, 0},    {-38, 0},   -45};
const Pose Hurt         = {{10, 78},   {-18, 118}, {-42, 136}, {34, 128},   75,     {26, 158},  60,     {36, 6},    {-22, 0},   55};
const Pose Pierced      = {{18, 82},   {12, 128},  {-6, 151},  {48, 142},   60,     {40, 100},  -20,    {30, 0},    {-6, 0},    60};

const Pose LightBack    = {{-12, 78},  {-16, 123}, {-6, 150},  {-60, 104},  170,    {36, 118},  0,      {34, 0},    {-38, 0}};
const Pose LightHit     = {{20, 72},   {36, 114},  {49, 139},  {84, 84},    0,      {-20, 104}, 180,    {52, 0},    {-46, 0}};
const Pose LightDone    = {{18, 66},   {42, 100},  {58, 120},  {70, 42},    -28,    {4, 70},    150,    {52, 0},    {-46, 0},   -25};
const Pose LightPulled  = {{4, 66},    {14, 106},  {27, 129},  {26, 70},    -48,    {20, 88},   60,     {44, 0},    {-42, 0},   -20};
const Pose HeavyBack    = {{-14, 82},  {-20, 130}, {-10, 157}, {-42, 176},  140,    {30, 124},  0,      {36, 0},    {-36, 0},   10};
const Pose HeavyHit     = {{26, 62},   {48, 100},  {63, 123},  {88, 66},    -5,     {78, 74},   20,     {58, 0},    {-50, 0},   -10};
const Pose HeavyDone    = {{24, 56},   {54, 84},   {74, 98},   {78, 26},    -14,    {70, 40},   20,     {58, 0},    {-50, 0},   -40};
const Pose HeavyPulled  = {{8, 60},    {26, 95},   {41, 115},  {36, 48},    -24,    {30, 66},   20,     {50, 0},    {-46, 0},   -30};
const Pose UpBack       = {{-8, 60},   {-6, 104},  {8, 129},   {-50, 56},   205,    {42, 98},   20,     {30, 0},    {-38, 0},   35};
const Pose UpHit        = {{6, 92},    {8, 139},   {2, 167},   {34, 190},   60,     {-26, 100}, 180,    {24, 0},    {-26, 0},   40};
const Pose UpDone       = {{2, 86},    {-4, 132},  {-8, 159},  {-44, 158},  150,    {-26, 96},  180,    {24, 0},    {-26, 0},   30};
const Pose StabBack     = {{-8, 78},   {-6, 124},  {6, 150},   {-52, 112},  5,      {52, 126},  0,      {34, 0},    {-36, 0}};
const Pose StabHit      = {{22, 74},   {36, 118},  {50, 142},  {92, 110},   0,      {-16, 100}, 180,    {52, 0},    {-46, 0}};

// A riposte: coil, run them through, lean into it, lift them, kick them off the blade, flick it clean.
const Pose RiposteBack  = {{-20, 64},  {-22, 106}, {-8, 131},  {-62, 98},   6,      {48, 116},  0,      {34, 0},    {-54, 0},   -5};
const Pose RiposteHit   = {{16, 62},   {36, 100},  {48, 126},  {74, 94},    6,      {-34, 112}, 180,    {50, 0},    {-64, 0}};
const Pose RipostePress = {{24, 60},   {48, 96},   {62, 121},  {88, 92},    6,      {-34, 106}, 180,    {50, 0},    {-64, 0}};
const Pose RiposteLift  = {{10, 74},   {18, 120},  {28, 147},  {64, 122},   20,     {-34, 104}, 200,    {42, 0},    {-46, 0},   15};
const Pose RiposteKick  = {{0, 82},    {-22, 122}, {-20, 149}, {24, 128},   20,     {-58, 112}, 190,    {80, 102},  {-10, 0},   5};
const Pose RiposteDone  = {{0, 82},    {-2, 128},  {6, 155},   {38, 66},    -42,    {-34, 88},  190,    {30, 0},    {-38, 0},   -10};
// A backstab: seize them by the shoulder, coil, run them through, rip the sword out upward.
const Pose StabSeize    = {{4, 78},    {14, 122},  {24, 148},  {-34, 84},   20,     {62, 128},  0,      {40, 0},    {-38, 0}};
const Pose StabCoil     = {{-18, 70},  {-16, 114}, {-4, 140},  {-70, 104},  4,      {44, 128},  0,      {34, 0},    {-52, 0}};
const Pose StabThrough  = {{12, 66},   {28, 106},  {38, 132},  {62, 104},   6,      {58, 134},  0,      {44, 0},    {-62, 0}};
const Pose StabLift     = {{6, 78},    {12, 124},  {20, 151},  {54, 126},   16,     {52, 150},  0,      {36, 0},    {-44, 0},   15};
const Pose StabRip      = {{4, 88},    {0, 135},   {4, 162},   {30, 184},   76,     {-34, 112}, 190,    {30, 0},    {-34, 0},   30};
const Pose Seized       = {{12, 80},   {-2, 124},  {-16, 147}, {36, 120},   60,     {42, 92},   -20,    {26, 0},    {-10, 0},   40};
const Pose Skewered     = {{12, 82},   {8, 126},   {-8, 147},  {48, 148},   70,     {44, 104},  -20,    {14, 5},    {-16, 2},   60};
const Pose Flipping     = {{0, 60},    {4, 104},   {0, 131},   {42, 124},   60,     {40, 96},   0,      {34, 24},   {14, 10},   20};
const Pose Impaled      = {{-10, 84},  {14, 118},  {30, 128},  {40, 66},    -80,    {46, 78},   -60,    {14, 6},    {-14, 0},   -55};
const Pose Launched     = {{8, 64},    {-28, 58},  {-52, 50},  {10, 112},   100,    {-14, 116}, 70,     {74, 88},   {62, 62},   100};

// Out of a dash: a low running thrust, and a leap that comes down with both hands on the sword.
const Pose Run          = {{10, 80},   {34, 119},  {50, 143},  {-30, 84},   205,    {44, 104},  -10,    {0, 0},     {0, 0},     -5};
const Pose RunGuard     = {{8, 78},    {28, 118},  {40, 143},  {-32, 90},   200,    {60, 116},  0,      {0, 0},     {0, 0}};
const Pose RunBack      = {{4, 70},    {24, 108},  {40, 132},  {-44, 90},   8,      {54, 104},  0,      {40, 0},    {-44, 10}};
const Pose RunHit       = {{26, 56},   {58, 86},   {74, 107},  {106, 86},   0,      {4, 60},    160,    {64, 0},    {-66, 0},   -5};
const Pose RunDone      = {{24, 54},   {58, 78},   {76, 94},   {92, 34},    -20,    {20, 48},   120,    {62, 0},    {-60, 0},   -35};
const Pose LeapBack     = {{0, 108},   {-6, 154},  {8, 180},   {-30, 206},  150,    {-24, 198}, 60,     {30, 58},   {-28, 40},  -10};
const Pose LeapHit      = {{24, 52},   {50, 86},   {66, 107},  {86, 48},    -12,    {78, 58},   20,     {62, 0},    {-46, 0},   -20};
const Pose LeapDone     = {{22, 48},   {52, 74},   {70, 90},   {76, 22},    -12,    {68, 34},   20,     {60, 0},    {-46, 0},   -45};

// Crouching, and the low attacks: a thrust along the ground, and a wide sweep with both hands.
const Pose Low          = {{-6, 50},   {8, 90},    {22, 114},  {-22, 58},   12,     {42, 84},   0,      {32, 0},    {-36, 0}};
const Pose LowBack      = {{-8, 48},   {0, 88},    {14, 112},  {-48, 56},   8,      {46, 84},   0,      {34, 0},    {-42, 0}};
const Pose LowHit       = {{22, 44},   {52, 70},   {69, 90},   {98, 42},    0,      {4, 48},    160,    {64, 0},    {-64, 0}};
const Pose LowDone      = {{20, 44},   {48, 68},   {65, 85},   {82, 26},    -14,    {14, 46},   130,    {62, 0},    {-60, 0},   -20};
const Pose SweepBack    = {{-14, 46},  {-18, 86},  {-4, 110},  {-66, 60},   205,    {-50, 74},  60,     {36, 0},    {-46, 0}};
const Pose SweepHit     = {{26, 42},   {54, 66},   {71, 84},   {92, 36},    -2,     {80, 46},   20,     {68, 0},    {-60, 0},   -5};
const Pose SweepDone    = {{24, 42},   {54, 62},   {70, 78},   {70, 24},    -12,    {62, 36},   20,     {66, 0},    {-58, 0},   -30};
const Pose Crouch       = {{-8, 52},   {8, 92},    {22, 115},  {24, 58},    20,     {38, 74},   0,      {22, 0},    {-28, 0},   -15};
const Pose Rise         = {{0, 92},    {6, 138},   {14, 165},  {-22, 84},   200,    {34, 126},  20,     {16, 34},   {-14, 6},   15};
const Pose Drop         = {{0, 90},    {8, 134},   {18, 159},  {-26, 118},  150,    {38, 104},  0,      {20, 14},   {-22, 30},  -20};
const Pose AirBack      = {{-4, 92},   {-8, 138},  {4, 164},   {-36, 176},  140,    {26, 140},  20,     {24, 40},   {-20, 22},  -15};
const Pose AirHit       = {{4, 86},    {22, 126},  {38, 147},  {70, 84},    -20,    {-14, 116}, 150,    {-2, 26},   {-38, 34},  -25};
const Pose AirDone      = {{4, 86},    {22, 126},  {38, 147},  {46, 60},    -70,    {-14, 116}, 150,    {10, 14},   {-30, 28},  -30};
// A jump heavy: the sword goes all the way back over the head, and comes straight down in both hands.
const Pose DiveBack     = {{-10, 96},  {-20, 140}, {-10, 167}, {-46, 192},  195,    {-36, 186}, 60,     {30, 52},   {-22, 44},  15};
const Pose DiveHit      = {{2, 80},    {30, 112},  {48, 130},  {66, 58},    -52,    {58, 70},   -10,    {-14, 38},  {-46, 56},  -35};
const Pose DiveDone     = {{4, 78},    {30, 108},  {48, 124},  {52, 40},    -72,    {46, 54},   -20,    {4, 16},    {-38, 34},  -40};
const Pose Tumble       = {{0, 58},    {-38, 62},  {-64, 66},  {-30, 104},  110,    {-8, 100},  90,     {44, 88},   {52, 58},   80};
const Pose Lie          = {{4, 13},    {-42, 13},  {-70, 13},  {18, 6},     0,      {14, 20},   90,     {92, 3},    {86, 10},   90};

const Color BodyColors[2] = {{0.1f, 0.3f, 0.85f}, {0.9f, 0.4f, 0.05f}};
const Color ScarfColors[2] = {{0.5f, 0.85f, 1.0f}, {0.55f, 0.02f, 0.06f}};
const Color OutlineColor = {0.0f, 0.0f, 0.0f};
const Color ArmorColor = {1.0f, 0.3f, 0.02f};
const Color SafeColor = {0.8f, 0.85f, 0.95f};
const Color TiredColor = {0.1f, 0.11f, 0.13f};
const Color HurtColor = {0.75f, 0.03f, 0.05f};
const Color SkinColor = {0.8f, 0.5f, 0.32f};
const Color SteelColor = {0.55f, 0.58f, 0.65f};
const Color ShieldColor = {0.3f, 0.33f, 0.4f};
const Color WindUpColor = {1.0f, 0.62f, 0.05f};
const Color WhiteColor = {1.0f, 1.0f, 1.0f};
const Color TrailColor = {0.42f, 0.45f, 0.55f};
const Color GlowColor = {1.0f, 0.04f, 0.06f};      // Around the blade of a finisher.
const Color FlashColor = {0.8f, 0.015f, 0.03f};    // The background as a finisher lands.
const Color FinisherDarkness = {0.05f, 0.002f, 0.006f};
const Color DustColor = {0.16f, 0.17f, 0.2f};

constexpr float Pi = 3.14159265f;
constexpr float SwordLength = 105.0f;

// Ripostes and backstabs, from the blow until the attacker can act, as parts of that time. A longer
// Recovery plays a riposte slower, and more Critical Frames a backstab.
struct FinisherTimes
{
	float hold;    // The sword stays in until here. Then they are lifted.
	float lifted;
	float release; // The victim comes off the sword.
	float land;
};
constexpr FinisherTimes RiposteTimes = {0.44f, 0.54f, 0.58f, 0.8f};
constexpr FinisherTimes BackstabTimes = {0.06f, 0.29f, 0.36f, 0.72f};
constexpr int ArmorHitFrames = 26;       // How long armor that took a hit glows.
constexpr int FlashFrames = 4;           // Black figures on red as it lands.
constexpr float RiposteDistance = 120.0f; // Between the two fighters while the sword is in.
constexpr float BackstabDistance = 88.0f;
constexpr float ImpaledHeight = 38.0f;

float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
float Mix(float a, float b, float t) { return a + (b - a) * t; }
Vec Mix(Vec a, Vec b, float t) { return {Mix(a.x, b.x, t), Mix(a.y, b.y, t)}; }
Color Mix(Color a, Color b, float t) { return {Mix(a.r, b.r, t), Mix(a.g, b.g, t), Mix(a.b, b.b, t)}; }
Vec Along(Vec from, float degrees, float length)
{
	return {from.x + std::cos(degrees * Pi / 180.0f) * length, from.y + std::sin(degrees * Pi / 180.0f) * length};
}
// How far `frame` is through `frames`, from 0 to 1.
float Progress(int frame, float frames) { return frames <= 0.0f ? 1.0f : Clamp01(static_cast<float>(frame) / frames); }
// Fast at first, then settles.
float Settle(float t) { return 1.0f - (1.0f - t) * (1.0f - t); }

Pose Mix(const Pose& a, const Pose& b, float t)
{
	Pose p;
	p.hip = Mix(a.hip, b.hip, t);
	p.chest = Mix(a.chest, b.chest, t);
	p.head = Mix(a.head, b.head, t);
	p.swordHand = Mix(a.swordHand, b.swordHand, t);
	p.swordAngle = Mix(a.swordAngle, b.swordAngle, t);
	p.shieldHand = Mix(a.shieldHand, b.shieldHand, t);
	p.shieldAngle = Mix(a.shieldAngle, b.shieldAngle, t);
	p.frontFoot = Mix(a.frontFoot, b.frontFoot, t);
	p.backFoot = Mix(a.backFoot, b.backFoot, t);
	p.headAngle = Mix(a.headAngle, b.headAngle, t);
	return p;
}

float Smooth(float t) { return t * t * (3.0f - 2.0f * t); }
// How far `t` is from `from` to `to`, from 0 to 1.
float Between(float from, float to, float t) { return Clamp01((t - from) / (to - from)); }
// Always the same scatter, from 0 to 1.
float Scatter(int i) { return static_cast<float>((i * 7919 + 37) % 101) / 100.0f; }

bool IsHeavy(const duel::Fighter& f) { return f.action == duel::Action::Heavy || f.action == duel::Action::HeavyCharge; }
bool IsAirborneAttack(const duel::Fighter& f) { return f.action == duel::Action::AirLight || f.action == duel::Action::AirHeavy; }

Swing GetSwing(const duel::Fighter& f, const duel::Params& params)
{
	if (f.action == duel::Action::HeavyCharge)
	{
		return {Phase::Startup, f.frame, 0};
	}
	if (f.action == duel::Action::Critical)
	{
		const int blow = params.backstab.criticalDamageFrame;
		return f.hasHit ? Swing{Phase::Recovery, f.frame - blow, f.duration - blow} : Swing{Phase::Startup, f.frame, blow};
	}
	const duel::AttackParams* attack = duel::FindAttack(params, f.action);
	if (attack == nullptr)
	{
		return {};
	}
	if (f.frame < attack->startup)
	{
		return {Phase::Startup, f.frame, attack->startup};
	}
	const int over = attack->startup + attack->active;
	if (f.frame < over)
	{
		return {Phase::Active, f.frame - attack->startup, attack->active};
	}
	return {Phase::Recovery, f.frame - over, f.duration > 0 ? f.duration - over : 0};
}

struct SwingPoses { const Pose& back; const Pose& hit; const Pose& done; };
SwingPoses GetSwingPoses(const duel::Fighter& f)
{
	if (f.action == duel::Action::AirHeavy) return {DiveBack, DiveHit, DiveDone};
	if (IsAirborneAttack(f)) return {AirBack, AirHit, AirDone};
	if (f.aim) return {UpBack, UpHit, UpDone};
	if (IsHeavy(f)) return {HeavyBack, HeavyHit, HeavyDone};
	if (f.action == duel::Action::DashLight) return {RunBack, RunHit, RunDone};
	if (f.action == duel::Action::DashHeavy) return {LeapBack, LeapHit, LeapDone};
	if (f.action == duel::Action::RollLight) return {LowBack, LowHit, LowDone};
	if (f.action == duel::Action::RollHeavy) return {SweepBack, SweepHit, SweepDone};
	if (f.action == duel::Action::Light) return {LightBack, LightHit, LightDone};
	return {StabBack, StabHit, LightDone};
}

Pose SwingPose(const duel::Fighter& f, const duel::Params& params, const Swing& swing)
{
	const SwingPoses poses = GetSwingPoses(f);
	const bool ran = f.action == duel::Action::DashLight || f.action == duel::Action::DashHeavy;
	const Pose& rest = f.y > 0 ? Rise : ran ? Run : duel::IsLow(f.action) ? Low : Stand;
	switch (swing.phase)
	{
	case Phase::Startup:
	{
		// Pulls back early and holds it there, so the wind-up is easy to see.
		if (f.action == duel::Action::HeavyCharge)
		{
			Pose p = Mix(rest, poses.back, Settle(Progress(f.frame, 9.0f)));
			// Sinks deeper as it charges.
			const float charge = static_cast<float>(duel::ChargePercent(f, params)) / 100.0f;
			p.hip.y -= 16.0f * charge;
			p.chest = {p.chest.x - 6.0f * charge, p.chest.y - 16.0f * charge};
			p.head = {p.head.x - 6.0f * charge, p.head.y - 16.0f * charge};
			p.swordHand.y -= 12.0f * charge;
			p.shieldHand.y -= 12.0f * charge;
			return p;
		}
		const float length = static_cast<float>(swing.length);
		// A released heavy is wound up already.
		const float back = f.action == duel::Action::Heavy ? 1.0f : Settle(Progress(swing.done, length * 0.45f));
		const float left = length - static_cast<float>(swing.done);
		const float launch = left <= 3.0f ? (4.0f - left) * 0.1f : 0.0f;
		return Mix(Mix(rest, poses.back, back), poses.hit, launch);
	}
	case Phase::Active:
		return poses.hit;
	case Phase::Recovery:
	{
		// Stays down for most of it, then gets back up just before it can act.
		Pose down = Mix(poses.hit, poses.done, Settle(Progress(swing.done, 5.0f)));
		const duel::WhiffParams* whiff = duel::FindWhiff(params, f.action);
		if (whiff != nullptr && !f.aim)
		{
			// Pulls the arm in when it can no longer be hit, and stays low.
			down = Mix(down, IsHeavy(f) || f.action == duel::Action::DashHeavy || f.action == duel::Action::RollHeavy ? HeavyPulled : LightPulled, Smooth(Progress(swing.done - whiff->armLinger, 8.0f)));
		}
		const float all = static_cast<float>(swing.length);
		const bool staysLow = duel::IsLow(f.action) && (f.lastInput & duel::InDown);
		return swing.length > 0 ? Mix(down, staysLow ? Low : Stand, Clamp01((static_cast<float>(swing.done) - all * 0.7f) / (all * 0.3f))) : down;
	}
	default:
		return rest;
	}
}

// Recoils at once, and straightens up as the stun runs out.
Pose Stunned(const Pose& hit, const Pose& after, const duel::Fighter& f)
{
	const float t = Progress(f.frame, static_cast<float>(f.duration));
	Pose p = Mix(hit, after, Clamp01((t - 0.55f) / 0.45f));
	const float shake = f.frame < 8 ? (f.frame % 4 < 2 ? 4.0f : -4.0f) * (1.0f - static_cast<float>(f.frame) / 8.0f) : 0.0f;
	for (Vec* joint : {&p.hip, &p.chest, &p.head, &p.swordHand, &p.shieldHand})
	{
		joint->x += shake;
	}
	return p;
}

// Moves the feet of a pose while a direction is held.
Pose Walk(Pose p, const duel::Fighter& f, float stride, float lift = 9.0f)
{
	const bool left = (f.lastInput & duel::InLeft) != 0;
	const bool right = (f.lastInput & duel::InRight) != 0;
	if (left == right)
	{
		return p;
	}
	// The steps follow the distance walked, so the feet do not slide.
	const float step = static_cast<float>(f.x * f.facing) / static_cast<float>(duel::kUnitsPerCm) / (4.0f * stride) * 2.0f * Pi;
	p.frontFoot = {stride * std::sin(step), lift * std::fmax(0.0f, std::cos(step))};
	p.backFoot = {-stride * std::sin(step), lift * std::fmax(0.0f, -std::cos(step))};
	return p;
}

Pose GetPose(const duel::Fighter& f, const duel::Params& params)
{
	const Swing swing = GetSwing(f, params);
	if (swing.phase != Phase::None)
	{
		return SwingPose(f, params, swing);
	}
	switch (f.action)
	{
	case duel::Action::Free: return Walk(Stand, f, 26.0f);
	case duel::Action::Dash: return Walk(Mix(Stand, duel::IsGuarding(f) ? RunGuard : Run, Settle(Progress(f.frame + 1, 5.0f))), f, 48.0f, 26.0f);
	case duel::Action::Block: return Walk(Mix(Stand, Guard, Settle(Progress(f.frame, 4.0f))), f, 20.0f);
	case duel::Action::Crouch: return Walk(Mix(Stand, Low, Settle(Progress(f.frame + 1, 5.0f))), f, 18.0f, 7.0f);
	case duel::Action::BlockStun: return Stunned(GuardHit, Guard, f);
	case duel::Action::HitStun: return Stunned(Hurt, Stand, f);
	case duel::Action::GuardBroken: return Stunned(GuardOpen, Stand, f);
	case duel::Action::CriticalHit: return Stunned(Pierced, Pierced, f);
	case duel::Action::JumpStart: return Mix(Stand, Crouch, Settle(Progress(f.frame + 1, 3.0f)));
	case duel::Action::Jump: return Mix(Rise, Drop, Progress(f.frame - f.duration / 3, static_cast<float>(f.duration) / 3.0f));
	case duel::Action::Land: return Mix(Crouch, Stand, Clamp01(Progress(f.frame, static_cast<float>(f.duration)) * 1.6f - 0.6f));
	case duel::Action::Falling: return Tumble;
	case duel::Action::Down:
	{
		// Gets up during the last frames.
		const float left = static_cast<float>(f.duration - f.frame);
		return left > 14.0f ? Lie : left > 6.0f ? Mix(Crouch, Lie, (left - 6.0f) / 8.0f) : Mix(Stand, Crouch, left / 6.0f);
	}
	case duel::Action::Dead: return f.y > 0 ? Tumble : Lie;
	default: return Stand;
	}
}

// Turns a whole pose around its hip.
Pose Spin(const Pose& pose, float degrees)
{
	Pose p = pose;
	const float c = std::cos(degrees * Pi / 180.0f);
	const float s = std::sin(degrees * Pi / 180.0f);
	for (Vec* joint : {&p.chest, &p.head, &p.swordHand, &p.shieldHand, &p.frontFoot, &p.backFoot})
	{
		const float x = joint->x - p.hip.x;
		const float y = joint->y - p.hip.y;
		*joint = {p.hip.x + x * c - y * s, p.hip.y + x * s + y * c};
	}
	p.swordAngle += degrees;
	p.shieldAngle += degrees;
	p.headAngle += degrees;
	return p;
}

// A riposte or a caught backstab, drawn as one scene. The fight puts the victim on the ground at the
// blow, some way off. The scene shows how they get there, and ends with both where the fight has them.
struct Finisher
{
	int attacker = -1; // -1 = nobody is doing one.
	bool backstab = false;
	bool landed = false;
	FinisherTimes at = {};
	float windUp = 0.0f;      // From 0 to 1, until the blow.
	int frame = 0;            // Since the blow. Before it, since the start.
	int length = 0;           // From the blow until the attacker can act.
	float time = 0.0f;        // From 0 to 1 over `length`.
	float distance = 0.0f;    // Between the two while the sword is in.
	float lunge = 0.0f;       // How far forward the attacker is drawn.
	Vec victim;               // Where the victim is drawn, from the attacker's true place.
};

bool IsFinishing(const duel::Fighter& f) { return f.action == duel::Action::Riposte || f.action == duel::Action::Critical; }

Finisher GetFinisher(const duel::State& state, const duel::Params& params)
{
	Finisher r;
	r.attacker = IsFinishing(state.p[0]) ? 0 : IsFinishing(state.p[1]) ? 1 : -1;
	if (r.attacker < 0)
	{
		return r;
	}
	const float cm = static_cast<float>(duel::kUnitsPerCm);
	const duel::Fighter& f = state.p[r.attacker];
	r.backstab = f.action == duel::Action::Critical;
	r.landed = f.hasHit != 0;
	r.at = r.backstab ? BackstabTimes : RiposteTimes;
	r.distance = r.backstab ? BackstabDistance : RiposteDistance;
	const int blow = r.backstab ? std::min(params.backstab.criticalDamageFrame, f.duration - 1) : params.riposte.startup;
	const float now = static_cast<float>((state.p[1 - r.attacker].x - f.x) * f.facing) / cm;
	const float wall = static_cast<float>(params.stageHalfWidth - params.bodyHalfWidth - f.x * f.facing) / cm;
	r.length = f.duration - blow - 1;
	r.victim = {now, 0.0f};
	if (!r.landed)
	{
		r.frame = f.frame;
		r.windUp = Progress(f.frame, static_cast<float>(blow));
		if (r.backstab)
		{
			// Steps up to the victim, then drags them back a little.
			const float close = Settle(Progress(f.frame, 6.0f));
			const float held = std::fmin(std::fmax(now, r.distance), wall);
			r.lunge = (held - r.distance) * close;
			r.victim.x = Mix(now, held, close) - 10.0f * Smooth(Between(0.25f, 0.6f, r.windUp)) * (1.0f - Between(0.85f, 1.0f, r.windUp));
			return r;
		}
		// Dashes in during the second half of the startup. If the opening is gone, steps back again.
		const float dash = Progress(f.frame - blow / 2, static_cast<float>(blow - blow / 2 + 1));
		const float back = 1.0f - Progress(f.frame - blow, 12.0f);
		r.lunge = std::fmax(0.0f, now - r.distance) * dash * dash * back;
		return r;
	}

	r.frame = f.frame - blow - 1;
	r.time = Progress(r.frame, static_cast<float>(r.length));
	// The blow has already pushed the victim away. Undo that, unless a wall was in the way.
	const float push = static_cast<float>(r.backstab ? params.backstab.criticalPushback : params.riposte.pushback) / cm;
	const float before = now >= wall ? now : now - push;
	const float held = std::fmin(std::fmax(before, r.distance), wall);
	r.lunge = (held - r.distance) * (1.0f - Smooth(Between(r.at.release + 0.1f, r.at.land, r.time)));

	const float lift = ImpaledHeight * Smooth(Between(r.at.hold, r.at.lifted, r.time));
	const float fly = Between(r.at.release, r.at.land, r.time);
	const float bounce = Between(r.at.land, r.at.land + 0.16f, r.time);
	r.victim.x = Mix(held, now, fly);
	r.victim.y = Mix(lift, 0.0f, fly) + (r.backstab ? 420.0f : 300.0f) * fly * (1.0f - fly) + 60.0f * bounce * (1.0f - bounce);
	if (r.time < r.at.release)
	{
		// Shudders on the blade.
		r.victim.x += (r.frame % 2 == 0 ? 3.0f : -3.0f) * (1.0f - r.time / r.at.release);
	}
	return r;
}

Pose FinisherPose(const Finisher& r, const duel::Fighter& f, const duel::Params& params)
{
	if (!r.landed && r.backstab)
	{
		const Pose seize = Mix(StabBack, StabSeize, Settle(Progress(r.frame, 4.0f)));
		const Pose coil = Mix(seize, StabCoil, Smooth(Between(0.25f, 0.6f, r.windUp)));
		return Mix(coil, StabThrough, 0.4f * Between(0.88f, 1.0f, r.windUp));
	}
	if (!r.landed)
	{
		const float half = static_cast<float>(params.riposte.startup) * 0.5f;
		const Pose back = Mix(Stand, RiposteBack, Settle(Progress(f.frame, half)));
		const Pose out = Mix(back, RiposteHit, 0.35f * Progress(f.frame - params.riposte.startup + 2, 2.0f));
		return Mix(out, Stand, Progress(f.frame - params.riposte.startup, 12.0f));
	}
	const Pose in = r.backstab ? StabThrough : Mix(RiposteHit, RipostePress, Smooth(Between(0.08f, r.at.hold, r.time)));
	Pose p = Mix(in, r.backstab ? StabLift : RiposteLift, Smooth(Between(r.at.hold, r.at.lifted, r.time)));
	p = Mix(p, r.backstab ? StabRip : RiposteKick, Settle(Between(r.at.release - (r.backstab ? 0.0f : 0.04f), r.at.release + 0.04f, r.time)));
	p = Mix(p, RiposteDone, Settle(Between(r.at.release + 0.12f, r.at.release + 0.24f, r.time)));
	return Mix(p, Stand, Between(0.85f, 1.0f, r.time));
}

Pose VictimPose(const Finisher& r)
{
	const float landing = Between(r.at.land - 0.08f, r.at.land, r.time);
	if (!r.backstab)
	{
		return Mix(Mix(Impaled, Launched, Settle(Between(r.at.release, r.at.release + 0.12f, r.time))), Lie, landing);
	}
	if (!r.landed)
	{
		return Mix(Stand, Seized, Settle(Progress(r.frame, 4.0f)));
	}
	if (r.time < r.at.release)
	{
		return Mix(Seized, Skewered, Settle(Progress(r.frame + 1, 3.0f)));
	}
	// Three quarters of a forward flip, onto the back.
	const Pose p = Mix(Skewered, Flipping, Settle(Between(r.at.release, r.at.release + 0.12f, r.time)));
	Pose lie = Lie;
	lie.swordAngle -= 360.0f;
	lie.shieldAngle -= 360.0f;
	lie.headAngle -= 360.0f;
	return Mix(Spin(p, -270.0f * Between(r.at.release, r.at.land - 0.03f, r.time)), r.time < r.at.land ? lie : Lie, landing);
}

// A thick line with round ends. Everything on a fighter is made of these.
struct Bone
{
	Vec a, b;
	float widthA, widthB; // Radius at each end.
	Color color;
};

// The knee or elbow between two joints.
Vec Bend(Vec from, Vec to, float length, float side)
{
	const float dx = to.x - from.x;
	const float dy = to.y - from.y;
	const float distance = std::sqrt(dx * dx + dy * dy) + 0.001f;
	const float out = std::sqrt(std::fmax(0.0f, length * length - distance * distance * 0.25f)) * side;
	return {(from.x + to.x) * 0.5f - dy / distance * out, (from.y + to.y) * 0.5f + dx / distance * out};
}

float TurnProgress(const duel::Fighter& f, const duel::Params& params)
{
	if (f.action == duel::Action::Turn)
	{
		return Progress(f.frame, static_cast<float>(f.duration));
	}
	return Progress(f.chargeTurn, static_cast<float>(duel::TurnLength(params, f.actionLocked != 0)));
}

// From the fighter's own space to the stage.
struct Placement
{
	float x, y, side;
	// Nothing is drawn below the ground.
	Vec Apply(Vec v) const { return {x + v.x * side, std::fmax(0.0f, y + v.y)}; }
};

Placement GetPlacement(const duel::Fighter& f)
{
	const float cm = static_cast<float>(duel::kUnitsPerCm);
	return {static_cast<float>(f.x) / cm, static_cast<float>(f.y) / cm, static_cast<float>(f.facing)};
}

void AddDisc(Vec center, float radius, Color color, std::vector<Shape>& out)
{
	Shape s;
	s.color = color;
	s.count = 12;
	for (int i = 0; i < s.count; ++i)
	{
		s.points[i] = Along(center, static_cast<float>(i) * 30.0f, radius);
	}
	out.push_back(s);
}

void AddBone(const Bone& bone, const Placement& place, float extra, Color color, std::vector<Shape>& out)
{
	const Vec a = place.Apply(bone.a);
	const Vec b = place.Apply(bone.b);
	const float wa = bone.widthA + extra;
	const float wb = bone.widthB + extra;
	const float dx = b.x - a.x;
	const float dy = b.y - a.y;
	const float length = std::sqrt(dx * dx + dy * dy);
	if (length > 0.01f)
	{
		const Vec n = {-dy / length, dx / length};
		Shape s;
		s.color = color;
		s.count = 4;
		s.points[0] = {a.x + n.x * wa, a.y + n.y * wa};
		s.points[1] = {b.x + n.x * wb, b.y + n.y * wb};
		s.points[2] = {b.x - n.x * wb, b.y - n.y * wb};
		s.points[3] = {a.x - n.x * wa, a.y - n.y * wa};
		out.push_back(s);
	}
	AddDisc(a, wa, color, out);
	AddDisc(b, wb, color, out);
}

// Distance from the fighter to the tip of the sword while it can hit.
float TipDistance(const duel::State& state, const duel::Params& params, int player, duel::Box& box)
{
	const duel::Fighter& f = state.p[player];
	const duel::AttackParams* attack = duel::FindAttack(params, f.action);
	if (attack == nullptr)
	{
		return 0.0f;
	}
	duel::State copy = state;
	copy.p[player].frame = attack->startup;
	duel::GetHitbox(copy, params, player, box);
	return static_cast<float>(f.facing > 0 ? box.right - f.x : f.x - box.left) / static_cast<float>(duel::kUnitsPerCm);
}

void AddSwingTrail(const duel::State& state, const duel::Params& params, int player, std::vector<Shape>& out)
{
	const duel::Fighter& f = state.p[player];
	const Swing swing = GetSwing(f, params);
	constexpr int FadeFrames = 6;
	const bool fading = swing.phase == Phase::Recovery && swing.done < FadeFrames;
	duel::Box box{};
	const float reach = TipDistance(state, params, player, box);
	if (reach <= 0.0f || IsFinishing(f) || (swing.phase != Phase::Active && !fading))
	{
		return;
	}

	// An arc that ends at the tip of the hitbox: center, height, and the angles it sweeps.
	Vec center = {0.0f, 78.0f};
	float height = 24.0f, from = 110.0f, to = -20.0f;
	if (f.aim)
	{
		center.y = 100.0f;
		height = static_cast<float>(box.top - f.y) / static_cast<float>(duel::kUnitsPerCm) - center.y;
		from = -30.0f;
		to = 100.0f;
	}
	else if (IsAirborneAttack(f))
	{
		center.y = 70.0f;
		height = 100.0f;
		from = 105.0f;
		to = -55.0f;
	}
	else if (duel::IsLow(f.action))
	{
		// Below the height that a low attack reaches.
		center.y = 38.0f;
		height = f.action == duel::Action::RollHeavy ? 22.0f : 12.0f;
		from = f.action == duel::Action::RollHeavy ? 120.0f : 60.0f;
	}
	else if (f.action == duel::Action::DashLight)
	{
		from = 35.0f;
		to = -12.0f;
	}
	else if (IsHeavy(f) || f.action == duel::Action::DashHeavy)
	{
		center.y = 60.0f;
		height = 140.0f;
		from = 115.0f;
		to = -15.0f;
	}
	const Color base = IsHeavy(f) ? Mix(TrailColor, ArmorColor, static_cast<float>(duel::ChargePercent(f, params)) / 100.0f) : TrailColor;
	const float fade = fading ? static_cast<float>(swing.done + 1) / static_cast<float>(FadeFrames + 1) : 0.0f;
	const Placement place = GetPlacement(f);
	constexpr int Pieces = 14;
	const auto point = [&](int i, bool outer)
	{
		const float t = static_cast<float>(i) / static_cast<float>(Pieces);
		const float angle = Mix(from, to, t) * Pi / 180.0f;
		const float size = outer ? 1.0f : 1.0f - 0.45f * t; // Thin where the swing began.
		return place.Apply({center.x + std::cos(angle) * reach * size, center.y + std::sin(angle) * height * size});
	};
	for (int i = 0; i < Pieces; ++i)
	{
		Shape s;
		const float t = static_cast<float>(i + 1) / static_cast<float>(Pieces);
		s.color = Mix({0.015f, 0.018f, 0.025f}, base, t * (1.0f - fade));
		s.count = 4;
		s.points[0] = point(i, true);
		s.points[1] = point(i + 1, true);
		s.points[2] = point(i + 1, false);
		s.points[3] = point(i, false);
		out.push_back(s);
	}
}

// Spikes that shoot out from a point.
void AddSpikes(Vec center, int count, float inner, float outer, float width, Color color, std::vector<Shape>& out)
{
	for (int i = 0; i < count; ++i)
	{
		const float angle = (static_cast<float>(i) + 0.6f * Scatter(i)) * 360.0f / static_cast<float>(count);
		const Vec root = Along(center, angle, inner);
		Shape s;
		s.color = color;
		s.count = 3;
		s.points[0] = Along(root, angle + 90.0f, width);
		s.points[1] = Along(center, angle, inner + (outer - inner) * (0.45f + 0.55f * Scatter(i + 50)));
		s.points[2] = Along(root, angle - 90.0f, width);
		out.push_back(s);
	}
}

// Shards that fly toward `angle` and fall. `age` is in frames.
void AddShards(Vec from, float angle, float spread, int count, float age, Color color, std::vector<Shape>& out)
{
	constexpr float Life = 26.0f;
	if (age < 0.0f || age >= Life)
	{
		return;
	}
	for (int i = 0; i < count; ++i)
	{
		const float way = angle + (Scatter(i * 3) - 0.5f) * spread;
		const float speed = 5.0f + 11.0f * Scatter(i * 5 + 1);
		Vec at = Along(from, way, speed * age * (1.0f - age / Life * 0.4f));
		at.y = std::fmax(1.0f, at.y - 0.28f * age * age);
		const float size = (3.0f + 5.0f * Scatter(i * 7 + 2)) * (1.0f - age / Life);
		const float turn = way + age * 20.0f * (Scatter(i + 9) - 0.5f);
		Shape s;
		s.color = color;
		s.count = 4;
		s.points[0] = Along(at, turn, size * 1.8f);
		s.points[1] = Along(at, turn + 90.0f, size * 0.6f);
		s.points[2] = Along(at, turn + 180.0f, size * 1.8f);
		s.points[3] = Along(at, turn + 270.0f, size * 0.6f);
		out.push_back(s);
	}
}

void AddDust(Vec from, float age, std::vector<Shape>& out)
{
	constexpr float Life = 20.0f;
	for (int i = 0; i < 12 && age >= 0.0f && age < Life; ++i)
	{
		const float side = i % 2 == 0 ? 1.0f : -1.0f;
		const float away = (20.0f + 90.0f * Scatter(i)) * Settle(age / Life);
		const float size = (6.0f + 9.0f * Scatter(i + 20)) * (1.0f - age / Life);
		AddDisc({from.x + side * away, size + 18.0f * Scatter(i + 40) * age / Life}, size, DustColor, out);
	}
}

// The slash that rips the sword out of a backstab.
void AddRipTrail(Vec center, float side, float age, std::vector<Shape>& out)
{
	constexpr float Life = 9.0f;
	constexpr int Pieces = 12;
	for (int i = 0; i < Pieces && age >= 0.0f && age < Life; ++i)
	{
		const float t = static_cast<float>(i) / static_cast<float>(Pieces);
		const float next = static_cast<float>(i + 1) / static_cast<float>(Pieces);
		const auto point = [&](float at, float radius)
		{
			const float angle = Mix(-25.0f, 105.0f, at) * Pi / 180.0f;
			return Vec{center.x + std::cos(angle) * radius * side, center.y + std::sin(angle) * radius};
		};
		const float width = 75.0f * (1.0f - age / Life);
		Shape s;
		s.color = Mix(GlowColor, WhiteColor, next * next * (1.0f - age / Life));
		s.count = 4;
		s.points[0] = point(t, 175.0f);
		s.points[1] = point(next, 175.0f);
		s.points[2] = point(next, 175.0f - width * std::sin(next * Pi * 0.9f));
		s.points[3] = point(t, 175.0f - width * std::sin(t * Pi * 0.9f));
		out.push_back(s);
	}
}

// A glint on the blade just before it goes in.
void AddGlint(const Finisher& r, const duel::Fighter& f, const duel::Params& params, const Placement& place, float size, std::vector<Shape>& out)
{
	if (size <= 0.05f)
	{
		return;
	}
	const Pose p = FinisherPose(r, f, params);
	const Vec at = Along(p.swordHand, p.swordAngle, r.backstab ? 30.0f : 80.0f);
	const Vec star = place.Apply({at.x + r.lunge, at.y});
	for (int i = 0; i < 4; ++i)
	{
		const Vec tip = Along(star, static_cast<float>(i) * 90.0f, (i % 2 == 0 ? 60.0f : 38.0f) * size);
		AddBone({star, tip, 5.0f * size, 0.5f, WhiteColor}, {0.0f, 0.0f, 1.0f}, 0.0f, WhiteColor, out);
	}
}

// Everything around a finisher. Half of it goes behind the fighters and half in front.
void AddFinisherEffects(const duel::State& state, const duel::Params& params, bool front, std::vector<Shape>& out)
{
	const Finisher r = GetFinisher(state, params);
	if (r.attacker < 0)
	{
		return;
	}
	const duel::Fighter& f = state.p[r.attacker];
	const Placement place = GetPlacement(f);
	const float age = static_cast<float>(r.frame);
	if (!r.landed)
	{
		if (!front)
		{
			return;
		}
		if (r.backstab && r.frame <= 5)
		{
			// The hand clamps down on their shoulder.
			AddSpikes(place.Apply({r.lunge + 66.0f, 130.0f}), 10, 14.0f, 75.0f - 8.0f * age, 7.0f - age, WhiteColor, out);
		}
		const float glint = r.backstab ? Between(0.55f, 0.95f, r.windUp)
			: f.frame > params.riposte.startup ? 0.0f : Progress(f.frame - 1, static_cast<float>(params.riposte.startup));
		AddGlint(r, f, params, place, std::sin(glint * Pi), out);
		return;
	}

	const float side = place.side;
	const float forward = side > 0.0f ? 0.0f : 180.0f;
	const float all = static_cast<float>(r.length);
	const float sinceRelease = age - std::ceil(all * r.at.release);
	const float sinceLanding = age - std::ceil(all * r.at.land);
	const Vec wound = place.Apply({r.lunge + r.distance + 14.0f, r.backstab ? 112.0f : 102.0f});
	const Vec release = place.Apply({r.lunge + r.distance - 14.0f, 102.0f + ImpaledHeight});
	if (!front)
	{
		if (r.frame < FlashFrames)
		{
			AddSpikes(wound, 22, 50.0f, 420.0f + 90.0f * age, 13.0f - 2.0f * age, WhiteColor, out);
		}
		if (sinceRelease >= 0.0f && sinceRelease < 6.0f && !r.backstab)
		{
			AddSpikes(release, 14, 20.0f, 150.0f + 22.0f * sinceRelease, 11.0f - 1.8f * sinceRelease, GlowColor, out);
		}
		if (r.backstab)
		{
			AddRipTrail(place.Apply({r.lunge + 20.0f, 100.0f}), side, sinceRelease, out);
		}
		AddDust(place.Apply({r.victim.x - (r.backstab ? 0.0f : 20.0f), 0.0f}), sinceLanding, out);
		return;
	}
	if (r.frame >= FlashFrames)
	{
		AddShards(wound, forward + side * 14.0f, 70.0f, 26, age, GlowColor, out);
	}
	if (r.frame < FlashFrames + 3)
	{
		AddSpikes(wound, 9, 0.0f, 70.0f - 9.0f * age, 9.0f - 1.2f * age, WhiteColor, out);
	}
	AddShards(release, forward + side * (r.backstab ? 60.0f : 35.0f), r.backstab ? 110.0f : 150.0f, r.backstab ? 30 : 22, sinceRelease, GlowColor, out);
	if (sinceRelease >= 0.0f && sinceRelease < 4.0f)
	{
		AddSpikes(release, 8, 0.0f, 70.0f - 14.0f * sinceRelease, 12.0f - 2.5f * sinceRelease, WhiteColor, out);
	}
}

// Armor took a hit: a burst behind the fighter, and pieces that bounce off toward the attacker.
void AddArmorEffects(const duel::State& state, const ArmorHits& armorHits, int player, bool front, std::vector<Shape>& out)
{
	const int since = armorHits.since[player];
	if (since >= ArmorHitFrames)
	{
		return;
	}
	const float age = static_cast<float>(since);
	const Placement place = GetPlacement(state.p[player]);
	const float side = state.p[1 - player].x < state.p[player].x ? -1.0f : 1.0f;
	if (!front)
	{
		if (since < 10)
		{
			AddSpikes({place.x, place.y + 100.0f}, 16, 60.0f + 9.0f * age, 170.0f + 14.0f * age, 14.0f - 1.4f * age, ArmorColor, out);
		}
		return;
	}
	const Vec at = {place.x + side * 34.0f, place.y + 112.0f};
	AddShards(at, side > 0.0f ? 20.0f : 160.0f, 100.0f, 18, age, WindUpColor, out);
	if (since < 8)
	{
		AddSpikes(at, 9, 0.0f, 85.0f - 8.0f * age, 12.0f - 1.5f * age, WhiteColor, out);
	}
}

// Curled up and spinning.
void AddRoll(const duel::Fighter& f, const Placement& place, Color body, Color scarf, std::vector<Shape>& out)
{
	const float spin = -360.0f * Progress(f.frame, static_cast<float>(f.duration)) * (f.moveTotal * f.facing < 0 ? -1.0f : 1.0f);
	const Vec center = {0.0f, 38.0f};
	const Vec head = Along(center, spin + 50.0f, 24.0f);
	const Bone bones[] = {
		{Along(center, spin + 110.0f, 26.0f), Along(center, spin + 160.0f, 52.0f), 6.0f, 3.0f, scarf},
		{Along(center, spin + 130.0f, 16.0f), Along(center, spin + 230.0f, 16.0f), 20.0f, 18.0f, body},
		{Along(center, spin + 230.0f, 24.0f), Along(center, spin + 330.0f, 26.0f), 9.0f, 8.0f, Mix(body, OutlineColor, 0.35f)},
		{Along(center, spin + 330.0f, 28.0f), Along(center, spin + 10.0f, 22.0f), 8.0f, 7.0f, body},
		{head, head, 13.0f, 13.0f, Mix(body, WhiteColor, 0.25f)},
	};
	for (const Bone& bone : bones) AddBone(bone, place, 2.5f, OutlineColor, out);
	for (const Bone& bone : bones) AddBone(bone, place, 0.0f, bone.color, out);
}

void AddFighter(const duel::State& state, const duel::Params& params, int player, int sinceArmorHit, std::vector<Shape>& out)
{
	const duel::Fighter& f = state.p[player];
	const Swing swing = GetSwing(f, params);
	const Finisher finisher = GetFinisher(state, params);
	const bool finishing = finisher.attacker == player;
	const bool finished = finisher.attacker == 1 - player && (finisher.landed || finisher.backstab);
	const bool flash = finisher.landed && finisher.frame < FlashFrames;
	const bool seized = finished && !finisher.landed; // Caught from behind, and not hurt yet.
	const bool hurt = f.action == duel::Action::HitStun || f.action == duel::Action::CriticalHit
		|| (finished && finisher.time < finisher.at.land);
	const bool safe = !hurt && (f.action == duel::Action::Down || f.action == duel::Action::Falling
		|| (f.action == duel::Action::Roll && duel::IsInvulnerable(f, params)));
	const bool recovering = (swing.phase == Phase::Recovery && !(finishing && finisher.landed)) || f.action == duel::Action::Land
		|| (f.action == duel::Action::Roll && !safe);

	// White means nothing can hit you. Dark means you are stuck. Red means you were hit.
	Color body = BodyColors[player];
	Color scarf = ScarfColors[player];
	const auto tint = [&](Color toward, float amount)
	{
		body = Mix(body, toward, amount);
		scarf = Mix(scarf, toward, amount);
	};
	if (flash) tint(OutlineColor, 1.0f);
	else if (seized) tint(finisher.frame <= 4 ? WhiteColor : TiredColor, finisher.frame <= 4 ? 0.9f : 0.45f);
	else if (finished && hurt) tint(HurtColor, 0.8f);
	else if (safe) tint(SafeColor, 0.85f);
	else if (sinceArmorHit < 5) tint(WhiteColor, 0.95f);
	else if (recovering) tint(TiredColor, 0.6f);
	else if (f.action == duel::Action::GuardBroken || f.action == duel::Action::Dead) tint(TiredColor, 0.7f);
	else if (hurt) tint(f.frame <= 4 ? WhiteColor : HurtColor, f.frame <= 4 ? 0.9f : 0.8f);

	Placement place = GetPlacement(f);
	if (f.action == duel::Action::Roll)
	{
		AddRoll(f, place, body, scarf, out);
		return;
	}

	// Turning swings the whole figure around, thin in the middle.
	const float turned = std::cos(TurnProgress(f, params) * Pi);
	place.side *= std::fabs(turned) < 0.2f ? (turned < 0.0f ? -0.2f : 0.2f) : turned;

	if (finishing)
	{
		place.x += finisher.lunge * place.side;
	}
	else if (finished)
	{
		const Vec at = GetPlacement(state.p[finisher.attacker]).Apply(finisher.victim);
		place.x = at.x;
		place.y = at.y;
	}

	// How much of an armor hit is left to show, from 1 to 0. The fighter shudders but keeps the pose.
	const float tanked = 1.0f - Progress(sinceArmorHit, static_cast<float>(ArmorHitFrames));
	const bool struck = f.frame <= 1 && (hurt || f.action == duel::Action::BlockStun || f.action == duel::Action::GuardBroken
		|| f.action == duel::Action::Falling || f.action == duel::Action::Down || f.action == duel::Action::Dead);
	if (state.hitStop > 0 && struck)
	{
		place.x += state.hitStop % 2 == 0 ? 5.0f : -5.0f;
	}
	place.x += (sinceArmorHit % 2 == 0 ? 6.0f : -6.0f) * std::fmax(0.0f, 2.0f * tanked - 1.0f);

	const Pose p = finishing ? FinisherPose(finisher, f, params) : finished ? VictimPose(finisher) : GetPose(f, params);
	const Color dark = Mix(body, OutlineColor, 0.5f); // The arm and leg on the far side.
	const Color light = flash ? body : Mix(body, WhiteColor, 0.18f);
	const bool legsSafe = duel::AreLegsSafe(f, params);
	const Vec shoulder = {p.chest.x, p.chest.y - 4.0f};
	const Vec neck = {p.chest.x - 4.0f, p.chest.y + 7.0f};
	const Vec frontKnee = Bend(p.hip, p.frontFoot, 47.0f, 1.0f);
	const Vec backKnee = Bend(p.hip, p.backFoot, 47.0f, 1.0f);
	const bool overhead = p.swordHand.x < shoulder.x && p.swordHand.y > shoulder.y; // Keeps the arm off the face.
	const Vec swordElbow = Bend(shoulder, p.swordHand, 33.0f, overhead ? 1.0f : -1.0f);
	const Vec shieldElbow = Bend(shoulder, p.shieldHand, 33.0f, -1.0f);

	// The sword: amber while it winds up, white when it can hit, dull afterwards.
	Color blade = SteelColor;
	float bladeWidth = 3.5f;
	Vec tip = Along(p.swordHand, p.swordAngle, SwordLength);
	const bool glowing = finishing && (finisher.landed ? finisher.time < 0.85f : finisher.backstab || f.frame <= params.riposte.startup);
	if (glowing)
	{
		blade = WhiteColor;
		bladeWidth = 5.0f;
	}
	else if (swing.phase == Phase::Startup)
	{
		blade = Mix(WindUpColor, ArmorColor, IsHeavy(f) ? static_cast<float>(duel::ChargePercent(f, params)) / 100.0f : 0.0f);
		bladeWidth = 4.5f;
	}
	else if (swing.phase == Phase::Active)
	{
		blade = WhiteColor;
		bladeWidth = 5.0f;
		duel::Box box{};
		const float reach = TipDistance(state, params, player, box);
		if (f.aim)
		{
			tip = {reach * 0.8f, 300.0f};
		}
		else if (reach > p.swordHand.x)
		{
			tip = {reach, tip.y};
		}
	}
	else if (recovering || f.action == duel::Action::GuardBroken)
	{
		blade = Mix(SteelColor, TiredColor, 0.7f);
	}
	if (tip.y + place.y < 2.0f && tip.y < p.swordHand.y)
	{
		// The point stops at the ground.
		tip = Mix(p.swordHand, tip, Clamp01((p.swordHand.y + place.y - 2.0f) / (p.swordHand.y - tip.y)));
	}
	const float swordSize = std::sqrt((tip.x - p.swordHand.x) * (tip.x - p.swordHand.x) + (tip.y - p.swordHand.y) * (tip.y - p.swordHand.y)) + 0.001f;
	const Vec bladeWay = {(tip.x - p.swordHand.x) / swordSize, (tip.y - p.swordHand.y) / swordSize};
	const Vec guard = {p.swordHand.x + bladeWay.x * 9.0f, p.swordHand.y + bladeWay.y * 9.0f};

	Color shield = flash ? OutlineColor : recovering ? Mix(ShieldColor, TiredColor, 0.6f) : ShieldColor;
	if (f.action == duel::Action::BlockStun) shield = f.frame <= 5 ? WhiteColor : Mix(ShieldColor, {0.1f, 0.45f, 1.0f}, 0.7f);
	const Vec boss = Along(p.shieldHand, p.shieldAngle, 6.0f);

	const Vec faceSide = Along(p.head, p.headAngle, 7.0f);
	const Vec eye = Along(Along(p.head, p.headAngle, 8.0f), p.headAngle + 90.0f, 2.5f);
	const Vec helmet = Along(p.head, p.headAngle + 165.0f, 7.0f);
	const Color skin = flash ? body : hurt || safe || recovering ? Mix(SkinColor, body, 0.45f) : SkinColor;
	const Color shin = legsSafe ? SafeColor : dark;
	const float flow = finished && hurt ? (finisher.time < finisher.at.release ? 215.0f : 60.0f) : f.action == duel::Action::Falling ? 60.0f : f.action == duel::Action::Down || f.action == duel::Action::Dead ? 178.0f : f.airFrame > 0 && f.airFrame * 2 > params.jumpAirFrames ? 135.0f : 200.0f;
	const Vec scarfMiddle = Along(neck, flow, 24.0f);

	const Bone bones[] = {
		// Back to front.
		{scarfMiddle, Along(scarfMiddle, flow + 12.0f, 24.0f), 5.0f, 2.5f, Mix(scarf, OutlineColor, 0.25f)},
		{neck, scarfMiddle, 5.0f, 5.0f, scarf},
		{shoulder, shieldElbow, 7.0f, 6.0f, dark},
		{shieldElbow, p.shieldHand, 6.0f, 5.0f, dark},
		{p.hip, backKnee, 10.0f, 7.5f, legsSafe ? SafeColor : dark},
		{backKnee, {p.backFoot.x, p.backFoot.y + 7.0f}, 7.5f, 5.5f, shin},
		{{p.backFoot.x - 2.0f, p.backFoot.y + 5.0f}, {p.backFoot.x + 15.0f, p.backFoot.y + 4.0f}, 5.0f, 3.5f, shin},
		{p.hip, frontKnee, 10.0f, 7.5f, legsSafe ? SafeColor : body},
		{frontKnee, {p.frontFoot.x, p.frontFoot.y + 7.0f}, 7.5f, 5.5f, legsSafe ? SafeColor : body},
		{{p.frontFoot.x - 2.0f, p.frontFoot.y + 5.0f}, {p.frontFoot.x + 15.0f, p.frontFoot.y + 4.0f}, 5.0f, 3.5f, legsSafe ? SafeColor : light},
		{p.hip, p.chest, 13.0f, 17.0f, body},
		{helmet, p.head, 11.0f, 13.0f, light},
		{faceSide, faceSide, 7.5f, 7.5f, skin},
		{eye, Along(eye, p.headAngle, 3.0f), 2.0f, 2.0f, OutlineColor},
		{Along(p.shieldHand, p.shieldAngle + 90.0f, 25.0f), Along(p.shieldHand, p.shieldAngle - 90.0f, 25.0f), 5.0f, 4.0f, shield},
		{boss, boss, 5.0f, 5.0f, flash ? shield : Mix(shield, WhiteColor, 0.3f)},
		{p.swordHand, tip, bladeWidth, 1.5f, blade},
		{{guard.x - bladeWay.y * 10.0f, guard.y + bladeWay.x * 10.0f}, {guard.x + bladeWay.y * 10.0f, guard.y - bladeWay.x * 10.0f}, 2.5f, 2.5f, dark},
		{shoulder, swordElbow, 8.0f, 6.5f, light},
		{swordElbow, p.swordHand, 6.5f, 5.5f, light},
	};
	if (duel::HasArmor(f, params))
	{
		if (tanked > 0.0f)
		{
			for (const Bone& bone : bones) AddBone(bone, place, 8.0f + 16.0f * tanked, WindUpColor, out);
		}
		for (const Bone& bone : bones) AddBone(bone, place, 8.0f, ArmorColor, out);
	}
	if (glowing)
	{
		AddBone({p.swordHand, tip, bladeWidth, 2.5f, GlowColor}, place, 5.0f, GlowColor, out);
	}
	for (const Bone& bone : bones) AddBone(bone, place, 2.5f, OutlineColor, out);
	for (const Bone& bone : bones) AddBone(bone, place, 0.0f, bone.color, out);
}

void AddFight(const duel::State& state, const duel::Params& params, const ArmorHits& armorHits, std::vector<Shape>& out)
{
	AddSwingTrail(state, params, 0, out);
	AddSwingTrail(state, params, 1, out);
	AddFinisherEffects(state, params, false, out);
	AddArmorEffects(state, armorHits, 0, false, out);
	AddArmorEffects(state, armorHits, 1, false, out);
	// The victim of a finisher goes in front, so the sword passes through them.
	const int first = GetFinisher(state, params).attacker == 1 ? 1 : 0;
	AddFighter(state, params, first, armorHits.since[first], out);
	AddFighter(state, params, 1 - first, armorHits.since[1 - first], out);
	AddArmorEffects(state, armorHits, 0, true, out);
	AddArmorEffects(state, armorHits, 1, true, out);
	AddFinisherEffects(state, params, true, out);
}

View GetView(const duel::State& state, const duel::Params& params)
{
	View v;
	const Finisher r = GetFinisher(state, params);
	if (r.attacker < 0)
	{
		return v;
	}
	const duel::Fighter& f = state.p[r.attacker];
	const Vec middle = GetPlacement(f).Apply({(r.lunge + r.victim.x) * 0.5f, 0.0f});
	v.focus = {middle.x, 110.0f};
	v.tint = FinisherDarkness;
	v.labels = !r.backstab && !r.landed;
	if (!r.landed && r.backstab)
	{
		// Creeps in until the blow. A short jolt as they are caught.
		v.close = 0.35f * Smooth(Progress(r.frame, 8.0f)) + 0.25f * r.windUp;
		v.tintAmount = Progress(r.frame, 8.0f);
		const float size = std::fmax(0.0f, 6.0f - static_cast<float>(r.frame));
		v.shake = {r.frame % 2 == 0 ? size : -size, 0.0f};
		return v;
	}
	if (!r.landed)
	{
		const float in = 0.5f * Smooth(Progress(f.frame, static_cast<float>(params.riposte.startup)));
		v.close = in * (1.0f - Smooth(Progress(f.frame - params.riposte.startup, 12.0f)));
		v.tintAmount = v.close * 2.0f;
		return v;
	}
	v.close = 1.0f - Smooth(Between(r.at.release + 0.06f, 0.95f, r.time));
	if (!r.backstab)
	{
		// Moves in during the flash, because a quick Startup leaves no time for it before.
		v.close *= Mix(0.5f, 1.0f, Smooth(Progress(r.frame, static_cast<float>(FlashFrames))));
	}
	v.tintAmount = 1.0f - Between(r.at.release, r.at.land, r.time);
	v.labels = r.time >= r.at.land;
	if (r.frame < FlashFrames)
	{
		v.tint = FlashColor;
	}
	// A hard jolt as the sword goes in, and smaller ones as it comes out and for the landing.
	const auto jolt = [&](float at, float size)
	{
		const float age = r.time - at;
		return age >= 0.0f && age < 0.2f ? size * (1.0f - age / 0.2f) : 0.0f;
	};
	const float size = jolt(0.0f, 16.0f) + jolt(r.at.release, 10.0f) + jolt(r.at.land, 7.0f);
	v.shake = {r.frame % 2 == 0 ? size : -size, r.frame % 4 < 2 ? size * 0.6f : -size * 0.6f};
	return v;
}
} // namespace duelfigure
