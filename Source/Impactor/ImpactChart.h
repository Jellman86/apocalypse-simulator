#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Danger.h"
#include "Widgets/SLeafWidget.h"

class AImpactScene;

// One quantity through the time after the impact, a day or years, with the moment shown and, under the mouse, any other. A click goes
// there.
class SDayChart : public SLeafWidget
{
public:
	struct FSeries
	{
		uint64 Key = 0;	  // changes whenever the values would
		double Until = 0; // seconds. 0 = nothing to draw
		TFunction<double(double Seconds)> Value; // NaN where there is none
		TFunction<FString(double)> Write;
		double Least = 1e-6; // between two lines across, or both could read the same
		TFunction<double(double Seconds)> Usual = nullptr; // what it would have been without all this, as a fainter line
		bool bApart = false; // on a time of its own, and not that of the scene
		TFunction<FString(double)> Tell = nullptr; // for the one value above the line, if not as beside the lines across
		struct FMark
		{
			double Value;
			bool bMost, bBelow;
		};
		TArray<FMark> Marks = {}; // from where on people die, and most of them
		// The same limits for a chart whose numbers are so many times those of the map, and start that much higher.
		static TArray<FMark> MarksOf(const impact::Dangers& Dangers, double Times = 1, double Plus = 0);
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
	void Fill(const FSeries& S) const;
	double ShareAt(const FGeometry& Geometry, const FVector2D& Screen) const; // of the day, under a point on the screen
	TWeakObjectPtr<AImpactScene> Scene;
	TFunction<FSeries()> Series;
	mutable uint64 ShownKey = 0;
	mutable double ShownUntil = 0;
	mutable TArray<double> Values, Usual;
	mutable double Low = 0, High = 1, Step = 1;
};
