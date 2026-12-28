#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/SolarStorm.h"

#include <memory>

// A storm from the Sun: what the user chose, and what the model makes of it.
class FImpactSun
{
public:
	// Whether the storm shall be at its worst by night or by day at the observer's place. As it was, for a real one.
	enum class EWhen { AsGiven, Night, Day };

	static FString Problem(const impact::SolarScenario& Scenario); // empty when it can be used

	FImpactSun();
	// The hour in the scenario only counts when it is taken as given.
	void Set(const impact::SolarScenario& Scenario, EWhen When, double HomeLongitudeDeg);
	const impact::SolarScenario& Scenario() const { return Chosen; }
	EWhen When() const { return Asked; }
	const impact::SolarStorm& Storm() const { return *Current; }
	std::shared_ptr<const impact::SolarStorm> Shared() const { return Current; } // for work on other threads
	uint32 Version() const { return Changes; } // grows with every change
	const char* Famous() const; // the id of the real one that this is, or null

	// In Earth's own axes: X through 0° N 0° E, Z through the north pole.
	FVector ToSun(double Seconds) const;
	static FVector ToMagneticPole(); // the one in the north
	// Where the lights are best seen at the height of the storm: midnight, and well inside the band they stand in.
	FVector2D BestPlace(bool bSouth) const;

private:
	impact::SolarScenario Chosen;
	EWhen Asked = EWhen::AsGiven;
	std::shared_ptr<const impact::SolarStorm> Current;
	uint32 Changes = 0;
};
