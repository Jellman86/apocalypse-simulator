#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Simulation.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SCompoundWidget.h"

class AImpactController;
class AImpactScene;

// Inputs on the left, results on the right, timeline along the bottom.
class SImpactPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactPanel) {}
		SLATE_ARGUMENT(AImpactScene*, Scene)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);

private:
	TSharedRef<SWidget> Inputs();
	TSharedRef<SWidget> Results();
	TSharedRef<SWidget> Timeline();

	// One quantity the user can set: a value that can be typed over, above a slider.
	struct FControl
	{
		const TCHAR* Label;
		double Low, High;
		double Step = 0;       // the slider moves in steps of this; 0 = three significant figures on a log scale
		bool bZero = false;    // the far left of a log slider means zero
		TArray<TPair<const TCHAR*, double>> Units; // accepted after a typed number, and what each multiplies it by
		TFunction<FString(double)> Format;
		TFunction<FString()> Note; // shown beside the label
		TFunction<double()> Read;
		TFunction<void(double)> Write;
		TFunction<FString(double)> Problem; // why a typed value is not allowed, or empty

		double Place() const; // slider position, 0 to 1
		double ValueAt(double Place) const;
		FString Type(const FString& Text) const; // applies typed text, or returns what is wrong with it
	};
	TSharedRef<SWidget> Control(FControl Settings);
	TSharedRef<SWidget> Control(FControl Settings, double impact::Scenario::*Field);
	TSharedRef<SWidget> Control(FControl Settings, double AImpactScene::*Field, const TCHAR* Problem);
	TSharedRef<SWidget> Row(const TCHAR* Label, TFunction<FString()> Value);
	TSharedRef<SWidget> Button(TAttribute<FText> Label, TFunction<void()> Action, TFunction<bool()> Active = nullptr);

	AImpactController* Controller() const;
	bool IsPicking() const;

	TWeakObjectPtr<AImpactScene> Scene;
	FString ExportStatus;
	// What is wrong with the text typed last, and the control it is shown under until something is changed. It does
	// not time out, because that would move the controls below from under the cursor.
	FString Mistake, MistakeLabel;
	double PlaceShownUntil = 0; // ground zero is marked on the planet for a while after it moves
	FButtonStyle ButtonStyle;
	FSliderStyle SliderStyle;
	FSlateBrush CardBrush, ValueBrush, ValueHoverBrush;
};
