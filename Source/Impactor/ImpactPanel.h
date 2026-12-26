#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Simulation.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SCompoundWidget.h"

class AImpactScene;
class SVerticalBox;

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

	// A slider over [Low, High], logarithmic or even, bound to one scenario field.
	TSharedRef<SWidget> Slider(const TCHAR* Label, double impact::Scenario::*Field, double Low, double High, bool bLog,
		TFunction<FString(double)> Format);
	TSharedRef<SWidget> Slider(const TCHAR* Label, TFunction<double()> Read, TFunction<void(double)> Write, double Low, double High, bool bLog,
		TFunction<FString(double)> Format);
	TSharedRef<SWidget> Row(const TCHAR* Label, TFunction<FString()> Value);
	TSharedRef<SWidget> Button(TAttribute<FText> Label, TFunction<void()> Action, TFunction<bool()> Active = nullptr);

	TWeakObjectPtr<AImpactScene> Scene;
	FString ExportStatus;
	FButtonStyle ButtonStyle;
	FSlateBrush CardBrush;
};
