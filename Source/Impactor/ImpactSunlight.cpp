#include "ImpactSunlight.h"

#include "ImpactBake.h"
#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactVolcano.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

FString FImpactSunlight::Problem(const impact::SunChange& Change) { return ImpactText::Say(impact::validate(Change).c_str()); }

void FImpactSunlight::Set(const impact::SunChange& Change)
{
	if (!impact::validate(Change).empty())
		return;
	Chosen = Change;
	++Changes;
}

const char* FImpactSunlight::Imagined() const
{
	for (const impact::ImaginedSun& One : impact::imaginedSuns())
		if (Chosen.share == One.change.share && Chosen.years == One.change.years && Chosen.day == One.change.day)
			return One.id;
	return nullptr;
}

void FImpactSunlight::Tick()
{
	if (Work.IsValid() && WorkOf != Changes)
		Stop();
	if (Work.IsValid() && Work.IsReady())
		if (TSharedPtr<const FKnown> Found = Work.Consume(); Found && !*Halt)
			Latest = MoveTemp(Found);
	const std::shared_ptr<const impact::Weather> Weather = FImpactVolcano::Weather();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (Work.IsValid() || IsCurrent() || !Weather || !Floor)
		return;
	*Done = 0;
	*Halt = false;
	WorkOf = Changes;
	Work = FImpactWork::Start([Of = Changes, C = Chosen, Weather, Floor, Share = Done, End = Halt]() -> TSharedPtr<const FKnown> {
		std::shared_ptr<const impact::SunYears> Loaded = impact::BakeStore::global().loadSunYears(C, *Weather);
		const bool bFromBake = Loaded != nullptr;
		if (!Loaded)
			Loaded = std::make_shared<const impact::SunYears>(C, *Floor, *Weather, Share.get(), End.get());
		if (*End || FImpactWork::IsClosing())
			return nullptr;
		if (!bFromBake && ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::sunYearsKey(C)))
			ImpactBake::SaveAsync([Saved = Loaded] { impact::BakeStore::global().saveSunYears(*Saved, 3); });
		// It asks for today's weather later on, so that has to live as long as it does.
		const auto Kept = std::make_shared<std::pair<std::shared_ptr<const impact::Weather>, std::shared_ptr<const impact::SunYears>>>(Weather, MoveTemp(Loaded));
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		Out->Of = Of;
		Out->Years = std::shared_ptr<const impact::SunYears>(Kept, Kept->second.get());
		return Out;
	});
}
