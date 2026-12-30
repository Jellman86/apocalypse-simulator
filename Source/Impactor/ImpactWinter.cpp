#include "ImpactWinter.h"

#include "ImpactBake.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void FImpactWinter::Tick(const FImpactAttack& Attack)
{
	if (Work.IsValid() && Work.IsReady())
	{
		if (TSharedPtr<const FKnown> Found = Work.Consume())
			Latest = MoveTemp(Found);
		else
			bMissing = true;
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (Work.IsValid() || !People || !Floor || WorkOf == Attack.Version())
		return;
	WorkOf = Attack.Version();
	Work = FImpactWork::Start([Of = WorkOf, Strike = Attack.Shared(), People, Floor]() -> TSharedPtr<const FKnown> {
		// These never change. Only one of these runs at a time.
		static const std::vector<float> Land = impact::Climate::landOf(*Floor);
		static const std::vector<float> Crowd = [&People] {
			if (std::optional<std::vector<float>> Loaded = impact::BakeStore::global().loadWinterPeople(*People))
				return *Loaded;
			std::vector<float> Built = impact::Winter::peopleOf(*People);
			if (ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::winterPeopleKey(*People)))
				impact::BakeStore::global().saveWinterPeople(*People, Built, 3);
			return Built;
		}();
		static const std::optional<impact::SmokeRuns> Runs = [] {
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data/Smoke.bin"));
			TArray<uint8> Raw;
			std::optional<impact::SmokeRuns> Read;
			if (FFileHelper::LoadFileToArray(Raw, *Path))
				Read = impact::SmokeRuns::read(Raw.GetData(), Raw.Num());
			UE_CLOG(!Read, LogTemp, Error, TEXT("Missing or damaged %s. Run Art/smoke.py."), *Path);
			return Read;
		}();
		if (!Runs)
			return nullptr;
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		Out->Of = Of;
		Out->Soot = impact::sootOf(*Strike, *People);
		Out->Years = std::make_shared<const impact::Winter>(*Runs, Out->Soot.mt.best, Land, Crowd);
		Out->Everybody = People->total();
		return Out;
	});
}
