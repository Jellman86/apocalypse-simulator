#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Simulation.h"
#include "InputCoreTypes.h"

class AImpactController;
class AImpactMode;
class AImpactPawn;
class AImpactScene;
class SWidget;

// Behind -ImpactControls: works every control with mouse and keyboard events sent through Slate, checks what
// the simulator did, saves screenshots to Saved/Controls and quits. Only runs offscreen, because on screen it
// would move the user's own cursor.
class FImpactControls : public TSharedFromThis<FImpactControls>
{
public:
	explicit FImpactControls(AImpactMode& Owner);
	void Tick();

private:
	// The script. Each step runs a few frames after the one before.
	void Plan();
	void PlanStart();
	void PlanPresetsAndPlayback();
	void PlanSliders();
	void PlanTyping();
	void PlanTimeline();
	void PlanPicking();
	void PlanCloseUp();
	void PlanPlaces();
	void PlanMap();
	void PlanNuclear();
	void PlanWar();
	void PlanSea();
	void PlanExport();
	void PlanFluid();

	void Do(TFunction<void()> Action);
	void Wait(double Seconds);
	void Until(double Seconds, TFunction<bool()> Ready); // goes on after that long at the latest
	void Check(const FString& Name, TFunction<FString()> Problem); // passes when the problem is empty
	void Shot(const FString& Name);
	void Render(int32 Percent); // the steps between screenshots run faster at a low resolution
	void Click(const FString& Label);
	void ClickAt(TFunction<FVector2D()> Where);
	void Drag(const FString& Slider, double Place, bool bRelease = true); // Place runs from 0 to 1
	void Enter(const FString& Label, const FString& Text, FKey Finish = EKeys::Enter);
	void Type(const FString& Typed, FKey Finish); // into the box that has the keyboard
	void Press(FKey Key);
	void CheckMap(const FString& Name);
	void CheckRing(const FString& Name, const char* Ring, double TowardsDegrees, bool bThere);

	// Input, in viewport pixels.
	void Move(const FVector2D& To);
	void Button(bool bDown);
	void Key(FKey Which, TCHAR Character = 0);

	TSharedPtr<SWidget> Find(TFunctionRef<bool(SWidget&)> Wanted) const;
	FString AtStart() const;
	TSharedPtr<SWidget> Tagged(const FString& Tag) const;
	TSharedPtr<SWidget> Text(const FString& Shown) const;
	FString ErrorShown(const FString& Label) const; // the message under a control, or empty
	FVector2D Centre(const TSharedPtr<SWidget>& Widget) const;
	FVector2D PlaceOnScreen(double Latitude, double Longitude) const;
	FString CompareWithMap(int32 Width, int32 Height, const TArray<FColor>& Pixels) const;

	AImpactScene& Scene() const;
	AImpactController& Player() const;
	AImpactPawn& Rig() const;
	const impact::Scenario& Now() const;

	AImpactMode& Mode;
	TArray<TFunction<void()>> Steps;
	int32 Next = 0;
	int32 WaitFrames = 0;
	double ResumeAt = 0;
	int32 Checks = 0, Failed = 0, Shots = 0;

	int32 Changes = 0, Finishes = 0; // how often the scene's two delegates fired
	impact::Scenario Before;
	double Saved = 0, SavedLatitude = 0, SavedLongitude = 0;
	TArray<FString> OldExports;
	FString MapProblem;
	double RingMatch = 0; // how far the nearest colour is from the ring's
	FString TimeProblem;	 // the first moment outside the timeline
	double Deadline = 0;	 // of the Until step under way, or 0
	double FluidLead = -1e30; // how far playback ever got ahead of the fluid simulation, in seconds
	double LowestEyeM = 1e30; // height of the camera above the smooth ground
};
