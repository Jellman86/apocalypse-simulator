#include "ImpactHouses.h"

#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactQuake.h"
#include "ImpactScene.h"
#include "ImpactWork.h"

#include "ImpactCore/Houses.h"
#include "ImpactCore/People.h"
#include "ImpactCore/Relief.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

void UImpactHouses::Build(AActor& Owner)
{
	Mesh = NewObject<UProceduralMeshComponent>(&Owner, TEXT("Houses"));
	Mesh->SetupAttachment(Owner.GetRootComponent());
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetVisibility(false);
	Mesh->RegisterComponent();
	Material = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Houses.M_Houses")), this);
}

void UImpactHouses::FTown::Add(const FVector2D& Centre, const FVector& Offset, double Tall, const FVector2D& Dice, int32 What, const FColor& Colour)
{
	Points.Add(FVector(Centre.X + Offset.X, Centre.Y + Offset.Y, Offset.Z) * 100);
	Off.Add(FVector2D(Offset.X, Offset.Y));
	High.Add(FVector2D(Offset.Z, Tall));
	Luck.Add(Dice);
	Kind.Add(FVector2D(What, 0));
	Colours.Add(Colour);
}

bool UImpactHouses::IsShown() const { return Mesh && Mesh->IsVisible() && Mesh->GetNumSections() > 0; }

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

// Two rows of houses back to back between streets, as in most towns. Where few people live, most of the plots are empty.
UImpactHouses::FTown UImpactHouses::Lay(double PeopleKm2, double Wooded, double LatitudeDeg, uint32 Seed)
{
	constexpr double PerHouse = 2.5, Rows = 31, Closest = 15;
	FTown Out;
	const FRandomStream Dice(static_cast<int32>(Seed));
	const double Turned = Dice.FRandRange(0.f, UE_HALF_PI);
	const FVector2D Along(FMath::Cos(Turned), FMath::Sin(Turned)), Across(-Along.Y, Along.X);
	// In dense towns people live above each other.
	const double Floors = FMath::Clamp(PeopleKm2 / (PerHouse * 1e6 / (Rows * Closest)), 1.4, 9.0), Homes = PeopleKm2 / PerHouse / FMath::Max(1.0, Floors / 1.4);
	const double Kept = FMath::Clamp(Homes * Rows * Closest / 1e6, 0.0, 0.9);
	static const FColor Walls[] = {{214, 205, 188}, {196, 178, 150}, {166, 110, 84}, {186, 160, 134}, {222, 220, 214}, {150, 92, 72}, {176, 168, 156}};
	static const FColor Tops[] = {{122, 62, 44}, {92, 58, 46}, {74, 74, 78}, {104, 98, 92}, {138, 78, 56}, {62, 60, 62}};
	const auto Thins = [](double Metres) { return 1 - FMath::SmoothStep(0.55 * ReachM, ReachM, Metres); };
	constexpr int32 Most = 7000;
	TArray<FVector2D> Taken;
	const auto House = [&](const FVector2D& At, const FVector2D& Front, const FVector2D& Side) {
		const FVector2D Chance(Dice.FRand(), Dice.FRand());
		const int32 Storeys = FMath::Max(1, FMath::RoundToInt32(Floors * Dice.FRandRange(0.7f, 1.35f)));
		const bool bFlat = Storeys > 3;
		const double Wide = (bFlat ? Dice.FRandRange(6.f, 7.2f) : Dice.FRandRange(4.f, 5.6f)), Deep = bFlat ? Dice.FRandRange(5.5f, 7.f) : Dice.FRandRange(3.6f, 4.8f);
		const double Eaves = 2.8 * Storeys + 0.3, Top = bFlat ? Eaves : Eaves + Deep * Dice.FRandRange(0.55f, 0.85f);
		const FColor Wall = Walls[Dice.RandHelper(UE_ARRAY_COUNT(Walls))], Roof = bFlat ? FColor(120, 118, 114) : Tops[Dice.RandHelper(UE_ARRAY_COUNT(Tops))];
		const auto Put = [&](double X, double Y, double Z, int32 What) {
			const FVector2D O = Front * X + Side * Y;
			Out.Add(At, FVector(O.X, O.Y, Z), Top, Chance, What, What ? Roof : Wall);
			return Out.Points.Num() - 1;
		};
		const auto Quad = [&](int32 A, int32 B, int32 C, int32 D) { Out.Triangles.Append({A, B, C, A, C, D}); };
		int32 Low[4], High4[4], Edge[4];
		constexpr double Corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
		for (int32 i = 0; i < 4; ++i)
		{
			Low[i] = Put(Corners[i][0] * Wide, Corners[i][1] * Deep, 0, 0);
			High4[i] = Put(Corners[i][0] * Wide, Corners[i][1] * Deep, Eaves, 0);
			Edge[i] = Put(Corners[i][0] * (Wide + (bFlat ? 0 : 0.35)), Corners[i][1] * (Deep + (bFlat ? 0 : 0.4)), Eaves, 1);
		}
		for (int32 i = 0; i < 4; ++i)
			Quad(Low[i], Low[(i + 1) % 4], High4[(i + 1) % 4], High4[i]);
		if (bFlat)
			Quad(Edge[0], Edge[1], Edge[2], Edge[3]);
		else
		{
			const int32 Left = Put(-Wide - 0.35, 0, Top, 1), Right = Put(Wide + 0.35, 0, Top, 1), WestTop = Put(-Wide, 0, Top - 0.1, 0), EastTop = Put(Wide, 0, Top - 0.1, 0);
			Quad(Edge[0], Edge[1], Right, Left);
			Quad(Edge[2], Edge[3], Left, Right);
			Out.Triangles.Append({High4[3], High4[0], WestTop, High4[1], High4[2], EastTop});
		}
		Taken.Add(At);
		++Out.Houses;
	};
	const int32 Plots = FMath::CeilToInt32(ReachM / Closest), Lines = FMath::CeilToInt32(ReachM / Rows);
	for (int32 Row = -Lines; Row <= Lines; ++Row)
		for (int32 Plot = -Plots; Plot <= Plots && Out.Houses < Most; ++Plot)
		{
			// Side streets every tenth plot.
			const bool bStreet = (Plot % 10 + 10) % 10 == 0;
			const double Shift = Row % 2 ? 5.5 : -5.5; // back to back, with a street in front of every other row
			const FVector2D At = Along * (Plot * Closest + Dice.FRandRange(-1.2f, 1.2f)) + Across * (Row * Rows + Shift + Dice.FRandRange(-1.5f, 1.5f));
			const float Lucky = Dice.FRand();
			if (bStreet || Lucky > Kept * Thins(At.Size()) || At.Size() < 45)
				continue;
			const double Skew = Kept < 0.3 ? Dice.FRandRange(-1.f, 1.f) : Dice.FRandRange(-0.05f, 0.05f);
			House(At, Along.GetRotated(Skew * 57), Across.GetRotated(Skew * 57));
		}

	// Trees: nearer ones are easier to see, so there are more of them. They stay clear of the houses.
	TSet<FIntPoint> Built;
	const auto Cell = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt32(P.X / 9), FMath::FloorToInt32(P.Y / 9)); };
	for (const FVector2D& P : Taken)
		for (int32 X = -1; X <= 1; ++X)
			for (int32 Y = -1; Y <= 1; ++Y)
				Built.Add(Cell(P) + FIntPoint(X, Y));
	const int32 Trees = FMath::RoundToInt32(5200 * Wooded * (Kept > 0.5 ? 0.45 : 1));
	const double Needles = FMath::SmoothStep(48.0, 62.0, FMath::Abs(LatitudeDeg));
	for (int32 i = 0; i < Trees; ++i)
	{
		const double Far = 28 + (ReachM - 28) * FMath::Pow(Dice.FRand(), 1.35), Way = Dice.FRandRange(0.f, UE_TWO_PI);
		const FVector2D At(Far * FMath::Cos(Way), Far * FMath::Sin(Way)), Chance(Dice.FRand(), Dice.FRand());
		if (Dice.FRand() > Thins(Far) || Built.Contains(Cell(At)))
			continue;
		const bool bNeedles = Dice.FRand() < Needles;
		const double Tall = Dice.FRandRange(6.f, 13.f) * (bNeedles ? 1.25 : 1), Crown = Tall * (bNeedles ? 0.17 : Dice.FRandRange(0.27f, 0.36f)), Foot = Tall * (bNeedles ? 0.14 : 0.25);
		const double Shade = Dice.FRandRange(0.75f, 1.2f);
		const FColor Leaf(static_cast<uint8>((bNeedles ? 34 : 58) * Shade), static_cast<uint8>((bNeedles ? 56 : 82) * Shade), static_cast<uint8>((bNeedles ? 34 : 36) * Shade)), Bark(84, 66, 50);
		const auto Put = [&](double Angle, double R, double Z, int32 What) {
			Out.Add(At, FVector(R * FMath::Cos(Angle), R * FMath::Sin(Angle), Z), Tall, Chance, What, What == 2 ? Leaf : Bark);
			return Out.Points.Num() - 1;
		};
		const double Spin = Dice.FRandRange(0.f, UE_TWO_PI), Thick = 0.022 * Tall;
		int32 Ring[3][6];
		for (int32 k = 0; k < 3; ++k)
			Ring[0][k] = Put(Spin + k * UE_TWO_PI / 3, Thick, 0, 3), Ring[1][k] = Put(Spin + k * UE_TWO_PI / 3, Thick * 0.7, Foot * 1.5, 3);
		for (int32 k = 0; k < 3; ++k)
			Out.Triangles.Append({Ring[0][k], Ring[0][(k + 1) % 3], Ring[1][(k + 1) % 3], Ring[0][k], Ring[1][(k + 1) % 3], Ring[1][k]});
		// A crown of two rings and a point above and below, each a little out of true.
		const auto Loose = [&Dice] { return Dice.FRandRange(0.8f, 1.2f); };
		const int32 Under = Put(0, 0, Foot, 2), Over = Put(0, 0, Tall, 2);
		for (int32 k = 0; k < 6; ++k)
		{
			const double Angle = Spin + k * UE_TWO_PI / 6;
			Ring[0][k] = Put(Angle, Crown * Loose() * (bNeedles ? 1 : 0.82), Foot + (Tall - Foot) * (bNeedles ? 0.1 : 0.26), 2);
			Ring[1][k] = Put(Angle + UE_TWO_PI / 12, Crown * Loose() * (bNeedles ? 0.55 : 0.88), Foot + (Tall - Foot) * (bNeedles ? 0.52 : 0.68), 2);
		}
		for (int32 k = 0; k < 6; ++k)
		{
			const int32 Next = (k + 1) % 6;
			Out.Triangles.Append({Under, Ring[0][Next], Ring[0][k], Ring[0][k], Ring[0][Next], Ring[1][k], Ring[0][Next], Ring[1][Next], Ring[1][k], Ring[1][k], Ring[1][Next], Over});
		}
	}
	return Out;
}

void UImpactHouses::Show(bool bOn, const FVector2D& Place, const FVector& Out, const FVector& Toward, const FFate& Fate)
{
	if (Making.IsValid() && Making.IsReady())
	{
		const FTown Town = Making.Consume();
		LaidAt = Asked;
		Count = Town.Houses;
		Mesh->ClearAllMeshSections();
		if (!Town.Triangles.IsEmpty())
		{
			TArray<FVector> Up;
			Up.Init(FVector::UpVector, Town.Points.Num());
			Mesh->CreateMeshSection(0, Town.Points, Town.Triangles, Up, Town.Off, Town.High, Town.Luck, Town.Kind, Town.Colours, {}, false);
			Mesh->SetMaterial(0, Material);
		}
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	const std::shared_ptr<const impact::Relief> Floor = UImpactOcean::Relief();
	if (bOn && People && Floor && !Making.IsValid() && (!LaidAt || !LaidAt->Equals(Place, 1e-4)))
	{
		constexpr double Around = 1500;
		const double Lives = People->within(Place.X, Place.Y, Around) / (UE_DOUBLE_PI * Around * Around / 1e6);
		const bool bSea = Floor->at(Place.X, Place.Y).heightM < 0 && Lives < 20;
		Asked = Place;
		Making = FImpactWork::Start([Lives = bSea ? 0 : Lives, Wooded = bSea ? 0 : WoodedAt(Place), Latitude = Place.X, Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(Place.X * 1e3)), GetTypeHash(FMath::RoundToInt32(Place.Y * 1e3)))] {
			return Lay(Lives, Wooded, Latitude, Seed);
		});
	}
	Mesh->SetVisibility(bOn && LaidAt && LaidAt->Equals(Place, 1e-4));
	if (!Mesh->IsVisible())
		return;

	const FVector East = FVector::CrossProduct(Out, FMath::Abs(Out.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal(), North = FVector::CrossProduct(Out, East);
	const FMatrix Axes(East, North, Out, FVector::ZeroVector);
	Mesh->SetWorldLocationAndRotation((Out * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM)) * 100, Axes.Rotator());
	const auto Level = [&](const FVector& V) { return FVector2D(FVector::DotProduct(V, East), FVector::DotProduct(V, North)).GetSafeNormal(); };
	const auto Set = [this](const TCHAR* Name, double X, double Y, double Z, double W) { Material->SetVectorParameterValue(Name, FLinearColor(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z), static_cast<float>(W))); };
	const FVector2D Way = Level(Fate.Way), To = Level(Toward);
	Set(TEXT("AxisX"), East.X, East.Y, East.Z, 0);
	Set(TEXT("AxisY"), North.X, North.Y, North.Z, 0);
	Set(TEXT("AxisZ"), Out.X, Out.Y, Out.Z, 0);
	Set(TEXT("Blow"), Way.X, Way.Y, Fate.Seconds, Way.IsZero() ? 0 : 1 / FMath::Max(Fate.SpeedMps, 1.0));
	Set(TEXT("Fall"), Fate.Down, Fate.Felled, Fate.Swept, Fate.Burnt);
	Set(TEXT("Load"), Fate.Cover, Fate.Roofs, Fate.SwayM, Fate.SwayHertz);
	Set(TEXT("Clock"), Fate.Clock, Fate.Spread, 0, 0);
	Set(TEXT("Fire"), To.X, To.Y, 0, 0);
	Set(TEXT("Shine"), Fate.Light.X, Fate.Light.Y, Fate.Light.Z, 0);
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
		Fate.Down = impact::housesDown(Pa), Fate.Felled = impact::treesDown(Mps);
		Fate.Seconds = Time - Seconds, Fate.Way = Going;
		// A shock goes faster than sound, by how much stronger it is: Glasstone & Dolan (1977), Eq. 3.55.1.
		Fate.SpeedMps = 340 * FMath::Sqrt(1 + 6 * Pa / (7 * 101325));
		Fate.Swept = FMath::SmoothStep(60e3, 200e3, Pa); // our own
	};
	const auto Flash = [&](double Seconds, double Jm2, double Lasts, double Burns) {
		if (Lasts <= 0 || Time < Seconds)
			return;
		const double T = (Time - Seconds) / Lasts, Suns = FMath::Min(Jm2 / Lasts / 1000, 60.0) * FMath::Exp(-1.6 * T);
		Fate.Light = FVector(1, 0.86, 0.66) * Suns;
		Fate.Burnt = FMath::SmoothStep(0.5, 1.5, Jm2 / Burns) * FMath::Min(1.0, T);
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
		if (H.heatFrom >= 0) // leaves and thin wood catch fire at about 10 cal/cm2
			Flash(H.heatSeconds, H.heat.exposureJm2, H.heat.seconds, 4.2e5);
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
				Fate.Down = Fate.Felled = Fate.Swept = 1, Fate.Seconds = Time - O.buriedSeconds, Fate.Way = Away;
		}
		else if (!IsFluid())
		{
			Hit(E.blastArrivalSeconds, E.overpressurePa, E.windMps, Away);
			const impact::Summary& S = Simulation->summary();
			if (S.fireballRadiusM > 0)
				Flash(S.fireballPeakSeconds, E.thermalExposureJm2.best, S.irradiationSeconds, ObserverM < Simulation->frameAt(Time).ignitionRadiusM ? 1 : 1e30);
			if (E.ejectaThicknessM > 0 && Time > E.ejectaArrivalSeconds)
				Buried(E.ejectaThicknessM * 1600); // the density in Eq. 33 of Rumpf et al. (2017)
			if (E.insideCrater && Time > 0)
				Fate.Down = Fate.Felled = Fate.Swept = 1, Fate.Seconds = Time;
		}
		if (Country > Fate.Down && !E.insideCrater)
			Fate.Down = Country, Fate.Seconds = Time - E.seismicArrivalSeconds, Fate.Way = FVector::ZeroVector, Fate.Spread = 20;
	}
	else if (IsQuake())
	{
		const impact::QuakeHere& H = QuakeAtHome();
		const impact::Swing Sway = SwingAtHome();
		Fate.Down = Country, Fate.Seconds = Time - H.strongSeconds, Fate.Spread = FMath::Max(H.endSeconds - H.strongSeconds, 5.0);
		Fate.SwayM = bPlaying ? Sway.metres : 0, Fate.SwayHertz = Sway.hertz;
	}
	else if (const impact::VolcanoHere* H = IsVolcano() ? VolcanoAtHome() : nullptr; H && Mountain.Known())
	{
		const impact::Volcano& V = *Mountain.Known()->Volcano;
		const double Since = Time - 0.7 * Mountain.Known()->ClimbSeconds;
		if (Since > 0)
			Buried(V.ash.kgPerM2(Place.X, Place.Y, Since).best);
		if (H->flows) // as far as they are drawn on the ground from above
			Fate.Down = Fate.Felled = Fate.Burnt = 1, Fate.Swept = 0.7, Fate.Way = Away, Fate.Seconds = Since - 0.5 * V.eruption.scenario().hours * 3600 * FMath::Square(H->distanceM / FMath::Max(V.flowsM(), 1.0)), Fate.SpeedMps = 30;
		if (H->flows && Fate.Seconds < 0)
			Fate.Burnt = 0;
	}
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
		StruckBy = Bombs.Version(), StruckAt = Place, StruckHere = Bombs.Strike().at(Place.X, Place.Y);
	return StruckHere;
}

void AImpactScene::UpdateHouses()
{
	const FVector Out = ObserverOut();
	const bool bOn = bLookFromHome && bShowHouses && Setup == ESetup::None;
	Houses->Show(bOn, ObserverPlace(), Out, FVector::VectorPlaneProject(FVector::UpVector - Out, Out).GetSafeNormal(), bOn ? HousesAtHome() : UImpactHouses::FFate());
}
