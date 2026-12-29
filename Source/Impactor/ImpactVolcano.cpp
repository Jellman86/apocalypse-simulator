#include "ImpactVolcano.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactWork.h"

#include "ImpactCore/Climate.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
std::shared_ptr<const impact::Weather> LoadedWeather;
std::atomic<bool> bWeatherReady{false};
} // namespace

void FImpactVolcano::Load()
{
	static bool bAsked = false;
	if (bAsked)
		return;
	bAsked = true;
	FImpactWork::Start([] {
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Data/Weather.bin"));
		TArray<uint8> Raw;
		std::optional<impact::Weather> Read;
		if (FFileHelper::LoadFileToArray(Raw, *Path))
			Read = impact::Weather::read(Raw.GetData(), Raw.Num());
		if (!Read)
		{
			UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/weather.py."), *Path);
			return;
		}
		LoadedWeather = std::make_shared<const impact::Weather>(std::move(*Read));
		bWeatherReady = true;
	});
}

std::shared_ptr<const impact::Weather> FImpactVolcano::Weather() { return bWeatherReady ? LoadedWeather : nullptr; }
FString FImpactVolcano::Problem(const impact::VolcanoScenario& Scenario) { return ImpactText::Say(impact::validate(Scenario).c_str()); }

void FImpactVolcano::Set(const impact::VolcanoScenario& Scenario, double LatitudeDeg, double LongitudeDeg)
{
	if (!impact::validate(Scenario).empty())
		return;
	const FVector2D Place(LatitudeDeg, LongitudeDeg);
	if (Place != At)
		Latest.Reset(); // never the dead of one place under the name of another
	Chosen = Scenario;
	At = Place;
	++Changes;
}

const char* FImpactVolcano::Famous() const
{
	for (const impact::FamousEruption& F : impact::famousEruptions())
		if (Chosen.magmaKm3 == F.scenario.magmaKm3 && Chosen.hours == F.scenario.hours && Chosen.sulphurMt == F.scenario.sulphurMt && Chosen.month == F.scenario.month && Chosen.ashShare == F.scenario.ashShare && At.Equals(FVector2D(F.latitudeDeg, F.longitudeDeg), 0.01))
			return F.id;
	return nullptr;
}

void FImpactVolcano::Tick()
{
	if (Work.IsValid() && WorkOf != Changes)
		Stop();
	if (Work.IsValid() && Work.IsReady())
		if (TSharedPtr<const FKnown> Found = Work.Consume(); Found && !*Halt)
			Latest = MoveTemp(Found);
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (Work.IsValid() || !Weather() || !Floor || (Latest && Latest->Of == Changes && (Latest->bPeople || !People)))
		return;
	*Done = 0;
	*Halt = false;
	WorkOf = Changes;
	// The people are counted afterwards, so that the rest can be seen sooner.
	const bool bCount = Latest && Latest->Of == Changes;
	const auto Edges = [](const std::vector<impact::StrikeRing>& Rings) {
		TArray<FImpactAttack::FEdge> All;
		for (const impact::StrikeRing& Ring : Rings)
		{
			FImpactAttack::FEdge& E = All.Add_GetRef({Ring.zone, {}, Ring.people, FImpactShare{Ring.share, Ring.shareByDay, Ring.killed, Ring.killedByDay}});
			for (const impact::Line& Line : Ring.edge)
			{
				TArray<FVector3f>& Out = E.Lines.AddDefaulted_GetRef();
				for (const impact::Position& P : Line)
					Out.Add(FVector3f(FRotator(P.latitudeDeg, P.longitudeDeg, 0).Vector()));
			}
		}
		return All;
	};
	Work = FImpactWork::Start([Edges, Before = bCount ? Latest : nullptr, S = Chosen, Place = At, Of = Changes, People, Floor, Air = Weather(), Share = Done, End = Halt]() -> TSharedPtr<const FKnown> {
		static const std::vector<float> Land = impact::Climate::landOf(*Floor); // which never changes
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		if (Before)
		{
			*Out = *Before;
			std::vector<impact::StrikeRing> Rings = impact::volcanoRings(*Out->Volcano);
			Out->Toll = impact::volcanoToll(Out->Volcano->eruption, Out->Volcano->ash, *People, Place.X, Place.Y, End.get(), &Rings);
			Out->Edges = Edges(Rings);
			Out->bPeople = true;
			return Out;
		}
		Out->Of = Of;
		Out->Volcano = std::make_shared<const impact::Volcano>(S, Place.X, Place.Y, *Air, Land, Share.get(), End.get());
		if (*End)
			return nullptr;
		Out->Film = std::make_shared<const impact::CloudFilm>(impact::filmOf(Out->Volcano->eruption, Out->Volcano->ash, Place.X));
		Out->Edges = Edges(impact::volcanoRings(*Out->Volcano));
		const impact::AshColumn Column(Out->Volcano->eruption);
		Out->ClimbSeconds = Column.secondsTo(Column.topM);
		return Out;
	});
}
