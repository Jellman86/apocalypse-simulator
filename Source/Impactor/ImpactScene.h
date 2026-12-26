#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ImpactCore/Simulation.h"
#include "ImpactScene.generated.h"

class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USkyLightComponent;

// Holds the current scenario and draws it. Everything it shows is read from impact::Simulation, at true
// scale: one Unreal unit is one centimetre, with ground zero at the origin and the asteroid arriving
// from -X.
UCLASS()
class AImpactScene : public AActor
{
	GENERATED_BODY()

public:
	AImpactScene();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const impact::Scenario& GetScenario() const { return Scenario; }
	const impact::Simulation& Sim() const { return *Simulation; }

	// Ignored when the scenario is not valid. Keeps the current moment unless bRestart is set.
	void SetScenario(const impact::Scenario& NewScenario, bool bRestart);

	void SetTime(double Seconds);
	double GetTime() const { return Time; }
	double StartTime() const;
	double EndTime() const;
	void Restart();

	// Where the camera should look by default at the current moment, in metres.
	double SuggestedDistance() const;
	FVector SuggestedTarget() const;

	bool bPlaying = true;
	double Rate = 1.0;
	double ObserverM = 50000.0;

	// Where on Earth it happens. Only the map uses this: the physics does not depend on it.
	double LatitudeDeg = 0.0;
	double LongitudeDeg = 0.0;
	bool bShowFireball = true;
	bool bShowDebris = true;
	bool bShowBlast = true;
	bool bShowDamage = true;
	bool bShowClouds = true;

	void LoadPreset(const impact::Preset& Preset);

	// Writes a JSON summary and two CSV tables. Returns the folder, or an empty string on failure.
	FString Export() const;

private:
	double FireballDrawnM(const impact::Frame& Frame) const; // 0 when hidden or outside the model
	void BuildRock();
	void UpdateGround();
	void UpdateTrail(const impact::Frame& Frame, const FVector& Eye, double ViewM);
	void UpdateCurtain();
	void UpdateMaterials(const impact::Frame& Frame);
	void UpdateSpheres(const impact::Frame& Frame, const FVector& Eye, double ViewM);

	impact::Scenario Scenario;
	TUniquePtr<impact::Simulation> Simulation;
	double Time = 0.0;
	double GroundTime = -1.0;
	bool bGroundDirty = true;
	double PeakDeposition = 1.0;

	std::vector<double> RingM;
	double SurfaceContactTime() const; // when the front of the asteroid touches the ground
	TArray<FVector> GroundPoints, GroundNormals;

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ground;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Trail;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Curtain;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Rock;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Stars;
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Glow;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Fireball;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Blast;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GroundMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FireballMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BlastMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DustMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StarMaterial;
};
