#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Danger.h"
#include "ImpactCore/Layers.h"
#include "ImpactFolk.h"
#include "ImpactOverlay.generated.h"

class AImpactScene;
class UMaterialInstanceDynamic;
class UTexture2D;

// Colours the map by one quantity, such as the strongest wind at every place. Works the numbers out in the background and
// hands them to the ground's material as pictures. The key beside the map uses the same colours.
UCLASS()
class UImpactOverlay : public UObject
{
	GENERATED_BODY()

public:
	TOptional<impact::Layer> Chosen; // nothing = the plain map
	bool bNow = false;				 // at the moment shown instead of the worst of the first day

	// What can be asked about what is being simulated, in the order it is listed.
	static TConstArrayView<impact::Layer> All(const AImpactScene& Scene);
	static bool Happens(const AImpactScene& Scene, impact::Layer Layer);
	static bool HasNow(const AImpactScene& Scene, impact::Layer Layer); // whether the model follows it through time

	// Call it every frame. The view is the middle of the map and how far it shows.
	void Follow(const AImpactScene& Scene, const FVector2D& Middle, double ReachM);
	void Apply(UMaterialInstanceDynamic* Material, const AImpactScene& Scene, bool bOn) const;
	bool IsWorking() const { return Work.IsValid() || Folk.IsWorking(); }
	bool IsReady() const { return Chosen == impact::Layer::People ? Folk.IsReady() : Shown.IsValid() && Shown->Of == Wanted; }
	const FImpactFolk& GetFolk() const { return Folk; } // who lives where, while the map shows that
	double Deadliest() const { return IsReady() && Shown ? Shown->Deadliest : -1; } // the largest share of people that an earthquake kills on this map

	// The value at a place, straight from the model, and where the picture has it on the scale: below 0 for nothing.
	std::optional<impact::Reading> At(const AImpactScene& Scene, double LatitudeDeg, double LongitudeDeg) const;
	impact::Harm HarmAt(const AImpactScene& Scene, double LatitudeDeg, double LongitudeDeg) const; // whether people die of it there
	double ShoreAt(double LatitudeDeg, double LongitudeDeg) const; // how high a tsunami comes on the shore there, in metres. -1 away from any
	static bool IsAshore(impact::Layer Layer) { return Layer == impact::Layer::Tsunami; } // whether the red marks go along the coasts, as the value on the map is that of the open sea
	double PlaceAt(const AImpactScene& Scene, double LatitudeDeg, double LongitudeDeg) const;

	static FLinearColor Colour(impact::Layer Layer, double Place); // of a place on the scale, from 0 to 1
	virtual void BeginDestroy() override;

private:
	enum class EKind // the numbers are those of Paint in Art/materials.py
	{
		Around = 1, // by direction and distance from ground zero
		Sheet = 2,	// by distance east and north of the middle of the map
		World = 3,	// by longitude and latitude
	};
	struct FField
	{
		uint64 Of = 0; // what it was worked out for
		EKind Kind = EKind::Around;
		impact::Layer Layer = impact::Layer::Pressure;
		bool bGiant = false, bSlow = false; // which scale it is on
		float Deadliest = -1; // only looked at for an earthquake
		int32 Columns = 0, Rows = 0;
		double LatitudeDeg = 0, LongitudeDeg = 0, HalfM = 0; // of a sheet
		uint8 Event = 0; // of the scene
		TArray<FVector2f> Values; // where on the scale, and whether there is a value at all
		TArray<float> Shores;	  // of a tsunami: how high it comes on the shore beside each cell of sea, in metres, or -1
	};
	// The worst of the day everywhere in a fluid simulation, for all quantities at once, because that takes seconds.
	struct FOutlooks
	{
		std::shared_ptr<const impact::Air> Of;
		TArray<impact::Outlook> Values;
	};
	// The strongest shaking of an earthquake and when it comes, kept so that the map can follow it.
	struct FShaken
	{
		uint64 Of = 0;
		std::vector<float> Strength, Seconds;
	};
	static void Write(FField& Field, int32 Index, std::optional<double> Value);
	static void Mend(FField& Field);
	static void MarkJumps(FField& Field);
	void Show();

	FImpactFolk Folk;
	uint64 Wanted = 0;
	TSharedPtr<const FField> Shown;
	bool bDrawn = false;
	TFuture<TSharedPtr<const FField>> Work;
	TSharedPtr<FOutlooks, ESPMode::ThreadSafe> Outlooks;
	TSharedPtr<FShaken, ESPMode::ThreadSafe> Shaken;
	double SheetHalfM = 0; // of the last one asked for
	FVector2D SheetAt = FVector2D(1e9);

	UPROPERTY() TObjectPtr<UTexture2D> Picture;
	UPROPERTY() TObjectPtr<UTexture2D> Crowds; // the picture of the people
	UPROPERTY() TObjectPtr<UTexture2D> Ramp;
	mutable TOptional<impact::Layer> RampOf;
};
