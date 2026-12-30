#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Terrain.h"
#include "ImpactHills.generated.h"

class UMaterialInstanceDynamic;
class UTexture2D;

// Hills and mountains around one place as they really are, from maps of heights that are free for everyone. Fetched when needed and kept
// in Saved/Map. For the pictures only: the numbers are for level ground.
UCLASS()
class UImpactHills : public UObject
{
	GENERATED_BODY()

public:
	static constexpr int32 Levels = 4;
	static constexpr double HalfWidthM[Levels] = {3000, 12000, 96000, 768000};

	// Call every frame with the place in the middle and the way to the Sun, both in Earth's own axes. Loading starts once the place has
	// stayed the same for a moment.
	void Show(const FVector& Out, bool bOn, const FVector& ToSun);
	const impact::Terrain* Get() const { return bOnNow && !Kept.IsEmpty() && Kept[0].Place.Equals(Middle, 1e-9) ? Kept[0].Ground.get() : nullptr; } // null until all of it is there
	std::shared_ptr<const impact::Terrain> Share() const { return Get() ? Kept[0].Ground : nullptr; }
	const FVector& Place() const { return Middle; }
	FVector2D Along(const FVector& Out) const; // metres east and north of the place
	bool IsLoading() const { return bOnNow && (Missing != nullptr || !Middle.Equals(Next, 1e-9)); } // or is about to
	double GetProgress() const { return !Middle.Equals(Next, 1e-9) ? 0 : Missing && Needed ? 1 - static_cast<double>(*Missing) / Needed : 1; }
	void Apply(UMaterialInstanceDynamic* Material, TFunctionRef<FVector(const FVector&)> FromEarth, bool bRaised) const;

private:
	struct FMaking;
	void Load();
	void Finish(TSharedRef<FMaking> Of);

	struct FKept
	{
		FVector Place;
		std::shared_ptr<const impact::Terrain> Ground;
		int32 Picture;
	};
	TArray<FKept> Kept; // the latest first, because one goes back and forth between ground zero and one's own place
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> Slopes; // how the ground leans and how much sky it sees, for each of those
	UPROPERTY() TObjectPtr<UTexture2D> Sunlit;		   // where the Sun gets past the hills, for the one shown
	TFuture<TArray<uint8>> Shading;
	FVector ShadedFrom = FVector::ZeroVector;
	std::shared_ptr<const impact::Terrain> ShadedOf, LitOf; // what the shadows are being made for, and what those in the picture are for
	FVector Middle = FVector::ZeroVector, Next = FVector::ZeroVector;
	double NextSince = 0;
	int32 Generation = 0;
	std::shared_ptr<std::atomic<int32>> Missing; // tiles still to come. Null when none are
	int32 Needed = 0;
	bool bOnNow = false;
};
