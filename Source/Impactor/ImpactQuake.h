#pragma once

#include "CoreMinimal.h"
#include "ImpactAttack.h"
#include "ImpactCore/Quake.h"

// An earthquake: what the user chose, the fault that breaks, and everywhere it is felt.
class FImpactQuake
{
public:
	static void Load(); // the plates and the countries, on another thread
	// Null until loaded.
	static std::shared_ptr<const impact::Faults> Faults();
	static std::shared_ptr<const impact::Countries> Countries();
	static std::shared_ptr<const impact::PlateEdges> Edges();
	static FString Problem(const impact::QuakeScenario& Scenario); // empty when it can be used

	FImpactQuake();
	void Set(const impact::QuakeScenario& Scenario, double LatitudeDeg, double LongitudeDeg);
	const impact::QuakeScenario& Scenario() const { return Chosen; }
	const impact::Quake& Quake() const { return *Current; }
	std::shared_ptr<const impact::Quake> Shared() const { return Current; } // for work on other threads
	uint32 Version() const { return Changes; } // grows with every change

	// Of the part that breaks: the middle, in Earth's axes, and how far its ends are from there.
	const FVector& Middle() const { return Centre; }
	double SpreadM() const { return Spread; }
	const TArray<FVector3f>& Outline() const { return Edge; } // on the ground above it. Closed

	struct FReach
	{
		TArray<FImpactAttack::FEdge> Edges;
		impact::Quake::Deaths Deaths;
		bool bPeople = false;  // whether they have been counted
		double SeaFloorM = 0;  // how far the bed of the sea moves, at most
		impact::Quake::Reach Whole; // what these were made from
	};
	const FReach* Reach() const { return Known.Get(); } // null until it has been worked out for this place
	bool IsReachCurrent() const { return Known && KnownOf == Current && Known->bPeople; }
	bool MovesSea() const { return Known && KnownOf == Current && Known->SeaFloorM >= LeastSeaM; }
	double GetProgress() const { return Task && Work.IsValid() ? Task->done.load() : 0; }
	void Tick(); // collects what the other thread has done, and gives it more
	void Stop() const; // it need not finish

private:
	static constexpr double LeastSeaM = 0.1; // the waves of anything less are lost among the others

	impact::QuakeScenario Chosen;
	FVector2D At = FVector2D::ZeroVector;
	std::shared_ptr<const impact::Quake> Current;
	bool bPlates = false; // whether the plates were there when it was made
	uint32 Changes = 0;
	FVector Centre = FVector::UpVector;
	double Spread = 0;
	TArray<FVector3f> Edge;

	TSharedPtr<const FReach> Known;
	std::shared_ptr<const impact::Quake> KnownOf, WorkingOn;
	FVector2D KnownAt = FVector2D(1e9);
	TFuture<TSharedPtr<const FReach>> Work;
	std::shared_ptr<impact::Work> Task;
};
