#include "ImpactAttack.h"

#include "ImpactMap.h"
#include "ImpactText.h"
#include "ImpactWork.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

static FVector Outward(double LatitudeDeg, double LongitudeDeg) { return FRotator(LatitudeDeg, LongitudeDeg, 0).Vector(); }

const std::vector<impact::War>& FImpactAttack::Wars()
{
	static const std::vector<impact::War> All = [] {
		TArray<uint8> Raw;
		const FString Path = FPaths::ProjectContentDir() / TEXT("Data/Wars.tsv");
		if (!FFileHelper::LoadFileToArray(Raw, *Path))
			UE_LOG(LogTemp, Error, TEXT("Missing %s. Run Art/wars.py."), *Path);
		return impact::readWars(std::string(reinterpret_cast<const char*>(Raw.GetData()), Raw.Num()));
	}();
	return All;
}

FImpactAttack::FImpactAttack()
{
	Set(FPlan(), 0, 0);
}

FString FImpactAttack::Problem(const FPlan& Plan)
{
	if (Plan.Count < 1 || Plan.Count > MostWeapons)
		return ImpactText::Say(TEXT("Between 1 and {0} bombs."), {MostWeapons});
	if (Plan.SpacingM != 0 && !(Plan.SpacingM >= 100 && Plan.SpacingM <= 500000))
		return ImpactText::Say(TEXT("Between 100 m and 500 km apart."));
	return ImpactText::Say(impact::validate(Plan.Weapon).c_str());
}

double FImpactAttack::BestHeightM(const FPlan& Plan)
{
	const double Kt = Plan.Weapon.yieldKt;
	return FMath::RoundToDouble(Plan.bForHeat && Kt > impact::kNuclearGiantKt ? impact::furthestBurnsBurstHeight(Kt) : impact::furthestReachBurstHeight(Kt));
}

void FImpactAttack::Set(const FPlan& Plan, double LatitudeDeg, double LongitudeDeg)
{
	if (!Problem(Plan).IsEmpty() || Plan.War >= static_cast<int32>(Wars().size()))
		return;
	if (const FVector2D To(LatitudeDeg, LongitudeDeg); Plan.War != Chosen.War || (Plan.War < 0 && To != Around))
	{
		// Never the dead of one city under the name of another.
		Known.Reset();
		KnownOf.reset();
		++Moves;
		Around = To;
	}
	const bool bSameWar = Current && Plan.War >= 0 && Plan.War == Chosen.War; // seen from somewhere else
	Chosen = Plan;
	++Changes;
	std::vector<impact::Burst> Bursts;
	Main = 0;
	if (const impact::War* Published = War())
	{
		Bursts = Published->bursts;
		double Nearest = TNumericLimits<double>::Max();
		for (size_t i = 0; i < Bursts.size(); ++i)
			if (const double Away = impact::bearingTo(LatitudeDeg, LongitudeDeg, Bursts[i].latitudeDeg, Bursts[i].longitudeDeg).distanceM; Away < Nearest)
				Nearest = Away, Main = static_cast<int32>(i);
		if (bSameWar)
			return; // so the people need not be counted again
	}
	else
	{
		if (Chosen.bBestHeight)
			Chosen.Weapon.burstHeightM = BestHeightM(Chosen);
		impact::Burst Middle;
		Middle.latitudeDeg = LatitudeDeg;
		Middle.longitudeDeg = LongitudeDeg;
		Middle.weapon = Chosen.Weapon;
		Spacing = Chosen.SpacingM > 0 ? Chosen.SpacingM : impact::touchingSpacing(Chosen.Weapon);
		Bursts = impact::spread(Middle, Chosen.Count, Spacing);
	}

	Outwards.Reset();
	Centre = FVector::ZeroVector;
	for (const impact::Burst& B : Bursts)
	{
		const FVector Out = Outward(B.latitudeDeg, B.longitudeDeg);
		Outwards.Add(FVector3f(Out));
		Centre += Out;
	}
	Centre = Centre.GetSafeNormal(1e-12, Outward(LatitudeDeg, LongitudeDeg));
	Spread = 0;
	for (const FVector3f& Out : Outwards)
		Spread = FMath::Max(Spread, impact::kEarthRadiusM * 2 * FMath::Asin(FMath::Min(1.0, FVector::Distance(FVector(Out), Centre) / 2)));

	Current = std::make_shared<const impact::Strike>(std::move(Bursts));
	bFallout = false;
	for (size_t i = 0; i < Current->bursts().size() && !bFallout; ++i)
		bFallout = Current->weapon(i).summary().makesFallout && Current->weapon(i).falloutAt(0, 0);
}

TArray<TArray<FVector3f>> FImpactAttack::OnGlobe(const std::vector<impact::Line>& Lines)
{
	TArray<TArray<FVector3f>> Out;
	for (const impact::Line& Line : Lines)
	{
		TArray<FVector3f>& Points = Out.AddDefaulted_GetRef();
		Points.Reserve(static_cast<int32>(Line.size()));
		for (const impact::Position& P : Line)
			Points.Add(FVector3f(Outward(P.latitudeDeg, P.longitudeDeg)));
	}
	return Out;
}

void FImpactAttack::Stop() const
{
	if (Task)
		Task->stop = true;
}

void FImpactAttack::Tick()
{
	if (Work.IsValid() && WorkingMoves != Moves)
		Stop();
	if (Work.IsValid() && Work.IsReady())
	{
		TSharedPtr<const FReach> Found = Work.Get();
		Work.Reset();
		if (WorkingMoves == Moves)
		{
			Known = MoveTemp(Found);
			KnownOf = WorkingOn;
		}
	}
	std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	if (Work.IsValid() || (KnownOf == Current && (Known->bPeople || !People)))
		return;
	bFirst = People && !Known && Current->bursts().size() > 20;
	bTwice = bFirst || (bTwice && Known && KnownOf == Current);
	if (bFirst)
		People.reset(); // counting takes seconds, so first what can be drawn
	Task = std::make_shared<impact::Work>();
	WorkingOn = Current;
	WorkingMoves = Moves;
	Work = FImpactWork::Start([Strike = Current, People, Mine = Task]() -> TSharedPtr<const FReach> {
		impact::Strike::Reach Found = Strike->reach(People.get(), Mine.get());
		const TSharedRef<FReach> Out = MakeShared<FReach>();
		Out->bPeople = People != nullptr;
		Out->Toll = Found.toll;
		for (const impact::StrikeRing& Ring : Found.rings)
			Out->Edges.Add({Ring.zone, OnGlobe(Ring.edge), Ring.people, FImpactShare{Ring.share, Ring.shareByDay, Ring.killed, Ring.killedByDay}});
		for (const impact::StrikeFallout& F : Found.fallout)
			Out->Edges.Add({{impact::ZoneKind::Fallout, F.name, F.doseGy > 4 ? "4.5 Gy" : F.doseGy == 1 ? "1 Gy" : "0.1 Gy", F.reachM, 0, F.main}, OnGlobe(F.edge), F.people, {}});
		Out->Whole = MoveTemp(Found);
		return Out;
	});
}

double FImpactAttack::GetProgress() const
{
	constexpr double First = 0.25; // of both together
	const double Share = Task && Work.IsValid() ? Task->done.load() : 0;
	return !bTwice ? Share : bFirst ? First * Share : First + (1 - First) * Share;
}
