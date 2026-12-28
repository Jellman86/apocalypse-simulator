#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactStreets.h"
#include "ImpactTown.h"
#include "ImpactHouses.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// Houses and trees around the observer, so that what happens there can be seen. The buildings and streets are the real ones where the
// street map has them. Otherwise how close together houses and trees stand comes from how many people live there and how wooded the land
// is. How many fall, and when, comes from the model. Which of them fall and how they come down is drawn.
UCLASS()
class UImpactHouses : public UObject
{
	GENERATED_BODY()

public:
	// What happens to them. Shares are of all houses or trees, 0 to 1.
	struct FFate
	{
		double Down = 0, Strong = 0, Felled = 0; // ordinary houses, bigger buildings and trees brought down by a blast or by shaking
		double Seconds = -1;		 // since that got to the observer
		double Spread = 0;			 // over how many seconds they fall, if not one after the other as a blast goes by
		double SpeedMps = 340;		 // of the blast along the ground
		FVector Way = FVector::ZeroVector; // it goes, in the scene. Zero: they fall where they stand
		double Swept = 0;			 // how far even the pieces are carried away, 0 to 1
		double Burnt = 0;			 // how charred the side that faces the fireball is, 0 to 1
		double Snow = 0;			 // how white with snow everything is
		double Cover = 0, Roofs = 0; // how white with ash everything is, and roofs that have fallen in under it
		double SwayM = 0, SwayHertz = 0, Clock = 0;
		double Suns = 0;			 // light of the fireball on a surface that faces it, against that of the sun
		FVector ToFire = FVector::ZeroVector; // from the observer
		double Lit = 0;				 // share of windows with light in them
	};
	void Build(AActor& Owner);
	struct FPlace
	{
		FVector2D At;		// latitude and longitude
		FVector Out, North; // from the Earth's centre and along the ground, in the scene
		FVector Toward;		// along the ground to ground zero
	};
	// Call it every frame. The street map is only asked for over the internet when `bMap` is set.
	void Show(bool bOn, bool bMap, const FPlace& Place, const FFate& Fate);
	bool IsWorking() const { return Loading.IsValid() || Making.IsValid(); }
	bool IsShown() const;
	bool IsReal() const { return bReal && IsShown(); }
	int32 Houses() const { return Count; }

private:
	static double WoodedAt(const FVector2D& Place);
	TFuture<FImpactStreets::FMap> Loading;
	TFuture<FImpactTown> Making;
	struct FAsked
	{
		FVector2D Place;
		bool bMap = false;
		bool operator==(const FAsked& Other) const { return bMap == Other.bMap && Place.Equals(Other.Place, 1e-5); }
	};
	TOptional<FAsked> Laid, Asked; // what the houses are for
	int32 Count = 0;
	bool bReal = false;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
};
