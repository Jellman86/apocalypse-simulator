#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Air.h"
#include "Widgets/SLeafWidget.h"

#include <memory>

class AImpactScene;

// One quantity through the day after the impact, with the moment shown and, under the mouse, any other. A click goes
// there.
class SDayChart : public SLeafWidget
{
public:
	struct FSeries
	{
		uint32 Key = 0; // changes whenever the values would, apart from new air
		TFunction<double(const impact::Air&, double Seconds)> Value; // NaN where there is none
		TFunction<FString(double)> Write;
		double Least = 1e-6; // between two lines across, or both could read the same
	};
	SLATE_BEGIN_ARGS(SDayChart) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AImpactScene>, Scene)
		SLATE_ARGUMENT(TFunction<FSeries()>, Series)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(300, 150); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const override { return FCursorReply::Cursor(EMouseCursor::Hand); }

private:
	void Fill(const std::shared_ptr<const impact::Air>& Around, const FSeries& S) const;
	double ShareAt(const FGeometry& Geometry, const FVector2D& Screen) const; // of the day, under a point on the screen
	TWeakObjectPtr<AImpactScene> Scene;
	TFunction<FSeries()> Series;
	mutable std::shared_ptr<const impact::Air> Shown;
	mutable uint32 ShownKey = 0;
	mutable TArray<double> Values;
	mutable double Low = 0, High = 1, Step = 1;
};
