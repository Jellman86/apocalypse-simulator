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

	struct FKnown
	{
		std::shared_ptr<const impact::StarPass> Pass;
		// The way of every body, one point every impact::StarPass::kStepDays, seen from the middle of all mass. In au, by impact::Orb.
		TArray<FVector> Ways[impact::kOrbs], Speeds[impact::kOrbs];
		uint32 Of = 0; // which version of the choice
		FVector Place(impact::Orb World, double Days) const; // in between as well
	};
	// Null until it has been worked out. While a slider is moved, that of a moment ago.
	const FKnown* Known() const { return Latest.Get(); }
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
	TFuture<impact::PassageOdds> Dice;
	impact::PassageOdds Chances;
	FVector OddsOf = FVector::ZeroVector;
	bool bOdds = false;
	std::shared_ptr<std::atomic<float>> Done = std::make_shared<std::atomic<float>>(0.f);
	std::shared_ptr<std::atomic<bool>> Halt = std::make_shared<std::atomic<bool>>(false);
};
