#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "ImpactCore/Strike.h"
#include "ImpactDeaths.h"

// One or more nuclear explosions: what the user chose, the bursts that makes, and everywhere they reach together.
class FImpactAttack
{
public:
	struct FPlan
	{
		impact::NuclearScenario Weapon; // each of them
		bool bBestHeight = true;		// burst where it flattens the most houses, whatever the yield
		bool bForHeat = false;			// a giant bomb: rather where it burns people furthest away. For all others the two are close together
		int32 Count = 1;
		double SpacingM = 0; // between neighbours; 0 = their 5 psi circles touch
		int32 War = -1;		 // one of Wars() instead of all this
	};
	static constexpr int32 MostWeapons = 500;

	FImpactAttack();
	static const std::vector<impact::War>& Wars(); // published plans
	static FString Problem(const FPlan& Plan);	   // empty when it can be used

	const FPlan& Plan() const { return Chosen; }
	const impact::War* War() const { return Chosen.War >= 0 ? &Wars()[Chosen.War] : nullptr; }
	// Around this place. A published plan has places of its own, so there the nearest burst becomes the main one.
	void Set(const FPlan& Plan, double LatitudeDeg, double LongitudeDeg);

	const impact::Strike& Strike() const { return *Current; }
	std::shared_ptr<const impact::Strike> Shared() const { return Current; } // for work on other threads
	uint32 Version() const { return Changes; } // grows with every change
	static double BestHeightM(const FPlan& Plan);
	int32 MainIndex() const { return Main; } // the one the scene is built around
	const impact::Burst& Burst() const { return Current->bursts()[Main]; }
	const impact::Nuclear& Bomb() const { return Current->weapon(Main); }
	double SpacingM() const { return Spacing; }
	bool HasFallout() const { return bFallout; }
	// Of all bursts: the middle, in Earth's axes, and how far the furthest is from it.
	const FVector& Middle() const { return Centre; }
	double SpreadM() const { return Spread; }
	const TArray<FVector3f>& Places() const { return Outwards; } // of each burst, in Earth's axes

	// Lines on the ground, in Earth's axes. The rings come first, then the fallout.
	struct FEdge
	{
		impact::Zone Zone;
		TArray<TArray<FVector3f>> Lines;
		double People = 0;
		TOptional<FImpactShare> Share; // killed. Unset for fallout
	};
	static TArray<TArray<FVector3f>> OnGlobe(const std::vector<impact::Line>& Lines);
	struct FReach
	{
		TArray<FEdge> Edges;
		impact::Toll Toll;
		bool bPeople = false; // whether they have been counted
		impact::Strike::Reach Whole; // what these were made from
	};
	// Null until it has been worked out for these places. While a slider moves it can be a moment behind.
	const FReach* Reach() const { return Known.Get(); }
	bool IsReachCurrent() const { return Known && KnownOf == Current && Known->bPeople; }
	double GetProgress() const; // the share that is done of working it out
	void Tick(); // collects what the other thread has done, and gives it more
	void Stop() const; // it need not finish

private:
	FPlan Chosen;
	std::shared_ptr<const impact::Strike> Current;
	uint32 Changes = 0;
	int32 Main = 0;
	double Spacing = 0, Spread = 0;
	FVector Centre = FVector::UpVector;
	TArray<FVector3f> Outwards;
	bool bFallout = false;

	TSharedPtr<const FReach> Known;
	std::shared_ptr<const impact::Strike> KnownOf, WorkingOn;
	FVector2D Around = FVector2D(1000); // what the attack was laid around
	uint32 Moves = 0, WorkingMoves = 0;	// grows when what is known belongs somewhere else
	TFuture<TSharedPtr<const FReach>> Work;
	std::shared_ptr<impact::Work> Task;		  // the work under way
	bool bTwice = false, bFirst = false;	  // whether it is done without people first, and whether this is that
};
