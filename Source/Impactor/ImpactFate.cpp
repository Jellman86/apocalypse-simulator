#include "ImpactFate.h"

#include "ImpactScene.h"

static FVector Direction(double LatitudeDeg, double LongitudeDeg) { return FRotator(LatitudeDeg, LongitudeDeg, 0).Vector(); } // the same axes as FPlace::Out

FImpactFate::FTown FImpactFate::Look(const AImpactScene& Scene, int32 Index) const
{
	FTown Out;
	Out.Place = &FImpactPlaces::Get()->All()[Index];
	const FVector Mine = Direction(From.X, From.Y), To = Direction(Out.Place->LatitudeDeg, Out.Place->LongitudeDeg);
	const FVector East = FVector(-Mine.Y, Mine.X, 0).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Mine, East);
	Out.Metres = impact::kEarthRadiusM * FMath::Atan2(FVector::CrossProduct(Mine, To).Size(), Mine | To);
	Out.Degrees = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(To | East, To | North)) + 360, 360.0);
	Out.Dies = Scene.DiesAt(Out.Place->LatitudeDeg, Out.Place->LongitudeDeg, &Out.bFallout).Get(0);
	return Out;
}

// The town next door, and not five suburbs of the same city.
void FImpactFate::PickTowns(const AImpactScene& Scene)
{
	const TArray<FImpactPlaces::FPlace>& All = FImpactPlaces::Get()->All(); // the largest first
	const FVector3f Mine(Direction(From.X, From.Y));
	constexpr int32 Most = 5;
	TArray<int32> Best;
	for (const double WithinM : {6e4, 2e5, 6e5, 2e6})
	{
		// As squares of the distances through the rock, which are exact even for towns next to each other.
		const auto Squared = [](double Metres) { return static_cast<float>(FMath::Square(2 * FMath::Sin(0.5 * Metres / impact::kEarthRadiusM))); };
		const float Close = Squared(WithinM / 8), Far = Squared(WithinM);
		TArray<int32> Now;
		for (int32 i = 0; i < All.Num() && Now.Num() < Most; ++i)
		{
			if (const float Away = FVector3f::DistSquared(All[i].Out, Mine); Away > Far || Away < Close || All[i].People < 1000)
				continue;
			if (!Now.ContainsByPredicate([&](int32 Other) { return FVector3f::DistSquared(All[Other].Out, All[i].Out) < Close; }))
				Now.Add(i);
		}
		if (Now.Num() > Best.Num())
			Best = Now;
		if (Best.Num() >= 4)
			break;
	}
	Near.Reset();
	for (const int32 Index : Best)
		Near.Add(Look(Scene, Index));
	Near.Sort([](const FTown& A, const FTown& B) { return A.Metres < B.Metres; });
}

void FImpactFate::Follow(const AImpactScene& Scene)
{
	const uint64 Now = FImpactPlaces::Get() ? Scene.DeathsOf() : 0;
	const FVector2D Here = Scene.ObserverPlace();
	if (Now != Of || !Here.Equals(From, 1e-7))
	{
		Of = Now, From = Here;
		bTowns = bSearched = false;
		Near.Reset(), Heap.Reset(), Found.Reset();
	}
	if (!Now)
		return;
	if (!bTowns)
	{
		PickTowns(Scene);
		bTowns = true;
		return;
	}
	if (bSearched)
		return;
	const TArray<FImpactPlaces::FPlace>& All = FImpactPlaces::Get()->All();
	const auto Nearer = [](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; };
	if (Heap.IsEmpty())
	{
		FTown Mine;
		Mine.Dies = Scene.DiesAt(From.X, From.Y, &Mine.bFallout).Get(0);
		bWasSafe = Mine.IsSafe();
		const FVector3f Me(Direction(From.X, From.Y));
		Heap.Reserve(All.Num());
		for (int32 i = 0; i < All.Num(); ++i)
			if (All[i].People >= 1000)
				Heap.Emplace(FVector3f::DistSquared(All[i].Out, Me), i);
		Heap.Heapify(Nearer);
		return;
	}
	const double Until = FPlatformTime::Seconds() + 0.002;
	do
	{
		TPair<float, int32> Next;
		Heap.HeapPop(Next, Nearer, EAllowShrinking::No);
		if (const FTown Town = Look(Scene, Next.Value); Town.IsSafe() != bWasSafe)
			Found = Town;
		bSearched = Found.IsSet() || Heap.IsEmpty();
	} while (!bSearched && FPlatformTime::Seconds() < Until);
	if (bSearched)
		Heap.Empty();
}
