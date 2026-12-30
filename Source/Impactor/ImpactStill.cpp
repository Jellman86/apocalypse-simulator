#include "ImpactStill.h"

#include "ImpactBake.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactPace.h"
#include "ImpactText.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

#include "Async/ParallelFor.h"

FString FImpactStill::Problem(const impact::Slowing& Slowing) { return ImpactText::Say(impact::validate(Slowing).c_str()); }

void FImpactStill::Set(const impact::Slowing& Next)
{
	if (!impact::validate(Next).empty())
		return;
	Chosen = Next;
	++Changes;
}

const char* FImpactStill::Imagined() const
{
	for (const impact::ImaginedStop& S : impact::imaginedStops())
		if (S.slowing.turning == Chosen.turning && S.slowing.sudden == Chosen.sudden && (Chosen.sudden || S.slowing.years == Chosen.years))
			return S.id;
	return nullptr;
}

// How far along the steps.
static double StepOf(double Turning) { return FMath::Clamp(1 - Turning * Turning, 0.0, 1.0) * FImpactStill::FKnown::Steps; }
static double TurningAt(int32 Step) { return FMath::Sqrt(FMath::Max(0.0, 1 - static_cast<double>(Step) / FImpactStill::FKnown::Steps)); }

impact::StillEarth::Whole FImpactStill::FKnown::World(double Turning) const
{
	const double At = StepOf(Turning);
	const int32 i = FMath::Min(FMath::FloorToInt32(At), Steps - 1);
	const impact::StillEarth::Whole &A = Worlds[i], &B = Worlds[i + 1];
	const auto Between = [Part = At - i](double From, double To) { return FMath::Lerp(From, To, Part); };
	impact::StillEarth::Whole Out;
	Out.landShare = Between(A.landShare, B.landShare);
	Out.floodedKm2 = Between(A.floodedKm2, B.floodedKm2), Out.driedKm2 = Between(A.driedKm2, B.driedKm2);
	Out.highestRiseM = Between(A.highestRiseM, B.highestRiseM), Out.deepestFallM = Between(A.deepestFallM, B.deepestFallM);
	Out.airAtSeaKPa = Between(A.airAtSeaKPa, B.airAtSeaKPa);
	return Out;
}

TOptional<impact::StillEarth::Lives> FImpactStill::Lives(double Turning) const
{
	if (!bCounted)
		return {};
	const double At = StepOf(Turning);
	const int32 i = FMath::Min(FMath::FloorToInt32(At), FKnown::Steps - 1);
	return impact::StillEarth::Lives{FMath::Lerp(Counted[i].drowned, Counted[i + 1].drowned, At - i), FMath::Lerp(Counted[i].noAir, Counted[i + 1].noAir, At - i)};
}

void FImpactStill::Finish()
{
	if (Rushing)
		Rushing->finish();
}

void FImpactStill::Renew()
{
	if (Rushing && Rushing->progress().cut)
		RushingTo = -1; // so it starts again
}

void FImpactStill::Tick(bool bShown)
{
	if (Work.IsValid() && Work.IsReady())
	{
		Latest = Work.Consume();
		if (Latest && Latest->BakedLives.Num() == FKnown::Steps + 1)
			Counted = Latest->BakedLives, bCounted = true;
	}
	if (Count.IsValid() && Count.IsReady())
	{
		Counted = Count.Consume(), bCounted = Counted.Num() == FKnown::Steps + 1;
		if (bCounted && Latest && !CountDoing->stop)
			if (const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
				Floor && ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::stillKey(*Floor, FKnown::Steps)))
			{
				impact::BakedStillEarth Baked;
				Baked.earth = Latest->Earth;
				Baked.worlds.assign(Latest->Worlds, Latest->Worlds + FKnown::Steps + 1);
				Baked.lives.assign(Counted.GetData(), Counted.GetData() + Counted.Num());
				ImpactBake::SaveAsync([Floor, Saved = MoveTemp(Baked)] { impact::BakeStore::global().saveStillEarth(*Floor, Saved, FKnown::Steps, {}, 3); });
			}
	}
	if ((Rushing || RushLoading.IsValid()) && (!Chosen.sudden || RushingTo != Chosen.turning))
		Rushing.reset(), RushLoading = {}, Dead.Reset(), Bury = {}, bRushSaved = false;
	if (RushLoading.IsValid() && RushLoading.IsReady())
	{
		if (std::optional<impact::BakedSuddenStop> Loaded = RushLoading.Consume(); Loaded && Loaded->stop)
		{
			Rushing = MoveTemp(Loaded->stop);
			bRushSaved = true;
			if (Loaded->toll)
				Dead = *Loaded->toll;
		}
		else if (Chosen.sudden && Latest && UImpactOcean::Relief())
		{
			bRushSaved = false;
			Rushing = std::make_shared<impact::SuddenStop>(UImpactOcean::Relief(), Latest->Earth, Chosen.turning, RushSettings);
		}
	}
	if (bShown && Chosen.sudden && Latest && !Rushing && !RushLoading.IsValid())
	{
		if (PLATFORM_IOS || FImpactPace::Size() < 2)
			impact::Sea::clearChartCache();
		const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
		impact::StopSettings Settings;
		Settings.along = FImpactPace::Size() < 2 ? 56 : 80; // tablets and phones have less memory and slower processors
		impact::StopSettings TrySettings = Settings;
		bool bHit = Floor && impact::BakeStore::global().has(impact::BakeStore::suddenStopKey(*Floor, Chosen.turning, Settings));
		if (!bHit && !PLATFORM_IOS && Settings.along == 56 && Floor)
		{
			impact::StopSettings Desk = Settings;
			Desk.along = 80;
			if (impact::BakeStore::global().hasInReadOnly(impact::BakeStore::suddenStopKey(*Floor, Chosen.turning, Desk)))
				TrySettings = Desk, bHit = true;
		}
		RushSettings = Settings;
		RushingTo = Chosen.turning;
		if (bHit)
		{
			RushLoading = FImpactWork::Start([Floor, Earth = Latest->Earth, Turning = Chosen.turning, TrySettings] {
				return impact::BakeStore::global().loadSuddenStop(Floor, Earth, Turning, TrySettings);
			});
		}
		else
		{
			bRushSaved = false;
			Rushing = std::make_shared<impact::SuddenStop>(Floor, Latest->Earth, Chosen.turning, Settings);
		}
	}
	if (Bury.IsValid() && Bury.IsReady())
		Dead = Bury.Consume();
	if (const std::shared_ptr<const impact::People> People = FImpactPlaces::People(); People && Rushing && !Dead && !Bury.IsValid() && Rushing->progress().finished)
		Bury = FImpactWork::Start([People, Floor = UImpactOcean::Relief(), Worst = Rushing->extremes(), Left = RushingTo] { return impact::SuddenStop::toll(*Worst, *Floor, *People, Left, FImpactWork::Closing()); });
	if (Dead && Rushing && !bRushSaved && Rushing->progress().finished && !Rushing->progress().cut)
	{
		bRushSaved = true;
		if (const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
			Floor && ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::suddenStopKey(*Floor, RushingTo, RushSettings)))
			ImpactBake::SaveAsync([Floor, Saved = Rushing, SavedToll = *Dead] {
				impact::BakeStore::global().saveSuddenStop(*Floor, *Saved, SavedToll, 3);
			});
	}
	if (const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief(); Floor && !Latest && !Work.IsValid())
	{
		Doing->stop = false;
		Work = FImpactWork::Start([Floor, Doing = Doing]() -> TSharedPtr<const FKnown> {
			if (std::optional<impact::BakedStillEarth> Loaded = impact::BakeStore::global().loadStillEarth(*Floor, FKnown::Steps);
				Loaded && Loaded->earth && Loaded->worlds.size() == FKnown::Steps + 1 && Loaded->lives.size() == FKnown::Steps + 1)
			{
				const TSharedRef<FKnown> Out = MakeShared<FKnown>();
				Out->Earth = MoveTemp(Loaded->earth);
				for (int32 Step = 0; Step <= FKnown::Steps; ++Step)
					Out->Worlds[Step] = Loaded->worlds[static_cast<std::size_t>(Step)];
				Out->BakedLives.SetNum(FKnown::Steps + 1);
				for (int32 Step = 0; Step <= FKnown::Steps; ++Step)
					Out->BakedLives[Step] = Loaded->lives[static_cast<std::size_t>(Step)];
				return Out;
			}
			const TSharedRef<FKnown> Out = MakeShared<FKnown>();
			Out->Earth = impact::StillEarth::make(*Floor, Doing.get());
			if (!Out->Earth || FImpactWork::IsClosing())
				return nullptr;
			ParallelFor(FKnown::Steps + 1, [&Out](int32 Step) { Out->Worlds[Step] = Out->Earth->world(TurningAt(Step)); });
			return Out;
		});
	}
	if (const std::shared_ptr<const impact::People> People = FImpactPlaces::People(); People && Latest && !bCounted && !Count.IsValid())
	{
		CountDoing->stop = false;
		Count = FImpactWork::Start([People, Earth = Latest->Earth, Doing = CountDoing] {
			std::vector<double> Turnings;
			Turnings.reserve(FKnown::Steps + 1);
			for (int32 Step = 0; Step <= FKnown::Steps; ++Step)
				Turnings.push_back(TurningAt(Step));
			const std::vector<impact::StillEarth::Lives> Found = Earth->lives(*People, Turnings, Doing.get());
			TArray<impact::StillEarth::Lives> Out;
			if (Found.size() == static_cast<std::size_t>(FKnown::Steps + 1))
			{
				Out.SetNum(FKnown::Steps + 1);
				for (int32 Step = 0; Step <= FKnown::Steps; ++Step)
					Out[Step] = Found[static_cast<std::size_t>(Step)];
			}
			return Out;
		});
	}
}
