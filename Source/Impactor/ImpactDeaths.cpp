#include "ImpactDeaths.h"

#include "Async/Async.h"
#include "ImpactMap.h"

FString FImpactShare::Text() const
{
	const auto Percent = [](double Share) { return Share > 0.99 ? 100 : Share < 0.01 ? 0 : FMath::RoundToInt32(100 * Share); };
	const int32 Low = Percent(Night), High = Percent(Day);
	if (Day < 0.0005)
		return FString();
	if (High == 0)
		return TEXT("under 1%");
	if (Low == 100)
		return TEXT("over 99%");
	return Low == High ? FString::Printf(TEXT("%d%%"), Low) : FString::Printf(TEXT("%d to %d%%"), Low, High);
}

void FImpactDeaths::Follow(double LatitudeDeg, double LongitudeDeg)
{
	if (Work.IsValid() && Work.IsReady())
	{
		Crowd = Work.Get();
		CrowdAt = WorkAt;
		Work.Reset();
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	if (IsReady(LatitudeDeg, LongitudeDeg) || Work.IsValid() || !People)
		return;
	WorkAt = FVector2D(LatitudeDeg, LongitudeDeg);
	Work = Async(EAsyncExecution::ThreadPool, [People, Place = WorkAt]() -> TSharedPtr<const impact::Crowd> { return MakeShared<impact::Crowd>(*People, Place.X, Place.Y); });
}

TArray<FImpactShare> FImpactDeaths::Inside(const std::vector<impact::Zone>& Zones, const std::function<double(double)>& Chance) const
{
	std::vector<double> Radii;
	for (const impact::Zone& Zone : Zones)
		Radii.push_back(Zone.radiusM);
	Radii.push_back(UE_DOUBLE_PI * impact::kEarthRadiusM);
	TArray<FImpactShare> Out;
	for (const impact::Crowd::Loss& Loss : Crowd->losses(Chance, Radii))
		Out.Add({Loss.share, Loss.share, Loss.killed, Loss.killed});
	return Out;
}
