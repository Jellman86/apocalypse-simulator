#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ImpactMode.generated.h"

class AImpactScene;
class FImpactControls;
class SImpactPanel;
class UCameraComponent;

// Orbits ground zero, or stands where the observer is and looks around. Follows the action until the user takes
// over. The map looks straight down with north up. While a place is being picked, the planet view does the same.
UCLASS()
class AImpactPawn : public APawn
{
	GENERATED_BODY()

public:
	AImpactPawn();
	virtual void Tick(float DeltaSeconds) override;
	void Orbit(double Yaw, double Pitch);
	void TurnMap(double Latitude, double Longitude); // by this much
	bool IsFlying() const { return Flight > 0.001; } // from one view to another
	void Zoom(double Steps);
	enum class EView
	{
		CloseUp,
		Planet,
		Map,
		Home,
	};
	EView GetView() const { return View; }
	void Follow() { bFollow = bMoved = true; View = EView::CloseUp; YawDeg = -90; PitchDeg = 16; }
	void ShowPlanet() { bFollow = bMoved = true; View = EView::Planet; YawDeg = -90; PitchDeg = 24; }
	void ShowMap() { bFit = bMoved = true; View = EView::Map; } // of everywhere the rings reach, and the observer
	void LookFromHome() { bMoved = true; View = EView::Home; TurnDeg = 0; UpDeg = 14; FieldDeg = WideDeg; }
	void Show(EView Which);
	// While setting up: the planet with the asteroid's path, from the side, or from above to choose places.
	void ShowWayIn(bool bFromAbove) { ShowPlanet(); PitchDeg = bFromAbove ? 58 : 20; }
	bool IsPlanet() const { return View == EView::Planet; }
	bool IsMap() const { return View == EView::Map; }
	bool IsAtHome() const { return View == EView::Home; }
	void Snap() { bSnap = true; }

private:
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	double YawDeg = -90; // looking north in the planet view, and across the asteroid's path in the close-up
	double PitchDeg = 16;
	double DistanceM = 200000;
	FVector TargetM = FVector::ZeroVector;
	EView View = EView::CloseUp;
	bool bFollow = true;
	bool bSnap = true;
	bool bMoved = false; // to another view, so fly there

	// At the observer's place, looking towards ground zero to begin with.
	static constexpr double WideDeg = 75;
	double TurnDeg = 0, UpDeg = 0, FieldDeg = WideDeg;

	// Straight down, for the map and while picking. The map fits itself to what is on it until it is moved.
	bool bGlobe = false, bWasPicking = false, bFit = false;
	double GlobeHeightM = 0;
	double MiddleLatitude = 0, MiddleLongitude = 0;

	// Kept in Earth's axes, so that moving ground zero does not make the flight jump.
	struct FView
	{
		FVector Eye, Forward, Up;
	};
	FView Last, From;
	double Flight = 0; // share of the way still to go
};

UCLASS()
class AImpactController : public APlayerController
{
	GENERATED_BODY()

public:
	AImpactController();
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaSeconds) override;

	// While picking, a click on Earth moves ground zero there, or the observer. Escape cancels.
	void SetPicking(bool bPick, bool bHome = false);
	bool PlaceUnderCursor(double& Latitude, double& Longitude) const;
	bool PlaceAt(const FVector2D& Pixel, double& Latitude, double& Longitude, double* PixelM = nullptr) const;
	void TogglePlay();

private:
	AImpactPawn* Rig() const { return Cast<AImpactPawn>(GetPawn()); }
	void StartDrag();
	void StopDrag();
	void ZoomIn();
	void ZoomOut();
	void TogglePicking();
	void StopPicking();
	void RestartEvent();
	void FollowAction();
	void PlanetView();
	void HomeView();
	void MapView();
	bool bDragging = false;
	bool bClick = false; // the button is down and the mouse has not moved since
	AImpactPawn::EView BackTo = AImpactPawn::EView::Planet; // once a place has been picked
	FVector2D PressedAt = FVector2D::ZeroVector, DraggedTo = FVector2D::ZeroVector;
	void TurnGlobe(); // to keep the place that was under the cursor there
	bool bHeld = false;
	double HeldLatitude = 0, HeldLongitude = 0;
};

UCLASS()
class AImpactMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AImpactMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY() TObjectPtr<AImpactScene> Scene;
	TSharedPtr<SImpactPanel> Panel;

private:
	void TickCaptures();

	TSharedPtr<FImpactControls> Controls; // -ImpactControls works every control and quits

	// -ImpactShots renders a fixed set of moments to Saved/Shots and quits.
	int32 Shot = -1;
	int32 ShotFrames = 0;
	FString ShotPreset;
	double ShotSeconds = 0;
	double FrameSeconds = 0;
};
