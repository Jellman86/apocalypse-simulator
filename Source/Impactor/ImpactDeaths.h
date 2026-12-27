#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Deaths.h"
#include "ImpactCore/Zones.h"

// Of the people at a place or inside a ring, the share that is killed on the first day, 0 to 1.
struct FImpactShare
{
	double Night = 0; // everybody at home
	double Day = 0;	  // a quarter of them in sight of the fireball. The same as Night for an asteroid
	double Killed = 0, KilledByDay = 0; // people

	FString Text() const; // "25 to 43%", or empty if nobody is
};

// Who dies in an asteroid impact. The people around the place are counted on another thread, which takes a moment.
class FImpactDeaths
{
public:
	void Follow(double LatitudeDeg, double LongitudeDeg);
	bool IsReady(double LatitudeDeg, double LongitudeDeg) const { return Crowd.IsValid() && CrowdAt == FVector2D(LatitudeDeg, LongitudeDeg); }
	// Inside each of these rings, and in the whole world as the last one. How likely it is to die grows from nothing at
	// all to 1 and depends on the distance. Quick, but remember it.
	TArray<FImpactShare> Inside(const std::vector<impact::Zone>& Zones, const std::function<double(double DistanceM)>& Chance) const;

private:
	TSharedPtr<const impact::Crowd> Crowd;
	TFuture<TSharedPtr<const impact::Crowd>> Work;
	FVector2D CrowdAt = FVector2D(1e9), WorkAt = FVector2D(1e9);
};
