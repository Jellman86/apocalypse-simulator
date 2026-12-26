#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ImpactMode.generated.h"

class AImpactScene;
class UCameraComponent;

// Orbits ground zero. Follows the action until the user takes over.
UCLASS()
class AImpactPawn : public APawn
{
	GENERATED_BODY()

public:
	AImpactPawn();
	virtual void Tick(float DeltaSeconds) override;
	void Orbit(double Yaw, double Pitch);
	void Zoom(double Steps);
	void Follow() { bFollow = true; bPlanet = false; YawDeg = -90; PitchDeg = 16; }
	void ShowPlanet() { bFollow = true; bPlanet = true; YawDeg = -90; PitchDeg = 24; }
	bool IsPlanet() const { return bPlanet; }
	void Snap() { bSnap = true; }

private:
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	double YawDeg = -90; // looking north
	double PitchDeg = 16;
	double DistanceM = 200000;
	FVector TargetM = FVector::ZeroVector;
	bool bFollow = true;
	bool bPlanet = false;
	bool bSnap = true;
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

private:
	AImpactPawn* Rig() const { return Cast<AImpactPawn>(GetPawn()); }
	void StartDrag();
	void StopDrag();
	void ZoomIn();
	void ZoomOut();
	void TogglePlay();
	void RestartEvent();
	void FollowAction();
	void PlanetView();
	bool bDragging = false;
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

private:
	void TickCaptures();

	// -ImpactShots renders a fixed set of moments to Saved/Shots and quits.
	int32 Shot = -1;
	int32 ShotFrames = 0;
	double ShotSeconds = 0;
	double FrameSeconds = 0;
};
