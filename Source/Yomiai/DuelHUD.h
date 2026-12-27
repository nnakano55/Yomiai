#pragma once

#include "CoreMinimal.h"
#include "DuelFigure.h"
#include "DuelSim.h"
#include "GameFramework/HUD.h"

#include <vector>

#include "DuelHUD.generated.h"

class ADuelGameMode;

/** Draws the whole duel as flat shapes. It only reads the fight and never changes it. */
UCLASS()
class ADuelHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void DrawBoxes(const ADuelGameMode& Mode, int32 Player);
	void DrawShapes(const std::vector<duelfigure::Shape>& Shapes);
	void DrawState(const ADuelGameMode& Mode, int32 Player);
	void DrawLockMark(const ADuelGameMode& Mode, int32 Player);
	void DrawYou(const ADuelGameMode& Mode);
	void DrawCallout(const ADuelGameMode& Mode, int32 Player, const TCHAR* Text, FLinearColor Color, int32 Steps);
	void DrawBars(const ADuelGameMode& Mode, int32 Player);
	void DrawHelp(const ADuelGameMode& Mode);
	void DrawControls(const ADuelGameMode& Mode);
	void DrawOnline(const ADuelGameMode& Mode);
	void DrawLabel(const FString& Text, const FLinearColor& Color, float X, float Y, float Size, bool bCentered = false);

	float ToScreenX(int32 Units) const;
	float ToPixels(int32 Units) const;

	float PixelsPerUnit = 1.0f;
	float CenterX = 0.0f;
	float GroundY = 0.0f;
	float UiScale = 1.0f;
};
