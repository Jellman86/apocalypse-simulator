#include "ImpactHand.h"

#include "ImpactMode.h"

FVector2D SImpactHand::PixelOf(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	FVector2D Whole = FVector2D(Geometry.GetLocalSize());
	if (const AImpactController* Player = Controller())
	{
		int32 Wide = 0, High = 0;
		Player->GetViewportSize(Wide, High);
		if (Wide > 0 && High > 0)
			Whole = FVector2D(Wide, High);
	}
	return FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) / FVector2D(Geometry.GetLocalSize()) * Whole;
}

FReply SImpactHand::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	// Fingers are for AImpactController::InputTouch.
	if (Event.IsTouchEvent() || Held.IsValid() || !Controller())
		return Held.IsValid() ? FReply::Handled() : FReply::Unhandled();
	Held = Event.GetEffectingButton();
	Controller()->Press(PixelOf(Geometry, Event), Held == EKeys::LeftMouseButton, Held != EKeys::LeftMouseButton || Event.IsShiftDown());
	return FReply::Handled().CaptureMouse(SharedThis(this));
}

FReply SImpactHand::OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!Held.IsValid() || !Controller())
		return FReply::Unhandled(); // the picture wants to know where the pointer is
	Controller()->Pull(PixelOf(Geometry, Event));
	return FReply::Handled();
}

FReply SImpactHand::OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (!Held.IsValid())
		return FReply::Unhandled();
	if (Event.GetEffectingButton() != Held)
		return FReply::Handled(); // the other one of two
	Held = FKey();
	if (Controller())
	{
		Controller()->Pull(PixelOf(Geometry, Event));
		Controller()->LetGo();
	}
	return FReply::Handled().ReleaseMouseCapture();
}

void SImpactHand::OnMouseCaptureLost(const FCaptureLostEvent&)
{
	if (Held.IsValid() && Controller())
		Controller()->LetGo(false);
	Held = FKey();
}
