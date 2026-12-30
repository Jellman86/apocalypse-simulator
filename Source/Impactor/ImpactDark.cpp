#include "ImpactDark.h"

#include "ImpactBake.h"
#include "ImpactOcean.h"
#include "ImpactVolcano.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

void FImpactDark::Stop()
{
	if (Work.IsValid() && Done)
		Done->stop = true;
}

void FImpactDark::Tick(uint64 Of, const impact::Simulation* Impact, double LatitudeDeg, double LongitudeDeg, const std::shared_ptr<const impact::Comet>& Comet)
{
	if (WorkOf != Of || (!Impact && !Comet))
		Stop();
	if (Work.IsValid() && Work.IsReady())
		if (TSharedPtr<const FKnown> Found = Work.Consume(); Found && !Done->stop)
			Latest = MoveTemp(Found);
	const std::shared_ptr<const impact::Weather> Weather = FImpactVolcano::Weather();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if ((!Impact && !Comet) || Work.IsValid() || Known(Of) || !Weather || !Floor)
		return;
	WorkOf = Of;
	Done = std::make_shared<impact::Work>();
	Work = FImpactWork::Start([Of, Copy = Impact ? std::make_shared<const impact::Simulation>(*Impact) : nullptr, Comet, LatitudeDeg, LongitudeDeg, Weather, Floor, Mine = Done]() -> TSharedPtr<const FKnown> {
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		Out->Of = Of;
		Out->Weather = Weather;
		auto& Store = impact::BakeStore::global();
		if (std::optional<impact::DarkSpread> Loaded = Comet ? Store.loadDarkComet(Comet->scenario(), *Weather) : Store.loadDarkRock(Copy->scenario(), LatitudeDeg, LongitudeDeg, *Weather))
			Out->Years = MoveTemp(*Loaded);
		else
		{
			Out->Years = Comet ? impact::darkYearsOf(*Comet, *Floor, *Weather, Mine.get()) : impact::darkYearsOf(*Copy, *Floor, *Weather, LatitudeDeg, LongitudeDeg, Mine.get());
			if (!Mine->stop && !FImpactWork::IsClosing() && ImpactBake::CanCache())
			{
				const impact::BakeKey Key = Comet ? impact::BakeStore::darkCometKey(Comet->scenario()) : impact::BakeStore::darkRockKey(Copy->scenario(), LatitudeDeg, LongitudeDeg);
				if (!Store.hasInReadOnly(Key))
					ImpactBake::SaveAsync([Comet, Copy, LatitudeDeg, LongitudeDeg, Saved = Out->Years] {
						if (Comet)
							impact::BakeStore::global().saveDarkComet(Comet->scenario(), Saved, 3);
						else
							impact::BakeStore::global().saveDarkRock(Copy->scenario(), LatitudeDeg, LongitudeDeg, Saved, 3);
					});
			}
		}
		return Out;
	});
}
