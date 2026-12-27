#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Widgets/SLeafWidget.h"

class AImpactController;
class AImpactScene;

// Drawn over the picture: names of towns, rings for how far each effect reaches, ground zero with an
// arrow along the asteroid's path, nuclear explosions, the observer, and the place under the cursor while one is being
// picked.
class SPlaceMarkers : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPlaceMarkers) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AImpactScene>, Scene)
		SLATE_ATTRIBUTE(bool, ShowGroundZero)
		SLATE_ATTRIBUTE(bool, ShowObserver)
		SLATE_ARGUMENT(TArray<TWeakPtr<SWidget>>, Above) // names keep clear of these
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;

private:
	struct FCanvas;
	void DrawTowns(const FCanvas& Canvas) const;
	void DrawRings(const FCanvas& Canvas) const;
	void DrawBombs(const FCanvas& Canvas) const;
	void DrawRingNames(const FCanvas& Canvas) const;
	void DrawGroundZero(const FCanvas& Canvas) const;
	void DrawWayIn(const FCanvas& Canvas) const;
	void DrawObserver(const FCanvas& Canvas) const;
	void DrawCursor(const FCanvas& Canvas) const;

	TWeakObjectPtr<AImpactScene> Scene;
	TAttribute<bool> ShowGroundZero, ShowObserver;
	FSlateBrush LabelBrush, DotBrush, FlashBrush, TagBrush;
	TArray<TWeakPtr<SWidget>> Above;
	TArray<FBox2D> Cards(const FGeometry& Geometry) const; // where those are
};
