#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Inside.h"
#include "ImpactCloud.generated.h"

class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UTexture2D;
class UVolumeTexture;

// The mushroom cloud. Simulates it in the background and draws it as a body of dust, drops and glowing gas that light
// passes through. Where it is, how thick, how hot and how it turns come from the simulation, which knows nothing smaller
// than its cells. The billows on it are drawn, but they move with the simulated air.
UCLASS()
class UImpactCloud : public UObject
{
	GENERATED_BODY()

public:
	void Build(AActor& Owner);

	// Call it every frame with what explodes, or null. Work starts once that has stayed the same for a moment, or at once when bImmediate is set.
	void Follow(const impact::CloudCause* Cause, bool bMayStart, bool bImmediate = false, bool bCovered = false);
	void Use(const std::shared_ptr<const impact::CloudFilm>& Ready); // the same for one that was worked out elsewhere, or null
	bool IsWorking() const { return Run != nullptr || Loading.IsValid() || Preparing.IsValid(); }
	bool IsReady() const { return Film != nullptr; }
	double GetProgress() const { return Run ? Run->progress().share : (Loading.IsValid() || Preparing.IsValid()) ? 1 : 0; }
	const impact::CloudFilm* GetFilm() const { return Film.get(); }
	const std::shared_ptr<const impact::CloudFilm>& Shared() const { return Film; }

	// Where clouds stand and how old they are. All of them come from the same kind of explosion.
	struct FStand
	{
		bool bOverhead = false; // it is not a volcano's, but as wide, and seen from below
		double Aside = 0.12; // the light from all around that is left deep under a wide cloud, as a share of what there is beside it
		FVector BaseM = FVector::ZeroVector, Up = FVector::UpVector; // on the ground, in the scene
		FVector WindMps = FVector::ZeroVector;						 // on average between the ground and the top
		FVector Lean = FVector::ZeroVector;							 // how far it leans to the side for every metre up, without the wind
		double Seconds = 0;
		double Share = 1;  // less while it takes over from the fireball
		double Glare = 1; // how much brighter what glows has to be drawn, because the picture is darkened
		double SkinK = 0; // how hot it looks from outside where it is hotter within
		FVector4 Bolt = FVector4(0, 0, 0, 0); // of lightning: its direction, where it starts and how long it is as shares of the height, and how bright
		double BoltSeed = 0;
		bool bLasting = false; // it is fed for hours, so it neither ages nor thins out by itself
	};
	bool bShadow = true;
	double Sunlit = 1; // Of the sunshine at the viewer, who stands on the ground. Where the lamp for that is dimmed, its shadow must not be painted as well.
	static constexpr int32 Most = 12;
	void Show(TConstArrayView<FStand> Stands, const FVector& ToSun, UMaterialInstanceDynamic* Ground); // the first of them throws its shadow there
	bool Hides(const FVector& EyeM, const FVector& PlaceM) const; // whether the upper part of one of them is in the way, roughly
	virtual void BeginDestroy() override;

	// Cut open through its axis, on the side of the viewer, and coloured by one quantity: whatever it is while there is a choice, unless it is
	// seen from where it should look as it would.
	TOptional<impact::Inside> Chosen;
	bool bMayOpen = false;
	bool IsOpen() const { return bMayOpen && Chosen && Film && Found[static_cast<int32>(*Chosen)]; }
	bool Has(impact::Inside What) const { return Film && Found[static_cast<int32>(What)]; } // whether there is any of it
	static FLinearColor Colour(impact::Inside What, double Place);							 // of a place on its scale, from 0 to 1
	void Meter(double Stops); // how bright the picture is: the colours have to end up as those of the key
	struct FReading
	{
		impact::CloudSample Is;
		double HeightM = 0, SideM = 0; // from its axis
		double Veil = 0;				   // how much light a tenth of the cloud's width stops there
	};
	TOptional<FReading> At(const FVector& EyeM, const FVector& Ray) const; // what is under the pointer

	void Stop();
	void ClearCache() { Results.Reset(); }
	void Settle(); // for what there is of it by now
	bool IsCut() const { return bSettled; }
	void Renew(); // what was cut starts afresh

private:
	struct FPicture
	{
		std::shared_ptr<const impact::CloudFilm> Film;
		TArray<FFloat16Color> Matter, Motion;
		std::array<bool, impact::kInsides> Found{};
	};
	static FPicture Prepare(std::shared_ptr<const impact::CloudFilm> Film);
	void Develop();
	std::shared_ptr<impact::CloudRun> Run;
	TFuture<std::shared_ptr<const impact::CloudFilm>> Loading;
	std::shared_ptr<const impact::CloudFilm> Film, Latest; // the one on the screen, and the best there is
	TFuture<FPicture> Preparing;
	struct FResult
	{
		impact::CloudCause Of;
		std::shared_ptr<const impact::CloudFilm> Film;
	};
	TArray<FResult> Results; // the last few that were finished
	TOptional<impact::CloudCause> Now;
	double Since = 0; // when that last changed
	bool bSettled = false, bLoadFailed = false;
	struct FBall
	{
		FVector BaseM, Up;
		double RadiusM, LowM, HighM;
	};
	TArray<FBall> Seen; // what there is to be seen of each of them now
	struct FAxis
	{
		FVector BaseM, Up, Lean;
		double Seconds;
	};
	TArray<FAxis> Axes; // of those that are drawn
	std::array<bool, impact::kInsides> Found{};
	TOptional<impact::Inside> ShadesOf;
	void MakeShades();
	float White = 1;
	double Turned = 0, TurnedAt = 0, TurnedClock = 0; // how often the billows of a lasting cloud have turned over, and when that was

	TFuture<TArray<FColor>> Carving; // the billows, which are made once
	UPROPERTY() TObjectPtr<UVolumeTexture> Billows;
	UPROPERTY() TObjectPtr<UVolumeTexture> Matter;
	UPROPERTY() TObjectPtr<UVolumeTexture> Motion;
	UPROPERTY() TObjectPtr<UTexture2D> Shades;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Boxes;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
};
