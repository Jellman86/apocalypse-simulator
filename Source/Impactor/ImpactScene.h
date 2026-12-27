#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ImpactAttack.h"
#include "ImpactCore/Fluid.h"
#include "ImpactCore/Zones.h"
#include "ImpactScene.generated.h"

class UDirectionalLightComponent;
class UImpactFluid;
class UImpactImagery;
class UImpactOcean;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class USkyLightComponent;

// Holds what is being simulated, an asteroid or a nuclear attack, and draws it. Everything it shows is read from the
// physics core, at true scale: one Unreal unit is one centimetre, with ground zero at the origin and the asteroid
// arriving from -X.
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

	// OnScenarioChanged fires at every change to the scenario, so many times while a slider is dragged.
	// OnEditFinished fires once the change is complete: when the slider is let go, or at once for anything
	// else. Turning the heading fires neither, and nor does moving ground zero from land to land.
	FSimpleMulticastDelegate OnScenarioChanged;
	FSimpleMulticastDelegate OnEditFinished;
	void BeginEdit() { bEditing = true; }
	void EndEdit();
	bool IsEditing() const { return bEditing; }

	// Nuclear weapons instead of the asteroid. Both are kept, so that one can go back to either. In ImpactNuclear.cpp.
	bool IsNuclear() const { return bNuclear; }
	void SetNuclear(bool bOn);
	const FImpactAttack& Attack() const { return Bombs; }
	void SetPlan(const FImpactAttack::FPlan& Plan, bool bRestart); // ignored when it cannot be used
	void LoadExplosion(const impact::NuclearPreset& Preset);	   // with its place, if it has one
	double SinceBurst() const { return Time - Bombs.Burst().seconds; } // the main one
	// Where the observer is, whether a place was chosen or only a distance.
	FVector2D ObserverPlace() const; // latitude and longitude
	static FVector2D PlaceOf(const FVector& EarthDirection);

	// Large impacts are worked out by the fluid simulation in the background and drawn from it. It restarts when
	// the scenario changes, but not while a slider is still being dragged.
	void SetFluid(bool bOn, double Detail);
	bool IsFluid() const; // on, and the scenario suits it
	bool WantsFluid() const { return bFluid; }
	double FluidDetail() const { return Detail; } // particles across the asteroid
	const UImpactFluid* GetFluid() const { return Fluid; }
	bool IsWaiting() const { return bWaiting; } // playback has caught up with the simulation
	double FluidSeconds() const; // since first contact, at the moment shown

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
	bool bAutoRate = true; // slows down for the impact and speeds up as events slow down, until a speed is chosen

	// Before the first simulation nothing moves: the asteroid hangs over ground zero to be looked at, or its way in is
	// shown from space. Begin() sets it off.
	enum class ESetup
	{
		None,
		Asteroid,
		Path,
		Weapon, // seen on the map
	};
	void SetSetup(ESetup Stage);
	ESetup GetSetup() const { return Setup; }
	void Begin();

	// Middle of the asteroid at a time before the impact, in metres, and how fast it is going. Follows its orbit in
	// from space, then the numbers of whichever model is running.
	FVector AsteroidAt(double Seconds, double* SpeedMps = nullptr) const;
	const TArray<FVector>& WayIn() const { return Way; } // its whole path from space to the ground
	// Somebody watching: at a real place if one has been chosen, otherwise this far away to the right of the asteroid's
	// path. Moving ground zero changes the distance to a real place.
	struct FHome
	{
		FString Name; // empty = none chosen
		double LatitudeDeg = 0, LongitudeDeg = 0;
	};
	double ObserverM = 50000.0;
	void SetObserver(double Metres); // forgets the real place
	void SetHome(const FHome& Place);
	const FHome& GetHome() const { return Home; }
	double ObserverBearing() const; // radians from the asteroid's direction of travel, towards the right
	FVector ObserverOut() const; // from Earth's centre, in the scene's axes
	double ObserverEyeM() const; // height of their eyes above the undisturbed ground

	// Where on Earth it happens, and the compass direction the asteroid travels. The scene always has it arriving from
	// -X. Moving the place sets the depth of the water to that of the sea there.
	double LatitudeDeg = 0.0;
	double LongitudeDeg = 0.0;
	double HeadingDeg = 90.0;

	void SetGroundZero(double Latitude, double Longitude); // and starts again
	FVector2D ChosenPlace = FVector2D(37.1, -116.05); // the last one, or the Nevada Test Site until then

	// The nearest town, or the coordinates where there is none.
	static FString NameOf(double Latitude, double Longitude);

	// Directions in the scene and in Earth's own axes: X through 0° N 0° E, Y through 90° E, Z through the north pole.
	FVector ToEarth(const FVector& SceneDirection) const;
	FVector FromEarth(const FVector& EarthDirection) const;

	// The place where a line of sight meets the ground. Returns the distance to it in metres, or -1 if the line
	// misses Earth. The ground is taken as a smooth sphere.
	double FindPlace(const FVector& EyeM, const FVector& Ray, double& Latitude, double& Longitude) const;

	// How far each kind of harm reaches: from the simulation where it runs, otherwise from the formulas. Empty until the
	// simulation has got far enough to say.
	const std::vector<impact::Zone>& Zones() const;
	// How far one of them goes in one direction, in radians from the asteroid's. The blast of an asteroid reaches further
	// to some sides than to others. Between the least and the most of it, in words.
	double EdgeOf(const impact::Zone& Zone, double Bearing) const;
	FString ReachOf(const impact::Zone& Zone) const;
	TOptional<double> PeopleIn(int32 Zone) const; // of those. Unset until they have been counted
	// How many are killed inside it. Unset until that is known, and for fallout.
	TOptional<FImpactShare> KilledIn(int32 Zone) const;
	TOptional<FImpactShare> KilledInAll() const; // in the whole world
	TOptional<FImpactShare> KilledHere() const;	  // by an asteroid, of the people around the observer
	double OverpressureAt(double Metres) const;	  // from the formulas, at its peak, averaged over all directions
	bool HasShaking() const { return !bNuclear && Simulation->summary().hasSeismic; }
	// How far the air blast and the first shaking have got by now, or 0.
	double BlastNowM() const;
	double ShakingNowM() const;
	bool IsRingOn(const impact::Zone& Zone) const;
	void SwitchRing(const impact::Zone& Zone);
	// What a map has to show: the latitude and longitude of its middle, and how far it is from there to the edge. That
	// takes in every ring that is on, all explosions, and the observer if not much further.
	FVector2D MapMiddle(double& ReachM) const;
	bool bShowRings = true;

	// Set while a place is being picked. Lights the side of Earth facing the viewer and hides the clouds.
	bool bPicking = false;
	bool bPickingHome = false; // for the observer rather than the asteroid
	bool bShowFireball = true;
	bool bShowDebris = true;
	bool bShowBlast = true;
	bool bShowDamage = true;
	bool bShowClouds = true;
	bool bCutaway = false; // see the shock wave inside the rock
	bool bShowSky = true;
	bool bShowPlaces = true; // borders and town names
	bool bSatellite = true;  // fetch detailed pictures of the ground
	const UImpactImagery* GetImagery() const { return Imagery; }
	bool bShowWaves = true;
	const UImpactOcean* GetOcean() const { return Ocean; }

	// Where the ground should be sharp: ground zero, or the observer's place while looking from there.
	bool bLookFromHome = false;
	bool bFromAbove = false; // the map: lit from above, without clouds

	void LoadPreset(const impact::Preset& Preset);

	// Writes a JSON summary and two CSV tables. Returns the folder, or an empty string on failure.
	FString Export() const;

private:
	bool bNuclear = false;
	FImpactAttack Bombs;
	FVector2D BombsAt = FVector2D::ZeroVector; // where they were laid out
	void LayBombs(const FImpactAttack::FPlan& Plan, double Latitude, double Longitude);
	double NuclearEnd() const;
	double NuclearRate() const;
	double NuclearDistance(FVector& Target) const;
	void TickNuclear();
	void UpdateExplosion(const impact::NuclearFrame& Frame);
	void PaintNuclear(const impact::NuclearFrame& Frame);
	double GroundHeight(double DistanceM) const; // now, by whichever formulas apply

	double FireballDrawnM(const impact::Frame& Frame) const; // 0 when hidden or outside the model
	double SuggestedRate() const;
	double BestRate() const; // for the moment shown
	void LayPath();
	FVector Hovering() const { return FVector(0, 0, 1.1 * Scenario.diameterM); } // to be looked at
	ESetup Setup = ESetup::None;
	std::vector<impact::Approach> Orbit; // on the scene's clock
	TArray<FVector> Way;
	FMatrix EarthAxes() const;
	void BuildRock();
	void UpdateGround();
	void UpdateHomeGround();
	void UpdateTrail(const impact::Frame& Frame, const FVector& Eye, double ViewM);
	void UpdateCurtain();
	void UpdateMaterials(const impact::Frame& Frame);
	void UpdateSpheres(const impact::Frame& Frame, const FVector& Eye, double ViewM);

	impact::Scenario Scenario;
	TUniquePtr<impact::Simulation> Simulation;
	uint32 ScenarioNumber = 0; // of changes to it
	void SetDepth();
	FVector2D DepthOf = FVector2D(1e9), DepthNext = FVector2D(1e9); // the place whose depth of water is set, and the next
	double DepthSince = 0;
	void FollowSea();
	double Time = 0.0;
	double GroundTime = -1.0;
	bool bGroundDirty = true;
	double PeakDeposition = 1.0;
	void RestartFluid();
	void LayRings();
	void FollowHome();
	mutable std::vector<impact::Zone> KnownZones;
	mutable bool bZonesOld = true;
	mutable uint64 ZonesFrame = 0;
	mutable TMap<double, double> PeopleKnown; // within each distance of PeopleAt
	mutable FVector2D PeopleAt = FVector2D(1e9);
	// Shares for the rings they were worked out for. The last one is the whole world.
	FImpactDeaths Deaths;
	mutable TArray<FImpactShare> KnownShares;
	mutable std::vector<impact::RiskRing> KnownRisks;
	mutable uint64 SharesOf = 0;
	const TArray<FImpactShare>* Shares() const;
	double ChanceAt(double DistanceM, double Bearing) const;
	TMap<FName, bool> RingSwitches; // those changed by hand
	bool IsBare() const { return bPicking || bFromAbove; }
	FHome Home;
	double FluidSpacing() const { return Scenario.diameterM / Detail; }
	impact::Approach Contact{}; // where the running simulation starts

	bool bFluid = true;
	double Detail = 7;
	bool bWaiting = false;

	bool bEditing = false;
	bool bEdited = false;

	std::vector<double> RingM;
	double SurfaceContactTime() const; // when the front of the asteroid touches the ground
	TArray<FVector> GroundPoints, GroundNormals;

	UPROPERTY() TObjectPtr<UImpactFluid> Fluid;
	UPROPERTY() TObjectPtr<UImpactImagery> Imagery;
	UPROPERTY() TObjectPtr<UImpactOcean> Ocean;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ground;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> HomeGround;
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
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RockMaterial;
};
