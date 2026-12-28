#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactHouses.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// Houses and trees around the observer, so that what happens there can be seen. How close together they stand comes from how many
// people live there and how wooded the land is, and how many of them fall, and when, from the model. The houses themselves, which
// of them fall and how they come down are drawn.
UCLASS()
class UImpactHouses : public UObject
{
	GENERATED_BODY()

public:
	static constexpr double ReachM = 1300; // from the observer

	// What happens to them. Shares are of all houses or trees, 0 to 1.
	struct FFate
	{
		double Down = 0, Felled = 0; // by a blast or by shaking
		double Seconds = -1;		 // since that got to the observer
		double Spread = 0;			 // over how many seconds they fall, if not one after the other as a blast goes by
		double SpeedMps = 340;		 // of the blast along the ground
		FVector Way = FVector::ZeroVector; // it goes, in the scene. Zero: they fall where they stand
		double Swept = 0;			 // how far even the pieces are carried away, 0 to 1
		double Burnt = 0;			 // how charred the side that faces the fireball is, 0 to 1
		double Cover = 0, Roofs = 0; // how white with ash everything is, and roofs that have fallen in under it
		double SwayM = 0, SwayHertz = 0, Clock = 0;
		FVector Light = FVector::ZeroVector; // of the fireball: red, green and blue against that of the sun
	};
	void Build(AActor& Owner);
	// Call it every frame. `Out` and `Toward` are where the observer is from the Earth's centre, and ground zero from there, in the scene.
	void Show(bool bOn, const FVector2D& Place, const FVector& Out, const FVector& Toward, const FFate& Fate);
	bool IsWorking() const { return Making.IsValid(); }
	int32 Houses() const { return Count; }
	bool IsShown() const;

private:
	struct FTown
	{
		TArray<FVector> Points;
		TArray<int32> Triangles;
		TArray<FVector2D> Off, High, Luck, Kind;
		TArray<FColor> Colours;
		int32 Houses = 0;
		void Add(const FVector2D& Centre, const FVector& Offset, double Tall, const FVector2D& Dice, int32 What, const FColor& Colour);
	};
	static FTown Lay(double PeopleKm2, double Wooded, double LatitudeDeg, uint32 Seed);
	static double WoodedAt(const FVector2D& Place);
	TFuture<FTown> Making;
	TOptional<FVector2D> LaidAt, Asked; // the place that the houses are for
	int32 Count = 0;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
};
