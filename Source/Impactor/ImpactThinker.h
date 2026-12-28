#pragma once

#include "CoreMinimal.h"
#include "ImpactSums.h"
#include "Math/RandomStream.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class AImpactScene;
class UTexture2D;

// The picture of the loading screen: the formulas that the simulation works with drift past, with the numbers of this event in them,
// and somebody tries to follow. Art/Thinker/draw.py draws it, and here it blinks, mutters and looks about. Where people really died,
// it stays away.
class SImpactThinker : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactThinker) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	void Begin(const AImpactScene& Scene, bool bWithSomebody);
	void Rest() { RestsAt = FPlatformTime::Seconds(); } // everything is worked out
	void End();											// gives the pictures back

	virtual void Tick(const FGeometry& Geometry, double Now, float DeltaSeconds) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(800, 400); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const override;

private:
	struct FLayer
	{
		FName Name;
		FVector2f At, Size; // on the sheet
		TStrongObjectPtr<UTexture2D> Picture;
		FSlateBrush Brush;
	};
	struct FNote // on the air
	{
		FImpactSum Sum;
		FVector2f At, Drift; // and how far it goes in a second
		float Strength = 1;
		double From = 0; // seconds into the shot
		bool bWritten = false;
	};
	void Lay(const FVector2f& Room, int32 Which);
	int32 PaintSomebody(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const;
	double Clock() const { return FPlatformTime::Seconds() - Began; }
	double Long() const; // seconds that a shot lasts

	TArray<FLayer> Layers;
	FImpactSums Sums;
	TArray<FNote> Notes;
	TArray<int32> Deck; // the formulas still to come before any of them comes again
	FRandomStream Dice;
	FVector2f LaidFor = FVector2f::ZeroVector;
	double Began = 0, RestsAt = -1;
	int32 Shot = -1;
	bool bSomebody = false;
};
