#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Course.h"

#include <memory>
#include <vector>

class AImpactScene;

// The people on the map: where they live, and who of them has been killed or hurt by the moment shown. White for the living, the
// brighter the more of them, red for the killed and blue for the hurt. Belongs to UImpactOverlay, and all of the counting goes on in the background.
class FImpactFolk
{
public:
	// Call it every frame while it is wanted. True when there is a new picture to show.
	bool Follow(const AImpactScene& Scene, const FVector2D& Middle, double ReachM, bool bNow);
	bool IsWorking() const { return Work.IsValid(); }
	bool IsReady() const { return Shown.IsValid() && Shown->Of == Wanted; }

	struct FSheet // a square of the globe around one place, rows from the south
	{
		uint64 Of = 0, Event = 0; // the latter as AImpactScene::DeathsOf()
		double LatitudeDeg = 0, LongitudeDeg = 0, HalfM = 0;
		int32 Size = 0;
		std::vector<float> Living; // how many people used to live in each cell
		std::vector<impact::Lot> Lots; // empty where the model has nothing to say about deaths
		int32 CellAt(double Latitude, double Longitude) const; // or -1
	};
	struct FPicture
	{
		uint64 Of = 0;
		TSharedPtr<const FSheet> Sheet;
		TArray<uint8> Colours; // blue, green, red and how much of the ground they cover
	};
	const FPicture* Picture() const { return Shown.Get(); }

	struct FHere
	{
		double PerKm2 = 0, Killed = 0, Hurt = 0; // shares, by now
	};
	TOptional<FHere> At(const AImpactScene& Scene, double Latitude, double Longitude, bool bNow) const;

	// Of all the world. Unset where the model has nothing to say, and until they are counted.
	const impact::Course* Course(const AImpactScene& Scene) const;
	struct FLand
	{
		FString Name; // in English
		double Killed = 0;
	};
	const TArray<FLand>* Lands(const AImpactScene& Scene) const; // in the end, the most first. Null where there is no Course()
	static bool Knows(const AImpactScene& Scene); // whether it says who dies where
	static double Clock(const AImpactScene& Scene, bool bNow);

	static FLinearColor Alive(double Place), Killed(double Place), Hurt(double Place); // on the scale from 0 to 1, as the screen has them

private:
	struct FSum
	{
		uint64 Of = 0;
		impact::Lots Lots;
		std::shared_ptr<const impact::Strike> Strike;
		impact::Course Course;
		TArray<FLand> Lands;
	};
	struct FDone
	{
		TSharedPtr<const FSum> Sum;
		TSharedPtr<const FSheet> Sheet;
		TSharedPtr<const FPicture> Picture;
	};
	static uint64 EventOf(const AImpactScene& Scene);

	uint64 Wanted = 0;
	TSharedPtr<const FSum> Sum;
	TSharedPtr<const FSheet> Sheet;
	TSharedPtr<const FPicture> Shown;
	TFuture<FDone> Work;
	double HalfM = 0; // of the last sheet asked for
	FVector2D Around = FVector2D(1e9);
};
