#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Bake.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/Sea.h"
#include "ImpactOcean.generated.h"

class UMaterialInstanceDynamic;
class UTexture2D;

// The tsunamis after an asteroid impact or an earthquake. Works them out in the background, and turns the height of the sea into a
// picture that the ground's material lays over the oceans.
UCLASS()
class UImpactOcean : public UObject
{
	GENERATED_BODY()

public:
	static constexpr int32 Columns = 1152, Rows = 576;
	struct FPlace
	{
		FString Name;
		double LatitudeDeg = 0, LongitudeDeg = 0;
		impact::SeaAt Sea;
	};

	static void Load(); // the sea floor, on another thread
	static std::shared_ptr<const impact::Relief> Relief(); // null until loaded
	static double DepthAt(double LatitudeDeg, double LongitudeDeg); // of the sea; 0 on land
	static double DepthOn(const impact::Relief& Floor, double LatitudeDeg, double LongitudeDeg); // the same on any thread
	static bool CanRaise(const impact::Simulation& Impact);			// whether its waves are worth working out

	// What has happened. The number is that of the scenario, and changes with it. Call it every frame: work starts once
	// everything has stayed the same for a moment.
	struct FCause
	{
		const impact::Simulation* Impact = nullptr; // nothing if null
		uint32 Number = 0;
		double LatitudeDeg = 0, LongitudeDeg = 0;
		std::shared_ptr<const impact::Air> Air; // of the fluid simulation, if there is one
		std::shared_ptr<const impact::Quake> Quake; // instead of an impact
		double FluidDetail = 0; // cellsAcross of the fluid simulation when Air is set
	};
	void Follow(const FCause& Cause, bool bImmediate = false);
	bool IsRunning() const { return Sea != nullptr || Loading.IsValid(); }
	bool IsAsking() const { return Asking.IsValid(); }
	std::shared_ptr<const impact::Sea> GetSea() const { return Sea; } // null while there are no waves
	impact::SeaProgress Progress() const { return Sea ? Sea->progress() : impact::SeaProgress(); }

	// What reaches the ports of the world and, last of all, one place of the user's own. Empty until known. Worked out
	// again now and then while the simulation is under way.
	const TArray<FPlace>& Places() const { return Known; }
	const impact::SeaAt* Home() const { return Known.IsEmpty() ? nullptr : &Known.Last().Sea; }
	void SetHome(double LatitudeDeg, double LongitudeDeg);
	void SetTowns(const TArray<FVector2D>& At); // latitude and longitude of more places to look at. They have no names
	const impact::SeaAt* At(double LatitudeDeg, double LongitudeDeg) const; // of one of all these. Null while nothing is known

	// Shows the sea this long after the impact.
	void Show(double Seconds, bool bOn);
	void Apply(UMaterialInstanceDynamic* Material) const;
	bool IsShown() const { return bShown; }
	bool IsPictureCurrent() const { return !Drawing.IsValid() && DrawnSeconds == WantedSeconds; }
	virtual void BeginDestroy() override;

	void Stop();

private:
	std::shared_ptr<impact::Sea> Sea;
	TFuture<std::shared_ptr<impact::Sea>> Loading;
	FCause Now;
	impact::BakeKey ActiveKey;
	impact::SeaSettings ActiveSettings;
	double Since = 0; // when that last changed
	bool bStarted = false, bCheckedKey = false, bBakeHit = false, bSaved = false;

	FVector2D HomeAt = FVector2D::ZeroVector;
	TArray<FPlace> Known;
	TFuture<TArray<FPlace>> Asking;
	TArray<FVector2D> TownsAt, AskedTowns;
	FVector2D AskedHome = FVector2D(1e9);
	double AskedSeconds = -1, AskedAt = 0; // how far the simulation was, and when

	struct FPicture
	{
		TArray<FFloat16> Heights;
		TArray<FVector2f> Crest; // when the wave from the crater comes and how high it is, if it has to be drawn by itself
		double CrestSeconds = 0;
	};
	TFuture<FPicture> Drawing;
	std::shared_ptr<impact::Sea> DrawingOf;
	double DrawnSeconds = -1, WantedSeconds = -1, DrawnKnownTo = 0;
	bool bShown = false, bHasPicture = false;
	double CrestSeconds = 0; // how long that wave lasts; 0 if there is none
	UPROPERTY() TObjectPtr<UTexture2D> Heights;
	UPROPERTY() TObjectPtr<UTexture2D> Crests;
};
