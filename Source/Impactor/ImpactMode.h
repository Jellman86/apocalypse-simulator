#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ImpactCloud.h"
#include "ImpactMode.generated.h"

class AImpactScene;
class FImpactControls;
class SImpactPanel;
class UCameraComponent;

// Orbits ground zero, or stands where the observer is and looks around. Follows the action until the user takes
// over. The map looks straight down with north up.
UCLASS()
class AImpactPawn : public APawn
{
	GENERATED_BODY()

public:
	AImpactPawn();
	virtual void Tick(float DeltaSeconds) override;
	void Orbit(double Yaw, double Pitch);
	// What the other mouse button does: tilts and turns the map, and moves sideways over the ground in the close-up. From space it turns
	// the head. At home there is nothing but turning the head.
	void Lean(double Yaw, double Pitch);
	void Round(double Yaw, double Pitch); // round what is in the middle, whichever of the two that takes
	bool IsTurned() const { return View == EView::Map ? TiltDeg > 0.5 || FMath::Abs(BearingDeg) > 0.5 : bTurned; }
	bool HasLeaned() const { return bLeaned; } // ever
	bool IsFarOff() const; // in space, where there is no ground to move over
	void Straighten(); // as it was when this view was opened
	double FacesDeg() const; // clockwise from north
	double TiltedDeg() const { return TiltDeg; } // the map
	bool IsTiltedMost(double Sign) const; // the map, so that it goes no further that way
	void TurnMap(double Latitude, double Longitude); // by this much
	void Slide(const FVector2D& Held, const FVector2D& Seen); // the map, so that the one place gets to where the other is seen now
	bool IsFlying() const { return Flight > 0.001; } // from one view to another
	void Zoom(double Steps);
	enum class EView
	{
		CloseUp,
		Planet,
		Map,
		Home,
		Orbits, // the solar system, which SImpactOrbits draws. The camera behind it stays with the planet
	};
	EView GetView() const { return View; }
	void Follow() { bFollow = bMoved = true; View = EView::CloseUp; YawDeg = -90; PitchDeg = 16; Settle(); }
	void ShowPlanet();
	void ShowOrbits();
	void ShowMap() { bFit = bMoved = true; View = EView::Map; Settle(); } // of everywhere the rings reach, and the observer
	void HoldMap(); // as it is right now, whatever changes
	void LookDownOn(double Latitude, double Longitude, double ReachM); // on the map, with this much around it
	void LookFromHome();
	void Show(EView Which);
	bool IsPlanet() const { return View == EView::Planet; }
	bool IsMap() const { return View == EView::Map; }
	bool IsHome() const { return View == EView::Home; }
	bool IsOrbits() const { return View == EView::Orbits; }
	bool IsAtHome() const { return View == EView::Home; }
	void Snap() { bSnap = true; }
	double AboveGroundM = 1e30; // of the eye in the last picture, for checks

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

	FVector Stood = FVector::ForwardVector; // the middle of the map when it was last drawn, as a direction from the Earth's centre
	bool bLeaned = false;
	void Settle() { bTurned = false; TiltDeg = BearingDeg = 0; Strolled = FQuat::Identity; HeadDeg = FVector2D::ZeroVector; }
	bool bTurned = false; // by hand
	double TiltDeg = 0, BearingDeg = 0; // of the map: from straight down, and which way is up on it
	static constexpr double MostTiltDeg = 72;
	FQuat Strolled = FQuat::Identity; // around the Earth's centre, from where the close-up would look by itself
	FVector2D HeadDeg = FVector2D::ZeroVector; // from space: to the right, and up

	// At the observer's place, looking towards ground zero to begin with.
	static constexpr double WideDeg = 75;
	double TurnDeg = 0, UpDeg = 0, FieldDeg = WideDeg, ShakenS = 0;

	// A Moon that comes closer stays in the picture, until the user turns it. From space the eye goes round the Earth by `BesideDeg`, and
	// looks from `AboveDeg` over the equator. The Moon is then `AsideDeg` further east than the eye.
	void FollowMoon(const class AImpactScene& Scene, float DeltaSeconds);
	double BesideDeg = 0, AboveDeg = 8, AsideDeg = 0;
	// And at home it looks up as a cloud rises, or to where an asteroid bursts, without losing the horizon.
	void FollowCloud(const AImpactScene& Scene, float DeltaSeconds);
	bool HasJumped(const AImpactScene& Scene); // to another view or another moment, so nothing has to ease in
	bool bByItself = false, bRan = false;
	double SeenS = 0;

	// Straight down. The map fits itself to what is on it until it is moved.
	bool bFit = false;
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
	virtual bool InputTouch(const FTouchId Touch, const ETouchType::Type Type, const FVector2D& At, const float Force, const uint64 Timestamp) override;
	virtual bool InputGesture(const FInputDeviceId Device, EGestureEvent Gesture, EGesturePhase Phase, const FVector2D& Delta, bool bInverted, const uint64 Timestamp) override;

	// Where the mouse is, or where a finger last was. False if neither is over the picture.
	bool Pointer(FVector2D& At) const;
	bool IsTouched() const { return bTouched; } // rather than worked with a mouse
	// The next click on the map says where the observer is. Escape cancels.
	void PickHome(bool bPick);
	bool IsDragging() const { return bDragging && !bClick; }
	bool PlaceUnderCursor(double& Latitude, double& Longitude) const;
	TOptional<UImpactCloud::FReading> InsideUnderCursor() const; // of a cloud that is cut open
	bool PlaceAt(const FVector2D& Pixel, double& Latitude, double& Longitude, double* PixelM = nullptr) const;
	int32 PieceUnderCursor() const; // of a comet, once it has hit and the map is shown. -1 if there is none
	void TogglePlay();
	void PlayWaiting();
	bool IsSteering() const; // an arrow key is down

	// From SImpactHand, in pixels of the whole window. Only the left button places anything.
	void Press(const FVector2D& At, bool bPlaces, bool bLean = false);
	void Pull(const FVector2D& To);
	void LetGo(bool bPlaces = true);
	TWeakPtr<SWidget> Hand;
	bool IsOverPicture() const { return bTouched || (Hand.IsValid() && Hand.Pin()->IsHovered()); } // and not over a panel

private:
	AImpactPawn* Rig() const { return Cast<AImpactPawn>(GetPawn()); }
	void Turn(const FVector2D& To);
	void Steer(float DeltaSeconds); // with the arrow keys
	void FoldPanels();
	SImpactPanel* Panel() const;
	bool IsListening() const; // to the keys that turn the view
	void ZoomBy(double Steps);
	bool IsLeaning() const; // Shift is down
	bool bLeaning = false; // during this drag
	double Fine() const;
	void StartDrag();
	void StopDrag();
	void ZoomIn();
	void ZoomOut();
	void StopPicking();
	void RestartEvent();
	void FollowAction();
	void PlanetView();
	void PlanetOr(bool bFar);
	bool bFromOrbits = false; // where to go back to once a place has been picked
	void HomeView();
	void MapView();
	// One finger does what the mouse does with its button down. Two turn the view and zoom.
	FVector2D Finger[2] = {FVector2D::ZeroVector, FVector2D::ZeroVector};
	bool bDown[2] = {false, false};
	bool bTouched = false;
	bool bDragging = false;
	bool bClick = false; // the button is down and the mouse has not moved since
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
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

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
