#pragma once

#include "CoreMinimal.h"
#include "ImpactAttack.h"
#include "ImpactCore/Air.h"
#include "Styling/SlateTypes.h"
#include "Widgets/SCompoundWidget.h"

#include <memory>

class AImpactController;
class AImpactPawn;
class AImpactScene;

// Inputs on the left, results on the right, timeline along the bottom.
class SImpactPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactPanel) {}
		SLATE_ARGUMENT(AImpactScene*, Scene)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	enum class EWay // in: what the questions are about
	{
		Asteroid,
		Weapon,
		War,
	};
	void GoTo(int32 Step); // of the questions asked first
	void Take(EWay Which);
	void ShowPage(int32 Index) { Page = Index; } // Impact, Whole world, Your location
	static constexpr double FarthestLog = 5.301; // the distance slider ends at the far side of the world, 100 m x 10^this

private:
	TSharedRef<SWidget> Inputs();
	// The same controls serve the first steps and the full list of settings.
	TSharedRef<SWidget> DiameterControl();
	TSharedRef<SWidget> DensityControl();
	TSharedRef<SWidget> SpeedControl();
	TSharedRef<SWidget> AngleControl();
	TSharedRef<SWidget> HeadingControl();
	TSharedRef<SWidget> FluidButtons();
	TSharedRef<SWidget> PickButton(bool bHome, const TCHAR* Label);
	void SetImpactPlace(double Latitude, double Longitude);

	// In ImpactWizard.cpp
	TSharedRef<SWidget> Wizard();
	TSharedRef<SWidget> WizardButtons(); // stay in view below a long page
	TSharedRef<SWidget> Choice(const FString& Name, const FString& About, TFunction<void()> Action, TFunction<bool()> Active);
	void Simulate();
	bool IsSettingUp() const;
	int32 Step = 0;
	EWay Way = EWay::Asteroid;
	enum class EQuestion
	{
		What, Made, Size, Path, Where, Ready,		  // an asteroid
		Weapon, Height, Many, Plans, ReadyAttack, // nuclear weapons
	};
	TConstArrayView<EQuestion> Asked() const; // in this order

	// In ImpactAttackPanel.cpp
	bool IsNuclear() const;
	bool IsWar() const;
	void ChangePlan(TFunctionRef<void(FImpactAttack::FPlan&)> Change);
	TSharedRef<SWidget> WeaponPage();
	TSharedRef<SWidget> HeightPage();
	TSharedRef<SWidget> ManyPage();
	TSharedRef<SWidget> PlansPage();
	TSharedRef<SWidget> ReadyAttackPage();
	TSharedRef<SWidget> ExpectAttack();
	TSharedRef<SWidget> AttackInputs();
	TSharedRef<SWidget> AttackPage();
	TSharedRef<SWidget> DoseTable();
	TSharedRef<SWidget> YieldControl();
	TSharedRef<SWidget> HeightControl();
	TSharedRef<SWidget> CountControl();
	TSharedRef<SWidget> SpacingControl();
	TSharedRef<SWidget> WindControls();
	TSharedRef<SWidget> WeaponButtons();
	void TellAttack(TFunctionRef<void(double Seconds, const TCHAR* Title, const FString& Detail)> Add) const;
	const impact::StrikeHere& HereAttacked() const;
	bool IsHit(const impact::Zone& Zone) const; // whether that reaches the observer
	mutable uint32 AttackedBy = 0;
	mutable FVector2D AttackedAt = FVector2D(1e9);
	mutable impact::StrikeHere Attacked;

	// In ImpactResults.cpp
	void TellSea(TFunctionRef<void(double Seconds, const TCHAR* Title, const FString& Detail)> Add) const;
	TSharedRef<SWidget> SeaKey();
	TSharedRef<SWidget> Results();
	TSharedRef<SWidget> ImpactPage();
	TSharedRef<SWidget> WorldPage();
	TSharedRef<SWidget> HomePage();
	TSharedRef<SWidget> History(); // of a real event, while it is the one shown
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
	TSharedRef<SWidget> Search(const TCHAR* Label, const TCHAR* Hint, TFunction<void(const FString& Name, double Latitude, double Longitude)> Chosen);
	TSharedRef<SWidget> Row(const TCHAR* Label, TFunction<FString()> Value);
	TSharedRef<SWidget> Title(TFunction<FString()> Value);
	TSharedRef<SWidget> Paragraph(const TCHAR* Text);
	static TSharedRef<SWidget> When(TFunction<bool()> Shown, TSharedRef<SWidget> Content); // hidden otherwise
	TSharedRef<SWidget> Note(TFunction<FString()> Value);
	TSharedRef<SWidget> Button(TAttribute<FText> Label, TFunction<void()> Action, TFunction<bool()> Active = nullptr);

	AImpactController* Controller() const;
	AImpactPawn* Rig() const;
	bool IsPicking() const;
	FString ImpactPlaceName() const;
	mutable FString Named;
	mutable FVector2D NamedAt = FVector2D(1e9);

	// Results that take a moment to work out, kept until something they depend on changes.
	struct FMost
	{
		double Value = 0, Seconds = 0, Where = 0;
	};
	static constexpr double TableM[] = {5e5, 1e6, 2.5e6, 5e6, 7.5e6, 1e7, 1.5e7, 2e7};
	struct FPlanetNumbers
	{
		std::shared_ptr<const impact::Air> Of;
		FMost AirK, HottestK, WindMps, HeatWm2;
		impact::Outlook Far[UE_ARRAY_COUNT(TableM)];
	};
	const FPlanetNumbers& Planet(const std::shared_ptr<const impact::Air>& Around) const;
	mutable FPlanetNumbers Numbers;

	const impact::Outlook& Here(const std::shared_ptr<const impact::Air>& Around) const;
	mutable std::shared_ptr<const impact::Air> HereOf;
	mutable double HereM = 0, HereRad = 0;
	mutable impact::Outlook HereIs;

	struct FEvent
	{
		double Seconds;
		FString Title, Detail;
	};
	const TArray<FEvent>& Story() const;
	mutable TArray<FEvent> Events;
	mutable uint64 StoryFrame = 0;

	TSharedRef<SWidget> RingList();

	int32 Page = 0;
	int32 WorldChart = 0, HomeChart = 0;

	TWeakObjectPtr<AImpactScene> Scene;
	FString ExportStatus;
	double ExportShownUntil = 0;
	// What is wrong with the text typed last, and the control it is shown under until something is changed. It does
	// not time out, because that would move the controls below from under the cursor.
	FString Mistake, MistakeLabel;
	double PlaceShownUntil = 0; // ground zero is marked on the planet for a while after it moves
	FButtonStyle ButtonStyle, MainStyle, RowStyle;
	FSliderStyle SliderStyle;
	FSlateBrush CardBrush, ValueBrush, ValueHoverBrush, SwatchBrush, SwatchOffBrush;
};
