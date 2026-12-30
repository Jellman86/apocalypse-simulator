#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

class AImpactController;
class AImpactScene;

// Drawn over the picture: names of towns, rings for how far each effect reaches, numbers along the lines of a coloured
// map, ground zero, the asteroid's path, nuclear explosions, the observer, and what is under the pointer.
class SPlaceMarkers : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPlaceMarkers) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AImpactScene>, Scene)
		SLATE_ARGUMENT(TArray<TWeakPtr<SWidget>>, Above) // names keep clear of these
		SLATE_ARGUMENT(TFunction<bool()>, Alone) // when only the next one is there, for a picture to keep
		SLATE_ARGUMENT(TWeakPtr<SWidget>, AlwaysAbove)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;

private:
	struct FCanvas;
	void DrawTowns(const FCanvas& Canvas) const;
	mutable TArray<FVector2f> TownSizes; // of their names on the screen, zero where nobody has asked yet
	mutable float TownScale = 0;
	mutable FString TownsIn; // the language they were measured in
	void DrawOnGround(const FCanvas& Canvas, TConstArrayView<FVector3f> Line, const FLinearColor& Colour) const;
	void DrawRings(const FCanvas& Canvas) const;
	void DrawFault(const FCanvas& Canvas) const;
	void DrawHorizon(const FCanvas& Canvas) const;
	void DrawStorm(const FCanvas& Canvas) const;
	void DrawJourney(const FCanvas& Canvas) const;
	void DrawBombs(const FCanvas& Canvas) const;
	void DrawPieces(const FCanvas& Canvas) const;
	void DrawRingNames(const FCanvas& Canvas, bool bRings) const;
	void DrawStops(const FCanvas& Canvas) const;
	void DrawGroundZero(const FCanvas& Canvas) const;
	void DrawWayIn(const FCanvas& Canvas) const;
	void DrawMoon(const FCanvas& Canvas) const;
	void DrawObserver(const FCanvas& Canvas) const;
	void DrawFog(const FCanvas& Canvas) const;
	void DrawPointer(const FCanvas& Canvas) const;
	void DrawTag(const FCanvas& Canvas, const FVector2D& Mouse, const FString& Loud, const FString& Rest, const FString& Dead) const;

	TWeakObjectPtr<AImpactScene> Scene;
	FSlateBrush DotBrush, FlashBrush;
	mutable FString PointedName; // of the place under the pointer, and where that is
	mutable FVector2D PointedAt = FVector2D(1e9);
	TArray<TWeakPtr<SWidget>> Above;
	TFunction<bool()> Alone;
	TWeakPtr<SWidget> AlwaysAbove;
	TArray<FBox2D> Cards(const FGeometry& Geometry) const; // where those are
};
