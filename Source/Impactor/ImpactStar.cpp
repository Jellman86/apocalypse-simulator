#include "ImpactStar.h"

#include "ImpactText.h"
#include "ImpactWork.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <atomic>

namespace
{
std::shared_ptr<const impact::Ozone> LoadedOzone;
std::atomic<bool> bOzoneReady{false};
} // namespace

void FImpactStar::Load()
{
	static bool bAsked = false;
	if (bAsked)
		return;
	bAsked = true;
	FImpactWork::Start([] {
		TArray<uint8> Raw;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Ozone.bin");
		std::optional<impact::Ozone> Read;
		if (FFileHelper::LoadFileToArray(Raw, *Path))
			Read = impact::Ozone::read(Raw.GetData(), Raw.Num());
		if (!Read)
		{
			UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/star.py."), *Path);
			return;
		}
		LoadedOzone = std::make_shared<const impact::Ozone>(std::move(*Read));
		bOzoneReady = true;
	});
}

std::shared_ptr<const impact::Ozone> FImpactStar::Ozone() { return bOzoneReady ? LoadedOzone : nullptr; }
FString FImpactStar::Problem(const impact::StarScenario& Scenario) { return ImpactText::Say(impact::validate(Scenario).c_str()); }

FImpactStar::FImpactStar() { Set(impact::typicalStar(impact::StarKind::Burst), 30, 0); }

void FImpactStar::Set(const impact::StarScenario& Scenario, double LatitudeDeg, double LongitudeDeg)
{
	if (!impact::validate(Scenario).empty())
		return;
	Chosen = Scenario;
	At = FVector2D(LatitudeDeg, LongitudeDeg);
	++Changes;
	const std::shared_ptr<const impact::Ozone> Known = Ozone();
	bOzone = Known != nullptr;
	Current = std::make_shared<const impact::Star>(Chosen, LatitudeDeg, LongitudeDeg, Known.get());
}

const char* FImpactStar::Famous() const
{
	for (const impact::FamousStar& F : impact::famousStars())
		if (Chosen.kind == F.scenario.kind && Chosen.distanceLy == F.scenario.distanceLy && Chosen.raysJ == F.scenario.raysJ && Chosen.day == F.scenario.day && At.Equals(FVector2D(F.latitudeDeg, F.longitudeDeg), 0.01))
			return F.id;
	return nullptr;
}

void FImpactStar::Tick()
{
	if (!bOzone && Ozone())
		Set(impact::StarScenario(Chosen), At.X, At.Y);
}
