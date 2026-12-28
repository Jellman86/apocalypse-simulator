#pragma once

#include "CoreMinimal.h"
#include "ImpactSums.h"
#include "Math/RandomStream.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class AImpactScene;
class UTexture2D;

// The picture of the loading screen. The formulas that the simulation works with scroll past, near ones and far ones, with the numbers
// of this event in them, and behind them the Earth turns, with the place where it is about to happen and how far the work has got.
// Unless people really died of it, a few formulas have crept in that prove nothing at all. All of this is drawn, not simulated.
class SImpactScroll : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactScroll) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&) {}
	void Begin(const AImpactScene& Scene, bool bSolemn);
	void SetShare(double Of) { Share = Of; } // of the work that is done
	void Rest() { RestsAt = FPlatformTime::Seconds(); } // everything is worked out
	void End();

	virtual void Tick(const FGeometry& Geometry, double Now, float DeltaSeconds) override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(800, 400); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool) const override;

private:
	struct FNote
	{
		FImpactSum Sum;
		int32 Which;
		FVector2f At;
		double From; // when it begins to be written, by the clock of this screen
	};
	static constexpr int32 Depths = 3; // from far to near
	void Refill(int32 Depth, bool bEverywhere);
	int32 PaintEarth(const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const;
	int32 PaintNotes(int32 Depth, const FGeometry& Geometry, FSlateWindowElementList& Out, int32 Layer, float Opacity) const;
	FImpactSum Next(int32 Depth, int32& Which);
	float Clear(int32 Depth, const FNote& Note) const; // of the nearer ones, or it steps back so that both can be read
	double Clock() const { return FPlatformTime::Seconds() - Began; }

	FImpactSums Sums;
	TArray<FString> Jokes;
	TArray<FNote> Notes[Depths];
	TArray<int32> Decks[Depths]; // what is still to come before anything comes again
	TOptional<FImpactSum> Waiting[Depths]; // for room
	int32 WaitingIs[Depths] = {};
	FRandomStream Dice;
	FVector2f Room = FVector2f::ZeroVector;
	double Began = 0, RestsAt = -1;

	enum class EWhat { Place, FromSpace, Storm, Everywhere, Stops } What = EWhat::Place;
	FVector2D Where = FVector2D::ZeroVector; // latitude and longitude
	double Heading = 0, Share = 0;
	FLinearColor Accent = FLinearColor::White;
	bool bQuiet = false;
	TArray<FVector3f> Land, Towns; // points on a ball of radius 1
	TStrongObjectPtr<UTexture2D> Light; // a soft round spot
	FSlateBrush Spot;
};
