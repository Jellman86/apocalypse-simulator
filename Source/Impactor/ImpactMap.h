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
		bool IsNeighbour(const FPlace& Other) const { return FVector3f::DistSquared(Out.GetSafeNormal(), Other.Out.GetSafeNormal()) < FMath::Square(0.0063f); } // within 40 km, so that a list needs only one of them
	};

	static void Load(); // on another thread
	static const FImpactPlaces* Get(); // null until loaded
	static FString Sea(double LatitudeDeg, double LongitudeDeg); // which one that is, in English. Empty on land, at places far from any, and until loaded
	static std::shared_ptr<const impact::People> People(); // everybody on Earth, not only in towns. Null until loaded

	const TArray<FPlace>& All() const { return Places; } // the largest come first
	TArray<const FPlace*> Largest(int32 Most) const; // of every country only its largest town, because half of the largest are in China
	FString FullName(const FPlace& Place) const
	{
		return Full(Place.Name, Regions[Place.Region]);
	}
	// What it is called in the language of the app: Köln is Cologne in English. From Content/Data/Languages/Towns, made by
	// Art/names.py. Only on the game thread.
	FString Shown(const FPlace& Place) const;
	FString Shown(const FString& FullName) const; // empty if it is not one of these places
	FString Shown(const FString& City, double LatitudeDeg, double LongitudeDeg) const // one that is known by its English name alone
	{
		const FPlace& Town = Near(LatitudeDeg, LongitudeDeg, 60000);
		return Town.Name.StartsWith(City) ? Shown(Town) : City;
	}
	// Those starting with the text in either name, exact matches first and then the largest. A region may follow a comma: "paris, texas".
	TArray<const FPlace*> Find(const FString& Text, int32 Most) const;
	// The largest place within this distance, or the nearest one if none is that close.
	const FPlace& Near(double LatitudeDeg, double LongitudeDeg, double WithinM) const;

private:
	struct FNames // in one language. Empty where they are the same
	{
		FString Code;
		TArray<FString> Towns, PlainTowns, Regions, PlainRegions;
		TSet<int32> Unusual; // names only good for searching
		TMap<FString, FString> Known; // full names looked up before
	};
	FNames& Names() const;
	static FString Full(const FString& Town, const FString& Region)
	{
		return Region.StartsWith(Town + TEXT(",")) || Region == Town ? Region : Town + TEXT(", ") + Region; // a region is often named after its largest town
	}

	TArray<FPlace> Places;
	TArray<FString> Regions, PlainRegions;
	mutable FNames Spoken;
};

// Satellite pictures around one place, sharper towards the middle, laid over the world map by the ground's
// material. Fetched from a public server when needed and kept in Saved/Map. Without a connection the ground
// falls back to the world map that comes with the project.
UCLASS()
class UImpactImagery : public UObject
{
	GENERATED_BODY()

public:
	static constexpr int32 Levels = 4;
	static constexpr double HalfWidthM[Levels] = {12000, 48000, 192000, 768000}; // M_Ground has them too

	// Call every frame with the place that should be sharp, as a direction in Earth's own axes. Loading starts once it
	// has stayed the same for a moment, so that dragging a slider does not fetch pictures all along the way. Those of the
	// place before stay until the first ones have come.
	void Show(const FVector& Out, bool bOn);
	const FVector& GetPlace() const { return Middle; }
	void Apply(UMaterialInstanceDynamic* Material, TFunctionRef<FVector(const FVector&)> FromEarth) const;
	bool IsShown() const { return Shown[Levels - 1] > 0; }
	bool IsLoading() const { return !Failure && Loaded < Levels && bWanted; }
	double GetProgress() const; // of loading
	double Reflects() const { return ShownAt.Equals(Middle, 1e-9) ? Lightness : -1; } // share of the light that the land in the sharpest picture sends back, below 0 if not known

private:
	struct FPicture;
	void Load(int32 Level);
	void Finish(int32 Level, TSharedRef<FPicture> Picture);

	UPROPERTY() TObjectPtr<UTexture2D> Textures[Levels];
	float Shown[Levels] = {}; // fades in
	FVector Middle = FVector::ZeroVector, Next = FVector::ZeroVector, ShownAt = FVector::ZeroVector;
	double Lightness = -1;
	int32 Usable = 0; // levels there are of the place shown, coarsest first
	double NextSince = 0;
	int32 Loaded = Levels; // levels finished, coarsest first
	int32 Generation = 0;
	std::shared_ptr<std::atomic<int32>> Missing; // tiles of the level that is loading
	int32 Needed = 0;							  // of them in all
	bool bWanted = false;
	bool Failure = false;
};
