#include "ImpactDark.h"

#include "ImpactOcean.h"
#include "ImpactVolcano.h"
#include "ImpactWork.h"

void FImpactDark::Stop()
{
	if (Work.IsValid() && Done)
		Done->stop = true;
}

void FImpactDark::Tick(uint64 Of, const impact::Simulation* Impact, double LatitudeDeg, double LongitudeDeg)
{
	if (WorkOf != Of || !Impact)
		Stop();
	if (Work.IsValid() && Work.IsReady())
		if (TSharedPtr<const FKnown> Found = Work.Consume(); Found && !Done->stop)
			Latest = MoveTemp(Found);
	const std::shared_ptr<const impact::Weather> Weather = FImpactVolcano::Weather();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (!Impact || Work.IsValid() || Known(Of) || !Weather || !Floor)
		return;
	WorkOf = Of;
	Done = std::make_shared<impact::Work>();
	Work = FImpactWork::Start([Of, Copy = *Impact, LatitudeDeg, LongitudeDeg, Weather, Floor, Mine = Done]() -> TSharedPtr<const FKnown> {
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		Out->Of = Of;
		Out->Weather = Weather;
		Out->Years = impact::darkYearsOf(Copy, *Floor, *Weather, LatitudeDeg, LongitudeDeg, Mine.get());
		return Out;
	});
}
