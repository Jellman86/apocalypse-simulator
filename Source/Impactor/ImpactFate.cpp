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

// The town next door, the city that one goes to, and so on outwards: the largest in each of five rings around the user. The rings
// reach to where people fare otherwise than here, so that the list has some of both.
void FImpactFate::PickTowns(const AImpactScene& Scene)
{
	const TArray<FImpactPlaces::FPlace>& All = FImpactPlaces::Get()->All(); // the largest first
	const FVector3f Mine(Direction(From.X, From.Y));
	// As squares of the distances through the rock, which are exact even for towns next to each other.
	const auto Squared = [](double Metres) { return static_cast<float>(FMath::Square(2 * FMath::Sin(0.5 * Metres / impact::kEarthRadiusM))); };
	constexpr double First = 3000, Widest = 2e7;
	constexpr int32 Most = 5;
	double Far = FMath::Clamp(Found ? 2 * Found->Metres : bWasSafe ? 0.0 : 2e6, 6e4, Widest);
	int32 Best[Most];
	for (int32 Filled = 0;; Far *= 4)
	{
		float Edge[Most + 1];
		for (int32 i = 0; i <= Most; ++i)
			Edge[i] = Squared(FMath::Min(Widest, First * FMath::Pow(Far / First, static_cast<double>(i) / Most)));
		for (int32& One : Best)
			One = INDEX_NONE;
		Filled = 0;
		for (int32 i = 0; i < All.Num() && Filled < Most && All[i].People >= 1000; ++i)
		{
			const float Away = FVector3f::DistSquared(All[i].Out, Mine);
			int32 Ring = 0;
			while (Ring < Most && Away >= Edge[Ring + 1])
				++Ring;
			if (Away < Edge[0] || Ring == Most || Best[Ring] != INDEX_NONE)
				continue;
			bool bApart = true; // and not a suburb of the one that is there already
			for (const int32 Other : Best)
				bApart &= Other == INDEX_NONE || FVector3f::DistSquared(All[Other].Out, All[i].Out) > 0.15f * Away;
			if (bApart)
				Best[Ring] = i, ++Filled;
		}
		if (Filled >= 3 || Far >= Widest)
			break;
	}
	Near.Reset();
	for (const int32 Index : Best)
		if (Index != INDEX_NONE)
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
	if (bSearched)
	{
		if (!bTowns)
			PickTowns(Scene);
		bTowns = true;
		return;
	}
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
