#include "ImpactMoon.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactWork.h"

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
	if (Running && RunningFor != Changes)
		Running.reset(), Wet.Reset(), Count = {};
	if (bShown && !Running && UImpactOcean::Relief())
	{
		Running = std::make_shared<impact::Tides>(UImpactOcean::Relief(), Chosen);
		RunningFor = Changes;
	}
	if (Count.IsValid() && Count.IsReady())
		Wet = Count.Consume();
	if (const std::shared_ptr<const impact::People> People = FImpactPlaces::People(); People && Running && !Wet && !Count.IsValid() && Running->progress().finished)
		Count = FImpactWork::Start([People, Floor = UImpactOcean::Relief(), Worst = Running->extremes()] { return impact::Tides::toll(*Worst, *Floor, *People, FImpactWork::Closing()); });
}
