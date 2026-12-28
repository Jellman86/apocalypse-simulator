#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/SunYears.h"

#include "Async/Future.h"

#include <atomic>
#include <memory>

// A Sun that fades, brightens or goes out: what the user chose, and what another thread has worked out about it.
class FImpactSunlight
{
public:
	static FString Problem(const impact::SunChange& Change); // empty when it can be used

	void Set(const impact::SunChange& Change);
	const impact::SunChange& Change() const { return Chosen; }
	const char* Imagined() const; // the id of the example that this is, or null

	struct FKnown
	{
		std::shared_ptr<const impact::SunYears> Years;
		uint32 Of = 0; // which version of the choice
	};
	// Null until it has been worked out. While a slider is moved, that of a moment ago.
	const FKnown* Known() const { return Latest.Get(); }
	bool IsCurrent() const { return Latest && Latest->Of == Changes; }
	uint32 Version() const { return Latest ? Latest->Of : 0; }
	double GetProgress() const { return Work.IsValid() ? Done->load() : 0; }
	void Tick();
	void Stop() const { *Halt = true; } // it need not finish

private:
	impact::SunChange Chosen = impact::imaginedSuns().front().change;
	uint32 Changes = 1, WorkOf = 0;
	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	std::shared_ptr<std::atomic<float>> Done = std::make_shared<std::atomic<float>>(0.f);
	std::shared_ptr<std::atomic<bool>> Halt = std::make_shared<std::atomic<bool>>(false);
};
