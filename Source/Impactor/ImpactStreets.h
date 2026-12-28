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
	static TFuture<FMap> Load(const FVector2D& Place, double RadiusM);
	static constexpr const TCHAR* Credit = TEXT("OpenFreeMap © OpenMapTiles. Data from OpenStreetMap"); // in the words of its owners
};
