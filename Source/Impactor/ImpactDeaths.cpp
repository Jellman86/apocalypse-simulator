#include "ImpactDeaths.h"

#include "ImpactMap.h"
#include "ImpactText.h"
#include "ImpactWork.h"

FString FImpactShare::Text() const
{
	const auto Percent = [](double Share) { return Share > 0.99 ? 100 : Share < 0.01 ? 0 : FMath::RoundToInt32(100 * Share); };
	const int32 Low = Percent(Night), High = Percent(Day);
	if (Day < 0.0005)
		return FString();
	if (High == 0)
		return ImpactText::Say(TEXT("less than 1%"));
	if (Low == 100)
		return ImpactText::Say(TEXT("over 99%"));
	return Low == High ? ImpactText::Percent(Low) : ImpactText::Say(TEXT("{0} to {1}%"), {Low, High});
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
	Work = FImpactWork::Start([People, Place = WorkAt]() -> TSharedPtr<const impact::Crowd> { return MakeShared<impact::Crowd>(*People, Place.X, Place.Y); });
}

TArray<FImpactShare> FImpactDeaths::Inside(std::vector<impact::Crowd::Edge> Edges, const std::function<double(double, double)>& Chance) const
{
	Edges.push_back([](double) { return UE_DOUBLE_PI * impact::kEarthRadiusM; });
	TArray<FImpactShare> Out;
	for (const impact::Crowd::Loss& Loss : Crowd->losses(Chance, Edges))
		Out.Add({Loss.share, Loss.share, Loss.killed, Loss.killed, Loss.people});
	return Out;
}
