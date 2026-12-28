#include "ImpactSun.h"

#include "ImpactText.h"

FString FImpactSun::Problem(const impact::SolarScenario& Scenario) { return ImpactText::Say(impact::validate(Scenario).c_str()); }

FImpactSun::FImpactSun() { Set(impact::famousSolarStorms().front().scenario, EWhen::AsGiven, 0); }

void FImpactSun::Set(const impact::SolarScenario& Scenario, EWhen When, double HomeLongitudeDeg)
{
	if (!impact::validate(Scenario).empty())
		return;
	Chosen = Scenario;
	Asked = When;
	if (When != EWhen::AsGiven)
	{
		// How long the cloud takes does not depend on the hour. Local time is the turn of the Earth since midnight.
		const double Later = impact::SolarStorm(Chosen).strongestSeconds() / 86400, Local = When == EWhen::Night ? 0 : 0.5;
		Chosen.hour = 24 * FMath::Frac(Local - Later - HomeLongitudeDeg / 360);
	}
	Current = std::make_shared<const impact::SolarStorm>(Chosen);
	++Changes;
}

const char* FImpactSun::Famous() const
{
	for (const impact::FamousSolarStorm& F : impact::famousSolarStorms())
		if (const impact::SolarScenario& S = F.scenario; Chosen.flareX == S.flareX && Chosen.cloudKmS == S.cloudKmS && Chosen.southNt == S.southNt && Chosen.shield == S.shield && Chosen.day == S.day && Chosen.hour == S.hour)
			return F.id;
	return nullptr;
}

FVector FImpactSun::ToSun(double Seconds) const
{
	// The sine of its height over a place is the part of its direction that points straight up there.
	const double Day = Current->dayOf(Seconds);
	return FVector(impact::sunHeight(0, 0, Day), impact::sunHeight(0, 90, Day), impact::sunHeight(90, 0, Day)).GetSafeNormal();
}

FVector FImpactSun::ToMagneticPole()
{
	const auto Part = [](double Latitude, double Longitude) { return FMath::Sin(FMath::DegreesToRadians(impact::magneticLatitude(Latitude, Longitude))); };
	return FVector(Part(0, 0), Part(0, 90), Part(90, 0)).GetSafeNormal();
}

FVector2D FImpactSun::BestPlace(bool bSouth) const
{
	constexpr double Inside = 62; // degrees of magnetic latitude, where even a quiet day has lights low in the sky
	const double Longitude = FMath::UnwindDegrees(-360 * FMath::Frac(Current->dayOf(Current->strongestSeconds())));
	double Low = 20, High = 85;
	for (int32 i = 0; i < 40; ++i)
	{
		const double Middle = (Low + High) / 2;
		(FMath::Abs(impact::magneticLatitude(bSouth ? -Middle : Middle, Longitude)) < Inside ? Low : High) = Middle;
	}
	return FVector2D(bSouth ? -Low : Low, Longitude);
}
