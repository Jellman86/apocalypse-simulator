#include "ImpactMoon.h"

#include "ImpactBake.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactPace.h"
#include "ImpactText.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

FString FImpactMoon::Problem(const impact::NearMoon& Moon) { return ImpactText::Say(impact::validate(Lasting(Moon)).c_str()); }

impact::NearMoon FImpactMoon::Lasting(impact::NearMoon Moon)
{
	Moon.days = Moon.comesDays + 9;
	return Moon;
}

void FImpactMoon::Set(const impact::NearMoon& Next)
{
	if (!impact::validate(Lasting(Next)).empty())
		return;
	Chosen = Lasting(Next);
	++Changes;
}

const char* FImpactMoon::Imagined() const
{
	for (const impact::ImaginedMoon& M : impact::imaginedMoons())
		if (M.moon.distanceM == Chosen.distanceM && M.moon.comesDays == Chosen.comesDays)
			return M.id;
	return nullptr;
}

void FImpactMoon::Finish()
{
	if (Running)
		Running->finish();
}

void FImpactMoon::Renew()
{
	if (Running && Running->progress().cut)
		RunningFor = 0; // so it starts again
}

void FImpactMoon::Tick(bool bShown)
{
	if ((Running || Loading.IsValid()) && RunningFor != Changes)
		Running.reset(), Loading = {}, Wet.Reset(), Count = {}, bSaved = false;
	if (Loading.IsValid() && Loading.IsReady())
	{
		if (std::optional<impact::BakedTides> Loaded = Loading.Consume(); Loaded && Loaded->tides)
		{
			Running = MoveTemp(Loaded->tides);
			bSaved = true;
			if (Loaded->toll)
				Wet = *Loaded->toll;
		}
		else if (UImpactOcean::Relief())
		{
			bSaved = false;
			Running = std::make_shared<impact::Tides>(UImpactOcean::Relief(), Chosen);
		}
	}
	if (bShown && !Running && !Loading.IsValid() && UImpactOcean::Relief())
	{
		if (PLATFORM_IOS || FImpactPace::Size() < 2)
			impact::Sea::clearChartCache();
		const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
		RunningFor = Changes;
		if (impact::BakeStore::global().has(impact::BakeStore::tidesKey(*Floor, Chosen)))
		{
			Loading = FImpactWork::Start([Floor, Moon = Chosen] { return impact::BakeStore::global().loadTides(Floor, Moon); });
		}
		else
		{
			bSaved = false;
			Running = std::make_shared<impact::Tides>(Floor, Chosen);
		}
	}
	if (Count.IsValid() && Count.IsReady())
		Wet = Count.Consume();
	if (const std::shared_ptr<const impact::People> People = FImpactPlaces::People(); People && Running && !Wet && !Count.IsValid() && Running->progress().finished)
		Count = FImpactWork::Start([People, Floor = UImpactOcean::Relief(), Worst = Running->extremes()] { return impact::Tides::toll(*Worst, *Floor, *People, FImpactWork::Closing()); });
	if (Wet && Running && !bSaved && Running->progress().finished && !Running->progress().cut)
	{
		bSaved = true;
		if (const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
			Floor && ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::tidesKey(*Floor, Running->moon())))
			ImpactBake::SaveAsync([Floor, Saved = Running, SavedToll = *Wet] {
				impact::BakeStore::global().saveTides(*Floor, *Saved, SavedToll, 3);
			});
	}
}
