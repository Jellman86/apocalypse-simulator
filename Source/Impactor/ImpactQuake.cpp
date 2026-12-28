#include "ImpactQuake.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactText.h"
#include "ImpactWork.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
std::shared_ptr<const impact::Faults> LoadedFaults;
std::shared_ptr<const impact::Countries> LoadedCountries;
std::shared_ptr<const impact::PlateEdges> LoadedEdges;
std::atomic<bool> bFaultsReady{false}, bCountriesReady{false}, bEdgesReady{false};

template <class Type> void ReadData(const TCHAR* Name, std::shared_ptr<const Type>& Into, std::atomic<bool>& bReady)
{
	TArray<uint8> Raw;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / Name;
	std::optional<Type> Read;
	if (FFileHelper::LoadFileToArray(Raw, *Path))
		Read = Type::read(Raw.GetData(), Raw.Num());
	if (!Read)
	{
		UE_LOG(LogTemp, Error, TEXT("Missing or damaged %s. Run Art/quake.py."), *Path);
		return;
	}
	Into = std::make_shared<const Type>(std::move(*Read));
	bReady = true;
}

TArray<FVector3f> InEarth(const impact::Line& Line)
{
	TArray<FVector3f> Out;
	Out.Reserve(static_cast<int32>(Line.size()));
	for (const impact::Position& P : Line)
		Out.Add(FVector3f(FRotator(P.latitudeDeg, P.longitudeDeg, 0).Vector()));
	return Out;
}
} // namespace

void FImpactQuake::Load()
{
	static bool bAsked = false;
	if (bAsked)
		return;
	bAsked = true;
	FImpactWork::Start([] {
		ReadData(TEXT("Faults.bin"), LoadedFaults, bFaultsReady);
		ReadData(TEXT("Countries.bin"), LoadedCountries, bCountriesReady);
		ReadData(TEXT("Edges.bin"), LoadedEdges, bEdgesReady);
	});
}

std::shared_ptr<const impact::Faults> FImpactQuake::Faults() { return bFaultsReady ? LoadedFaults : nullptr; }
std::shared_ptr<const impact::Countries> FImpactQuake::Countries() { return bCountriesReady ? LoadedCountries : nullptr; }
std::shared_ptr<const impact::PlateEdges> FImpactQuake::Edges() { return bEdgesReady ? LoadedEdges : nullptr; }
FString FImpactQuake::Problem(const impact::QuakeScenario& Scenario) { return ImpactText::Say(impact::validate(Scenario).c_str()); }

FImpactQuake::FImpactQuake()
{
	Set(impact::typicalQuake(impact::FaultKind::Subduction, 9), 38.3, 142.4);
}

void FImpactQuake::Set(const impact::QuakeScenario& Scenario, double LatitudeDeg, double LongitudeDeg)
{
	if (!impact::validate(Scenario).empty())
		return;
	Chosen = Scenario;
	At = FVector2D(LatitudeDeg, LongitudeDeg);
	if (At != KnownAt)
		Known.Reset(); // never the dead of one place under the name of another
	++Changes;
	const std::shared_ptr<const impact::Faults> Plates = Faults();
	bPlates = Plates != nullptr;
	Current = std::make_shared<const impact::Quake>(Chosen, LatitudeDeg, LongitudeDeg, Plates.get());

	Centre = FVector::ZeroVector;
	for (const impact::FaultPatch& P : Current->patches())
		Centre += FRotator(P.middle.latitudeDeg, P.middle.longitudeDeg, 0).Vector();
	Centre = Centre.GetSafeNormal(1e-12, FRotator(LatitudeDeg, LongitudeDeg, 0).Vector());
	Edge = InEarth(Current->outline());
	Spread = 0;
	for (const FVector3f& Out : Edge)
		Spread = FMath::Max(Spread, impact::kEarthRadiusM * 2 * FMath::Asin(FMath::Min(1.0, FVector::Distance(FVector(Out), Centre) / 2)));
}

void FImpactQuake::Stop() const
{
	if (Task)
		Task->stop = true;
}

void FImpactQuake::Tick()
{
	if (!bPlates && Faults())
		Set(impact::QuakeScenario(Chosen), At.X, At.Y); // now that the shape of the plates is known
	if (Work.IsValid() && WorkingOn != Current)
		Stop();
	if (Work.IsValid() && Work.IsReady())
	{
		TSharedPtr<const FReach> Found = Work.Consume();
		if (Found && !Task->stop)
		{
			Known = MoveTemp(Found);
			KnownOf = WorkingOn;
			KnownAt = FVector2D(KnownOf->latitudeDeg(), KnownOf->longitudeDeg());
		}
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (Work.IsValid() || !bPlates || !Countries() || !Floor || (KnownOf == Current && Known && (Known->bPeople || !People)))
		return;
	Task = std::make_shared<impact::Work>();
	WorkingOn = Current;
	Work = FImpactWork::Start([Quake = Current, People, Floor, Lands = Countries(), Mine = Task]() -> TSharedPtr<const FReach> {
		const TSharedRef<FReach> Out = MakeShared<FReach>();
		Out->SeaFloorM = Quake->seaFloorM(*Floor);
		impact::Quake::Reach Found = Quake->reach(People.get(), Lands.get(), Mine.get());
		Out->bPeople = People != nullptr;
		Out->Deaths = Found.deaths;
		for (const impact::StrikeRing& Ring : Found.rings)
		{
			FImpactAttack::FEdge& E = Out->Edges.Add_GetRef({Ring.zone, {}, Ring.people, FImpactShare{Ring.share, Ring.shareByDay, Ring.killed, Ring.killedByDay}});
			for (const impact::Line& Line : Ring.edge)
				E.Lines.Add(InEarth(Line));
		}
		Out->Whole = MoveTemp(Found);
		return Out;
	});
}
