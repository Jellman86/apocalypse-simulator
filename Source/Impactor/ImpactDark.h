#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Veil.h"

#include "Async/Future.h"

#include <memory>

// What an asteroid leaves in the air for years, and the cold under it. Worked out on another thread.
class FImpactDark
{
public:
	struct FKnown
	{
		impact::DarkSpread Years;
		std::shared_ptr<const impact::Weather> Weather; // the years ask for today's later on
		uint64 Of = 0; // which impact, and where
	};
	// Null until it has been worked out for this one.
	const FKnown* Known(uint64 Of) const { return Latest && Latest->Of == Of ? Latest.Get() : nullptr; }
	TOptional<double> GetProgress() const { return Work.IsValid() && Done ? Done->done.load() : TOptional<double>(); }
	// Collects what the other thread has done, and gives it this one if it is new: an asteroid, or a comet in pieces. Null for nothing.
	void Tick(uint64 Of, const impact::Simulation* Impact, double LatitudeDeg, double LongitudeDeg, const std::shared_ptr<const impact::Comet>& Comet = nullptr);
	void Stop();

private:
	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	std::shared_ptr<impact::Work> Done;
	uint64 WorkOf = 0;
};
