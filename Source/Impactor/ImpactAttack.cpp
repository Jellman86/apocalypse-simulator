#include "ImpactAttack.h"

#include "ImpactMap.h"

#include "Async/Async.h"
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
		return FString::Printf(TEXT("Between 1 and %d weapons."), MostWeapons);
	if (Plan.SpacingM != 0 && !(Plan.SpacingM >= 100 && Plan.SpacingM <= 500000))
		return TEXT("Between 100 m and 500 km apart.");
	return UTF8_TO_TCHAR(impact::validate(Plan.Weapon).c_str());
}

void FImpactAttack::Set(const FPlan& Plan, double LatitudeDeg, double LongitudeDeg)
{
	if (!Problem(Plan).IsEmpty() || Plan.War >= static_cast<int32>(Wars().size()))
		return;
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
	}
	else
	{
		if (Chosen.bBestHeight)
			Chosen.Weapon.burstHeightM = FMath::RoundToDouble(impact::furthestReachBurstHeight(Chosen.Weapon.yieldKt));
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

static TArray<TArray<FVector3f>> OnGlobe(const std::vector<impact::Line>& Lines)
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

void FImpactAttack::Tick()
{
	if (Work.IsValid() && Work.IsReady())
	{
		Known = Work.Get();
		KnownOf = WorkingOn;
		Work.Reset();
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	if (Work.IsValid() || (KnownOf == Current && (Known->bPeople || !People)))
		return;
	WorkingOn = Current;
	Work = Async(EAsyncExecution::ThreadPool, [Strike = Current, People]() -> TSharedPtr<const FReach> {
		const impact::Strike::Reach Found = Strike->reach(People.get());
		const TSharedRef<FReach> Out = MakeShared<FReach>();
		Out->bPeople = People != nullptr;
		Out->Toll = Found.toll;
		for (const impact::StrikeRing& Ring : Found.rings)
			Out->Edges.Add({Ring.zone, OnGlobe(Ring.edge), Ring.people, FImpactShare{Ring.share, Ring.shareByDay, Ring.killed, Ring.killedByDay}});
		for (const impact::StrikeFallout& F : Found.fallout)
			Out->Edges.Add({{impact::ZoneKind::Fallout, F.name, F.doseGy == 5 ? "5 Gy" : F.doseGy == 1 ? "1 Gy" : "0.1 Gy", F.reachM, 0, F.main}, OnGlobe(F.edge), F.people, {}});
		return Out;
	});
}
