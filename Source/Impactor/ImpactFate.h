#pragma once

#include "CoreMinimal.h"
#include "ImpactMap.h"

class AImpactScene;

// How the people in the towns around the user fare, and where the nearest one is in which hardly anybody dies. There are
// 166,000 towns to look through, so it does a little of it in each frame.
class FImpactFate
{
public:
	struct FTown
	{
		const FImpactPlaces::FPlace* Place = nullptr;
		double Metres = 0, Degrees = 0; // from the user, clockwise from north
		double Dies = 0; // the share on the first day, 0 to 1
		bool bFallout = false; // and what falls there in a day can kill people outdoors
		bool IsSafe() const { return Dies < 0.0005 && !bFallout; } // from there on it says that hardly anybody dies
	};
	void Follow(const AImpactScene& Scene); // in each frame in which somebody looks at it
	bool IsKnown() const { return bTowns; }
	const TArray<FTown>& Towns() const { return Near; } // one in each of five rings, the nearest first. Known after the search
	bool IsSearching() const { return !bSearched; }
	bool IsSafeHere() const { return bWasSafe; } // once it is no longer searching
	const TOptional<FTown>& Other() const { return Found; } // the nearest one that is safe if the user is not, and the other way round. Unset if there is none

private:
	FTown Look(const AImpactScene& Scene, int32 Index) const;
	void PickTowns(const AImpactScene& Scene);
	uint64 Of = 0;
	FVector2D From = FVector2D(1e9);
	bool bTowns = false, bSearched = false, bWasSafe = false;
	TArray<TPair<float, int32>> Heap; // the nearest on top
	TArray<FTown> Near;
	TOptional<FTown> Found;
};
