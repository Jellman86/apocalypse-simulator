#pragma once

#include "CoreMinimal.h"
#include "ImpactAttack.h"
#include "ImpactCore/Aftermath.h"
#include "ImpactCore/AshColumn.h"

#include "Async/Future.h"

#include <atomic>
#include <memory>

// An eruption: what the user chose, and what another thread has worked out about it.
class FImpactVolcano
{
public:
	static void Load(); // the winds, on another thread
	static std::shared_ptr<const impact::Weather> Weather(); // null until loaded
	static FString Problem(const impact::VolcanoScenario& Scenario); // empty when it can be used

	void Set(const impact::VolcanoScenario& Scenario, double LatitudeDeg, double LongitudeDeg);
	const impact::VolcanoScenario& Scenario() const { return Chosen; }
	const FVector2D& Place() const { return At; }

	struct FKnown
	{
		std::shared_ptr<const impact::Volcano> Volcano;
		std::shared_ptr<const impact::CloudFilm> Film;
		double ClimbSeconds = 0; // of the first ash to the top
		TArray<FImpactAttack::FEdge> Edges; // around everywhere with so much ash
		impact::VolcanoToll Toll;
		bool bPeople = false; // whether they have been counted
		uint32 Of = 0;		  // which version of the scenario
	};
	// Null until it has been worked out for this place. While a slider is moved, that of a moment ago.
	const FKnown* Known() const { return Latest.Get(); }
	bool IsCurrent() const { return Latest && Latest->Of == Changes && Latest->bPeople; }
	bool IsCounting() const { return Latest && Latest->Of == Changes && !Latest->bPeople; }
	uint32 Version() const { return Latest ? Latest->Of * 2 + (Latest->bPeople ? 1 : 0) : 0; } // changes with what is known
	double GetProgress() const { return Work.IsValid() ? Done->load() : 0; }
	const char* Famous() const; // the id of the real one that this is, or null
	void Tick();				// collects what the other thread has done, and gives it more
	void Stop() const { *Halt = true; } // it need not finish

private:
	impact::VolcanoScenario Chosen = impact::famousEruptions().front().scenario;
	FVector2D At = FVector2D(impact::famousEruptions().front().latitudeDeg, impact::famousEruptions().front().longitudeDeg);
	uint32 Changes = 1;
	TSharedPtr<const FKnown> Latest;
	TFuture<TSharedPtr<const FKnown>> Work;
	uint32 WorkOf = 0;
	std::shared_ptr<std::atomic<float>> Done = std::make_shared<std::atomic<float>>(0.f);
	std::shared_ptr<std::atomic<bool>> Halt = std::make_shared<std::atomic<bool>>(false);
};
