#pragma once

#include "CoreMinimal.h"
#include "ImpactTown.h"
#include "ImpactSmoke.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UTexture;

// Smoke and flames above the houses around the observer that burn. How many of them burn comes from the model. How high the smoke
// rises, how far the wind bends it and how dark it is follow from the heat of a burning house. Its billows and the flames are drawn.
UCLASS()
class UImpactSmoke : public UObject
{
	GENERATED_BODY()

public:
	void Build(AActor& Owner, const TCHAR* Name);
	void SetDice(UTexture* Dice); // random numbers for the billows
	// `Look` is where the eye looks, which is where most of what is drawn should be. `At` is the mesh of the houses. `Ablaze` is the share of them that burns, since `Seconds`. The wind goes `To` (x is north, y is east).
	// Seen from outside of the town, `Chance` says how likely a house at some distance from its middle is to burn, for that version of the scenario.
	void Show(const TArray<FImpactTown::FBlock>& Blocks, const UProceduralMeshComponent& At, const FVector2D& To, double WindMps, const FVector2D& Look, double Ablaze, double Seconds, const FVector& ToSun, const TFunction<double(double)>& Chance = {}, uint32 Version = 0);
	void Hide();
	bool IsShown() const;

private:
	void Lay(const TArray<FImpactTown::FBlock>& Blocks, const FVector2D& To, double WindMps, const FVector2D& Look, const TFunction<double(double)>& Chance);
	uint32 LaidFor = 0;
	FVector2D Looked = FVector2D::ZeroVector;
	FVector4 Laid = FVector4(0, 0, 0, 0); // the wind and the houses that it is for
	double Clock = 0, WindHere = 5;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Material;
};
