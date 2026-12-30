#pragma once

#include "CoreMinimal.h"
#include "ImpactPass.h"
#include "Widgets/SLeafWidget.h"

// The solar system from above while a star passes: where everything is, the way it came and the way it will go. Distances are true, sizes
// are drawn. Dragging turns it and the wheel zooms.
class SImpactOrbits : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactOrbits) {}
		SLATE_ARGUMENT(TFunction<const FImpactPass*()>, Pass)
		SLATE_ARGUMENT(TFunction<double()>, Days) // since the start
		SLATE_ATTRIBUTE(FMargin, Room) // that is covered by panels
		SLATE_ATTRIBUTE(double, Ahead) // for how many years to show where the Earth will go
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	void Turn(double Yaw, double Pitch, double Closer);
	void Reset() { Zoom = 1, Turned = 0, Raised = 52; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(400, 300); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual void Tick(const FGeometry& Geometry, const double Clock, const float Passed) override;
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& Event) override;
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(HasMouseCapture() ? EMouseCursor::GrabHandClosed : EMouseCursor::GrabHand); }

private:
	TFunction<const FImpactPass*()> Pass;
	TFunction<double()> Days;
	TAttribute<FMargin> Room;
	TAttribute<double> Ahead;
	double Zoom = 1, Turned = 0, Raised = 52; // degrees
	double Wide = 0; // au from the middle to the edge, before the zoom. It follows what there is to see
	FVector2D Gone = FVector2D::ZeroVector; // of a finger or the mouse, to tell a drag from a click
};
