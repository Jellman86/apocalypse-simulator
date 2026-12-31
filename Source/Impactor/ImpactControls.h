#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Inside.h"
#include "ImpactCore/Layers.h"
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
	void Smoothness();
	// The script. Each step runs a few frames after the one before.
	void Plan();
	void PlanStart();
	void PlanEvents();
	void PlanSliders();
	void PlanTyping();
	void PlanTimeline();
	void PlanPlacing();
	void PlanCloseUp();
	void PlanPlaces();
	void PlanRings();
	void PlanColours();
	void PlanPeople();
	void PlanHeat();
	void PlanNuclear();
	void PlanGiants();
	void PlanQuake();
	void PlanStar();
	void PlanSolar();
	void PlanPass();
	void PlanStill();
	void PlanSunlight();
	void PlanMoon();
	void PlanComet();
	void PlanDark();
	void PlanLights();
	void PlanGuide();
	void PlanStore();
	double MoonLow() const;
	void PlanSpeed();
	void PlanSmooth();
	void PlanVolcano();
	void PlanHomes();
	void PlanSound();
	void PlanSpoken();
	void PlanSky();
	void PlanViews();
	void PlanSlips();
	void PlanReal();
	void PlanCloud();
	void PlanInside();
	void PlanHills();
	void PlanCity();
	void PlanPhotos();
	void CheckInside(const FString& Name, impact::Inside What);
	void PlanPlume();
	void PlanWar();
	void PlanSea();
	void PlanSave();
	void PlanFluid();
	void PlanLanguages();
	void PlanTouch();
	void PlanWaiting();
	void PlanBaked();
	void PlanMap();
	void PlanLook();
	void Hold(FKey Which, double Seconds);
	void Pull(FKey Which, const FVector2D& From, const FVector2D& To, bool bShift = false); // all of it between two frames
	void PlanAsk();
	void PlanSpoiled();
	void PlanChance();
	void PlanHand();
	FString AtRandom(FRandomStream& Dice); // what a visitor in a hurry might do next, and what that was
	void PlanArt();
	FString CutOff() const; // text on the screen that does not fit where it is
	FString CardClear() const;
	FString BarFits() const;
	FString CutBefore; // what it said a moment ago
	void Watch(const TCHAR* Id);  // an event from the lists on the first screen
	void Shelf(const TCHAR* Name); // which of those is open
	void Take(const TCHAR* Kind); // the settings for an asteroid, a weapon or a war
	void ToTheEnd();
	void ColourBy(const TCHAR* What, std::initializer_list<impact::Layer> Layers);

	void Do(TFunction<void()> Action);
	void Wait(double Seconds);
	void Until(double Seconds, TFunction<bool()> Ready); // goes on after that long at the latest
	void Check(const FString& Name, TFunction<FString()> Problem); // passes when the problem is empty
	void Shot(const FString& Name);
	void Render(int32 Percent); // the steps between screenshots run faster at a low resolution
	void Reveal(TFunction<TSharedPtr<SWidget>()> Which);
	void Click(const FString& Label);
	void ClickMark(const FString& Slider, double Place); // the name under it
	void ClickAt(TFunction<FVector2D()> Where);
	void Drag(const FString& Slider, double Place, bool bRelease = true); // Place runs from 0 to 1
	void Enter(const FString& Label, const FString& Text, FKey Finish = EKeys::Enter);
	void Enter(const FString& Label, TFunction<FString()> Text, FKey Finish = EKeys::Enter); // known only when its turn comes
	void Type(const FString& Typed, FKey Finish); // into the box that has the keyboard
	void Type(TFunction<FString()> Typed, FKey Finish);
	void Press(FKey Key);
	void CheckMap(const FString& Name);
	void CheckColours(const FString& Name);
	void CheckCloud(const FString& Name);
	void CheckCloudSeen(const FString& Name);
	bool FogAt(double Seconds);
	// Waits as Until() does while a background task runs, and notes how its progress bar moves.
	void Trace(FName Kind, double Seconds, TFunction<bool()> Ready);
	void CheckTrace(const FString& Name);
	TArray<FVector2D> Traced; // the time and the share done
	double TracedFrom = 0, TracedTo = 0;
	void CheckRing(const FString& Name, const char* Ring, double TowardsDegrees, bool bThere);

	// Input, in viewport pixels.
	void Move(const FVector2D& To);
	void Button(bool bDown);
	void Finger(int32 Which, const FVector2D& At, ETouchType::Type What); // on a touch screen
	void Tap(TFunction<FVector2D()> Where);
	void Key(FKey Which, TCHAR Character = 0);

	TSharedPtr<SWidget> Find(TFunctionRef<bool(SWidget&)> Wanted) const;
	FString AtStart() const;
	TSharedPtr<SWidget> Tagged(const FString& Tag) const;
	TSharedPtr<SWidget> Text(const FString& Shown) const;
	FString ErrorShown(const FString& Label) const; // the message under a control, or empty
	FVector2D Centre(const TSharedPtr<SWidget>& Widget) const;
	FVector2D OnTrack(const FString& Slider, double Share, bool bName = false) const;
	FVector2D PlaceOnScreen(double Latitude, double Longitude) const;
	FString CompareWithMap(int32 Width, int32 Height, const TArray<FColor>& Pixels) const;
	void CheckLit(const FString& Name); // that the ground in the middle of the picture is not dark
	FString CompareWithKey(int32 Width, int32 Height, const TArray<FColor>& Pixels) const;

	AImpactScene& Scene() const;
	AImpactController& Player() const;
	AImpactPawn& Rig() const;
	const impact::Scenario& Now() const;

	AImpactMode& Mode;
	TArray<TFunction<void()>> Steps;
	int32 Next = 0;
	int32 WaitFrames = 0;
	double FrameSeconds = 0; // on average over the last few
	double ResumeAt = 0;
	int32 Checks = 0, Failed = 0, Shots = 0;

	int32 Changes = 0, Finishes = 0; // how often the scene's two delegates fired
	impact::Scenario Before;
	double Saved = 0, SavedLatitude = 0, SavedLongitude = 0;
	FVector2D Shares = FVector2D::ZeroVector; // how often something was seen, and how often it was looked for
	bool bSaved = false;
	TArray<FString> OldExports;
	FString MapProblem;
	int32 Miscoloured = 0; // pictures of maps in the wrong colours
	TArray<FColor> Without; // the same picture with nothing in the way
	double RingSeen = 0; // the share of a stretch of it that is on the screen
	FString TimeProblem;	 // the first moment outside the timeline
	double Deadline = 0;	 // of the Until step under way, or 0
	double FluidLead = -1e30; // how far playback ever got ahead of the fluid simulation, in seconds
	double LowestEyeM = 1e30; // height of the camera above the smooth ground
};
