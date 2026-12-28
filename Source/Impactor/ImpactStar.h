#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Star.h"

#include <memory>

// An exploding star: what the user chose, and what it does to the ozone layer.
class FImpactStar
{
public:
	static void Load(); // what is known about the ozone layer, on another thread
	static std::shared_ptr<const impact::Ozone> Ozone(); // null until loaded
	static FString Problem(const impact::StarScenario& Scenario); // empty when it can be used

	FImpactStar();
	void Set(const impact::StarScenario& Scenario, double LatitudeDeg, double LongitudeDeg); // the place over which it stands when its rays arrive
	const impact::StarScenario& Scenario() const { return Chosen; }
	const impact::Star& Star() const { return *Current; }
	std::shared_ptr<const impact::Star> Shared() const { return Current; } // for work on other threads
	uint32 Version() const { return Changes; } // grows with every change
	bool Harms() const { return Current->worstOfWorld() >= LeastLoss; }
	const char* Famous() const; // the id of the real one that this is, or null
	void Tick();

private:
	static constexpr double LeastLoss = 0.003; // of the world's ozone: the weather changes it by more

	impact::StarScenario Chosen;
	FVector2D At = FVector2D::ZeroVector;
	std::shared_ptr<const impact::Star> Current;
	bool bOzone = false; // whether that was known when it was made
	uint32 Changes = 0;
};
