#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactSmoke.h"
#include "ImpactStreets.h"
#include "ImpactTown.h"
#include "ImpactHouses.generated.h"

class UMaterialInstanceDynamic;
class UHierarchicalInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UTexture2D;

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
		double Lamps = 0, Panes = 1; // how bright the street is below a lamp, and a lit window against how it looks at night
		double Broken = 0;			 // share of windows that the blast breaks
		double Ablaze = 0;			 // share of the houses that are on fire
		double FiresS = 0;			 // seconds since the first of them caught it
		double WindMps = 5;			 // which carries the smoke off
		FVector WindTo = FVector::ZeroVector; // zero: to the east
		double Dusty = 0;			 // share of all houses whose dust is in the air
	};
	void Build(AActor& Owner, const TCHAR* Name);
	void SetDice(UTexture* Dice) { Smoke->SetDice(Dice); }
	struct FPlace
	{
		FVector2D At;		// latitude and longitude
		FVector Out, North; // from the Earth's centre and along the ground, in the scene
		FVector Toward;		// along the ground to ground zero
		FVector Look;		// along the ground to what there is to see
		FVector Sun;
		double UpM = 0; // how high it lies in the scene
		std::shared_ptr<const impact::Terrain> Land; // null while the ground is level
		bool bLandComes = false;
		FImpactTown::FLevel Level; // ground that the scene has made level
	};
	// What happens to a town around ground zero, by how far away: from the middle out to `ReachM`, evenly. It takes the place of most of FFate.
	struct FRing
	{
		double Down = 0, Strong = 0, Felled = 0, Arrives = 0; // shares as in FFate, and seconds after the start until the blast is there
		double Swept = 0, Burnt = 0, Broken = 0, Ablaze = 0; // `Swept` is 2 where there is nothing left but a hole
		double Fires = 0; // share of the houses that burn sooner or later
	};
	struct FRings
	{
		TArray<FRing> All;
		double ReachM = 0, Seconds = 0; // now
		uint32 Version = 0; // of the scenario
	};
	static constexpr int32 RingCount = 256; // M_Houses has it too
	// Call it every frame. The street map is only asked for over the internet when `bMap` is set.
	void Show(bool bOn, bool bMap, const FPlace& Place, const FFate& Fate, const FRings* Rings = nullptr);
	bool IsWorking() const { return Loading.IsValid() || Making.IsValid(); }
	UMaterialInstanceDynamic* GetMaterial() const { return Material; } // for the pictures of the land
	bool IsGrowing() const { return FarLoading.IsValid() || FarMaking.IsValid() || (bWide && !(Spread && Laid && *Spread == *Laid)); } // the outskirts, which come later
	bool IsShown() const;
	bool IsReal() const { return bReal && IsShown(); }
	int32 Houses() const { return Count; }
	int32 FarHouses() const { return Outside; }
	int32 Planted() const { return Woods; }
	int32 Planted(const FBox2D& Within) const; // metres north and east
	const TArray<FImpactTown::FBlock>& Standing() const { return Blocks; }
	double Dusty() const { return Raised * Built; } // against a town whose houses have all just fallen, 0 to 1
	double Smoky() const { return Burning * Built; } // the same for one in which all burn
	double Full() const { return Built; }			 // how closely they stand, 1 as in the middle of a town
	FVector Lookout() const { return Eye; } // metres north, east and up from the place on the ground: where one sees best from

private:
	static double WoodedAt(const FVector2D& Place);
	TFuture<FImpactStreets::FMap> Loading;
	TFuture<FImpactTown> Making;
	TFuture<FImpactStreets::FMap> FarLoading;
	struct FOuter
	{
		FImpactTown Town;
		TArray<FImpactTown> Slices;
	};
	TFuture<FOuter> FarMaking;
	TFuture<FImpactStreets::FMap> Streets(const FVector2D& Place, double RadiusM);
	TSharedRef<uint32> Requests = MakeShared<uint32>(0); // for streets, so far
	bool bFarDropped = false; // the one for the outskirts has been given up for another
	void Widen(); // by the outskirts
	void Grow(const FImpactTown& Town); // its trees
	struct FAsked
	{
		FVector2D Place;
		bool bMap = false;
		std::shared_ptr<const impact::Terrain> Land;
		FImpactTown::FLevel Level;
		bool operator==(const FAsked& Other) const { return bMap == Other.bMap && Land == Other.Land && Level == Other.Level && Place.Equals(Other.Place, 1e-5); }
	};
	TOptional<FAsked> Laid, Asked, Spread, Spreading; // what the houses are for, and the outskirts
	FImpactTown::FCore Core;
	bool bWide = false; // whether there will be some
	int32 Count = 0, Woods = 0, Outside = 0;
	TArray<FFloat16> Sent; // to `Falls`
	double Built = 0, Raised = 0, Burning = 0;
	TArray<FImpactTown::FBlock> Blocks;
	FVector2D Looked = FVector2D::ZeroVector; // which way, when `Eye` was found
	FVector Eye = FVector(0, 0, 30);
	bool bReal = false;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Wide; // the outskirts, in slices
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
	UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Trees; // by FImpactTown::EPlant
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Leaves;
	UPROPERTY() TObjectPtr<UImpactSmoke> Smoke;
	UPROPERTY() TObjectPtr<UTexture2D> Falls; // the rings, for M_Houses
};
