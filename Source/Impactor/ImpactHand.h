#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AImpactController;

// Lies between the picture and the panels, and turns the picture for any button that is held down. It goes by where each click and
// movement says it was: asked once a frame, a mouse seems to have done nothing between two of them, however far it went.
class SImpactHand : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactHand) {}
		SLATE_ARGUMENT(TFunction<AImpactController*()>, Controller)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args) { Controller = Args._Controller; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32 Layer, const FWidgetStyle&, bool) const override { return Layer; }
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event) override { return OnMouseButtonDown(Geometry, Event); }
	virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override;

private:
	FVector2D PixelOf(const FGeometry& Geometry, const FPointerEvent& Event) const; // of the whole window
	TFunction<AImpactController*()> Controller;
	FKey Held;
};
