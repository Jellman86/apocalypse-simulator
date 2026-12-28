// The part of the scene that shows a Sun that fades, brightens or goes out. The light and the ice are drawn in ImpactPassing.cpp.
#include "ImpactScene.h"

namespace
{
constexpr double DayS = 86400, YearDays = 365.25;
} // namespace

void AImpactScene::SetSunlight(const impact::SunChange& Next, bool bRestart)
{
	if (!FImpactSunlight::Problem(Next).IsEmpty())
		return;
	Dimmer.Set(Next);
	SnowedAt = -1e9;
	if (bRestart)
		Restart();
}

void AImpactScene::LoadSunlight(const impact::ImaginedSun& One)
{
	SetEvent(EEvent::Sunlight);
	SetSunlight(One.change, true);
}

void AImpactScene::TickSunlight()
{
	if (WandererFor != FVector2D(Home.LatitudeDeg, Home.LongitudeDeg))
		LayPass();
	Dimmer.Tick();
	if (!bPlaying || Rate <= 60 * DayS)
		SlowUntil = Time / DayS;
}

// When months go by in a second, summer and winter would only flicker. So it stays the same day of the year then.
double AImpactScene::SunlightDays() const
{
	const double Days = FMath::Max(0.0, Time / DayS);
	return bPlaying && Rate > 60 * DayS && Days > SlowUntil ? SlowUntil + FMath::FloorToDouble((Days - SlowUntil) / YearDays) * YearDays : Days;
}

double AImpactScene::SunlightEnd() const { return impact::SunYears::yearsShown(Dimmer.Change()) * YearDays * DayS; }

// In real time when it goes out, and then ever faster: every few seconds as long again as all that has gone before.
double AImpactScene::SunlightRate() const
{
	const double Least = Dimmer.Change().years > 0 || Dimmer.Change().share > 0.5 ? 14 * DayS : 1;
	return FMath::Clamp((Time - 2) / 3.2, Least, FMath::Max(SunlightEnd() / 40, Least));
}
