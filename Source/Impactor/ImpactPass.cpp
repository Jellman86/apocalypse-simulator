#include "ImpactPass.h"

#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactVolcano.h"
#include "ImpactWork.h"

FString FImpactPass::Problem(const impact::PassingStar& Star) { return ImpactText::Say(impact::validate(Star).c_str()); }

void FImpactPass::Set(const impact::PassingStar& Star)
{
	if (!impact::validate(Star).empty())
		return;
	Chosen = Star;
	++Changes;
}

FVector FImpactPass::FKnown::Place(impact::Orb World, double Days) const
{
	const TArray<FVector>&At = Ways[static_cast<int32>(World)], &Moves = Speeds[static_cast<int32>(World)];
	const double Step = FMath::Clamp(Days / impact::StarPass::kStepDays, 0.0, At.Num() - 1.0);
	const int32 i = FMath::Min(FMath::FloorToInt32(Step), FMath::Max(At.Num() - 2, 0)), j = FMath::Min(i + 1, At.Num() - 1);
	return FMath::CubicInterp(At[i], Moves[i], At[j], Moves[j], Step - i);
}

const char* FImpactPass::Imagined() const
{
	for (const impact::ImaginedPass& P : impact::imaginedPasses())
		if (const impact::PassingStar& S = P.star; Chosen.massSuns == S.massSuns && Chosen.speedKmS == S.speedKmS && Chosen.closestAu == S.closestAu && Chosen.fromLongitudeDeg == S.fromLongitudeDeg && Chosen.fromLatitudeDeg == S.fromLatitudeDeg && Chosen.turnDeg == S.turnDeg && Chosen.day == S.day && Chosen.shines == S.shines)
			return P.id;
	return nullptr;
}

void FImpactPass::Tick()
{
	if (Work.IsValid() && WorkOf != Changes)
		Stop();
	if (Work.IsValid() && Work.IsReady())
		if (TSharedPtr<const FKnown> Found = Work.Consume(); Found && !*Halt)
			Latest = MoveTemp(Found);
	if (Dice.IsValid() && Dice.IsReady())
		Chances = Dice.Consume(), bOdds = true;
	// The odds come second, so that the passage itself can be seen sooner.
	if (!Work.IsValid() && IsCurrent() && !Dice.IsValid() && !(bOdds && OddsOf == Kind()))
	{
		OddsOf = Kind(), bOdds = false;
		Dice = FImpactWork::Start([S = Chosen] {
			// In portions, so that closing the app need not wait for all of them.
			impact::PassageOdds All;
			for (unsigned Part = 0; Part < 20 && !FImpactWork::IsClosing(); ++Part)
			{
				const impact::PassageOdds P = impact::oddsOf(S, 10, Part + 1);
				const double Share = static_cast<double>(P.cases) / (All.cases + P.cases);
				for (const auto Of : {&impact::PassageOdds::away, &impact::PassageOdds::taken, &impact::PassageOdds::burnt, &impact::PassageOdds::oval})
					All.*Of += (P.*Of - All.*Of) * Share;
				All.cases += P.cases;
			}
			return All;
		});
	}
	const std::shared_ptr<const impact::Weather> Weather = FImpactVolcano::Weather();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (Work.IsValid() || IsCurrent() || !Weather || !Floor)
		return;
	*Done = 0;
	*Halt = false;
	WorkOf = Changes;
	Work = FImpactWork::Start([S = Chosen, Of = Changes, Weather, Floor, Share = Done, End = Halt]() -> TSharedPtr<const FKnown> {
		const TSharedRef<FKnown> Out = MakeShared<FKnown>();
		Out->Of = Of;
		// It asks for today's weather later on, so that has to live as long as it does.
		const auto Kept = std::make_shared<std::pair<std::shared_ptr<const impact::Weather>, std::unique_ptr<const impact::StarPass>>>(Weather, std::make_unique<const impact::StarPass>(S, *Floor, *Weather, Share.get(), End.get()));
		if (*End || FImpactWork::IsClosing())
			return nullptr;
		Out->Pass = std::shared_ptr<const impact::StarPass>(Kept, Kept->second.get());
		for (double Days = 0; Days <= Out->Pass->lastDays() && !*End; Days += impact::StarPass::kStepDays)
		{
			const impact::Bodies B = Out->Pass->passage().at(FMath::Min(Days, Out->Pass->passage().reached()));
			for (int32 i = 0; i < impact::kOrbs; ++i)
				Out->Ways[i].Add(FVector(B.at[i].x, B.at[i].y, B.at[i].z)), Out->Speeds[i].Add(FVector(B.moves[i].x, B.moves[i].y, B.moves[i].z) * impact::StarPass::kStepDays);
		}
		return Out;
	});
}
