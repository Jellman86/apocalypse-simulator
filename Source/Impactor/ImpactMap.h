#pragma once

#include "CoreMinimal.h"
#include <memory>
#include "ImpactMap.generated.h"

namespace impact
{
class People;
}

class UMaterialInstanceDynamic;
class UTexture2D;

// Towns and cities of the world, largest first. From Content/Data/Places.tsv.gz, made by Art/map.py.
class FImpactPlaces
{
public:
	struct FPlace
	{
		FString Name;
		FString Plain; // for searching: lower case without accents
		FVector3f Out; // from Earth's centre, in Earth's own axes
		float LatitudeDeg, LongitudeDeg;
		int32 People;
		int32 Region;
	};

	static void Load(); // on another thread
	static const FImpactPlaces* Get(); // null until loaded
	static std::shared_ptr<const impact::People> People(); // everybody on Earth, not only in towns. Null until loaded

	const TArray<FPlace>& All() const { return Places; }
	FString FullName(const FPlace& Place) const
	{
		const FString& Region = Regions[Place.Region]; // which is often named after its largest town
		return Region.StartsWith(Place.Name + TEXT(",")) || Region == Place.Name ? Region : Place.Name + TEXT(", ") + Region;
	}
	// Those starting with the text, exact matches first and then the largest. A region may follow a comma: "paris, texas".
	TArray<const FPlace*> Find(const FString& Text, int32 Most) const;
	// The largest place within this distance, or the nearest one if none is that close.
	const FPlace& Near(double LatitudeDeg, double LongitudeDeg, double WithinM) const;

private:
	TArray<FPlace> Places;
	TArray<FString> Regions, PlainRegions;
};

// Satellite pictures around one place, sharper towards the middle, laid over the world map by the ground's
// material. Fetched from a public server when needed and kept in Saved/Map. Without a connection the ground
// falls back to the world map that comes with the project.
UCLASS()
class UImpactImagery : public UObject
{
	GENERATED_BODY()

public:
	static constexpr int32 Levels = 3;
	static constexpr double HalfWidthM[Levels] = {12000, 96000, 768000};

	// Call every frame with the place that should be sharp, as a direction in Earth's own axes. Loading starts once it
	// has stayed the same for a moment, so that dragging a slider does not fetch pictures all along the way. Those of the
	// place before stay until the first ones have come.
	void Show(const FVector& Out, bool bOn);
	const FVector& GetPlace() const { return Middle; }
	void Apply(UMaterialInstanceDynamic* Material, TFunctionRef<FVector(const FVector&)> FromEarth) const;
	bool IsShown() const { return Shown[Levels - 1] > 0; }
	bool IsLoading() const { return !Failure && Loaded < Levels && bWanted; }
	double GetProgress() const; // of loading

private:
	struct FPicture;
	void Load(int32 Level);
	void Finish(int32 Level, TSharedRef<FPicture> Picture);

	UPROPERTY() TObjectPtr<UTexture2D> Textures[Levels];
	float Shown[Levels] = {}; // fades in
	FVector Middle = FVector::ZeroVector, Next = FVector::ZeroVector, ShownAt = FVector::ZeroVector;
	int32 Usable = 0; // levels there are of the place shown, coarsest first
	double NextSince = 0;
	int32 Loaded = Levels; // levels finished, coarsest first
	int32 Generation = 0;
	std::shared_ptr<std::atomic<int32>> Missing; // tiles of the level that is loading
	int32 Needed = 0;							  // of them in all
	bool bWanted = false;
	bool Failure = false;
};
