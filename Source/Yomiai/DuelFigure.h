#pragma once

#include "DuelSim.h"

#include <vector>

// What a fighter looks like, as flat shapes. Plain C++ that only reads the fight, so nothing here
// can change a rule. The poses are the table at the top of DuelFigure.cpp.

namespace duelfigure
{
struct Vec
{
	float x = 0.0f;
	float y = 0.0f;
};

struct Color
{
	float r = 0.0f;
	float g = 0.0f;
	float b = 0.0f;
};

// A filled convex polygon. Points are in centimeters on the stage, with y up from the ground.
struct Shape
{
	Color color;
	int count = 0;
	Vec points[12];
};

enum class Phase { None, Startup, Active, Recovery };

// Which part of an attack a fighter is in. `done` and `length` count frames of that part.
struct Swing
{
	Phase phase = Phase::None;
	int done = 0;
	int length = 0; // 0 when it has no set length.
};
Swing GetSwing(const duel::Fighter& fighter, const duel::Params& params);

// Frames since each fighter's armor last took a hit, or a large number.
struct ArmorHits
{
	int since[2] = {1000, 1000};
};

// Adds both fighters and their effects, in drawing order.
void AddFight(const duel::State& state, const duel::Params& params, const ArmorHits& armorHits, std::vector<Shape>& out);

// How the camera and the background react. Only ripostes and backstabs move them.
struct View
{
	float close = 0.0f; // 0 = the whole stage, 1 = right up to the fighters.
	Vec focus;          // The place on the stage to move in on.
	Vec shake;          // Centimeters.
	Color tint;         // The background blends into this color.
	float tintAmount = 0.0f;
	bool labels = true; // Off while the fighters are drawn away from where the fight has them.
};
View GetView(const duel::State& state, const duel::Params& params);
} // namespace duelfigure
