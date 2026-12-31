#include "ImpactHouses.h"
#include "ImpactCloud.h"

#include "ImpactFluid.h"
#include "ImpactHills.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactPicture.h"
#include "ImpactQuake.h"
#include "ImpactScene.h"
#include "ImpactWork.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "ImpactCore/Houses.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Relief.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

void UImpactHouses::Build(AActor& Owner, const TCHAR* Name)
{
	Mesh = NewObject<UProceduralMeshComponent>(&Owner, Name);
	Mesh->SetupAttachment(Owner.GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetVisibility(false);
	Mesh->RegisterComponent();
	for (int32 i = 0; i < 12; ++i)
	{
		UProceduralMeshComponent* Slice = NewObject<UProceduralMeshComponent>(&Owner, *FString::Printf(TEXT("%sWide%d"), Name, i));
		Slice->SetupAttachment(Mesh);
		Slice->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Slice->SetVisibility(false);
		Slice->RegisterComponent();
		Wide.Add(Slice);
	}
	Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Houses.M_Houses")), this);
	Smoke = NewObject<UImpactSmoke>(this);
	Smoke->Build(Owner, *(FString(Name) + TEXT("Smoke")));
	Falls = ImpactPicture::Make(RingCount, 2, PF_FloatRGBA, false);
	Material->SetTextureParameterValue(TEXT("Falls"), Falls);
	Leaves = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Tree.M_Tree")), this);
	Leaves->SetTextureParameterValue(TEXT("Falls"), Falls);
	static const TCHAR* const Names[] = {TEXT("Round"), TEXT("Tall"), TEXT("Spreading"), TEXT("Spruce"), TEXT("Pine"), TEXT("Palm")};
	static_assert(UE_ARRAY_COUNT(Names) == static_cast<int32>(FImpactTown::EPlant::Count));
	for (const TCHAR* Kind : Names)
	{
		UHierarchicalInstancedStaticMeshComponent* All = NewObject<UHierarchicalInstancedStaticMeshComponent>(&Owner, *(FString(Name) + Kind));
		All->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Trees/SM_%s.SM_%s"), Kind, Kind)));
		All->SetupAttachment(Mesh);
		All->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		All->SetMaterial(0, Leaves);
		All->SetNumCustomDataFloats(6);
		All->SetVisibility(false);
		All->RegisterComponent();
		Trees.Add(All);
	}
}

bool UImpactHouses::IsShown() const { return Mesh && Mesh->IsVisible() && (Mesh->GetNumSections() > 0 || Woods > 0); }

// From Art/trees.py: half degrees from the north pole down and from 180 degrees west.
double UImpactHouses::WoodedAt(const FVector2D& Place)
{
	static const TArray<uint8> Map = [] {
		TArray<uint8> Out;
		FFileHelper::LoadFileToArray(Out, *(FPaths::ProjectContentDir() / TEXT("Data/Trees.bin")));
		return Out;
	}();
	constexpr int32 Columns = 720, Rows = 360;
	if (Map.Num() != Columns * Rows)
		return 0;
	const int32 Row = FMath::Clamp(FMath::FloorToInt32((90 - Place.X) * 2), 0, Rows - 1), Column = (FMath::FloorToInt32((Place.Y + 180) * 2) % Columns + Columns) % Columns;
	return Map[Row * Columns + Column] / 255.0;
}

void UImpactHouses::Grow(const FImpactTown& Town)
{
	Woods += Town.Trees.Num();
	for (int32 Kind = 0; Kind < Trees.Num(); ++Kind)
	{
		UHierarchicalInstancedStaticMeshComponent& All = *Trees[Kind];
			const double High = All.GetStaticMesh() ? All.GetStaticMesh()->GetBoundingBox().Max.Z : 0;
		TArray<FTransform> Where;
		TArray<float> Told; // see M_Tree
		for (const FImpactTown::FPlant& Tree : Town.Trees)
			if (static_cast<int32>(Tree.Kind) == Kind && High > 0)
			{
				Where.Emplace(FRotator(0, Tree.Turned, 0), Tree.At * 100, FVector(Tree.Tall * 100 / High));
				for (const double V : {Tree.At.X, Tree.At.Y, Tree.At.Z, Tree.Dice.X, Tree.Dice.Y, Tree.Tall})
					Told.Add(static_cast<float>(V));
			}
		if (Where.IsEmpty())
			continue;
		const int32 First = All.GetInstanceCount();
		All.AddInstances(Where, false, false, false);
		for (int32 i = 0; i < Where.Num(); ++i)
			All.SetCustomData(First + i, MakeArrayView(&Told[6 * i], 6), false);
		All.BuildTreeIfOutdated(true, true);
	}
}

int32 UImpactHouses::Planted(const FBox2D& Within) const
{
	int32 Out = 0;
	for (const UHierarchicalInstancedStaticMeshComponent* All : Trees)
		for (int32 i = 0; i < All->GetInstanceCount(); ++i)
			if (FTransform Where; All->GetInstanceTransform(i, Where) && Within.IsInside(FVector2D(Where.GetLocation()) / 100))
				++Out;
	return Out;
}

// Once the town itself stands. It needs more squares of the street map, and nobody should have to wait for those.
void UImpactHouses::Widen()
{
	if (FarMaking.IsValid() && FarMaking.IsReady())
	{
		const FOuter Outer = FarMaking.Consume();
		const FImpactTown& Town = Outer.Town;
		if (Laid && Spreading && *Spreading == *Laid)
		{
			Spread = Spreading;
			Outside = Town.Houses;
			for (int32 i = 0; i < Outer.Slices.Num(); ++i)
				if (const FImpactTown& S = Outer.Slices[i]; !S.Triangles.IsEmpty())
				{
					Wide[i]->CreateMeshSection(0, S.Points, S.Triangles, S.Normals, S.Off, S.High, S.Luck, S.What, S.Colours, {}, false);
					Wide[i]->SetMaterial(0, Material);
				}
			Grow(Town);
			UE_LOG(LogTemp, Display, TEXT("Outskirts: %d houses, %d points and %d trees beyond %.0f m"), Town.Houses, Town.Points.Num(), Town.Trees.Num(), Core.BuiltM);
		}
	}
	if (FarLoading.IsValid() && FarLoading.IsReady())
	{
		const FImpactStreets::FMap Map = FarLoading.Consume();
		// Without it, when the town was wanted somewhere else in the meantime, it is simply asked for again.
		if (Laid && *Spreading == *Laid && (Map || !bFarDropped))
		{
			if (Map)
				FarMaking = FImpactWork::Start([Map, From = Core, Land = Spreading->Land, Level = Spreading->Level, Wooded = WoodedAt(Spreading->Place), Latitude = Spreading->Place.X, Seed = GetTypeHash(FMath::RoundToInt32(Spreading->Place.Y * 1e3)), Many = Wide.Num()] {
					FOuter Outer;
					Outer.Town = FImpactTown::Outskirts(*Map, From, Wooded, Latitude, Seed);
					if (Land)
						Outer.Town.Settle(*Land, Level);
					Outer.Slices = Outer.Town.Slices(Many);
					return Outer;
				});
			else
				bWide = false; // no connection, so it stays as it is
		}
	}
	if (bWide && Laid && Mesh->IsVisible() && !IsWorking() && !FarLoading.IsValid() && !FarMaking.IsValid() && !(Spread && *Spread == *Laid))
	{
		Spreading = Laid;
		FarLoading = Streets(Laid->Place, FImpactTown::FarM(Laid->Place.X)), bFarDropped = false;
	}
}

// Each request makes the one before it needless, but only that of the same town.
TFuture<FImpactStreets::FMap> UImpactHouses::Streets(const FVector2D& Place, double RadiusM)
{
	bFarDropped = true;
	return FImpactStreets::Load(Place, RadiusM, [All = Requests, Mine = ++*Requests] { return *All == Mine; });
}

void UImpactHouses::Show(bool bOn, bool bMap, const FPlace& Place, const FFate& Fate, const FRings* Rings)
{
	const FAsked Now{Place.At, bMap, Place.Land, Place.Land ? Place.Level : FImpactTown::FLevel()};
	if (Making.IsValid() && Making.IsReady())
	{
		const FImpactTown Town = Making.Consume();
		Laid = Asked;
		Count = Town.Houses, bReal = Town.bReal;
		// A fifth of the ground under roofs is a town with houses close together.
		double Roofed = 0;
		for (const FImpactTown::FBlock& Block : Town.Blocks)
			for (int32 i = 0; i < Block.Corners.Num() && Block.Middle.Size() < 800; ++i)
				Roofed += 0.5 * FVector2D::CrossProduct(Block.Corners[i], Block.Corners[(i + 1) % Block.Corners.Num()]);
		Built = FMath::Min(1.0, FMath::Abs(Roofed) / (UE_DOUBLE_PI * 800 * 800) / 0.2);
		Blocks = Town.Blocks, Looked = FVector2D::ZeroVector;
		Mesh->ClearAllMeshSections();
		if (!Town.Triangles.IsEmpty())
		{
			Mesh->CreateMeshSection(0, Town.Points, Town.Triangles, Town.Normals, Town.Off, Town.High, Town.Luck, Town.What, Town.Colours, {}, false);
			Mesh->SetMaterial(0, Material);
		}
		for (UHierarchicalInstancedStaticMeshComponent* All : Trees)
			All->ClearInstances();
		Woods = 0;
		Grow(Town);
		for (UProceduralMeshComponent* Slice : Wide)
			Slice->ClearAllMeshSections();
		Outside = 0;
		Spread.Reset();
		Core = {Town.BuiltM, Town.WoodPerM2};
		bWide = bReal && FImpactTown::FarM(Laid->Place.X) > FImpactTown::ReachM;
	}
	Widen();
	const auto Lay = [this](FImpactStreets::FMap Map) {
		const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
		const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
		constexpr double Around = 1500;
		const FVector2D At = Asked->Place;
		const double Lives = People->within(At.X, At.Y, Around) / (UE_DOUBLE_PI * Around * Around / 1e6);
		const bool bSea = Floor->at(At.X, At.Y).heightM < 0 && Lives < 20;
		Making = FImpactWork::Start([Map, Lives, Land = Asked->Land, Level = Asked->Level, Wooded = bSea ? 0 : WoodedAt(At), Latitude = At.X, bSea, Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(At.X * 1e3)), GetTypeHash(FMath::RoundToInt32(At.Y * 1e3)))] {
			FImpactTown Town = Map && FImpactTown::Fits(*Map, Lives) ? FImpactTown::Of(*Map, Wooded, Latitude, Seed) : bSea ? FImpactTown() : FImpactTown::Invent(Lives, Wooded, Latitude, Seed);
			if (Land)
				Town.Settle(*Land, Level);
			return Town;
		});
	};
	if (Loading.IsValid() && Loading.IsReady())
		Lay(Loading.Consume());
	if (bOn && !Place.bLandComes && !IsWorking() && FImpactPlaces::People() && UImpactOcean::Relief() && !(Laid && *Laid == Now))
	{
		Asked = Now;
		if (bMap)
			Loading = Streets(Now.Place, FImpactTown::ReachM);
		else
			Lay(nullptr);
	}
	// Only when it changes: Unreal builds everything that hangs on it anew each time, seen or not, which takes a tenth of a second.
	if (const bool bSeen = bOn && Laid && *Laid == Now; bSeen != Mesh->GetVisibleFlag())
		Mesh->SetVisibility(bSeen, true);
	if (!Mesh->IsVisible())
	{
		Eye = FVector(0, 0, 30), Looked = FVector2D::ZeroVector;
		Smoke->Hide();
		return;
	}

	const FVector East = FVector::CrossProduct(Place.Out, Place.North); // the scene is left-handed
	const FVector Foot = (Place.Out * (impact::kEarthRadiusM + Place.UpM) - FVector(0, 0, impact::kEarthRadiusM)) * 100;
	const FQuat Lies(FMatrix(Place.North, East, Place.Out, FVector::ZeroVector));
	if (!Mesh->GetComponentLocation().Equals(Foot, 0.1) || !Mesh->GetComponentQuat().Equals(Lies, 1e-7))
		Mesh->SetWorldLocationAndRotation(Foot, Lies);
	const auto Level = [&](const FVector& V) { return FVector2D(FVector::DotProduct(V, Place.North), FVector::DotProduct(V, East)).GetSafeNormal(); };
	const auto Set = [this](const TCHAR* Name, double X, double Y, double Z, double W) {
		for (UMaterialInstanceDynamic* Of : {Material.Get(), Leaves.Get()})
			Of->SetVectorParameterValue(Name, FLinearColor(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z), static_cast<float>(W)));
	};
	const FVector2D Way = Level(Fate.Way), To = Level(Place.Toward);
	if (const FVector2D Look = Level(Place.Look); !Rings && (Looked.IsZero() || FVector2D::DotProduct(Looked, Look) < 0.97))
		Looked = Look, Eye = FImpactTown::Lookout(Blocks, Look);
	Set(TEXT("AxisX"), Place.North.X, Place.North.Y, Place.North.Z, 0);
	Set(TEXT("AxisY"), East.X, East.Y, East.Z, 0);
	Set(TEXT("AxisZ"), Place.Out.X, Place.Out.Y, Place.Out.Z, 0);
	Set(TEXT("Blow"), Way.X, Way.Y, Fate.Seconds, Way.IsZero() ? 0 : 1 / FMath::Max(Fate.SpeedMps, 1.0));
	Set(TEXT("Fall"), Fate.Down, Fate.Felled, Fate.Swept, Fate.Burnt);
	Set(TEXT("Load"), Fate.Cover, Fate.Roofs, Fate.SwayM, Fate.SwayHertz);
	Set(TEXT("Clock"), Fate.Clock, Fate.Spread, Fate.Strong, Fate.Lit);
	Set(TEXT("Fire"), To.X, To.Y, Fate.Snow, 0);
	Set(TEXT("Harm"), Fate.Broken, Fate.Ablaze, Fate.Lamps, Fate.Panes);
	Material->SetScalarParameterValue(TEXT("Near"), Place.Land ? 0.01f : 0.f);
	// Where the town begins to turn into the picture of the land, and where there is nothing else left.
	const double Edge = bReal ? bWide ? FImpactTown::FarM(Place.At.X) : FImpactTown::ReachM : 0;
	Material->SetVectorParameterValue(TEXT("Edge"), FLinearColor(static_cast<float>(0.4 * Edge), static_cast<float>(0.92 * Edge), 0, 0));
	Raised = Fate.Dusty, Burning = Fate.Ablaze;
	const FVector2D Downwind = Fate.WindTo.IsZero() ? FVector2D(0, 1) : Level(Fate.WindTo);
	Set(TEXT("Rings"), Rings ? 1 : 0, Rings ? Rings->ReachM : 1, Rings ? Rings->Seconds : 0, 0);
	if (!Rings)
	{
		Smoke->Show(Blocks, *Mesh, Downwind, Fate.WindMps, Looked, Fate.Ablaze, Fate.FiresS, Place.Sun);
		return;
	}
	TArray<FFloat16> Texels;
	for (const FRing& R : Rings->All)
		for (const double V : {R.Down, R.Strong, R.Felled, FMath::Min(R.Arrives, 60000.0)})
			Texels.Add(static_cast<float>(V));
	for (const FRing& R : Rings->All)
		for (const double V : {R.Swept, R.Burnt, R.Broken, R.Ablaze})
			Texels.Add(static_cast<float>(V));
	if (Texels != Sent)
		ImpactPicture::Send(Falls, Texels), Sent = Texels;
	Smoke->Show(Blocks, *Mesh, Downwind, Fate.WindMps, FVector2D(1, 0), Fate.Ablaze, Fate.FiresS, Place.Sun,
		[Rings](double Far) { return Rings->All[FMath::Clamp(FMath::RoundToInt32(Far / Rings->ReachM * (RingCount - 1)), 0, RingCount - 1)].Fires; }, Rings->Version);
}

// ---- What the model says about the observer's place ------------------------------------------------------------------

// Everything but the moment is worked out again only when the scenario or the place changes.
UImpactHouses::FFate AImpactScene::HousesAtHome() const
{
	UImpactHouses::FFate Fate;
	const FVector Out = ObserverOut();
	const FVector2D Place = ObserverPlace();
	const FVector Away = FVector::VectorPlaneProject(Out - FVector::UpVector, Out).GetSafeNormal(); // from ground zero
	const double Country = [&](double Intensity) {
		const std::shared_ptr<const impact::Countries> All = FImpactQuake::Countries();
		const impact::Countries::Country* In = All ? All->at(Place.X, Place.Y) : nullptr;
		return In ? impact::housesShakenDown(In->killed(Intensity)) : 0.0;
	}(IsQuake() ? QuakeAtHome().intensity.best : IsRock() ? EffectsHere().shakingIntensity : 0);
	const auto Hit = [&](double Seconds, double Pa, double Mps, const FVector& Going) {
		Fate.Down = impact::housesDown(Pa), Fate.Strong = impact::strongHousesDown(Pa), Fate.Felled = impact::treesDown(Mps);
		Fate.Seconds = Time - Seconds, Fate.Way = Going, Fate.Broken = impact::windowsBroken(Pa);
		// A shock goes faster than sound, by how much stronger it is: Glasstone & Dolan (1977), Eq. 3.55.1.
		Fate.SpeedMps = 340 * FMath::Sqrt(1 + 6 * Pa / (7 * 101325));
		Fate.Swept = 0.9 * FMath::SmoothStep(60e3, 200e3, Pa); // our own. From 0.95 on the ground goes too
	};
	// The full sun gives about 1000 W/m2. Leaves and thin wood catch fire at so many J/m2.
	const auto Flash = [&](const FVector& Fire, double FireK, double Wm2, double Jm2, double Sent, double Burns) {
		Fate.Suns = Wm2 / 1000 * impact::seenOfHeat(FireK);
		Fate.ToFire = (Fire - (Out * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM))).GetSafeNormal();
		Fate.Burnt = FMath::SmoothStep(0.5, 1.5, Jm2 / Burns) * Sent;
	};
	const auto Buried = [&](double KgM2) {
		constexpr double Grain = 2e-4 * 1000; // as on the ground from above: a layer as deep as one grain is wide leaves a third to be seen
		Fate.Cover = 1 - FMath::Exp(-KgM2 / Grain), Fate.Roofs = impact::roofsDown(KgM2);
	};
	if (IsNuclear())
	{
		const impact::StrikeHere& H = AttackedHere();
		if (H.blastFrom >= 0)
		{
			const impact::Burst& From = Bombs.Strike().bursts()[H.blastFrom];
			Hit(H.blastSeconds, H.blast.overpressurePa, H.blast.windMps, FVector::VectorPlaneProject(Out - FromEarth(FRotator(From.latitudeDeg, From.longitudeDeg, 0).Vector()), Out).GetSafeNormal());
		}
		if (H.heatFrom >= 0 && Time > H.heatSeconds)
		{
			const impact::Burst& From = Bombs.Strike().bursts()[H.heatFrom];
			const impact::NuclearFrame Shining = StruckBomb->frameAt(Time - H.heatSeconds);
			const FVector Fire = FromEarth(FRotator(From.latitudeDeg, From.longitudeDeg, 0).Vector()) * (impact::kEarthRadiusM + Shining.fireballHeightM + 0.5 * Shining.fireballRadiusM) - FVector(0, 0, impact::kEarthRadiusM);
			Flash(Fire, Shining.fireballK, H.heat.peakWm2 * Shining.lightShare, H.heat.exposureJm2, Shining.heatSent, 10 * impact::kJm2PerCalCm2);
		}
	}
	else if (IsRock())
	{
		const std::shared_ptr<const impact::Air> Air = IsFluid() ? GetAir() : nullptr;
		const impact::Effects& E = EffectsHere();
		if (Air)
		{
			const impact::Outlook O = Air->outlookAt(ObserverM, ObserverBearing());
			if (O.blastSeconds > 0)
				Hit(O.blastSeconds, O.overpressurePa.value, O.windMps.value, Away);
			if (O.buriedSeconds > 0 && Time > O.buriedSeconds)
				Fate.Down = Fate.Strong = Fate.Felled = Fate.Swept = 1, Fate.Seconds = Time - O.buriedSeconds, Fate.Way = Away;
		}
		else if (!IsFluid())
		{
			Hit(E.blastArrivalSeconds, E.overpressurePa, E.windMps, Away);
			const impact::Summary& S = Simulation->summary();
			if (S.fireballRadiusM > 0)
			{
				const impact::Frame Shining = Simulation->frameAt(Time);
				const double Sent = FMath::Clamp((Time - S.fireballPeakSeconds) / FMath::Max(S.irradiationSeconds, 1e-6), 0.0, 1.0);
				Flash(FVector(0, 0, 0.5 * Shining.fireballRadiusM), 3000, E.thermalExposureJm2.best / FMath::Max(S.irradiationSeconds, 1e-6) * Shining.fireballHeat, 1, Sent, ObserverM < Shining.ignitionRadiusM ? 0.1 : 1e30);
			}
			if (E.insideCrater && Time > 0)
				Fate.Down = Fate.Strong = Fate.Felled = Fate.Swept = 1, Fate.Seconds = Time;
		}
		if (const double OnGround = DebrisAtHome().DownKgM2; OnGround > 0)
			Buried(OnGround);
		if (Country > Fate.Down && !E.insideCrater)
			Fate.Down = Fate.Strong = Country, Fate.Seconds = Time - E.seismicArrivalSeconds, Fate.Way = FVector::ZeroVector, Fate.Spread = 20;
		const impact::Swing Sway = SwingAtHome();
		Fate.SwayM = bPlaying ? Sway.metres : 0, Fate.SwayHertz = Sway.hertz;
	}
	else if (IsQuake())
	{
		const impact::QuakeHere& H = QuakeAtHome();
		const impact::Swing Sway = SwingAtHome();
		Fate.Down = Fate.Strong = Country, Fate.Seconds = Time - H.strongSeconds, Fate.Spread = FMath::Max(H.endSeconds - H.strongSeconds, 5.0);
		Fate.SwayM = bPlaying ? Sway.metres : 0, Fate.SwayHertz = Sway.hertz;
	}
	else if (const impact::VolcanoHere* H = IsVolcano() ? VolcanoAtHome() : nullptr; H && Mountain.Known())
	{
		const impact::Volcano& V = *Mountain.Known()->Volcano;
		const double Since = Time - 0.7 * Mountain.Known()->ClimbSeconds;
		if (Since > 0)
			Buried(V.ash.kgPerM2(Place.X, Place.Y, Since).best);
		if (H->flows) // as far as they are drawn on the ground from above
			Fate.Down = Fate.Strong = Fate.Felled = Fate.Burnt = 1, Fate.Swept = 0.7, Fate.Way = Away, Fate.Seconds = Since - 0.5 * V.eruption.scenario().hours * 3600 * FMath::Square(H->distanceM / FMath::Max(V.flowsM(), 1.0)), Fate.SpeedMps = 30;
		if (H->flows && Fate.Seconds < 0)
			Fate.Burnt = 0;
	}
	else if (IsWarmth())
	{
		Fate.Snow = SnowAt(Place.X, Place.Y);
		Fate.Lit = 0.5 * FMath::SmoothStep(2.0, 4.0, -FMath::LogX(10, FMath::Max(Lamps().All(), impact::kStarlight))) * PeopleLeft();
	}
	else if (IsStill() && Slowed().Slowing().sudden)
	{
		// The ground is gone from under them, everywhere at the same moment. How far the pieces fly is our own.
		const double Lost = impact::SuddenStop::groundSpeedMps(Place.X, Slowed().Slowing().turning);
		if (Lost > impact::SuddenStop::kRuinMps)
			Fate.Down = Fate.Strong = Fate.Felled = 1, Fate.Swept = FMath::SmoothStep(20.0, 100.0, Lost), Fate.Seconds = Time, Fate.SpeedMps = 1e5, Fate.Way = FromEarth(FRotator(0, Place.Y + 90, 0).Vector());
	}
	else if (IsMoon()) // their lamps are on at night, as long as they stand dry
		Fate.Lit = FloodM() > 0.5 ? 0 : 0.5 * FMath::SmoothStep(2.5, 4.0, -FMath::LogX(10, FMath::Max(MoonlightAtHome().Sun, 1e-9)));
	else if (IsSolar())
	{
		// Half of the windows are lit at night. Where the storm pulls on power lines as hard as it did in Quebec in 1989, they go dark for
		// the nine hours that it took there. Whether that would really happen depends on the grid, so this is drawn.
		const double Since = Time - Solar().Storm().strongestSeconds();
		Fate.Lit = PowerAgainstQuebec() >= 0.95 && Since >= 0 && Since < 9 * 3600 ? 0 : 0.5 * FMath::SmoothStep(-0.05, 0.10, -FVector::DotProduct(Out, ToSun()));
	}
	if (HasHours()) // where houses have fallen the power is off, and so it is where a bomb over the town has broken most windows. That is our own.
		Fate.Lit = 0.5 * DaytimeAtHome().Night * (Fate.Seconds > 0 ? 1 - FMath::Max(FMath::SmoothStep(0.0, 0.15, Fate.Down), FMath::SmoothStep(0.55, 0.95, Fate.Broken)) : 1);
	// A street sends some 0.4 cd/m2 to the eye below its lamps, and a lit window about 50. Sunlight of 100,000 lux is SunLit here, so that is by
	// how much both are dimmer, and an eye that is used to the dark makes up for it. EN 13201-2 asks for 0.3 to 2 on streets.
	const double Widened = bHours ? Opened : 10000;
	Fate.Lamps = 0.4 * 5.0 / 1e5 * Widened * Fate.Lit / 0.5, Fate.Panes = FMath::Min(1.0, 50 * 5.0 / 1e5 * Widened);
	if (IsNuclear() || IsRock())
	{
		// In Hiroshima the single fires had grown together after some twenty minutes, were at their worst after two to three hours and
		// the wind that they made had died down after six: Glasstone & Dolan (1977), 7.71. Until then a few burn.
		const double Since = Time - (IsNuclear() ? AttackedHere().heatSeconds : 0.0);
		Fate.FiresS = FMath::Max(Since, 0.0);
		Fate.Ablaze = Fate.Burnt * FMath::Lerp(0.12, 1.0, FMath::SmoothStep(60.0, 1800.0, Since)) * (1 - FMath::SmoothStep(3.0 * 3600, 8.0 * 3600, Since));
		if (IsNuclear())
		{
			const impact::NuclearScenario& Bomb = Bombs.Strike().bursts()[FMath::Max(AttackedHere().heatFrom, 0)].weapon;
			const double To = FMath::DegreesToRadians(Bomb.windToDeg);
			Fate.WindMps = FMath::Clamp(Bomb.windMps, 1.0, 20.0);
			Fate.WindTo = FromEarth(FRotator(Place.X + 90, Place.Y, 0).Vector()) * FMath::Cos(To) + FromEarth(FRotator(0, Place.Y + 90, 0).Vector()) * FMath::Sin(To);
		}
	}
	// The dust of the houses that fall hangs over the town for some minutes. How long is our own.
	if (Fate.Seconds > 0 && !IsStill() && !IsWarmth() && !IsVolcano())
		Fate.Dusty = Fate.Down * FMath::SmoothStep(0.0, 6.0 + Fate.Spread, Fate.Seconds) * FMath::Exp(-Fate.Seconds / 400);
	if (FVector ToFire; IsRock())
		if (const double Suns = ShineOn(Out, ToFire); Suns > Fate.Suns)
			Fate.Suns = Suns, Fate.ToFire = ToFire;
	Fate.Clock = FMath::Fmod(FPlatformTime::Seconds(), 1000.0);
	return Fate;
}

const impact::Effects& AImpactScene::EffectsHere() const
{
	if (HitBy != Simulation.Get() || HitAt != FVector2D(ObserverM, ObserverBearing()))
		HitBy = Simulation.Get(), HitAt = FVector2D(ObserverM, ObserverBearing()), HitHere = Simulation->effectsAt(ObserverM, {ObserverBearing()});
	return HitHere;
}

const impact::StrikeHere& AImpactScene::AttackedHere() const
{
	const FVector2D Place = ObserverPlace();
	if (StruckBy != Bombs.Version() || !StruckAt.Equals(Place, 1e-7))
		StruckBy = Bombs.Version(), StruckAt = Place, StruckHere = Bombs.Strike().at(Place.X, Place.Y), StruckBomb = StruckHere.heatFrom >= 0 ? MakeShared<impact::Nuclear>(Bombs.Strike().bursts()[StruckHere.heatFrom].weapon) : TSharedPtr<impact::Nuclear>();
	return StruckHere;
}

// How hard the storm pulls on power lines here, against those of Quebec on the day that the grid there went down.
double AImpactScene::PowerAgainstQuebec() const
{
	static const double There = impact::SolarStorm(impact::famousSolarStorms()[1].scenario).voltsPerKm(46.8, -71.2).best;
	return SolarAtHome().voltsPerKm.best / There;
}

bool AImpactScene::HasTownAtZero() const { return IsNuclear() || (IsRock() && !IsFluid() && !IsComet() && !Simulation->splash()); }

// What becomes of a town at ground zero, by the distance from there. Everything but the moment is only worked out for a new scenario.
bool AImpactScene::RingsAtZero(UImpactHouses::FRings& Out, UImpactHouses::FFate& Fate)
{
	using FRing = UImpactHouses::FRing;
	if (!HasTownAtZero())
		return false;
	const double Reach = 1.05 * FImpactTown::FarM(LatitudeDeg);
	const void* const Of = IsNuclear() ? static_cast<const void*>(&Bombs) : Simulation.Get();
	const uint32 Which = IsNuclear() ? Bombs.Version() : 0;
	if (RingsOf != Of || RingsFor != Which)
	{
		RingsOf = Of, RingsFor = Which, ++RingsVersion, AroundZero.Reset(), Heats.Reset();
		for (int32 i = 0; i < UImpactHouses::RingCount; ++i)
		{
			const double Far = Reach * i / (UImpactHouses::RingCount - 1);
			FRing R;
			double Pa = 0, Mps = 0, CraterM = 0;
			if (IsNuclear())
			{
				const FVector There = ToEarth(FVector(FMath::Sin(Far / impact::kEarthRadiusM), 0, FMath::Cos(Far / impact::kEarthRadiusM)));
				const impact::StrikeHere H = Bombs.Strike().at(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(There.Z, -1.0, 1.0))), FMath::RadiansToDegrees(FMath::Atan2(There.Y, There.X)));
				if (H.blastFrom >= 0)
					Pa = H.blast.overpressurePa, Mps = H.blast.windMps, R.Arrives = H.blastSeconds;
				Heats.Add(H.heatFrom >= 0 ? H.heat.exposureJm2 / (10 * impact::kJm2PerCalCm2) : 0);
				CraterM = Bombs.Bomb().summary().craterRadiusM.best;
			}
			else
			{
				const impact::Effects E = Simulation->effectsAt(Far, {0});
				Pa = E.overpressurePa, Mps = E.windMps, R.Arrives = E.blastArrivalSeconds;
				Heats.Add(Far); // the ground catches fire out to a radius that the model has
				CraterM = E.insideCrater ? 1e30 : 0;
			}
			R.Down = impact::housesDown(Pa), R.Strong = impact::strongHousesDown(Pa), R.Felled = impact::treesDown(Mps), R.Broken = impact::windowsBroken(Pa);
			R.Swept = Far < 1.15 * CraterM ? 2 : 0.9 * FMath::SmoothStep(60e3, 200e3, Pa);
			if (R.Swept > 1.5)
				R.Down = R.Strong = R.Felled = 1, R.Arrives = IsNuclear() ? Bombs.Burst().seconds : 0;
			AroundZero.Add(R);
		}
	}
	const double Since = IsNuclear() ? SinceBurst() : Time;
	double Sent = 0, IgnitionM = 0;
	if (IsNuclear())
		Sent = Since > 0 ? Bombs.Bomb().frameAt(Since).heatSent : 0;
	else
	{
		const impact::Summary& S = Simulation->summary();
		IgnitionM = Simulation->frameAt(Time).ignitionRadiusM;
		Sent = S.fireballRadiusM > 0 ? FMath::Clamp((Time - S.fireballPeakSeconds) / FMath::Max(S.irradiationSeconds, 1e-6), 0.0, 1.0) : 0;
	}
	// The same course of the fires as around the observer.
	const double Course = FMath::Lerp(0.12, 1.0, FMath::SmoothStep(60.0, 1800.0, Since)) * (1 - FMath::SmoothStep(3.0 * 3600, 8.0 * 3600, Since));
	for (int32 i = 0; i < AroundZero.Num(); ++i)
	{
		FRing& R = AroundZero[i];
		R.Fires = IsNuclear() ? FMath::SmoothStep(0.5, 1.5, Heats[i]) : Heats[i] < IgnitionM ? 1 : 0;
		R.Burnt = R.Fires * Sent, R.Ablaze = R.Burnt * Course;
	}
	Out.All = AroundZero, Out.ReachM = Reach, Out.Seconds = Time, Out.Version = HashCombine(RingsVersion, FMath::FloorToInt32(FMath::Min(IgnitionM, Reach) / 500)); // the fires of an asteroid spread while it glows
	Fate.FiresS = FMath::Max(Since, 0.0), Fate.Ablaze = Sent * Course;
	if (IsNuclear())
	{
		const impact::NuclearScenario& Bomb = Bombs.Bomb().scenario();
		const double To = FMath::DegreesToRadians(Bomb.windToDeg);
		Fate.WindMps = FMath::Clamp(Bomb.windMps, 1.0, 20.0);
		Fate.WindTo = FromEarth(FRotator(LatitudeDeg + 90, LongitudeDeg, 0).Vector()) * FMath::Cos(To) + FromEarth(FRotator(0, LongitudeDeg + 90, 0).Vector()) * FMath::Sin(To);
	}
	Fate.Clock = FMath::Fmod(FPlatformTime::Seconds(), 1000.0);
	return true;
}

void AImpactScene::UpdateCity(double ViewM)
{
	UImpactHouses::FRings Now;
	UImpactHouses::FFate Fate;
	// From further away than this a town is a few points on the screen.
	const bool bThere = !bLookFromHome && !bFromAbove && Setup == ESetup::None && bShowHouses && !IsOverlayOn() && ViewM < 30000 && RingsAtZero(Now, Fate);
	const FVector2D Place(LatitudeDeg, LongitudeDeg);
	const FVector North = FromEarth(FRotator(Place.X + 90, Place.Y, 0).Vector());
	City->Show(bThere, bSatellite, {Place, FVector::UpVector, North, North, North, ToLight(), HillM(FVector::UpVector), HasHills() && Hills->Place().Equals(ToEarth(FVector::UpVector), 1e-9) ? Hills->Share() : nullptr, Hills->IsLoading(), {FVector2D::ZeroVector, RimM()}}, Fate, &Now);
}

bool AImpactScene::IsAblaze() const { return Blaze->IsVisible(); }

// The fireball stands low over the land that it lights, so in the close-up its light spreads from a point: glaring below, faint at the edge of
// the picture. As the cameras at the tests were stopped down for it, the picture gets darker with the light halfway to what it shows.
void AImpactScene::UpdateBlaze(double ViewM)
{
	const double Since = IsNuclear() ? SinceBurst() : 0;
	const bool bThere = !bLookFromHome && !bFromAbove && Since > 0 && Setup == ESetup::None && !IsOverlayOn() && !Cloud->IsOpen();
	const impact::NuclearFrame Now = bThere ? ExplosionNow() : impact::NuclearFrame();
	const double Halfway = FMath::Clamp(0.5 * ViewM, 300.0, 30000.0);
	if (bThere && (Bombs.Version() != BlazeFor.Key || Halfway != BlazeFor.Value))
	{
		BlazeFor = {Bombs.Version(), Halfway}, BlazePeak = Bombs.Bomb().effectsAt(Halfway).heat.peakWm2;
	}
	const double Suns = bThere ? BlazePeak * Now.lightShare / 1000 * impact::seenOfHeat(Now.fireballK) : 0;
	Blaze->SetVisibility(Suns > 0.02);
	if (!Blaze->IsVisible())
		return;
	constexpr double SunLux = 5, Faintest = 0.05; // the light of the sun in the scene, and what nobody would see any more
	const double Candela = SunLux * Suns * Halfway * Halfway;
	Blaze->SetRelativeLocation(FVector(0, 0, FMath::Max(Now.fireballHeightM + 0.3 * Now.fireballRadiusM, 0.6 * Now.fireballRadiusM)) * 100);
	Blaze->SetIntensity(static_cast<float>(Candela));
	Blaze->SetSourceRadius(static_cast<float>(0.5 * Now.fireballRadiusM * 100));
	Blaze->SetAttenuationRadius(static_cast<float>(FMath::Clamp(FMath::Sqrt(Candela / Faintest), 1000.0, 100000.0) * 100));
	const impact::Colour Hot = impact::glowColour(Now.fireballK);
	const float Most = FMath::Max3(static_cast<float>(Hot.r), static_cast<float>(Hot.g), static_cast<float>(Hot.b));
	if (Most > 0)
		Blaze->SetLightColor(FMath::Lerp(FLinearColor(Hot.r / Most, Hot.g / Most, Hot.b / Most), FLinearColor::White, 0.4f)); // as film and eyes adapt
	DazzledStops = 0.75 * FMath::Log2(1 + FMath::Min(Suns, 2000.0));
}

void AImpactScene::UpdateHouses()
{
	const bool bThere = bLookFromHome && Setup == ESetup::None;
	const FVector Out = ObserverOut();
	const FVector2D Place = ObserverPlace();
	UImpactHouses::FFate Fate = bThere ? HousesAtHome() : UImpactHouses::FFate();
	if (!bThere && !bFromAbove)
		Fate.Suns = ShineOn(FVector::UpVector, Fate.ToFire); // the land below an asteroid that bursts lights up too
	const FVector North = FromEarth(FRotator(Place.X + 90, Place.Y, 0).Vector());
	FImpactTown::FLevel Level;
	if (HasHills() && ObserverM < 2 * RimM() + 1.5 * FImpactTown::FarM(Place.X))
	{
		const FVector2D Zero = Hills->Along(ToEarth(FVector::UpVector));
		Level = {FVector2D(Zero.Y, Zero.X), RimM()};
	}
	Houses->Show(bThere && bShowHouses, bSatellite, {Place, Out, North, FVector::VectorPlaneProject(FVector::UpVector - Out, Out).GetSafeNormal(), ObserverLook(), ToLight(), HillM(Out), HasHills() && Hills->Place().Equals(ToEarth(Out), 1e-9) ? Hills->Share() : nullptr, Hills->IsLoading(), Level}, Fate);

	// The fireball lights the place like a second sun, up to hundreds of times as bright. A film or an eye can only make up for part of that:
	// here for the square root of it, so that the sky turns dark while the ground is glaring. That and the limit are our own.
	const double Suns = FMath::Min(Fate.Suns, 150.0);
	Shone = Fate.ToFire.GetSafeNormal(1e-6, Out), ShoneSuns = Fate.Suns;
	for (UMaterialInstanceDynamic* Material : {GroundMaterial.Get(), Fluid->SurfaceMaterial.Get()})
		Material->SetVectorParameterValue(TEXT("Street"), FLinearColor(bThere ? 1.f : 0.f, static_cast<float>(0.5 * Fate.Lamps), static_cast<float>(FMath::Max(ObserverEyeM() - HillM(Out), 5.0)), 0)); // on average, and how high the eye is above the town
	Streetlit = bThere ? Fate.Lit / 0.5 * Houses->Full() : 0;
	DazzledStops = 0;
	if (IsEverywhere()) // which has another use for this light
		return;
	Flare->SetVisibility(Suns > 0.01);
	if (!Flare->IsVisible())
		return;
	Flare->SetRelativeRotation((-Fate.ToFire).Rotation());
	Flare->SetIntensity(static_cast<float>(5 * Suns));
	Flare->SetDynamicShadowDistanceMovableLight(Sun->DynamicShadowDistanceMovableLight);
	DazzledStops = (bLookFromHome ? 0.5 : 0.75) * FMath::Log2(1 + Suns); // from outside it is watched through the lens of a camera, see UpdateBlaze
}
