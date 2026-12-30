#pragma once

#include "Async/Future.h"
#include "CoreMinimal.h"
#include "ImpactCore/StreetMap.h"

// The squares of the street map around a place, from the disk or else from the internet.
class FImpactStreets
{
public:
	using FMap = TSharedPtr<const impact::StreetMap>;
	// Call it on the game thread. The answer is null when a square is missing: half a town would be worse than none.
	// Null as well once `Wanted`, which is asked on the game thread, says that nobody waits for it any more.
	static TFuture<FMap> Load(const FVector2D& Place, double RadiusM, TFunction<bool()> Wanted);
	static constexpr const TCHAR* Credit = TEXT("OpenFreeMap © OpenMapTiles. Data from OpenStreetMap"); // in the words of its owners
};
