#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/StarPass.h"

#include "Async/Future.h"

#include <atomic>
#include <memory>

// A star that passes through the solar system: what the user chose, and what another thread has worked out about it.
class FImpactPass
{
public:
	static FString Problem(const impact::PassingStar& Star); // empty when it can be used

	void Set(const impact::PassingStar& Star);
	const impact::PassingStar& Star() const { return Chosen; }

	// The way of every body, one point every impact::StarPass::kStepDays, seen from the middle of all mass. In au, by impact::Orb.
	struct FWay
	{
		TArray<FVector> Ways[impact::kOrbs], Speeds[impact::kOrbs];
		uint32 Of = 0; // which version of the choice
		double Closest = 0, Last = 0; // days since the start
		impact::Fate Fate = impact::Fate::WithTheSun; // at the last of them
		impact::Orb Hit = impact::Orb::Earth;		  // what the Earth ran into. The Earth itself for nothing
		impact::OrbitShape Orbit;
		double Left = -1; // when the Earth leaves the Sun for good. Less than zero if it stays
		FVector Place(impact::Orb World, double Days) const; // in between as well
		double Apart(impact::Orb A, impact::Orb B, double Days) const { return FVector::Dist(Place(A, Days), Place(B, Days)); }
	};
	struct FKnown : FWay
	{
		std::shared_ptr<const impact::StarPass> Pass;
	};
	// Null until it has been worked out. While a slider is moved, that of a moment ago.
	const FKnown* Known() const { return Latest.Get(); }
	// The first years of the way alone, which are there at once.
	const FWay* Way() const { return Latest && (!Sketch || Latest->Of >= Sketch->Of) ? Latest.Get() : Sketch.Get(); }
	bool IsCurrent() const { return Latest && Latest->Of == Changes; }
	uint32 Version() const { return Latest ? Latest->Of : 0; }
	double GetProgress() const { return Work.IsValid() ? Done->load() : 0; }
	// How it goes if the same star comes from any side, on any date. Null until known.
	const impact::PassageOdds* Odds() const { return bOdds && OddsOf == Kind() ? &Chances : nullptr; }
	const char* Imagined() const; // the id of the example that this is, or null
	void Tick();
	void Stop() const { *Halt = true; } // it need not finish

private:
	FVector Kind() const { return FVector(Chosen.massSuns, Chosen.speedKmS, Chosen.closestAu); }
	impact::PassingStar Chosen = impact::imaginedPasses().front().star;
	uint32 Changes = 1;
	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	uint32 WorkOf = 0;
	TSharedPtr<const FWay> Sketch;
	TFuture<TSharedPtr<const FWay>> Sketching;
	TFuture<impact::PassageOdds> Dice;
	impact::PassageOdds Chances;
	FVector OddsOf = FVector::ZeroVector;
	bool bOdds = false;
	std::shared_ptr<std::atomic<float>> Done = std::make_shared<std::atomic<float>>(0.f);
	std::shared_ptr<std::atomic<bool>> Halt = std::make_shared<std::atomic<bool>>(false);
};
