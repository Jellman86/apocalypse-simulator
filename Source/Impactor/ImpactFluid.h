#pragma once

#include "Components/SceneComponent.h"
#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/FluidRun.h"
#include "ImpactFluid.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UTexture2D;

// Runs the fluid simulation in the background and draws the rock, the spray and the glowing sky it produces.
// The simulation and the meshes are worked out on other threads; the game thread only hands them over.
UCLASS()
class UImpactFluid : public USceneComponent
{
	GENERATED_BODY()

public:
	UImpactFluid();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// Detail is the number of particles across the asteroid. Replaces any run already going.
	void Start(const impact::Scenario& Scenario, double Detail);
	void Poll(); // finishes async bake load and kicks off async cache save when uncut work completes
	void Stop();
	void Finish(); // with what is known by now
	bool IsRunning() const { return Run != nullptr || Loading.IsValid(); }
	double GetDetail() const { return Across; }

	const impact::FluidSettings& Settings() const { return Used; }
	void SetSun(const FVector& Direction, double Seconds); // towards it
	impact::FluidProgress Progress() const { return Run ? Run->progress() : impact::FluidProgress(); }
	std::shared_ptr<const impact::Air> Air() const { return Run ? Run->air() : nullptr; }
	std::vector<impact::Zone> Zones() const { return Run ? Run->zones() : std::vector<impact::Zone>(); }
	std::vector<impact::RiskRing> Risks() const { return Run ? Run->risks() : std::vector<impact::RiskRing>(); }

	// Shows the moment Seconds after first contact. EyeM is the camera, for sorting the spray.
	void Show(double Seconds, const FVector& EyeM, bool bSpray, bool bSky, bool bCutaway);
	bool HasPicture() const { return bHasPicture; }
	bool IsPictureEarlier() const { return bShownShort; } // shows an earlier moment, because the simulation had not got further
	// Waits for the picture of the last requested moment. For automated captures only.
	bool IsPictureCurrent() const { return !Pending.IsValid() && IsFresh(WantedSeconds); }

	// How much of the ground the debris that has come down so far hides. Returns how many directions the picture has, or 0
	// if there is none.
	int32 Bury(UMaterialInstanceDynamic* Material) const;

	// The surface shares its map lookup with the ground, so the scene sets the same parameters on both.
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SurfaceMaterial;

private:
	struct FPicture
	{
		double Seconds = 0;
		double KnownTo = 0;  // how far the simulation had got
		bool bShort = false; // that was not far enough, so this shows an earlier moment
		std::shared_ptr<const impact::Air> Air;
		TArray<FVector> Points, Normals;
		TArray<int32> Triangles;
		TArray<FVector2D> From, Rock; // where it came from; depth and shock pressure
		TArray<FColor> Glow;
		TArray<FVector> SprayPoints;
		TArray<int32> SprayTriangles;
		TArray<FVector2D> SprayCorners, SpraySeeds;
		TArray<FColor> SprayGlow;
		TArray<FVector> SkyPoints;
		TArray<int32> SkyTriangles;
		TArray<FColor> SkyGlow;
		TArray<FVector2f> Buried; // by direction and distance: the share of it that is hidden, on land and at sea
	};
	static TSharedPtr<FPicture> Build(const impact::FluidRun& Run, double Seconds, FVector EyeM, bool bSpray, bool bSky, bool bCutaway);
	void Take(const FPicture& Picture);
	void Hide();
	bool IsFresh(double Seconds) const; // the picture shows this moment as well as is known by now

	std::shared_ptr<impact::FluidRun> Run, Kept; // the last one that came to its end, for when somebody wants to see it again
	TFuture<std::shared_ptr<impact::FluidRun>> Loading;
	bool bSaved = false;
	impact::Scenario Of, KeptOf;
	impact::FluidSettings Used;
	double Across = 0, KeptAcross = 0; // the detail
	TFuture<TSharedPtr<FPicture>> Pending;
	int32 Generation = 0, PendingGeneration = 0;
	double ShownSeconds = -1, WantedSeconds = -1, PendingSince = 0;
	double ShownKnownTo = 0;
	bool bShownShort = false;
	std::shared_ptr<const impact::Air> ShownAir;
	bool bHasPicture = false, bBuried = false, bShownSpray = false, bShownSky = false, bShownCutaway = false;
	FVector ShownEyeM = FVector::ZeroVector;

	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Surface;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Spray;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sky;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SprayMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SkyMaterial;
	UPROPERTY() TObjectPtr<UTexture2D> Buried;
};
