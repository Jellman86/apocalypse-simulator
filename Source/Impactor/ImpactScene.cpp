#include "ImpactScene.h"

#include "ImpactCore/Report.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Algo/Reverse.h"
#include "Math/RandomStream.h"

namespace
{
constexpr double Cm = 100.0;
constexpr int32 InnerRings = 200;
constexpr int32 OuterRings = 110;
constexpr int32 GlobeRings = 80;
constexpr int32 Segments = 160;
constexpr int32 RockRows = 129;
constexpr int32 RockColumns = 257;
constexpr int32 TrailPoints = 200;
constexpr int32 CurtainRings = 72;
constexpr int32 CurtainSegments = 96;

// A point above the curved ground, where Distance is measured along the surface.
FVector OnGlobe(double DistanceM, double HeightM, double Cosine, double Sine)
{
	const double Angle = DistanceM / impact::kEarthRadiusM;
	const double Radius = impact::kEarthRadiusM + HeightM;
	const double Out = Radius * FMath::Sin(Angle);
	const double Half = FMath::Sin(Angle / 2);
	// Same as Radius * cos(Angle) - EarthRadius, without losing precision near the origin.
	const double Up = HeightM - 2 * Radius * Half * Half;
	return FVector(Out * Cosine, Out * Sine, Up) * Cm;
}

void GridTriangles(int32 Rows, int32 Columns, TArray<int32>& Out)
{
	Out.Reset((Rows - 1) * (Columns - 1) * 6);
	for (int32 Row = 0; Row + 1 < Rows; ++Row)
		for (int32 Column = 0; Column + 1 < Columns; ++Column)
		{
			const int32 A = Row * Columns + Column;
			const int32 B = A + Columns;
			Out.Append({A, A + 1, B, A + 1, B + 1, B});
		}
}

void SetSphere(UProceduralMeshComponent* Mesh, const FVector& CentreM, const FVector& RadiusM)
{
	const bool bVisible = RadiusM.GetMin() > 0.01;
	Mesh->SetVisibility(bVisible);
	if (bVisible)
	{
		Mesh->SetWorldLocation(CentreM * Cm);
		Mesh->SetWorldScale3D(RadiusM * Cm);
	}
}
// A closed surface around the origin, given its shape as a function of direction.
void BuildBall(UProceduralMeshComponent* Mesh, TFunctionRef<FVector(const FVector&)> Shape)
{
	TArray<FVector> Points, Normals;
	for (int32 Row = 0; Row < RockRows; ++Row)
		for (int32 Column = 0; Column < RockColumns; ++Column)
		{
			const double Down = UE_DOUBLE_PI * FMath::Clamp(static_cast<double>(Row) / (RockRows - 1), 1e-4, 1 - 1e-4);
			const double Around = UE_DOUBLE_TWO_PI * (Column % (RockColumns - 1)) / (RockColumns - 1);
			const FVector D(FMath::Sin(Down) * FMath::Cos(Around), FMath::Sin(Down) * FMath::Sin(Around), FMath::Cos(Down));
			const FVector East(-FMath::Sin(Around), FMath::Cos(Around), 0);
			const FVector South = FVector::CrossProduct(East, D);
			const double Step = 0.012;
			const FVector Tilt = FVector::CrossProduct(Shape((D + East * Step).GetSafeNormal()) - Shape((D - East * Step).GetSafeNormal()),
				Shape((D + South * Step).GetSafeNormal()) - Shape((D - South * Step).GetSafeNormal())).GetSafeNormal();
			Points.Add(Shape(D));
			Normals.Add(FVector::DotProduct(Tilt, D) < 0 ? -Tilt : Tilt);
		}
	TArray<int32> Triangles;
	GridTriangles(RockRows, RockColumns, Triangles);
	Algo::Reverse(Triangles); // rows run downwards here, so flip the faces outwards
	Mesh->CreateMeshSection(0, Points, Triangles, Normals, {}, {}, {}, false);
}
} // namespace

AImpactScene::AImpactScene()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	const auto MakeProcedural = [this](const TCHAR* Name, bool bShadow) {
		UProceduralMeshComponent* Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(bShadow);
		return Mesh;
	};
	Ground = MakeProcedural(TEXT("Ground"), true);
	Trail = MakeProcedural(TEXT("Trail"), false);
	Curtain = MakeProcedural(TEXT("Curtain"), false);

	Rock = MakeProcedural(TEXT("Rock"), true);
	Stars = MakeProcedural(TEXT("Stars"), false);
	Glow = MakeProcedural(TEXT("Glow"), false);
	Fireball = MakeProcedural(TEXT("Fireball"), false);
	Blast = MakeProcedural(TEXT("Blast"), false);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetRelativeRotation(FRotator(-28, 20, 0));
	Sun->Intensity = 5;
	Sun->bAtmosphereSunLight = true;
	Sun->DynamicShadowCascades = 3;

	USkyAtmosphereComponent* Sky = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->BottomRadius = impact::kEarthRadiusM / 1000;
	Sky->AerialPespectiveViewDistanceScale = 0.25f; // less haze, so distant damage stays readable

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->bRealTimeCapture = true;
	SkyLight->Intensity = 1;

	UPostProcessComponent* Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
	Post->Settings.bOverride_BloomIntensity = true;
	Post->Settings.BloomIntensity = 0.8f;
	Post->Settings.bOverride_VignetteIntensity = true;
	Post->Settings.VignetteIntensity = 0.2f;
}

void AImpactScene::BeginPlay()
{
	Super::BeginPlay();

	const auto Instance = [this](const TCHAR* Path) {
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Parent)
			UE_LOG(LogTemp, Error, TEXT("Missing %s. Run ./Setup.command to generate the materials."), Path);
		return UMaterialInstanceDynamic::Create(Parent, this);
	};
	const TCHAR* GlowPath = TEXT("/Game/Materials/M_Glow.M_Glow");
	GroundMaterial = Instance(TEXT("/Game/Materials/M_Ground.M_Ground"));
	GlowMaterial = Instance(GlowPath);
	FireballMaterial = Instance(GlowPath);
	BlastMaterial = Instance(GlowPath);
	BlastMaterial->SetScalarParameterValue(TEXT("Rim"), 1);
	for (UProceduralMeshComponent* Ball : {Stars.Get(), Glow.Get(), Fireball.Get(), Blast.Get()})
		BuildBall(Ball, [](const FVector& D) { return D; });
	Glow->SetMaterial(0, GlowMaterial);
	Fireball->SetMaterial(0, FireballMaterial);
	Blast->SetMaterial(0, BlastMaterial);
	StarMaterial = Instance(TEXT("/Game/Materials/M_Stars.M_Stars"));
	Stars->SetMaterial(0, StarMaterial);
	DustMaterial = Instance(TEXT("/Game/Materials/M_Dust.M_Dust"));
	BuildRock();
	Rock->SetMaterial(0, Instance(TEXT("/Game/Materials/M_Rock.M_Rock")));

	// Fixed topology; only positions change after this.
	const auto MakeGrid = [](UProceduralMeshComponent* Mesh, int32 Rows, int32 Columns, UMaterialInterface* Material) {
		TArray<int32> Triangles;
		GridTriangles(Rows, Columns, Triangles);
		TArray<FVector> Zero;
		Zero.Init(FVector::ZeroVector, Rows * Columns);
		TArray<FVector> Up;
		Up.Init(FVector::UpVector, Rows * Columns);
		TArray<FColor> Clear;
		Clear.Init(FColor(0, 0, 0, 0), Rows * Columns);
		Mesh->CreateMeshSection(0, Zero, Triangles, Up, {}, Clear, {}, false);
		Mesh->SetMaterial(0, Material);
	};
	MakeGrid(Ground, InnerRings + OuterRings + GlobeRings, Segments + 1, GroundMaterial);
	UMaterialInstanceDynamic* TrailMaterial = Instance(GlowPath);
	TrailMaterial->SetScalarParameterValue(TEXT("Ribbon"), 1);
	MakeGrid(Trail, TrailPoints, 2, TrailMaterial);
	MakeGrid(Curtain, CurtainRings, CurtainSegments + 1, DustMaterial);

	LoadPreset(impact::presets()[2]);
}

// A lumpy, cratered sphere of radius 1 cm, scaled to size when drawn.
void AImpactScene::BuildRock()
{
	struct FPit
	{
		FVector At;
		double Size;
	};
	FRandomStream Random(7);
	TArray<FPit> Pits;
	for (int32 i = 0; i < 90; ++i)
		Pits.Add({FVector(Random.GetUnitVector()), 0.05 + 0.34 * FMath::Pow(Random.FRand(), 3.0)});
	const auto Shape = [&Pits](const FVector& D) {
		double R = 1;
		for (int32 Octave = 0; Octave < 5; ++Octave)
			R += 0.16 * FMath::Pow(0.5, Octave) * FMath::PerlinNoise3D(D * 1.4 * FMath::Pow(2.0, Octave) + FVector(11.3));
		for (const FPit& Pit : Pits)
		{
			const double X = FVector::Distance(D, Pit.At) / Pit.Size;
			if (X < 1.6)
				R += Pit.Size * (X < 1 ? 0.24 * (X * X - 1) + 0.05 : 0.05 * FMath::Square((1.6 - X) / 0.6));
		}
		return D * FVector(1.06, 0.97, 0.93) * R;
	};
	BuildBall(Rock, Shape);
}

void AImpactScene::LoadPreset(const impact::Preset& Preset)
{
	LatitudeDeg = Preset.latitudeDeg;
	LongitudeDeg = Preset.longitudeDeg;
	HeadingDeg = 90;
	SetScenario(Preset.scenario, true);
}

void AImpactScene::EndEdit()
{
	bEditing = false;
	if (!bEdited)
		return;
	bEdited = false;
	OnEditFinished.Broadcast();
}

void AImpactScene::SetObserver(double Metres)
{
	const bool bAtEnd = Time >= EndTime() - 0.01;
	ObserverM = Metres;
	SetTime(bAtEnd ? EndTime() : Time);
}

// Rows are Earth's axes for the scene's X, Y and Z at ground zero: the way the asteroid travels, 90 degrees to
// the right of that, and up. The scene is left-handed, so travelling east puts south on the right.
FMatrix AImpactScene::EarthAxes() const
{
	const double Lat = FMath::DegreesToRadians(LatitudeDeg), Lon = FMath::DegreesToRadians(LongitudeDeg);
	const double Turn = FMath::DegreesToRadians(HeadingDeg);
	const FVector East(-FMath::Sin(Lon), FMath::Cos(Lon), 0);
	const FVector North(-FMath::Sin(Lat) * FMath::Cos(Lon), -FMath::Sin(Lat) * FMath::Sin(Lon), FMath::Cos(Lat));
	const FVector Up(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
	return FMatrix(North * FMath::Cos(Turn) + East * FMath::Sin(Turn), East * FMath::Cos(Turn) - North * FMath::Sin(Turn), Up, FVector::ZeroVector);
}

FVector AImpactScene::ToEarth(const FVector& SceneDirection) const { return EarthAxes().TransformVector(SceneDirection); }
FVector AImpactScene::FromEarth(const FVector& EarthDirection) const { return EarthAxes().GetTransposed().TransformVector(EarthDirection); }

double AImpactScene::FindPlace(const FVector& EyeM, const FVector& Ray, double& Latitude, double& Longitude) const
{
	const FVector Eye = EyeM + FVector(0, 0, impact::kEarthRadiusM);
	const double Along = -FVector::DotProduct(Eye, Ray);
	const double Inside = Along * Along - Eye.SizeSquared() + FMath::Square(impact::kEarthRadiusM);
	const double Distance = Inside < 0 ? -1 : Along - FMath::Sqrt(Inside);
	if (Distance < 0)
		return -1;
	const FVector Earth = ToEarth((Eye + Ray * Distance).GetSafeNormal());
	Latitude = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Earth.Z, -1.0, 1.0)));
	Longitude = FMath::RadiansToDegrees(FMath::Atan2(Earth.Y, Earth.X));
	return Distance;
}

void AImpactScene::SetScenario(const impact::Scenario& NewScenario, bool bRestart)
{
	if (!impact::validate(NewScenario).empty())
		return;
	const bool bAtEnd = Simulation && Time >= EndTime() - 0.01;
	const bool bUsualRate = Simulation && Rate == SuggestedRate();
	Scenario = NewScenario;
	Simulation = MakeUnique<impact::Simulation>(Scenario);
	const impact::Summary& S = Simulation->summary();

	PeakDeposition = 1;
	for (const impact::EntryPoint& Point : Simulation->entry())
		PeakDeposition = FMath::Max(PeakDeposition, Point.depositionJPerM);

	// Fine, even rings across the crater, then logarithmic spacing, then even rings round to the antipode.
	const double Inner = FMath::Max(S.craterDiameterM.best * 1.1, 100.0);
	const double Outer = FMath::Max(Inner * 1.3, impact::kEarthRadiusM * 0.12);
	RingM.resize(InnerRings + OuterRings + GlobeRings);
	for (int32 i = 0; i < GlobeRings; ++i)
		RingM[InnerRings + OuterRings + i] = FMath::Lerp(Outer, impact::kEarthRadiusM * UE_DOUBLE_PI, (i + 1.0) / GlobeRings);
	for (int32 i = 0; i < InnerRings; ++i)
		RingM[i] = Inner * i / (InnerRings - 1);
	for (int32 i = 0; i < OuterRings; ++i)
		RingM[InnerRings + i] = Inner * FMath::Pow(Outer / Inner, (i + 1.0) / OuterRings);

	bGroundDirty = true;
	if (bRestart || bUsualRate)
		Rate = SuggestedRate();
	if (bRestart)
		Restart();
	else
		SetTime(bAtEnd ? EndTime() : Time);

	bEdited = true;
	OnScenarioChanged.Broadcast();
	if (!bEditing)
		EndEdit();
}

// The slowest speed that still shows the whole event in under a minute or so.
double AImpactScene::SuggestedRate() const
{
	const impact::Summary& S = Simulation->summary();
	const double Span = S.outcome == impact::Outcome::Airburst ? Simulation->blastArrival(0) : S.settledSeconds;
	return Span > 1200 ? 60 : Span > 300 ? 10 : Span > 90 ? 5 : 1;
}

double AImpactScene::StartTime() const
{
	// Give very large bodies room to approach before they touch the ground.
	const impact::EntryPoint& First = Simulation->entry().front();
	const double Extra = FMath::Max(0.0, Scenario.diameterM * 5 - First.altitudeM);
	return First.timeSeconds - Extra / (First.speedMps * FMath::Sin(FMath::DegreesToRadians(Scenario.angleDeg)));
}

double AImpactScene::SurfaceContactTime() const
{
	const double Sink = Simulation->summary().finalSpeedMps * FMath::Sin(FMath::DegreesToRadians(Scenario.angleDeg));
	return -0.5 * Scenario.diameterM / Sink;
}

double AImpactScene::EndTime() const
{
	const impact::Summary& S = Simulation->summary();
	const double Seen = FMath::Max(S.settledSeconds * 1.2, Simulation->blastArrival(ObserverM) * 1.1);
	return FMath::Clamp(Seen, 60.0, 4 * 3600.0);
}

void AImpactScene::SetTime(double Seconds)
{
	Time = FMath::Clamp(Seconds, StartTime(), EndTime());
}

void AImpactScene::Restart()
{
	Time = StartTime();
	bPlaying = true;
}

double AImpactScene::SuggestedDistance() const
{
	const impact::Summary& S = Simulation->summary();
	const impact::Frame Frame = Simulation->frameAt(Time);
	const double Falling = Time < 0 ? 2.6 * FMath::Max(Frame.impactor.altitudeM, Frame.impactor.downrangeM * 0.7) : 0;
	if (S.outcome == impact::Outcome::Airburst)
		return FMath::Max(S.burstAltitudeM * 3.2, Falling);
	const double Crater = FMath::Max(S.craterDiameterM.best * 2.4, 200.0);
	if (Time < 0)
		return FMath::Max(Crater * 2, Falling);
	return FMath::Max(Crater, FireballDrawnM(Frame) * 4 * Frame.fireballHeat);
}

FVector AImpactScene::SuggestedTarget() const
{
	const impact::Summary& S = Simulation->summary();
	const impact::EntryPoint P = Simulation->frameAt(Time).impactor;
	if (S.outcome == impact::Outcome::Airburst)
		return FVector(Time < 0 ? -P.downrangeM * 0.5 : 0, 0, FMath::Max(S.burstAltitudeM, P.altitudeM) * 0.5);
	return Time < 0 ? FVector(-P.downrangeM * 0.5, 0, P.altitudeM * 0.5) : FVector::ZeroVector;
}

double AImpactScene::FireballDrawnM(const impact::Frame& Frame) const
{
	return bShowFireball && Frame.fireballRadiusM < 0.25 * impact::kEarthRadiusM ? Frame.fireballRadiusM : 0;
}

void AImpactScene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bPlaying)
	{
		SetTime(Time + DeltaSeconds * Rate);
		if (Time >= EndTime())
			bPlaying = false;
	}

	FVector Eye(0, -1e6, 1e6);
	FRotator Look;
	if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
		Player->GetPlayerViewPoint(Eye, Look);
	const double ViewM = Eye.Size() / Cm;
	// Sky light has no business reaching the night side, so fade it as the view leaves the atmosphere.
	const double AltitudeM = (Eye / Cm + FVector(0, 0, impact::kEarthRadiusM)).Size() - impact::kEarthRadiusM;
	const double Space = FMath::SmoothStep(40000.0, 900000.0, AltitudeM);
	SkyLight->SetIntensity(static_cast<float>(FMath::Lerp(1.0, 0.03, Space)));
	StarMaterial->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(FMath::SmoothStep(60000.0, 250000.0, AltitudeM)));
	SetSphere(Stars, Eye / Cm, FVector(2e8));
	Sun->SetRelativeRotation(bPicking && Space >= 1 ? Look : FRotator(-28, 20, 0));
	const impact::Frame Frame = Simulation->frameAt(Time);

	Sun->SetDynamicShadowDistanceMovableLight(FMath::Min(ViewM * 3, 2e6) * Cm);

	const double Settled = Simulation->summary().settledSeconds;
	const double Shown = FMath::Clamp(Time, 0.0, Settled);
	if (bGroundDirty || Shown != GroundTime)
	{
		GroundTime = Shown;
		bGroundDirty = false;
		UpdateGround();
	}
	UpdateTrail(Frame, Eye, ViewM);
	UpdateCurtain();
	UpdateSpheres(Frame, Eye, ViewM);
	UpdateMaterials(Frame);
}

void AImpactScene::UpdateGround()
{
	const int32 Rows = static_cast<int32>(RingM.size());
	const int32 Columns = Segments + 1;
	const double Step = FMath::Max(0.5, 0.002 * RingM[InnerRings - 1]);
	std::vector<double> Before, After;
	for (const double R : RingM)
	{
		Before.push_back(FMath::Max(0.0, R - Step));
		After.push_back(R + Step);
	}
	const std::vector<double> Heights = Simulation->groundProfile(RingM, GroundTime);
	const std::vector<double> Low = Simulation->groundProfile(Before, GroundTime);
	const std::vector<double> High = Simulation->groundProfile(After, GroundTime);

	static const TArray<FVector2D> Compass = [] {
		TArray<FVector2D> Out;
		for (int32 i = 0; i <= Segments; ++i)
			Out.Add(FVector2D(FMath::Cos(UE_DOUBLE_TWO_PI * (i % Segments) / Segments), FMath::Sin(UE_DOUBLE_TWO_PI * (i % Segments) / Segments)));
		return Out;
	}();
	GroundPoints.SetNumUninitialized(Rows * Columns);
	GroundNormals.SetNumUninitialized(Rows * Columns);
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const double Lean = RingM[Row] / impact::kEarthRadiusM - FMath::Atan((High[Row] - Low[Row]) / (After[Row] - Before[Row]));
		const double Out = Row == 0 ? 0 : FMath::Sin(Lean);
		const double Up = Row == 0 ? 1 : FMath::Cos(Lean);
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const FVector2D& C = Compass[Column];
			GroundPoints[Row * Columns + Column] = OnGlobe(RingM[Row], Heights[Row], C.X, C.Y);
			GroundNormals[Row * Columns + Column] = FVector(Out * C.X, Out * C.Y, Up);
		}
	}
	Ground->UpdateMeshSection(0, GroundPoints, GroundNormals, {}, {}, {});
}

void AImpactScene::UpdateTrail(const impact::Frame& Frame, const FVector& Eye, double ViewM)
{
	const std::vector<impact::EntryPoint>& Entry = Simulation->entry();
	const double Now = FMath::Min(Time, 0.0);
	TArray<FVector> Points;
	TArray<FColor> Colours;
	Points.Reserve(TrailPoints * 2);
	Colours.Reserve(TrailPoints * 2);
	const FVector Along = FVector(Frame.impactor.downrangeM, 0, -Frame.impactor.altitudeM).GetSafeNormal();
	const FVector Path = Along.IsNearlyZero() ? FVector(FMath::Cos(FMath::DegreesToRadians(Scenario.angleDeg)), 0, -FMath::Sin(FMath::DegreesToRadians(Scenario.angleDeg))) : Along;
	for (int32 i = 0; i < TrailPoints; ++i)
	{
		const double At = Entry.front().timeSeconds * (1 - static_cast<double>(i) / (TrailPoints - 1));
		const impact::EntryPoint P = Simulation->frameAt(FMath::Min(At, Now)).impactor;
		const FVector Centre = FVector(-P.downrangeM, 0, P.altitudeM) * Cm;
		const double Heat = FMath::Pow(P.depositionJPerM / PeakDeposition, 0.35);
		const double Half = FMath::Max(P.widthM * 0.5, ViewM * 0.0022 * (0.3 + 0.7 * Heat));
		const FVector Side = FVector::CrossProduct(Path, Eye - Centre).GetSafeNormal() * Half * Cm;
		const uint8 Alpha = static_cast<uint8>(255 * FMath::Clamp(Heat, 0.0, 1.0));
		Points.Append({Centre - Side, Centre + Side});
		Colours.Append({FColor(255, 170, 90, Alpha), FColor(255, 170, 90, Alpha)});
	}
	Trail->UpdateMeshSection(0, Points, {}, {}, Colours, {});
}

void AImpactScene::UpdateCurtain()
{
	const std::vector<impact::Debris> Sheet = bShowDebris ? Simulation->debrisAt(Time) : std::vector<impact::Debris>();
	Curtain->SetVisibility(Sheet.size() >= 2);
	if (Sheet.size() < 2)
		return;
	TArray<FVector> Points;
	TArray<FColor> Colours;
	Points.Reserve(CurtainRings * (CurtainSegments + 1));
	Colours.Reserve(CurtainRings * (CurtainSegments + 1));
	for (int32 Row = 0; Row < CurtainRings; ++Row)
	{
		// The mesh has a fixed number of rings, so any that are not needed collapse onto the last one.
		const impact::Debris& D = Sheet[FMath::Min<size_t>(Row, Sheet.size() - 1)];
		const impact::Colour Hot = impact::glowColour(D.temperatureK);
		const auto Byte = [](double V) { return static_cast<uint8>(255 * FMath::Clamp(V, 0.0, 1.0)); };
		const FColor Colour(Byte(Hot.r), Byte(Hot.g), Byte(Hot.b), Byte(D.opacity));
		for (int32 Column = 0; Column <= CurtainSegments; ++Column)
		{
			const double Around = UE_DOUBLE_TWO_PI * Column / CurtainSegments;
			Points.Add(OnGlobe(D.distanceM, D.heightM, FMath::Cos(Around), FMath::Sin(Around)));
			Colours.Add(Colour);
		}
	}
	Curtain->UpdateMeshSection(0, Points, {}, {}, Colours, {});
}

void AImpactScene::UpdateSpheres(const impact::Frame& Frame, const FVector& Eye, double ViewM)
{
	const impact::Summary& S = Simulation->summary();
	const impact::EntryPoint& P = Frame.impactor;
	FVector Head(-P.downrangeM, 0, P.altitudeM);
	const bool bAirburst = S.outcome == impact::Outcome::Airburst;

	// After first contact the asteroid ploughs on at its impact speed until it is buried.
	const double Lean = FMath::DegreesToRadians(Scenario.angleDeg);
	if (Time > 0 && !bAirburst)
		Head += FVector(FMath::Cos(Lean), 0, -FMath::Sin(Lean)) * S.finalSpeedMps * Time;
	const double Hidden = Time < (bAirburst ? 0 : -SurfaceContactTime()) ? 1 : 0;
	Rock->SetVisibility(Hidden > 0);
	Rock->SetWorldLocationAndRotation(Head * Cm, FRotator(Time * 0.4, 35, 20));
	Rock->SetWorldScale3D(FVector(P.widthM * 0.5 * Cm));
	const double Heat = FMath::Pow(P.depositionJPerM / PeakDeposition, 0.35);
	// A marker for bodies too small to see, as bright as the energy being released. The model does not
	// calculate this for bodies of 1 km or more, so they get none.
	const bool bMark = Time < 0 && P.depositionJPerM > 0;
	SetSphere(Glow, Head, FVector(bMark ? FMath::Max(P.widthM, ViewM * 0.008 * (0.35 + 0.65 * Heat)) : 0));
	GlowMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, 0.62f, 0.3f) * static_cast<float>(2 + 14 * Heat));

	// Eqs. 32-35: a 3000 K ball that fades as its heat is spent.
	SetSphere(Fireball, FVector::ZeroVector, FVector(Frame.fireballHeat > 0 ? FireballDrawnM(Frame) : 0));
	const impact::Colour Hot = impact::glowColour(3000);
	FireballMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(Hot.r, Hot.g, Hot.b) * static_cast<float>(1.6 * Frame.fireballHeat));

	// A sphere that meets the ground at the blast front. It shows how strongly the shock compresses the air
	// and thins out with the atmosphere above it.
	double Reach = 2 * impact::kEarthRadiusM * FMath::Sin(Frame.blastRadiusM / impact::kEarthRadiusM / 2);
	if (bAirburst)
		Reach = Time > 0 ? S.burstAltitudeM * Time / Simulation->blastArrival(0) : 0;
	SetSphere(Blast, FVector(0, 0, S.burstAltitudeM), FVector(bShowBlast ? Reach : 0));
	BlastMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.78f, 1) * static_cast<float>(2 * (Frame.shockCompression - 1) / 5));
}

void AImpactScene::UpdateMaterials(const impact::Frame& Frame)
{
	const impact::Summary& S = Simulation->summary();
	const auto Metres = [](double V) { return static_cast<float>(V); };
	GroundMaterial->SetVectorParameterValue(TEXT("Fronts"),
		FLinearColor(Metres(Frame.blastRadiusM), Metres(Frame.seismicRadiusM), Metres(ObserverM), Metres(S.transientDiameterM.best)));
	// Damage zones appear as the blast passes.
	const auto Zone = [&](double Pascals) { return bShowDamage ? Metres(FMath::Min(Simulation->radiusOfOverpressure(Pascals), Frame.blastRadiusM)) : 0.f; };
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"),
		FLinearColor(Zone(26800), Zone(impact::kWindowBreakPa), bShowDamage ? Metres(Frame.ignitionRadiusM) : 0.f, bShowClouds && !bPicking ? 1.f : 0.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Look"), FLinearColor(Scenario.waterDepthM > 0 ? 1.f : 0.f, Metres(Frame.ejectaRadiusM), 0, 0));
	const double Opening = S.excavationSeconds > 0 ? FMath::Pow(FMath::Clamp(Time / S.excavationSeconds, 0.0, 1.0), 0.36) : 0;
	const impact::Colour Hot = impact::glowColour(Frame.meltTemperatureK);
	GroundMaterial->SetVectorParameterValue(TEXT("Melt"), FLinearColor(Hot.r, Hot.g, Hot.b, Metres(S.transientDiameterM.best / 2 * Opening)));

	// For looking up the map. The material takes the scene's +X, -Y and +Z, which it calls East, North and Up
	// because that is what they are when the asteroid travels east.
	GroundMaterial->SetVectorParameterValue(TEXT("East"), FLinearColor(ToEarth(FVector(1, 0, 0))));
	GroundMaterial->SetVectorParameterValue(TEXT("North"), FLinearColor(ToEarth(FVector(0, -1, 0))));
	GroundMaterial->SetVectorParameterValue(TEXT("Up"), FLinearColor(ToEarth(FVector(0, 0, 1))));
}

FString AImpactScene::Export() const
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Exports") / FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M-%S")));
	std::vector<double> Distances = impact::logDistances(100, 1e7, 251);
	const auto Save = [&Folder](const TCHAR* Name, const std::string& Text) {
		return FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Text.c_str())), *(Folder / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	};
	const bool bSaved = Save(TEXT("summary.json"), impact::toJson(*Simulation, {ObserverM})) &&
						Save(TEXT("effects_by_distance.csv"), impact::effectsCsv(*Simulation, Distances)) &&
						Save(TEXT("entry.csv"), impact::entryCsv(*Simulation));
	return bSaved ? Folder : FString();
}
