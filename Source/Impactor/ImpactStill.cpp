#include "ImpactStill.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactPace.h"
#include "ImpactText.h"
#include "ImpactWork.h"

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
	if (Rushing && (!Chosen.sudden || RushingTo != Chosen.turning))
		Rushing.reset(), Dead.Reset(), Bury = {};
	if (bShown && Chosen.sudden && Latest && !Rushing)
	{
		impact::StopSettings Settings;
		Settings.along = FImpactPace::Size() < 2 ? 56 : 80; // tablets and phones have less memory and slower processors
		Rushing = std::make_shared<impact::SuddenStop>(UImpactOcean::Relief(), Latest->Earth, Chosen.turning, Settings);
		RushingTo = Chosen.turning;
	}
	if (Bury.IsValid() && Bury.IsReady())
		Dead = Bury.Consume();
	if (const std::shared_ptr<const impact::People> People = FImpactPlaces::People(); People && Rushing && !Dead && !Bury.IsValid() && Rushing->progress().finished)
		Bury = FImpactWork::Start([People, Floor = UImpactOcean::Relief(), Worst = Rushing->extremes(), Left = RushingTo] { return impact::SuddenStop::toll(*Worst, *Floor, *People, Left, FImpactWork::Closing()); });
	if (Work.IsValid() && Work.IsReady())
		Latest = Work.Consume();
	if (Count.IsValid() && Count.IsReady())
		Counted = Count.Consume(), bCounted = Counted.Num() == FKnown::Steps + 1;
	if (const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief(); Floor && !Latest && !Work.IsValid())
	{
		Doing->stop = false;
		Work = FImpactWork::Start([Floor, Doing = Doing]() -> TSharedPtr<const FKnown> {
			const TSharedRef<FKnown> Out = MakeShared<FKnown>();
			Out->Earth = impact::StillEarth::make(*Floor, Doing.get());
			if (!Out->Earth || FImpactWork::IsClosing())
				return nullptr;
			ParallelFor(FKnown::Steps + 1, [&Out](int32 Step) { Out->Worlds[Step] = Out->Earth->world(TurningAt(Step)); });
			return Out;
		});
	}
	if (const std::shared_ptr<const impact::People> People = FImpactPlaces::People(); People && Latest && !bCounted && !Count.IsValid())
		Count = FImpactWork::Start([People, Earth = Latest->Earth] {
			TArray<impact::StillEarth::Lives> Out;
			Out.SetNum(FKnown::Steps + 1);
			ParallelFor(FKnown::Steps + 1, [&](int32 Step) {
				if (!FImpactWork::IsClosing())
					Out[Step] = Earth->lives(*People, TurningAt(Step));
			});
			return Out;
		});
}
