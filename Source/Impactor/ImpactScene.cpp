#include "ImpactScene.h"

#include "ImpactBake.h"
#include "ImpactCloud.h"
#include "ImpactEars.h"
#include "ImpactFluid.h"
#include "ImpactHills.h"
#include "ImpactMap.h"
#include "ImpactBlast.h"
#include "ImpactOcean.h"
#include "ImpactOverlay.h"
#include "ImpactPace.h"
#include "ImpactPicture.h"
#include "ImpactText.h"
#include "ImpactTiles.h"
#include "ImpactWork.h"

#include "ImpactCore/People.h"
#include "ImpactCore/Report.h"
#include "ImpactCore/Splash.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Async/ParallelFor.h"
#include "ProceduralMeshComponent.h"
#include "Algo/Reverse.h"
#include "Engine/VolumeTexture.h"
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
// A closed surface around the origin, given its shape as a function of direction. Only one side of it is drawn.
void BuildBall(UProceduralMeshComponent* Mesh, TFunctionRef<FVector(const FVector&)> Shape, bool bFromInside = false)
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
	if (bFromInside)
		Algo::Reverse(Triangles);
	Mesh->CreateMeshSection(0, Points, Triangles, Normals, {}, {}, {}, false);
}

// Perfect balls, all of the same points. Some of them can be around the viewer and are seen from inside.
void BuildUnitSpheres(TConstArrayView<UProceduralMeshComponent*> Outside, TConstArrayView<UProceduralMeshComponent*> Inside)
{
	TArray<FVector> Points;
	Points.Reserve(RockRows * RockColumns);
	for (int32 Row = 0; Row < RockRows; ++Row)
	{
		const double Down = UE_DOUBLE_PI * FMath::Clamp(static_cast<double>(Row) / (RockRows - 1), 1e-4, 1 - 1e-4);
		for (int32 Column = 0; Column < RockColumns; ++Column)
		{
			const double Around = UE_DOUBLE_TWO_PI * (Column % (RockColumns - 1)) / (RockColumns - 1);
			Points.Add(FVector(FMath::Sin(Down) * FMath::Cos(Around), FMath::Sin(Down) * FMath::Sin(Around), FMath::Cos(Down)));
		}
	}
	TArray<int32> Triangles;
	GridTriangles(RockRows, RockColumns, Triangles);
	for (UProceduralMeshComponent* Mesh : Outside)
		Mesh->CreateMeshSection(0, Points, Triangles, Points, {}, {}, {}, false);
	Algo::Reverse(Triangles);
	for (UProceduralMeshComponent* Mesh : Inside)
		Mesh->CreateMeshSection(0, Points, Triangles, Points, {}, {}, {}, false);
}
} // namespace

// The observer's place is remembered on this computer, but not used or changed by the automated captures and checks.
static const TCHAR* HomeSection = TEXT("Impactor.Home");
static const TCHAR* PicturesSection = TEXT("Impactor.Pictures");
static bool IsAutomated() { return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")); }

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
	HomeGround = MakeProcedural(TEXT("HomeGround"), false);
	Wake = MakeProcedural(TEXT("Wake"), false);
	Trail = MakeProcedural(TEXT("Trail"), false);
	Curtain = MakeProcedural(TEXT("Curtain"), false);
	Clouds = {MakeProcedural(TEXT("NearClouds"), false), MakeProcedural(TEXT("FarClouds"), false)};
	Falling = MakeProcedural(TEXT("Falling"), false);

	Rock = MakeProcedural(TEXT("Rock"), true);
	Stars = MakeProcedural(TEXT("Stars"), false);
	Glow = MakeProcedural(TEXT("Glow"), false);
	Lights = MakeProcedural(TEXT("Lights"), false);
	Fireball = MakeProcedural(TEXT("Fireball"), false);
	Blast = MakeProcedural(TEXT("Blast"), false);
	Veil = MakeProcedural(TEXT("Veil"), false);
	Streaks = MakeProcedural(TEXT("Streaks"), false);
	Streaks->SetVisibility(false);
	Luna = MakeProcedural(TEXT("Luna"), false);
	Luna->SetVisibility(false);

	Fluid = CreateDefaultSubobject<UImpactFluid>(TEXT("Fluid"));
	Fluid->SetupAttachment(RootComponent);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->SetRelativeRotation(FRotator(-28, 20, 0));
	Sun->Intensity = 5;
	Sun->bAtmosphereSunLight = true;
	Sun->DynamicShadowCascades = 3;
	Sun->ForwardShadingPriority = 2; // what is see-through takes its light from one of them only

	// Unreal dims the Sun for the whole Earth by how low it stands over ground zero. Where the far side is in view as well, the
	// ground gets a light of its own that is not dimmed, and the Sun only lights the air. The colour is what is left of
	// sunlight below the air with the Sun halfway up.
	Daylight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Daylight"));
	Daylight->SetupAttachment(RootComponent);
	Daylight->SetVisibility(false);
	Daylight->bAtmosphereSunLight = false;
	Daylight->DynamicShadowCascades = 3;
	Daylight->ForwardShadingPriority = 1;
	Daylight->LightColor = FLinearColor(0.92f, 0.85f, 0.70f).ToFColorSRGB();

	Flare = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Flare"));
	Flare->SetupAttachment(RootComponent);
	Flare->SetVisibility(false);
	Flare->bAtmosphereSunLight = false;
	Flare->DynamicShadowCascades = 3;
	Flare->LightColor = FLinearColor(1, 0.93f, 0.82f).ToFColorSRGB();

	Blaze = CreateDefaultSubobject<UPointLightComponent>(TEXT("Blaze"));
	Blaze->SetupAttachment(RootComponent);
	Blaze->SetVisibility(false);
	Blaze->SetIntensityUnits(ELightUnits::Candelas);
	Blaze->SetCastShadows(false);

	Sky = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Sky"));
	Sky->SetupAttachment(RootComponent);
	Sky->BottomRadius = impact::kEarthRadiusM / 1000;
	Sky->TraceSampleCountScale = 6; // see DefaultEngine.ini
	Sky->AerialPespectiveViewDistanceScale = 0.25f; // less haze, so distant damage stays readable

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->bRealTimeCapture = true;
	SkyLight->Intensity = 1;
	SkyLight->bLowerHemisphereIsBlack = false; // it takes the scene's axes for up and down, and there is a planet below anyway

	Dust = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Dust"));
	Dust->SetupAttachment(RootComponent);
	Dust->SetVisibility(false);
	Dust->SetFogMaxOpacity(1);
	Dust->SetDirectionalInscatteringExponent(8.5f); // as wide as the glow around the Sun in M_Cloud
	Dust->SetDirectionalInscatteringStartDistance(0);
	Dust->SetSkyAtmosphereAmbientContributionColorScale(FLinearColor::Black); // its light is worked out in UpdateDust

	Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post"));
	Post->SetupAttachment(RootComponent);
	Post->bUnbound = true;
	Post->Settings.bOverride_BloomIntensity = true;
	Post->Settings.BloomIntensity = 0.8f;
	Post->Settings.bOverride_VignetteIntensity = true;
	Post->Settings.VignetteIntensity = 0.2f;
}

void AImpactScene::EndPlay(const EEndPlayReason::Type Reason)
{
	Super::EndPlay(Reason);
	Bombs.Stop();
	Swarm.Stop();
	Fault.Stop();
	Mountain.Stop();
	if (SkyTask)
		SkyTask->stop = true;
	Haze.Stop();
	Wanderer.Stop();
	Dimmer.Stop();
	Orbiter.Stop();
	Brake.Stop();
	Shock->Stop();
	Cloud->Stop();
	Ocean->Stop();
	Fluid->Stop();
	FImpactWork::Close();
}

void AImpactScene::BeginPlay()
{
	Super::BeginPlay();
	FImpactWork::Open();
	ImpactBake::Init();
	FImpactTiles::Trim();
	FImpactPlaces::Load();
	UImpactOcean::Load();
	FImpactQuake::Load();
	FImpactStar::Load();
	FImpactVolcano::Load();
	Imagery = NewObject<UImpactImagery>(this);
	Hills = NewObject<UImpactHills>(this);
	Ocean = NewObject<UImpactOcean>(this);
	Shock = NewObject<UImpactBlast>(this);
	Overlay = NewObject<UImpactOverlay>(this);
	Cloud = NewObject<UImpactCloud>(this);
	Cloud->Build(*this);
	Houses = NewObject<UImpactHouses>(this);
	Houses->Build(*this, TEXT("Houses"));
	City = NewObject<UImpactHouses>(this);
	City->Build(*this, TEXT("City"));
	Ears = NewObject<UImpactEars>(this);
	Ears->RegisterComponent();

	const auto Instance = [this](const TCHAR* Path) {
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Parent)
			UE_LOG(LogTemp, Error, TEXT("Missing %s. Run Tools/unreal.sh materials."), Path);
		return UMaterialInstanceDynamic::Create(Parent, this);
	};
	const TCHAR* GlowPath = TEXT("/Game/Materials/M_Glow.M_Glow");
	GroundMaterial = Instance(TEXT("/Game/Materials/M_Ground.M_Ground"));
	GlowMaterial = Instance(GlowPath);
	GlowMaterial->SetScalarParameterValue(TEXT("Glare"), 1);
	FireballMaterial = Instance(GlowPath);
	BlastMaterial = Instance(GlowPath);
	BlastMaterial->SetScalarParameterValue(TEXT("Rim"), 1);
	BuildUnitSpheres({Glow.Get(), Fireball.Get(), Luna.Get()}, {Stars.Get(), Blast.Get(), Lights.Get(), Streaks.Get(), Clouds[0].Get(), Clouds[1].Get()});
	Glow->SetMaterial(0, GlowMaterial);
	Fireball->SetMaterial(0, FireballMaterial);
	Blast->SetMaterial(0, BlastMaterial);
	StarMaterial = Instance(TEXT("/Game/Materials/M_Stars.M_Stars"));
	Stars->SetMaterial(0, StarMaterial);
	Stars->SetTranslucentSortPriority(-20); // everything else is in front of them
	MoonMaterial = Instance(TEXT("/Game/Materials/M_Moon.M_Moon"));
	Luna->SetMaterial(0, MoonMaterial);
	Luna->SetTranslucentSortPriority(-10);
	StreakMaterial = Instance(TEXT("/Game/Materials/M_Gale.M_Gale"));
	Streaks->SetMaterial(0, StreakMaterial);
	LightsMaterial = Instance(TEXT("/Game/Materials/M_Aurora.M_Aurora"));
	Lights->SetMaterial(0, LightsMaterial);
	CurvesMaterial = Instance(TEXT("/Game/Materials/M_Curves.M_Curves"));
	BuildClouds(Instance);
	BuildFalling(Instance);
	TArray<FFloat16> Dice; // for the folds of the curtains
	FRandomStream Hand(1859);
	for (int32 i = 0; i < 64 * 64 * 64; ++i)
		Dice.Add(FFloat16(Hand.FRand()));
	UTexture* AnyNumbers = ImpactPicture::MakeVolume(FIntVector(64), PF_R16F, Dice.GetData(), Dice.Num() * sizeof(FFloat16), TA_Wrap);
	LightsMaterial->SetTextureParameterValue(TEXT("Dice"), AnyNumbers);
	CurvesMaterial->SetTextureParameterValue(TEXT("Dice"), AnyNumbers);
	Houses->SetDice(AnyNumbers);
	City->SetDice(AnyNumbers);
	WakeMaterial = Instance(TEXT("/Game/Materials/M_Smoke.M_Smoke"));
	WakeMaterial->SetTextureParameterValue(TEXT("Dice"), AnyNumbers);
	WakeMaterial->SetScalarParameterValue(TEXT("Wake"), 1);
	Lights->SetVisibility(false);
	DustMaterial = Instance(TEXT("/Game/Materials/M_Dust.M_Dust"));
	BuildRock();
	RockMaterial = Instance(TEXT("/Game/Materials/M_Rock.M_Rock"));
	Rock->SetMaterial(0, RockMaterial);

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
	const int32 Card = FMath::Clamp(FImpactPace::Size(), 0, 3);
	constexpr int32 Across[] = {320, 448, 768, 1024}, Outwards[] = {160, 224, 352, 448};
	HomeSegments = Across[Card], HomeRings = Outwards[Card];
	MakeGrid(HomeGround, HomeRings, HomeSegments + 1, GroundMaterial);
	VeilMaterial = Instance(TEXT("/Game/Materials/M_Ash.M_Ash"));
	MakeGrid(Veil, VeilRings().Num(), impact::AshFall::kWays + 1, VeilMaterial);
	Laid = ImpactPicture::Make(impact::AshFall::kWays, 96, PF_G16R16F, true);
	Snow = ImpactPicture::Make(144, 72, PF_G16R16F, true);
	UMaterialInstanceDynamic* TrailMaterial = Instance(GlowPath);
	TrailMaterial->SetScalarParameterValue(TEXT("Ribbon"), 1);
	MakeGrid(Trail, TrailPoints, 2, TrailMaterial);
	MakeGrid(Curtain, CurtainRings, CurtainSegments + 1, DustMaterial);

	OnScenarioChanged.AddWeakLambda(this, [this] {
		if (bEditing)
			Fluid->Stop(); // the quick model shows the effect of the slider meanwhile
	});
	OnEditFinished.AddUObject(this, &AImpactScene::RestartFluid);
	LoadPreset(IsAutomated() ? impact::presets().back() : impact::presets()[4]);
	if (!IsAutomated())
		GConfig->GetBool(PicturesSection, TEXT("Satellite"), bSatellite, GGameUserSettingsIni);
	FHome Last;
	if (!IsAutomated() && GConfig->GetString(HomeSection, TEXT("Name"), Last.Name, GGameUserSettingsIni) && GConfig->GetDouble(HomeSection, TEXT("Latitude"), Last.LatitudeDeg, GGameUserSettingsIni) &&
		GConfig->GetDouble(HomeSection, TEXT("Longitude"), Last.LongitudeDeg, GGameUserSettingsIni))
		SetHome(Last);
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
	SetEvent(EEvent::Asteroid);
	SetComet(false);
	LatitudeDeg = Preset.latitudeDeg;
	LongitudeDeg = Preset.longitudeDeg;
	HeadingDeg = Preset.headingDeg;
	DepthOf = FVector2D(LatitudeDeg, LongitudeDeg); // it brings its own, from the time that it happened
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
	Home = Stand = FHome();
	const bool bAtEnd = Time >= EndTime() - 0.01;
	ObserverM = Metres;
	SetTime(bAtEnd ? EndTime() : Time);
}

void AImpactScene::ShowSatellite(bool bOn)
{
	bSatellite = bOn;
	if (IsAutomated())
		return;
	GConfig->SetBool(PicturesSection, TEXT("Satellite"), bOn, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AImpactScene::Visit(const FHome& Place)
{
	if (TrueHome.Name.IsEmpty())
		TrueHome = Home;
	Home = Place;
	if (Home.Name == TrueHome.Name)
		TrueHome = {};
	FollowHome();
}

void AImpactScene::GoHome()
{
	if (GetOwn())
		Visit(FHome(TrueHome));
}

void AImpactScene::SetHome(const FHome& Place)
{
	Home = Place;
	TrueHome = {};
	if (Setup != ESetup::None && (IsRock() || (IsNuclear() && !Bombs.War())) && !ChosenPlace && Nearby && *Nearby == FVector2D(LatitudeDeg, LongitudeDeg))
		SetNearby();
	FollowHome();
	if (IsAutomated())
		return;
	GConfig->SetString(HomeSection, TEXT("Name"), *Home.Name, GGameUserSettingsIni);
	GConfig->SetDouble(HomeSection, TEXT("Latitude"), Home.LatitudeDeg, GGameUserSettingsIni);
	GConfig->SetDouble(HomeSection, TEXT("Longitude"), Home.LongitudeDeg, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// Ground zero may have moved. The timeline's end depends on the distance, so keep the time inside it.
void AImpactScene::FollowHome()
{
	if (Home.Name.IsEmpty() && !GetStand())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	const FVector Out = ObserverOut();
	ObserverM = impact::kEarthRadiusM * FMath::Atan2(FVector2D(Out.X, Out.Y).Size(), Out.Z);
	SetTime(bAtEnd ? EndTime() : Time);
}

FString AImpactScene::PlaceWord() const
{
	return IsComet() ? ImpactText::Say(TEXT("Piece {0}"), {Swarm.Shown + 1}) : IsNuclear() ? ImpactText::Say(TEXT("Explosion")) : IsQuake() ? ImpactText::Say(TEXT("Where it starts")) : IsStar() ? ImpactText::Say(TEXT("Right under the star")) : IsVolcano() ? ImpactText::Say(TEXT("Volcano")) : Simulation->summary().outcome == impact::Outcome::Airburst ? ImpactText::Say(TEXT("Burst")) : ImpactText::Say(TEXT("Impact"));
}

FVector AImpactScene::ObserverOut() const
{
	if (const FHome* Place = Home.Name.IsEmpty() ? GetStand() : &Home)
		return FromEarth(FRotator(Place->LatitudeDeg, Place->LongitudeDeg, 0).Vector());
	const double Angle = ObserverM / impact::kEarthRadiusM;
	return FVector(0, FMath::Sin(Angle), FMath::Cos(Angle));
}

// On a rooftop. Ground inside the rock simulation heaves about by more than that, so there the view is from as far
// up as its particles are apart.
double AImpactScene::ObserverEyeM() const
{
	const double Edge = FMath::Min(6 * Scenario.diameterM, 1.2 * impact::kEarthRadiusM);
	return Houses->Lookout().Z + FloodM() + HillM(ObserverOut()) + (Fluid->IsRunning() ? ObserverM < Edge ? FluidSpacing() : 0.0 : FMath::Max(0.0, GroundHeight(ObserverM)));
}

FVector AImpactScene::ObserverEye() const
{
	const FVector Out = ObserverOut(), North = FVector::VectorPlaneProject(FromEarth(FVector::UpVector), Out).GetSafeNormal(1e-9, FVector::ForwardVector), Spot = Houses->Lookout();
	return Out * (impact::kEarthRadiusM + ObserverEyeM()) + North * Spot.X + FVector::CrossProduct(Out, North) * Spot.Y;
}

FVector AImpactScene::ObserverLook() const
{
	const FVector Up = ObserverOut(), Pole = FromEarth(FVector::UpVector);
	// A Moon that comes closer goes along above the equator, and the Sun from side to side: so towards the equator.
	const FVector To = IsSolar() ? ToLights() : IsMoon() ? Pole * (FVector::DotProduct(Up, Pole) > 0 ? -1 : 1) : IsEverywhere() ? ToLamp(impact::Orb::Earth) : FVector::UpVector;
	const FVector Left = FVector::CrossProduct(Up, To - Up).GetSafeNormal(1e-12, FVector::RightVector);
	return FVector::CrossProduct(Left, Up);
}

double AImpactScene::GroundHeight(double DistanceM) const
{
	return IsRock() ? SurfaceHeights({DistanceM}, Time)[0] : IsNuclear() ? Bombs.Bomb().groundHeight(DistanceM, SinceBurst()) : 0;
}

FVector2D AImpactScene::ShorePlace() const
{
	const FVector2D Place = ObserverPlace();
	if (ShoreOf != Place && UImpactOcean::Relief() && FImpactPlaces::People())
		ShoreOf = Place, ShoreAt = Ashore(Place);
	return ShoreOf == Place ? ShoreAt : Place;
}

FVector2D AImpactScene::Ashore(const FVector2D& Place)
{
	const impact::Relief* Floor = UImpactOcean::Relief().get();
	constexpr double TownM = 3000, FarthestM = 30e3;
	if (Floor && FImpactPlaces::People() && Floor->at(Place.X, Place.Y).ocean && FImpactPlaces::People()->within(Place.X, Place.Y, TownM) > 1000)
		for (double Metres = 2000; Metres <= FarthestM; Metres += 2000)
			for (double Degrees = 0; Degrees < 360; Degrees += 30)
				if (const FVector2D Next = PlaceFrom(Place.X, Place.Y, Metres, Degrees); !Floor->at(Next.X, Next.Y).ocean)
					return Next;
	return Place;
}

FVector2D AImpactScene::PlaceFrom(double Latitude, double Longitude, double Metres, double Degrees)
{
	const FVector Here = FRotator(Latitude, Longitude, 0).Vector();
	const FVector East = FVector(-Here.Y, Here.X, 0).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Here, East);
	const double Turn = Metres / impact::kEarthRadiusM, A = FMath::DegreesToRadians(Degrees);
	return PlaceOf(Here * FMath::Cos(Turn) + (North * FMath::Cos(A) + East * FMath::Sin(A)) * FMath::Sin(Turn));
}

FVector2D AImpactScene::PlaceNearby() const
{
	return Home.Name.IsEmpty() ? FVector2D(40.7128, -74.006) : PlaceFrom(Home.LatitudeDeg, Home.LongitudeDeg, IsNuclear() ? 1e4 : 3e4, 90);
}

void AImpactScene::SetNearby()
{
	const TOptional<FVector2D> Before = ChosenPlace;
	const FVector2D Place = Before ? *Before : PlaceNearby();
	if (IsNuclear() || Place != FVector2D(LatitudeDeg, LongitudeDeg))
		SetGroundZero(Place.X, Place.Y);
	ChosenPlace = Before;
	Nearby = Before ? TOptional<FVector2D>() : FVector2D(LatitudeDeg, LongitudeDeg);
}

void AImpactScene::SetGroundZero(double Latitude, double Longitude)
{
	LatitudeDeg = Latitude;
	LongitudeDeg = Longitude;
	if (IsRock() || (IsNuclear() && !Bombs.War()))
		ChosenPlace = FVector2D(Latitude, Longitude);
	if (IsNuclear())
		LayBombs(Bombs.Plan(), Latitude, Longitude);
	if (IsQuake())
		MoveFault();
	if (IsStar())
		LayStar(impact::StarScenario(Bright.Scenario()));
	if (IsVolcano())
		LayVolcano(impact::VolcanoScenario(Mountain.Scenario()));
	if (IsSolar())
		LaySolar(impact::SolarScenario(Gale.Scenario()), Gale.When()); // which has a place of its own
	if (IsEverywhere())
		LayPass();
	SetDepth();
	Restart();
}

// To that of the real sea at ground zero.
void AImpactScene::SetDepth()
{
	const FVector2D Here(LatitudeDeg, LongitudeDeg);
	if (!IsRock() || Here == DepthOf || !UImpactOcean::Relief())
		return;
	DepthOf = Here;
	impact::Scenario Next = Scenario;
	Next.waterDepthM = UImpactOcean::DepthAt(LatitudeDeg, LongitudeDeg);
	if (Next.waterDepthM != Scenario.waterDepthM)
		SetScenario(Next, false);
}

void AImpactScene::FollowSea()
{
	// The sliders move the place many times a second.
	const FVector2D Here(LatitudeDeg, LongitudeDeg);
	if (Here != DepthNext)
	{
		DepthNext = Here;
		DepthSince = FPlatformTime::Seconds();
	}
	else if (Setup == ESetup::None || FPlatformTime::Seconds() - DepthSince > 0.3)
	{
		SetDepth();
		if (IsRock())
			Deaths.Follow(LatitudeDeg, LongitudeDeg);
	}

	// After the simulation of the rock, which knows better than a formula how strong the blast is.
	Fluid->Poll();
	const bool bChosen = Setup == ESetup::None && !bEditing;
	const bool bReady = IsRock() && bChosen && UImpactOcean::CanRaise(*Simulation) && (!Fluid->IsRunning() || (Fluid->Progress().finished && Fluid->Air()));
	const std::shared_ptr<const impact::Quake> Quake = IsQuake() && bChosen && Fault.MovesSea() ? Fault.Shared() : nullptr;
	Ocean->Follow({bReady ? Simulation.Get() : nullptr, ScenarioNumber, LatitudeDeg, LongitudeDeg, bReady && Fluid->IsRunning() ? Fluid->Air() : nullptr, Quake, bReady && Fluid->IsRunning() ? Fluid->GetDetail() : 0.0}, Setup == ESetup::None);
	const FVector2D You = ObserverPlace();
	Ocean->SetHome(You.X, You.Y);
	Ocean->Show(Time, bShowWaves);
}

// Something that bursts in the air is simulated once it has been set off. The formula's answer stands until then.
void AImpactScene::FollowBlast()
{
	const bool bAtEnd = Time >= EndTime() - 0.01;
	if (!IsRock() || !Shock->Follow(*Simulation, ScenarioNumber, Setup == ESetup::None && !bEditing, Setup == ESetup::None))
		return;
	// Its middle lies elsewhere under the path than the formula has it, and it takes another time to get about.
	LayPath();
	bZonesOld = true;
	KnownShares.Reset();
	SetTime(bAtEnd ? EndTime() : Time);
}

void AImpactScene::FollowSky()
{
	if (SkyWork.IsValid() && SkyOf != ScenarioNumber)
		SkyTask->stop = true;
	if (SkyWork.IsValid() && SkyWork.IsReady())
	{
		const std::shared_ptr<const impact::Reentry> Heated = SkyWork.Consume();
		if (SkyOf == ScenarioNumber)
		{
			Simulation->use(Heated);
			bZonesOld = true;
			KnownShares.Reset();
		}
	}
	if (SkyNext != ScenarioNumber)
	{
		SkyNext = ScenarioNumber;
		SkySince = FPlatformTime::Seconds();
	}
	if (!IsRock() || IsFluid() || bEditing || SkyWork.IsValid() || SkyOf == ScenarioNumber || !impact::Reentry::suits(*Simulation) || (Setup != ESetup::None && FPlatformTime::Seconds() - SkySince < 0.3))
		return;
	SkyOf = ScenarioNumber;
	SkyTask = std::make_shared<impact::Work>();
	SkyWork = FImpactWork::Start([Of = *Simulation, Mine = SkyTask]() -> std::shared_ptr<const impact::Reentry> { return std::make_shared<const impact::Reentry>(Of, impact::Reentry::kDay, Mine.get()); });
}

uint64 AImpactScene::HazeOf() const { return IsComet() ? (1ull << 32) + Swarm.Version() : HashCombine(ScenarioNumber, GetTypeHash(FVector2D(LatitudeDeg, LongitudeDeg))); }

std::shared_ptr<const impact::Air> AImpactScene::GetAir() const
{
	if (!IsRock())
		return nullptr;
	return IsFluid() ? Fluid->Air() : Simulation->sky() ? Simulation->sky()->air() : nullptr;
}

FString AImpactScene::NameOf(double Latitude, double Longitude, bool* bNear)
{
	if (bNear)
		*bNear = false;
	if (const FImpactPlaces* Places = FImpactPlaces::Get())
	{
		// The town it is in, or else the largest one nearby.
		for (const double Within : {8000.0, 40000.0})
		{
			const FImpactPlaces::FPlace& Town = Places->Near(Latitude, Longitude, Within);
			if (impact::kEarthRadiusM * FMath::Acos(FMath::Min(1.0, FVector::DotProduct(FVector(Town.Out), FRotator(Latitude, Longitude, 0).Vector()))) < Within * 1.01)
			{
				if (bNear)
					*bNear = Within > 8000;
				return Within > 8000 && !bNear ? TEXT("Near ") + Places->FullName(Town) /* English, for SayPlace */ : Places->FullName(Town);
			}
		}
	}
	const FString Sea = FImpactPlaces::Sea(Latitude, Longitude), At = ImpactText::Coordinates(Latitude, Longitude);
	return Sea.IsEmpty() ? At : At + TEXT(", ") + Sea; // in English behind the comma like a country, for SayPlace
}

double AImpactScene::ObserverBearing() const
{
	const FVector Out = ObserverOut();
	return FMath::Atan2(Out.Y, Out.X);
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

const TArray<FImpactAttack::FEdge>* AImpactScene::Edges() const
{
	return AllPieces() ? &AllPieces()->Edges : IsNuclear() && Bombs.Reach() ? &Bombs.Reach()->Edges : IsQuake() && Fault.Reach() ? &Fault.Reach()->Edges : IsVolcano() && Mountain.Known() ? &Mountain.Known()->Edges : nullptr;
}

const std::vector<impact::Zone>& AImpactScene::Zones() const
{
	if (!IsRock() || IsComet())
	{
		const TArray<FImpactAttack::FEdge>* All = Edges();
		if (ZonesFrame != GFrameCounter || ZonesOf != All)
		{
			ZonesOf = All;
			KnownZones.clear();
			if (All)
				for (const FImpactAttack::FEdge& Edge : *All)
					KnownZones.push_back(Edge.Zone);
		}
		ZonesFrame = GFrameCounter;
		bZonesOld = true;
	}
	else if (Fluid->IsRunning())
	{
		if (ZonesFrame != GFrameCounter)
			KnownZones = Fluid->Zones(); // they grow as the simulation goes on
		ZonesFrame = GFrameCounter;
		bZonesOld = true;
	}
	else if (Setup != ESetup::None && bFluid && impact::FluidRun::suits(Scenario))
	{
		KnownZones.clear(); // to be simulated, and far beyond what the formulas are for
		bZonesOld = true;
	}
	else if (bZonesOld)
	{
		KnownZones = impact::zones(*Simulation);
		bZonesOld = false;
	}
	return KnownZones;
}

bool AImpactScene::IsRingOn(const impact::Zone& Zone) const
{
	const bool* Chosen = RingSwitches.Find(FName(UTF8_TO_TCHAR(Zone.name)));
	return Chosen ? *Chosen : Zone.main;
}

void AImpactScene::SwitchRing(const impact::Zone& Zone) { RingSwitches.Add(FName(UTF8_TO_TCHAR(Zone.name)), !IsRingOn(Zone)); }

double AImpactScene::EdgeOf(const impact::Zone& Zone, double Bearing) const
{
	return !IsRock() || IsComet() || Fluid->IsRunning() ? Zone.radiusM : impact::edge(*Simulation, Zone, Bearing);
}

FString AImpactScene::ReachOf(const impact::Zone& Zone) const
{
	// Ovals are longest and shortest along the path and across it.
	const double Ahead = EdgeOf(Zone, 0), Side = EdgeOf(Zone, UE_DOUBLE_HALF_PI), Behind = EdgeOf(Zone, UE_DOUBLE_PI);
	const double Least = FMath::Min3(Ahead, Side, Behind), Most = FMath::Max3(Ahead, Side, Behind);
	if (Most < 1.1 * Least || Least < 1000)
		return ImpactText::Reach(Zone.radiusM);
	return ImpactText::Between({Least, Zone.radiusM, Most}, ImpactText::Rough);
}

bool AImpactScene::HasCounted() const { return IsComet() ? AllPieces() && AllPieces()->bWhole : IsNuclear() ? Bombs.Reach() && Bombs.Reach()->bPeople : IsVolcano() ? Mountain.Known() && Mountain.Known()->bPeople : IsQuake() && Fault.Reach() && Fault.Reach()->bPeople; }

TOptional<double> AImpactScene::PeopleIn(int32 Zone) const
{
	const std::vector<impact::Zone>& All = Zones();
	if (Zone < 0 || Zone >= static_cast<int32>(All.size()))
		return {};
	if (!IsRock() || IsComet())
		return HasCounted() ? (*Edges())[Zone].People : TOptional<double>();
	if (All[Zone].kind == impact::ZoneKind::Blast && !Fluid->IsRunning())
	{
		const TOptional<FImpactShare> Oval = KilledIn(Zone);
		return Oval ? Oval->People : TOptional<double>();
	}
	const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
	if (!People)
		return {};
	if (PeopleAt != FVector2D(LatitudeDeg, LongitudeDeg) || PeopleKnown.Num() > 200)
		PeopleKnown.Reset();
	PeopleAt = FVector2D(LatitudeDeg, LongitudeDeg);
	// In steps, because the rings of a running simulation keep growing.
	const double Radius = ImpactText::ThreeFigures(All[Zone].radiusM);
	double* Known = PeopleKnown.Find(Radius);
	return Known ? *Known : PeopleKnown.Add(Radius, People->within(LatitudeDeg, LongitudeDeg, Radius));
}

double AImpactScene::ChanceAt(double DistanceM, double Bearing) const
{
	if (!Fluid->IsRunning())
		return impact::riskAt(*Simulation, DistanceM, Bearing).all();
	// Between the distances it was worked out for. Closer in than the first of them everything is over anyway.
	if (KnownRisks.empty())
		return 0;
	size_t i = 0;
	while (i < KnownRisks.size() && KnownRisks[i].distanceM < DistanceM)
		++i;
	if (i == 0 || i == KnownRisks.size())
		return KnownRisks[i == 0 ? 0 : i - 1].dies;
	const impact::RiskRing &A = KnownRisks[i - 1], &B = KnownRisks[i];
	return FMath::Lerp(A.dies, B.dies, FMath::Loge(DistanceM / A.distanceM) / FMath::Loge(B.distanceM / A.distanceM));
}

const TArray<FImpactShare>* AImpactScene::Shares() const
{
	const std::vector<impact::Zone>& All = Zones();
	if (!IsRock() || All.empty() || !Deaths.IsReady(LatitudeDeg, LongitudeDeg))
		return nullptr;
	uint64 Of = GetTypeHash(FVector(LatitudeDeg, LongitudeDeg, HeadingDeg)) ^ (static_cast<uint64>(ScenarioNumber) << 32);
	for (const impact::Zone& Zone : All)
		Of = HashCombineFast(static_cast<uint32>(Of), GetTypeHash(Zone.radiusM)) | (Of & 0xFFFFFFFF00000000ull);
	if (Of != SharesOf || KnownShares.IsEmpty())
	{
		SharesOf = Of;
		KnownRisks = Fluid->Risks();
		const double Heading = FMath::DegreesToRadians(HeadingDeg);
		std::vector<impact::Crowd::Edge> Edges;
		for (const impact::Zone& Zone : All)
			Edges.push_back([this, &Zone, Heading](double Bearing) { return EdgeOf(Zone, Bearing - Heading); });
		KnownShares = Deaths.Inside(MoveTemp(Edges), [this, Heading](double DistanceM, double Bearing) { return ChanceAt(DistanceM, Bearing - Heading); });
	}
	return &KnownShares;
}

TOptional<FImpactShare> AImpactScene::KilledIn(int32 Zone) const
{
	if (Zone < 0 || Zone >= static_cast<int32>(Zones().size()))
		return {};
	if (!IsRock() || IsComet())
		return HasCounted() ? (*Edges())[Zone].Share : TOptional<FImpactShare>();
	const TArray<FImpactShare>* All = Shares();
	return All ? (*All)[Zone] : TOptional<FImpactShare>();
}

TOptional<FImpactShare> AImpactScene::KilledNearEdge(int32 Zone) const
{
	const TOptional<FImpactShare> All = KilledIn(Zone);
	const auto Living = [this](int32 Of, const FImpactShare& Share) { return IsRock() ? Share.People : PeopleIn(Of).Get(0); };
	if (!All || (IsNuclear() && Bombs.War()) || IsComet()) // whose rings are many circles of different sizes
		return {};
	const double People = Living(Zone, *All);
	FImpactShare Inner;
	for (int32 i = 0; i < static_cast<int32>(Zones().size()); ++i)
		if (const TOptional<FImpactShare> Other = i == Zone ? TOptional<FImpactShare>() : KilledIn(i); Other && Zones()[i].radiusM < 0.95 * Zones()[Zone].radiusM)
			if (const double Fewer = Living(i, *Other); Fewer < 0.98 * People && Fewer > Inner.People)
				Inner = *Other, Inner.People = Fewer;
	FImpactShare Out;
	Out.People = People - Inner.People;
	if (Out.People < 100)
		return {};
	Out.Killed = FMath::Clamp(All->Killed - Inner.Killed, 0.0, Out.People), Out.KilledByDay = FMath::Clamp(All->KilledByDay - Inner.KilledByDay, 0.0, Out.People);
	Out.Night = Out.Killed / Out.People, Out.Day = FMath::Max(Out.Night, Out.KilledByDay / Out.People);
	return Out;
}

TOptional<FImpactShare> AImpactScene::KilledInAll() const
{
	if (IsComet())
		return HasCounted() ? FImpactShare{0, 0, AllPieces()->Toll.killed, AllPieces()->Toll.killed} : TOptional<FImpactShare>();
	const TArray<FImpactShare>* All = Shares();
	return All ? All->Last() : TOptional<FImpactShare>();
}

TOptional<double> AImpactScene::KilledByAny() const
{
	if (IsNuclear())
		return Attack().IsReachCurrent() && Attack().Reach()->bPeople ? Attack().Reach()->Toll.killed : TOptional<double>();
	if (IsQuake())
		return Tremor().IsReachCurrent() && Tremor().Reach() ? Tremor().Reach()->Deaths.killed.best : TOptional<double>();
	if (IsVolcano())
		return Vent().Known() && Vent().Known()->bPeople ? Vent().Known()->Toll.killed.best : TOptional<double>();
	const TOptional<FImpactShare> All = KilledInAll();
	return All ? All->Killed : TOptional<double>();
}

TOptional<FImpactShare> AImpactScene::KilledHere() const
{
	if (IsQuake())
	{
		const std::shared_ptr<const impact::Countries> Lands = FImpactQuake::Countries();
		const FVector2D Here = ObserverPlace();
		if (!Lands)
			return {};
		const impact::Countries::Country* Land = Lands->at(Here.X, Here.Y);
		const double Share = Land ? Fault.Quake().killed(*Land, QuakeAtHome().faultM) : 0;
		return FImpactShare{Share, Share};
	}
	if (IsVolcano())
	{
		const impact::VolcanoHere* Here = VolcanoAtHome();
		return Here ? FImpactShare{Here->killed.best, Here->killed.best} : TOptional<FImpactShare>();
	}
	if (IsComet())
		return HasCounted() ? FImpactShare{PiecesAtHome()->killed, PiecesAtHome()->killed} : TOptional<FImpactShare>();
	if (!Shares())
		return {};
	const double Share = ChanceAt(ObserverM, ObserverBearing());
	return FImpactShare{Share, Share};
}

TOptional<double> AImpactScene::DiesAt(double Latitude, double Longitude, bool* bFallout) const
{
	if (bFallout)
		*bFallout = false;
	if (IsNuclear())
	{
		const impact::StrikeHere There = Bombs.Strike().at(Latitude, Longitude);
		if (bFallout)
			*bFallout = !There.fallout.empty() && impact::killedByDose(There.falloutGy(0, There.falloutSeconds + 86400)) >= 0.001;
		return There.risk().all();
	}
	if (IsQuake())
	{
		const std::shared_ptr<const impact::Countries> Lands = FImpactQuake::Countries();
		if (!Lands)
			return {};
		const impact::Countries::Country* Land = Lands->at(Latitude, Longitude);
		return Land ? Fault.Quake().killed(*Land, Fault.Quake().at(Latitude, Longitude).faultM) : 0;
	}
	if (IsVolcano())
	{
		const FImpactVolcano::FKnown* Known = Mountain.Known();
		const std::shared_ptr<const impact::Weather> Air = FImpactVolcano::Weather();
		if (!Known || !Air)
			return {};
		return impact::volcanoAt(Known->Volcano->eruption, Known->Volcano->ash, *Air, Known->Volcano->latitudeDeg, Known->Volcano->longitudeDeg, Latitude, Longitude).killed.best;
	}
	if (IsComet())
		return HasCounted() ? AllPieces()->Comet->at(Latitude, Longitude).killed : TOptional<double>();
	if (!IsRock() || !Shares())
		return {};
	const FVector Mine = FRotator(LatitudeDeg, LongitudeDeg, 0).Vector(), To = FRotator(Latitude, Longitude, 0).Vector();
	const FVector East = FVector(-Mine.Y, Mine.X, 0).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Mine, East);
	const double Metres = impact::kEarthRadiusM * FMath::Atan2(FVector::CrossProduct(Mine, To).Size(), Mine | To);
	return ChanceAt(FMath::Max(1.0, Metres), FMath::Atan2(To | East, To | North) - FMath::DegreesToRadians(HeadingDeg));
}

uint64 AImpactScene::DeathsOf() const
{
	if (Setup != ESetup::None)
		return 0;
	const auto Pointer = [](const void* Any) { return static_cast<uint64>(reinterpret_cast<UPTRINT>(Any)); };
	uint64 Key = 0;
	if (IsNuclear())
		Key = 1 + static_cast<uint64>(Bombs.Version());
	else if (IsQuake())
		Key = FImpactQuake::Countries() ? 1 + static_cast<uint64>(Fault.Version()) : 0;
	else if (IsVolcano())
		Key = Mountain.Known() && FImpactVolcano::Weather() ? 1 + static_cast<uint64>(Mountain.Known()->Of) : 0;
	else if (IsComet())
		Key = HasCounted() ? Pointer(AllPieces()->Comet.get()) : 0;
	else if (IsRock() && Shares())
		Key = SharesOf | 1;
	return Key ? CityHash128to64({Key, 1 + static_cast<uint64>(Event)}) : 0;
}

double AImpactScene::OverpressureAt(double Metres) const
{
	if (IsRock())
		return Simulation->overpressureAt(Metres);
	if (!IsNuclear())
		return 0;
	const std::optional<impact::NuclearBlast> There = Bombs.Bomb().effectsAt(Metres).blast;
	return There ? There->overpressurePa : 0;
}

// Around where satellite pictures are needed. On the map and in the close-up that is wherever one looks, but as long as those of the ground zero, or
// the ones there are already, cover it, nothing new is loaded.
FVector AImpactScene::PicturesAt() const
{
	const FVector Middle = ToEarth(bLookFromHome ? ObserverOut() : FVector::UpVector);
	const double HalfM = 0.5 * (bFromAbove ? ViewReachM : CloseReachM); // of the height of the screen
	const double* const Widths = UImpactImagery::HalfWidthM;
	if (bLookFromHome || HalfM > 2 * Widths[UImpactImagery::Levels - 1])
		return Middle;
	int32 Level = 0;
	while (Level < UImpactImagery::Levels - 1 && Widths[Level] < 1.3 * HalfM)
		++Level;
	const double Room = FMath::Max(0.9 * Widths[Level] - 0.5 * HalfM, 0.25 * Widths[Level]);
	const FVector Looks = bFromAbove ? FRotator(ViewMiddle.X, ViewMiddle.Y, 0).Vector() : ToEarth(CloseTo);
	for (const FVector& There : {Middle, Imagery->GetPlace()})
		if (FMath::Acos(FMath::Clamp(There | Looks, -1.0, 1.0)) * impact::kEarthRadiusM < Room)
			return There;
	return Looks;
}

FVector2D AImpactScene::MapMiddle(double& ReachM) const
{
	if (bNothingYet && !Home.Name.IsEmpty())
	{
		ReachM = impact::kEarthRadiusM;
		return FVector2D(Home.LatitudeDeg, Home.LongitudeDeg);
	}
	// It concerns the whole world, seen from above the observer once it runs.
	if (IsStar() || IsSolar() || IsEverywhere())
	{
		ReachM = impact::kEarthRadiusM;
		// The flare silences the side that faced the Sun.
		if (IsSolar() && Setup == ESetup::None && Overlay->Chosen == impact::Layer::Radio)
		{
			const FVector Sunny = Gale.ToSun(0);
			return FVector2D(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Sunny.Z, -1.0, 1.0))), FMath::RadiansToDegrees(FMath::Atan2(Sunny.Y, Sunny.X)));
		}
		return (!IsStar() || Setup == ESetup::None) && !Home.Name.IsEmpty() ? FVector2D(Home.LatitudeDeg, Home.LongitudeDeg) : FVector2D(LatitudeDeg, LongitudeDeg);
	}
	if (IsComet())
	{
		ReachM = impact::kEarthRadiusM; // they come down all around it
		return FVector2D(LatitudeDeg, LongitudeDeg);
	}
	const FVector Middle = IsNuclear() ? FromEarth(Bombs.Middle()) : IsQuake() ? FromEarth(Fault.Middle()) : FVector::UpVector;
	double Rings = IsRock() ? 3 * Scenario.diameterM : 1000;
	// Ash goes much further to one side than to the others.
	if (IsVolcano())
		Rings = FMath::Clamp(Mountain.Known() ? Mountain.Known()->Volcano->ash.furthestM(10) : 0, 300e3, 0.5 * UE_DOUBLE_PI * impact::kEarthRadiusM);
	else
	for (const impact::Zone& Zone : Zones())
		if (IsRingOn(Zone) && Zone.kind != impact::ZoneKind::Fallout) // which goes on far beyond the rest
			for (int32 Quarter = 0; Quarter < 3; ++Quarter)
				Rings = FMath::Max(Rings, EdgeOf(Zone, Quarter * UE_DOUBLE_HALF_PI));
	ReachM = Rings + (IsNuclear() ? Bombs.SpreadM() : IsQuake() ? Fault.SpreadM() : 0);
	const double ToHome = impact::kEarthRadiusM * FMath::Acos(FMath::Clamp(FVector::DotProduct(ObserverOut(), Middle), -1.0, 1.0));
	if (!Home.Name.IsEmpty() && ToHome < 8 * ReachM)
		ReachM = FMath::Max(ReachM, ToHome);
	return IsNuclear() ? PlaceOf(Bombs.Middle()) : IsQuake() ? PlaceOf(Fault.Middle()) : FVector2D(LatitudeDeg, LongitudeDeg);
}

double AImpactScene::FindPlace(const FVector& EyeM, const FVector& Ray, double& Latitude, double& Longitude) const
{
	const FVector Eye = EyeM + FVector(0, 0, impact::kEarthRadiusM);
	const double Along = -FVector::DotProduct(Eye, Ray);
	const double Inside = Along * Along - Eye.SizeSquared() + FMath::Square(impact::kEarthRadiusM);
	const double Distance = Inside < 0 ? -1 : Along - FMath::Sqrt(Inside);
	if (Distance < 0)
		return -1;
	const FVector2D Place = PlaceOf(ToEarth((Eye + Ray * Distance).GetSafeNormal()));
	Latitude = Place.X;
	Longitude = Place.Y;
	return Distance;
}

void AImpactScene::SetScenario(const impact::Scenario& NewScenario, bool bRestart)
{
	if (!impact::validate(NewScenario).empty() || (IsComet() && Swarm.Shown == 0 && !Swarm.Problem(NewScenario, LatitudeDeg, LongitudeDeg, HeadingDeg).IsEmpty()))
		return;
	const bool bAtEnd = Simulation && Time >= EndTime() - 0.01;
	Scenario = NewScenario;
	Simulation = MakeUnique<impact::Simulation>(Scenario);
	Dug = impact::CloudCause::fromImpact(*Simulation);
	HitBy = nullptr;
	RingsOf = nullptr;
	WakeOf = nullptr;
	++ScenarioNumber;
	bZonesOld = true;
	const impact::Summary& S = Simulation->summary();

	PeakDeposition = 1;
	for (const impact::EntryPoint& Point : Simulation->entry())
		PeakDeposition = FMath::Max(PeakDeposition, Point.depositionJPerM);

	LayRings();
	LayPath();
	bGroundDirty = true;
	if (bRestart)
		Restart();
	else
		SetTime(bAtEnd ? EndTime() : Time);

	bEdited = true;
	OnScenarioChanged.Broadcast();
	if (!bEditing)
		EndEdit();
}

void AImpactScene::LayRings()
{
	const impact::Splash* Splash = IsRock() ? Simulation->splash() : nullptr;
	const double CraterM = Splash ? 6 * Splash->radiusM() : IsNuclear() ? 3 * Bombs.Bomb().summary().craterRadiusM.best : !IsRock() ? 0 : 1.1 * Simulation->summary().craterDiameterM.best;
	// Fine, even rings across the crater, then logarithmic spacing, then even rings round to the antipode.
	// The fluid simulation draws its own patch of ground, so there the rings start just inside its edge.
	const double Hole = Fluid->IsRunning() ? FMath::Min(6 * Scenario.diameterM, 1.2 * impact::kEarthRadiusM) - 4.6 * FluidSpacing() : 0;
	const double Inner = Hole > 0 ? Hole + 6 * FluidSpacing() : FMath::Max(CraterM, 100.0);
	const double Outer = FMath::Max(Inner * 1.3, impact::kEarthRadiusM * 0.12);
	RingM.resize(InnerRings + OuterRings + GlobeRings);
	for (int32 i = 0; i < GlobeRings; ++i)
		RingM[InnerRings + OuterRings + i] = FMath::Lerp(Outer, impact::kEarthRadiusM * UE_DOUBLE_PI, (i + 1.0) / GlobeRings);
	for (int32 i = 0; i < InnerRings; ++i)
		RingM[i] = FMath::Lerp(Hole, Inner, static_cast<double>(i) / (InnerRings - 1));
	for (int32 i = 0; i < OuterRings; ++i)
		RingM[InnerRings + i] = Inner * FMath::Pow(Outer / Inner, (i + 1.0) / OuterRings);
	bGroundDirty = true;
}

void AImpactScene::SetFluid(bool bOn, double NewDetail)
{
	bFluid = bOn;
	Detail = NewDetail;
	RestartFluid();
}

bool AImpactScene::IsFluid() const { return Fluid->IsRunning(); }

const impact::Dangers& AImpactScene::DangersOf(impact::Layer Of) const
{
	const std::shared_ptr<const impact::Air> Air = IsRock() && IsFluid() ? GetAir() : nullptr;
	const auto Pointer = [](const void* Any) { return static_cast<uint64>(reinterpret_cast<UPTRINT>(Any)); };
	uint64 Key = 1 + static_cast<uint64>(Event);
	for (const uint64 Part : {IsRock() ? static_cast<uint64>(GetTypeHash(Sim().summary().surfaceEnergyJ)) : 0, IsRock() ? Pointer(Sim().sky().get()) : 0, Pointer(Air.get()), static_cast<uint64>(IsNuclear() ? Bombs.Version() : IsQuake() ? 2 * Fault.Version() + (FImpactQuake::Countries() != nullptr) : 0)})
		Key = CityHash128to64({Key, Part});
	FDeadly& Kept = Deadly[static_cast<int32>(Of)];
	if (Kept.Of != Key)
	{
		Kept.Of = Key;
		Kept.Known = IsRock() ? impact::dangers(Of, Sim(), Air.get()) : IsNuclear() ? impact::dangers(Of, Bombs.Strike())
			: IsQuake() && FImpactQuake::Countries() ? impact::dangers(Of, Fault.Quake(), *FImpactQuake::Countries()) : impact::dangers(Of);
	}
	return Kept.Known;
}
std::vector<impact::RiskRing> AImpactScene::FluidRisks() const { return Fluid->Risks(); }
bool AImpactScene::IsOverlayOn() const { return bFromAbove && Setup == ESetup::None && Overlay->Chosen.IsSet(); }

double AImpactScene::GetFluidProgress() const
{
	const impact::FluidProgress P = Fluid->Progress();
	return P.finished ? 1 : P.until > 0 ? P.seconds / P.until : 0;
}

void AImpactScene::RestartFluid()
{
	const bool bWas = Fluid->IsRunning();
	if (IsRock() && Setup == ESetup::None && bFluid && impact::FluidRun::suits(Scenario))
	{
		Fluid->Start(Scenario, Detail);
		Contact = impact::approach(Scenario, impact::contactHeight(Scenario, FluidSpacing()));
		LayPath();
		// Go back to a moment before contact, because the rest has yet to be worked out.
		Time = FMath::Min(Time, -Contact.seconds - 3.4 * Scenario.diameterM / Scenario.speedMps);
		bPlaying = true;
		bAutoRate = true;
	}
	else
		Fluid->Stop();
	if (bWas && !Fluid->IsRunning())
	{
		LayPath();
		bAutoRate = true;
	}
	LayRings();
	SetTime(Time);
}

// The fluid simulation starts with the asteroid just touching the ground. The scene's clock starts when its middle
// would reach ground level.
double AImpactScene::FluidSeconds() const { return Time + Contact.seconds; }

// The slowest speed that still shows the whole event in under a minute or so.
double AImpactScene::SuggestedRate() const
{
	const impact::Summary& S = Simulation->summary();
	const double Span = S.outcome == impact::Outcome::Airburst ? Simulation->blastArrival(0) : Simulation->splash() ? 8 * Simulation->splash()->openingSeconds() : S.settledSeconds;
	return Span > 1200 ? 60 : Span > 300 ? 10 : Span > 90 ? 5 : 1;
}

// Slows down as the asteroid comes in, so that the last few seconds are seen as they would be, or as the asteroid
// takes to move its own width if that is longer.
double AImpactScene::BestRate() const
{
	if (IsNuclear())
		return NuclearRate();
	if (IsQuake())
		return QuakeRate();
	if (IsStar())
		return StarRate();
	if (IsVolcano())
		return VolcanoRate();
	if (IsSolar())
		return SolarRate();
	if (IsPass())
		return PassRate();
	if (IsSunlight())
		return SunlightRate();
	if (IsStill())
		return StillRate();
	if (IsMoon())
		return MoonRate();
	const double Touch = Fluid->IsRunning() ? -Contact.seconds : Simulation->summary().outcome == impact::Outcome::Airburst ? 0 : SurfaceContactTime();
	const double Steady = FMath::Max(1.0, Scenario.diameterM / Scenario.speedMps), Left = Touch - Time;
	if (Left > 0)
		return FMath::RoundToDouble(FMath::Max(Steady, Left / 3));
	if (Fluid->IsRunning())
		return FMath::Clamp(FMath::RoundToDouble(FluidSeconds() / 12), 10.0, 3000.0);
	return FMath::RoundToDouble(FMath::Clamp(Steady - Left / 2, 1.0, FMath::Max3(Steady, SuggestedRate(), -Left / 15)));
}

double AImpactScene::StartTime() const { return IsRock() ? Orbit.front().seconds : IsSolar() ? -600 : IsPass() ? PassStart() : (IsStill() && !Brake.Slowing().sudden) || IsMoon() || (IsSunlight() && Dimmer.Change().years > 0) ? 0 : -3; } // a flare takes some minutes to brighten

// From as far away as Earth is wide.
void AImpactScene::LayPath()
{
	constexpr double FarM = 2 * impact::kEarthRadiusM;
	impact::Approach Nearest = Contact;
	Nearest.seconds *= -1;
	if (!Fluid->IsRunning())
	{
		const impact::EntryPoint& First = Simulation->entry().front();
		const double Lean = FMath::DegreesToRadians(Scenario.angleDeg);
		Nearest = {First.timeSeconds, -First.downrangeM, First.altitudeM, First.speedMps * FMath::Cos(Lean), -First.speedMps * FMath::Sin(Lean)};
	}
	Orbit = impact::pathBefore(Nearest, FarM);
	Way.Reset();
	for (const impact::Approach& P : Orbit)
		Way.Add(FVector(P.x, 0, P.z));
	const impact::Summary& S = Simulation->summary();
	Way.Add(Fluid->IsRunning() ? FVector::ZeroVector : FVector(-Simulation->entry().back().downrangeM, 0, S.burstAltitudeM));
}

FVector AImpactScene::AsteroidAt(double Seconds, double* SpeedMps) const
{
	if (Seconds < Orbit.back().seconds)
	{
		size_t i = 1;
		while (i + 1 < Orbit.size() && Orbit[i].seconds < Seconds)
			++i;
		const impact::Approach &A = Orbit[i - 1], &B = Orbit[i];
		const double Share = FMath::Clamp((Seconds - A.seconds) / (B.seconds - A.seconds), 0.0, 1.0);
		if (SpeedMps)
			*SpeedMps = FMath::Lerp(FMath::Sqrt(A.vx * A.vx + A.vz * A.vz), FMath::Sqrt(B.vx * B.vx + B.vz * B.vz), Share);
		return FVector(FMath::Lerp(A.x, B.x, Share), 0, FMath::Lerp(A.z, B.z, Share));
	}
	if (Fluid->IsRunning())
	{
		if (SpeedMps)
			*SpeedMps = FMath::Sqrt(Contact.vx * Contact.vx + Contact.vz * Contact.vz);
		const double Since = Seconds + Contact.seconds;
		return FVector(Contact.x + Contact.vx * Since, 0, Contact.z + Contact.vz * Since);
	}
	const impact::EntryPoint P = Simulation->frameAt(Seconds).impactor;
	if (SpeedMps)
		*SpeedMps = P.speedMps;
	return FVector(-P.downrangeM, 0, P.altitudeM);
}

void AImpactScene::SetSetup(ESetup Stage)
{
	const bool bWas = Setup == ESetup::None;
	Setup = Stage;
	if (Stage != ESetup::None)
		Ready.End();
	if (bWas && Stage != ESetup::None)
		RestartFluid(); // stops it
	Time = StartTime();
}

void AImpactScene::Begin()
{
	Setup = ESetup::None;
	SetDepth();
	Restart();
	Brake.Renew();
	Orbiter.Renew();
	Shock->Renew();
	Cloud->Renew();
	RestartFluid();
	if (FImpactReady::IsWanted())
		Ready.Begin();
}

void AImpactScene::Play()
{
	Ready.End();
	bPlaying = true;
}

bool AImpactScene::CanStop() const
{
	return Setup == ESetup::None && ((Fluid->IsRunning() && !Fluid->Progress().finished) || (IsRock() && Shock->IsWorking()) || Cloud->IsWorking() || (IsStill() && Brake.Rush() && !Brake.Rush()->progress().finished) || (IsMoon() && Orbiter.Sea() && !Orbiter.Sea()->progress().finished));
}

bool AImpactScene::IsGrowing() const
{
	return Setup == ESetup::None && ((Fluid->IsRunning() && !Fluid->Progress().finished) || (IsStill() && Brake.Rush() && !Brake.Rush()->progress().finished) || (IsMoon() && Orbiter.Sea() && !Orbiter.Sea()->progress().finished));
}

bool AImpactScene::AwaitsWaves() const { return Setup == ESetup::None && IsRock() && UImpactOcean::CanRaise(*Simulation) && !Ocean->IsRunning(); }

bool AImpactScene::HasPendingWork() const
{
	if (Setup != ESetup::None)
		return false;
	if (IsRock())
	{
		if (IsComet() && !Swarm.IsCurrent())
			return true;
		if (!IsComet() && !Deaths.IsReady(LatitudeDeg, LongitudeDeg))
			return true;
		if (IsFluid() && !Fluid->Progress().finished)
			return true;
		if (impact::BlastRun::suits(*Simulation) && !Shock->IsDone(ScenarioNumber))
			return true;
		if (!IsFluid() && impact::Reentry::suits(*Simulation) && (SkyOf != ScenarioNumber || SkyWork.IsValid()))
			return true;
		if (!Haze.Known(HazeOf()))
			return true;
		if (HasCloud() && !Cloud->IsReady() && !Cloud->IsCut())
			return true;
		if (UImpactOcean::CanRaise(*Simulation) && (!Ocean->IsRunning() || !Ocean->Progress().finished || Ocean->IsAsking()))
			return true;
	}
	else if (IsNuclear())
	{
		if (!Bombs.IsReachCurrent() || Smoke.IsPending(Bombs))
			return true;
		if (HasCloud() && !Cloud->IsReady() && !Cloud->IsCut())
			return true;
	}
	else if (IsQuake())
	{
		if (!Fault.IsReachCurrent())
			return true;
		if (Fault.MovesSea() && (!Ocean->IsRunning() || !Ocean->Progress().finished || Ocean->IsAsking()))
			return true;
	}
	else if (IsVolcano())
	{
		if (!Mountain.IsCurrent())
			return true;
		if (const FImpactVolcano::FKnown* Known = Mountain.Known(); Known && Known->Film && Cloud->GetFilm() != Known->Film.get())
			return true;
	}
	else if (IsPass())
		return !Wanderer.IsCurrent();
	else if (IsSunlight())
		return !Dimmer.IsCurrent();
	else if (IsStill())
		return !Brake.Known() || !Brake.Lives(0) || (Brake.Slowing().sudden && (!Brake.Rush() || !Brake.Rush()->progress().finished || !Brake.Toll()));
	else if (IsMoon())
		return !Orbiter.Sea() || !Orbiter.Sea()->progress().finished || !Orbiter.Toll();
	return false;
}

bool AImpactScene::WasCut() const
{
	return Setup == ESetup::None && ((Fluid->IsRunning() && Fluid->Progress().cut) || (IsRock() && Shock->IsCut() && impact::BlastRun::suits(*Simulation)) || ((IsRock() || IsNuclear()) && Cloud->IsCut()) || (IsStill() && Brake.Rush() && Brake.Rush()->progress().cut) || (IsMoon() && Orbiter.Sea() && Orbiter.Sea()->progress().cut));
}

void AImpactScene::StopWorking()
{
	Fluid->Finish();
	if (IsStill())
		Brake.Finish();
	if (IsMoon())
		Orbiter.Finish();
	Shock->Settle();
	Cloud->Settle();
	Ready.Stop();
}

double AImpactScene::SurfaceContactTime() const
{
	const double Sink = Simulation->summary().finalSpeedMps * FMath::Sin(FMath::DegreesToRadians(Scenario.angleDeg));
	return -0.5 * Scenario.diameterM / Sink;
}

double AImpactScene::EndTime() const
{
	if (IsNuclear())
		return NuclearEnd();
	if (IsQuake())
		return QuakeEnd();
	if (IsStar())
		return StarEnd();
	if (IsVolcano())
		return VolcanoEnd();
	if (IsSolar())
		return Gale.Storm().endSeconds();
	if (IsPass())
		return PassEnd();
	if (IsSunlight())
		return SunlightEnd();
	if (IsStill())
		return StillEnd();
	if (IsMoon())
		return MoonEnd();
	if (Fluid->IsRunning())
		return Fluid->Progress().cut ? Fluid->Progress().until - Contact.seconds : 24 * 3600; // as far as the air is worked out
	const impact::Summary& S = Simulation->summary();
	double Seen = FMath::Max(S.settledSeconds * 1.2, Simulation->blastArrival(ObserverM, ObserverBearing()) * 1.1);
	if (const std::optional<impact::CloudCause> Cause = Digging())
		Seen = FMath::Max(Seen, Cause->untilS()); // by then the cloud has stopped climbing, or has fallen back
	for (const impact::Zone& Zone : Zones())
		if (Zone.main)
			Seen = FMath::Max(Seen, Zone.seconds * 1.1);
	if (UImpactOcean::CanRaise(*Simulation))
		return 24 * 3600; // waves cross the oceans in a day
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
	bAutoRate = true;
}

double AImpactScene::SuggestedDistance() const
{
	FVector Target;
	if (IsNuclear())
		return NuclearDistance(Target);
	if (IsQuake())
		return QuakeDistance(Target);
	if (IsStar())
		return StarDistance(Target);
	if (IsVolcano())
		return VolcanoDistance(Target);
	if (IsSolar())
		return SolarDistance(Target);
	if (IsWarmth())
		return PassDistance(Target);
	if (IsStill() || IsMoon())
		return StillDistance(Target);
	const impact::Summary& S = Simulation->summary();
	const impact::Frame Frame = Simulation->frameAt(Time);
	const FVector Asteroid = AsteroidAt(FMath::Min(Time, 0.0));
	const double Diving = Time < 0 ? 2.6 * FMath::Max(Asteroid.Z, -Asteroid.X * 0.7) : 0;
	// Follows the cloud up, as far as it is in the picture.
	const impact::CloudFilm::Frame Picture = Time < 0 ? impact::CloudFilm::Frame() : CloudNow();
	const double Rising = FMath::Max(2.3 * CloudGrownM(Picture), 2.2 * Picture.cloudRadiusM);
	if (S.outcome == impact::Outcome::Airburst) // with its trail, which gets much wider than it is at first
		return FMath::Max3(S.burstAltitudeM * 3.2, 12 * WakeWideM, FMath::Max(Diving, Rising));
	const double Crater = Fluid->IsRunning() ? S.transientDiameterM.best * 3.4 : Simulation->splash() ? 5 * Simulation->splash()->radiusM() : FMath::Max(S.craterDiameterM.best * 2.4, 200.0);
	if (Time < 0)
		return FMath::Max(Crater * 2, Diving);
	return Fluid->IsRunning() ? Crater : FMath::Max3(Crater, Rising, FireballDrawnM(Frame) * 4 * Frame.fireballHeat);
}

FVector AImpactScene::SuggestedTarget() const
{
	FVector Target;
	if (!IsRock())
	{
		IsNuclear() ? NuclearDistance(Target) : IsQuake() ? QuakeDistance(Target) : IsVolcano() ? VolcanoDistance(Target) : IsSolar() ? SolarDistance(Target) : IsWarmth() ? PassDistance(Target) : IsStill() || IsMoon() ? StillDistance(Target) : StarDistance(Target);
		return Target;
	}
	const impact::Summary& S = Simulation->summary();
	const FVector P = AsteroidAt(FMath::Min(Time, 0.0));
	if (S.outcome == impact::Outcome::Airburst && Time < 0)
		return FVector(P.X * 0.5, 0, FMath::Max(S.burstAltitudeM, P.Z) * 0.5);
	if (S.outcome == impact::Outcome::Airburst)
	{
		const impact::CloudFilm::Frame Now = CloudNow();
		const double Middle = FMath::Max(S.burstAltitudeM * 0.5, 0.53 * CloudGrownM(Now));
		return FVector(CloudAxis(FMath::Max(Middle, S.burstAltitudeM), Now).X, 0, Middle);
	}
	return Time < 0 ? P * 0.5 : FVector(0, 0, 0.53 * CloudNow().cloudTopM);
}

double AImpactScene::FireballDrawnM(const impact::Frame& Frame) const
{
	return bShowFireball && Frame.fireballRadiusM < 0.25 * impact::kEarthRadiusM ? Frame.fireballRadiusM : 0;
}

void AImpactScene::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	TickComet();
	if (IsNuclear())
		TickNuclear();
	if (IsQuake())
		TickQuake();
	if (IsStar())
		TickStar();
	if (IsVolcano())
		TickVolcano();
	if (IsSolar())
		TickSolar();
	if (IsPass())
		TickPass();
	if (IsSunlight())
		TickSunlight();
	if (IsStill())
		TickStill();
	if (IsMoon())
		TickMoon();
	FollowHome();
	bWaiting = false;
	if (bPlaying && Setup == ESetup::None && !Ready.IsOn())
	{
		DanceS += DeltaSeconds;
		if (bAutoRate)
			Rate = BestRate();
		double Next = Time + DeltaSeconds * Rate;
		if (Fluid->IsRunning())
		{
			// Do not run ahead of the simulation.
			const impact::FluidProgress Run = Fluid->Progress();
			const double Known = Run.seconds - (FluidSeconds() - Time);
			if (!Run.finished && Next > Known)
			{
				bWaiting = true;
				Next = FMath::Max(Time, Known);
			}
		}
		if ((IsPass() && !Wanderer.IsCurrent()) || (IsSunlight() && !Dimmer.IsCurrent()) || (IsStill() && (!Brake.Known() || (Brake.Slowing().sudden && (!Brake.Rush() || (!Brake.Rush()->progress().finished && Next > Brake.Rush()->progress().seconds))))) || (IsMoon() && (!Orbiter.Sea() || (!Orbiter.Sea()->progress().finished && Next > Orbiter.Sea()->progress().seconds))))
		{
			bWaiting = true;
			Next = Time;
		}
		SetTime(Next);
		if (Time >= EndTime())
		{
			bPlaying = false;
			bPlayedOut = Setup == ESetup::None;
		}
	}
	bPlayedOut &= !bPlaying && Time >= EndTime() - 0.01;

	FVector Eye(0, -1e6, 1e6);
	FRotator Look;
	if (const APlayerController* Player = GetWorld()->GetFirstPlayerController())
		Player->GetPlayerViewPoint(Eye, Look);
	const double ViewM = Eye.Size() / Cm;
	// Sky light has no business reaching the night side, so fade it as the view leaves the atmosphere.
	const double AltitudeM = (Eye / Cm + FVector(0, 0, impact::kEarthRadiusM)).Size() - impact::kEarthRadiusM;
	const double Space = FMath::SmoothStep(40000.0, 900000.0, AltitudeM);
	SkyLight->SetIntensity(static_cast<float>(FMath::Lerp(1.0, 0.03, Space)));
	// By night they can be seen from the ground too.
	if (const char* Now = Famous(); Now != HourOf)
		HourOf = Now, bOwnHour = false;
	if (bHours)
		Sun->SetIntensity(5); // whatever dims it begins from there
	const FVector Overhead = (Eye / Cm + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal();
	const double Night = IsSolar() ? 0.5 * FMath::SmoothStep(0.1, 0.25, -FVector::DotProduct(Overhead, ToSun())) : IsMoon() && bLookFromHome ? 0.5 * FMath::SmoothStep(3.0, 5.0, -FMath::LogX(10, FMath::Max(MoonlightAtHome().Sun, 1e-9))) : bLookFromHome && HasHours() ? 0.5 * DaytimeAtHome().Starry * (1 - Heavens.Share()) : 0;
	StarMaterial->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(FMath::Max(Night, FMath::SmoothStep(60000.0, 250000.0, AltitudeM))));
	SetSphere(Stars, Eye / Cm, FVector(IsMoon() ? 1e9 : 2e8)); // behind the Moon
	// The map is lit from behind the viewer's left shoulder, wherever on Earth it is.
	const FQuat Behind = Look.Quaternion() * FRotator(-28, 32, 0).Quaternion(), Usual = FRotator(-28, 20, 0).Quaternion();
	const double Later = IsVolcano() && !bLookFromHome ? VolcanoLater() : 0;
	const bool bStarlit = IsWarmth() && !bLookFromHome && Setup == ESetup::None && Lamps().All() < impact::kStarlight; // which comes from all around
	Sun->SetRelativeRotation((bFromAbove || bStarlit ? Behind : IsSolar() ? (-ToSun()).Rotation().Quaternion() : bLookFromHome && HasHours() ? (-DaytimeAtHome().ToSun).Rotation().Quaternion() : IsEverywhere() ? (-ToLamp(impact::Orb::Sun)).Rotation().Quaternion() : Later > 0 ? FQuat::Slerp(Usual, Behind, Later) : Usual).Rotator());
	const impact::Frame Frame = Simulation->frameAt(Time);

	Sun->SetDynamicShadowDistanceMovableLight((bLookFromHome ? 2250 : FMath::Min(ViewM * 3, 2e6)) * Cm);
	UpdateAir();
	if (const bool bWhole = bFromAbove || IsSolar() || IsVolcano() || (IsEverywhere() && !bLookFromHome) || (bLookFromHome && HasHours()); bWhole != Daylight->IsVisible())
	{
		Daylight->SetVisibility(bWhole);
		Sun->SetLightingChannels(!bWhole, false, bWhole); // nothing is on the last one
	}
	Daylight->SetRelativeRotation(Sun->GetRelativeRotation());
	Daylight->SetDynamicShadowDistanceMovableLight(Sun->DynamicShadowDistanceMovableLight);
	Daylight->SetIntensity(Sun->Intensity);

	const double Settled = Simulation->splash() ? Simulation->splash()->calmSeconds() : Simulation->summary().settledSeconds;
	const double Shown = IsNuclear() ? FMath::Clamp(SinceBurst(), 0.0, Bombs.Bomb().summary().craterSeconds) : !IsRock() || Fluid->IsRunning() ? 0.0 : FMath::Clamp(Time, 0.0, Settled);
	if (Event != LaidFor)
	{
		// Or it would keep those of a giant asteroid, whose wide flat pieces dip far below the feet of whoever stands there.
		LaidFor = Event;
		LayRings();
	}
	Hills->Show(ToEarth(bLookFromHome ? ObserverOut() : FVector::UpVector), bSatellite && Setup == ESetup::None && !bNothingYet && CanHaveHills(), ToEarth(ToLight()));
	UpdateHomeGround();
	if (bGroundDirty || Shown != GroundTime)
	{
		GroundTime = Shown;
		bGroundDirty = false;
		UpdateGround();
	}
	UpdateHouses();
	UpdateCity(ViewM);
	UpdateBlaze(ViewM);
	if (bLookFromHome)
	{
		// The waves on the water around: where the eye is in them, and their own clock.
		const FVector Out = ObserverOut(), Along = FVector::CrossProduct(Out, FMath::Abs(Out.X) < 0.9 ? FVector::ForwardVector : FVector::RightVector).GetSafeNormal(), Across = FVector::CrossProduct(Out, Along);
		const FVector There = Eye / Cm + FVector(0, 0, impact::kEarthRadiusM) - Out * impact::kEarthRadiusM;
		GroundMaterial->SetVectorParameterValue(TEXT("SeaAlong"), FLinearColor(Along));
		GroundMaterial->SetVectorParameterValue(TEXT("SeaAcross"), FLinearColor(Across));
		GroundMaterial->SetVectorParameterValue(TEXT("SeaAt"), FLinearColor(static_cast<float>(There | Along), static_cast<float>(There | Across), static_cast<float>(FMath::Fmod(FPlatformTime::Seconds(), 1000.0)), 1));
	}
	else
		GroundMaterial->SetVectorParameterValue(TEXT("SeaAt"), FLinearColor(0, 0, 0, 0));
	UpdateTrail(Frame, Eye, ViewM);
	UpdateWake();
	UpdateCurtain(Frame);
	const impact::NuclearFrame Explosion = IsNuclear() ? ExplosionNow() : impact::NuclearFrame();
	if (!IsVolcano())
		UpdateCloud(Explosion, Frame);
	else
		StoppedDown = CloudFills = 0; // or it would stay as dark as the last fireball left it
	if (IsNuclear())
		UpdateExplosion(Explosion);
	else if (IsRock())
		UpdateSpheres(Frame, Eye, ViewM);
	Imagery->Show(PicturesAt(), bSatellite && !bNothingYet); // the start screen asks nobody for pictures
	FollowBlast();
	FollowSky();
	Haze.Tick(HazeOf(), IsRock() && !IsComet() && Setup == ESetup::None ? Simulation.Get() : nullptr, LatitudeDeg, LongitudeDeg, IsComet() && Setup == ESetup::None && Swarm.IsCurrent() ? Swarm.Known()->Comet : nullptr);
	FollowSea();
	Progress.Follow(*this);
	const bool bWasStopping = Ready.GetState() == FImpactReady::EState::Stopping;
	Ready.Follow(*this);
	if (bWasStopping && Ready.GetState() == FImpactReady::EState::Done)
		Play(); // somebody who does not want to wait for the rest does not want to press another button either
	if (UGameViewportClient* View = GetWorld()->GetGameViewport())
		View->bDisableWorldRendering = Ready.IsWorking(); // nobody sees it, and the simulations need the computer
	UpdateMaterials(Frame);
	if (IsNuclear())
		PaintNuclear(Explosion);
	if (IsQuake() || IsStar() || IsVolcano() || IsSolar() || IsEverywhere())
		PaintQuake();
	EyeStops = -DazzledStops - StoppedDown - DaylightStops(ViewM);
	if (IsVolcano())
		UpdateVolcano(Eye);
	else if (Veil->IsVisible() || bVeiled)
	{
		Veil->SetVisibility(false);
		GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, 0, 0));
		Sun->SetIntensity(5);
	}
	bVeiled = IsVolcano();
	UpdateShade();
	if (IsStar())
		UpdateStar(Eye);
	UpdateSolar(Space, Eye);
	UpdateWarmth(Space);
	UpdateStill(Eye);
	UpdateMoon();
	UpdateHours();
	// Slightly behind first contact there is nothing to simulate, only undisturbed ground.
	const bool bMeasured = IsOverlayOn();
	Fluid->Show(FluidSeconds(), Eye / Cm, bShowDebris && !bMeasured, bShowSky && !bCutaway && !bMeasured && !bHours, bCutaway); // at home it is seen from below

	// The colours of a measured map have to be those of its key, so nothing may come between them and the screen.
	Overlay->Follow(*this, ViewMiddle, ViewReachM);
	for (UMaterialInstanceDynamic* Material : {GroundMaterial.Get(), Fluid->SurfaceMaterial.Get()})
		Overlay->Apply(Material, *this, bMeasured);
	Sky->SetVisibility(!bMeasured);
	SkyLight->SetVisibility(!bMeasured); // it lights by the sky, and complains on the screen when there is none
	// Shadows cost as much for a light that is out, or when there is only the smooth globe, which cannot throw one on itself. Nobody sees the
	// shadow of a light that gives less than a hundredth of what the brightest one does.
	const bool bHasCrater = GroundTime > 0 && ((IsRock() && !Fluid->IsRunning()) || (IsNuclear() && Bombs.Bomb().summary().craterRadiusM.best > 0));
	const bool bHasCasters = !bMeasured && (Houses->IsShown() || City->IsShown() || Rock->IsVisible() || Fluid->IsRunning() || bHasCrater);
	const auto Given = [](const UDirectionalLightComponent* Light) { return Light->Intensity * FLinearColor(Light->LightColor).GetLuminance(); };
	const float BySun = Daylight->IsVisible() ? 0 : Given(Sun), ByDay = Daylight->IsVisible() ? Given(Daylight) : 0, ByFlare = Flare->IsVisible() ? Given(Flare) : 0;
	const float Seen = FMath::Max(1e-4f, 0.01f * FMath::Max3(BySun, ByDay, ByFlare));
	for (const auto& [Light, Gives] : {std::pair(Sun.Get(), BySun), std::pair(Daylight.Get(), ByDay), std::pair(Flare.Get(), ByFlare)})
		if (const bool bWant = bHasCasters && Gives > Seen; bWant != static_cast<bool>(Light->CastShadows))
			Light->SetCastShadows(bWant);
	FPostProcessSettings& Lens = Post->Settings;
	// Shade in corners only shows between houses, and close to a crater or to flying rock.
	const bool bNeedAO = !bMeasured && (Houses->IsShown() || City->IsShown() || (!bFromAbove && (Fluid->IsRunning() || bHasCrater)));
	Lens.bOverride_AmbientOcclusionIntensity = !bNeedAO;
	Lens.AmbientOcclusionIntensity = 0.0f;
	Lens.BloomIntensity = bMeasured ? 0 : 0.8f;
	static const IConsoleVariable* Exposure = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.Bias"));
	if (!FMath::IsFinite(EyeStops))
		EyeStops = 0; // rather than a black picture
	Lens.bOverride_AutoExposureBias = bMeasured || EyeStops != 0;
	Lens.AutoExposureBias = bMeasured ? 0 : (Exposure ? Exposure->GetFloat() : 1.f) + static_cast<float>(EyeStops);
	Cloud->Meter(Lens.bOverride_AutoExposureBias ? Lens.AutoExposureBias : Exposure ? Exposure->GetFloat() : 1.f);
	Lens.VignetteIntensity = bMeasured ? 0 : 0.2f;
	Lens.bOverride_ToneCurveAmount = Lens.bOverride_ExpandGamut = Lens.bOverride_BlueCorrection = bMeasured;
	Lens.ToneCurveAmount = Lens.ExpandGamut = Lens.BlueCorrection = 0;
	UpdateSound(DeltaSeconds);
}

// By day photographers set the time in seconds to one part of the speed of the film, and the lens to f/16. Then a grey card that sends back
// 18% of the sunlight comes out as just that grey, sand stays sand, and a white cloud keeps its shades. The scene is as it was drawn to begin
// with, 1.35 steps brighter, where that does not hold: at night, and far above the Earth.
double AImpactScene::DaylightStops(double ViewM) const
{
	constexpr double Stops = 1.35;
	if (bLookFromHome)
		return IsStar() ? 0 : HasHours() || IsSolar() ? Stops * FMath::SmoothStep(-6.0, 8.0, DaytimeAtHome().SunHighDeg) : Stops;
	if (bFromAbove)
		return 0;
	// Seen from above, the land fills the picture. The meter of a camera sees that a forest is darker than the grey card, and takes most of that
	// back. It also sees that the land lies flat under a Sun that is not overhead, where the card would be held up to it: with the blue sky,
	// which gives about a seventh of what the Sun does. How much of it all the meter takes back is our own.
	const double High = FMath::Max(0.05, -Sun->GetComponentTransform().GetUnitAxis(EAxis::X).Z), Lit = FMath::Min(1.0, High + 0.15);
	const double Land = Imagery->Reflects(), Back = 0.8 * FMath::Log2(0.18 / (FMath::Max(Land > 0 ? Land : 0.12, 0.01) * Lit));
	// Whoever photographs an explosion does not want its cloud white, and leaves the land as dark as it is.
	const double ForLand = (1 - 0.75 * FMath::Min(CloudFills, 1.0)) / (1 + ShoneSuns);
	return (Stops - FMath::Clamp(Back, 0.0, 1.8) * ForLand) * (1 - FMath::SmoothStep(1e5, 6e5, ViewM));
}

std::vector<double> AImpactScene::SurfaceHeights(const std::vector<double>& DistancesM, double Seconds) const
{
	return Simulation->splash() ? Simulation->splash()->profile(DistancesM, Seconds) : Simulation->groundProfile(DistancesM, Seconds);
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
	const auto Profile = [this](const std::vector<double>& Distances) {
		if (IsRock())
			return SurfaceHeights(Distances, GroundTime);
		std::vector<double> Out;
		if (!IsNuclear())
			Out.resize(Distances.size());
		else for (const double R : Distances)
			Out.push_back(Bombs.Bomb().groundHeight(R, GroundTime));
		return Out;
	};
	std::vector<double> Heights = Profile(RingM), Low = Profile(Before), High = Profile(After);
	if (Fluid->IsRunning())
	{
		// Level, and tucked just under the edge of the simulated patch where the two overlap.
		Low.assign(Rows, 0.0);
		High = Low;
		for (int32 i = 0; i < Rows; ++i)
			Heights[i] = -0.08 * FluidSpacing() * (1 - FMath::SmoothStep(RingM[0], RingM[0] + 3 * FluidSpacing(), RingM[i]));
	}

	static const TArray<FVector2D> Compass = [] {
		TArray<FVector2D> Out;
		for (int32 i = 0; i <= Segments; ++i)
			Out.Add(FVector2D(FMath::Cos(UE_DOUBLE_TWO_PI * (i % Segments) / Segments), FMath::Sin(UE_DOUBLE_TWO_PI * (i % Segments) / Segments)));
		return Out;
	}();
	// Out of the way of the hills, which HomeGround has.
	const double DeepM = HasHills() ? FMath::Max(ZeroM, 0.0) + 600 : 0, Shaped = RimM();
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
			FVector& Point = GroundPoints[Row * Columns + Column] = OnGlobe(RingM[Row], Heights[Row], C.X, C.Y);
			if (DeepM > 0 && RingM[Row] > Shaped)
			{
				const double Covered = 1 - FMath::SmoothStep(0.90, 0.98, Hills->Along(ToEarth((Point / Cm + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal())).Size() / Hills->Get()->reachM());
				Point = OnGlobe(RingM[Row], Heights[Row] - DeepM * Covered * FMath::SmoothStep(1.0, 1.6, RingM[Row] / Shaped), C.X, C.Y);
			}
			GroundNormals[Row * Columns + Column] = FVector(Out * C.X, Out * C.Y, Up);
		}
	}
	Ground->UpdateMeshSection(0, GroundPoints, GroundNormals, {}, {}, {});
}

double AImpactScene::RimM() const { return RingM[Fluid->IsRunning() ? 0 : InnerRings - 1] * 1.2; }

// Not where the ground is melted or the sea comes over it, and not on the map.
bool AImpactScene::HasHills() const
{
	return CanHaveHills() && Hills->Get();
}

bool AImpactScene::CanHaveHills() const { return bShowHills && !bFromAbove && !Fluid->IsRunning() && !IsStill() && !IsMoon() && !(IsRock() && Simulation->splash()); }

double AImpactScene::HillM(const FVector& Out) const
{
	if (!HasHills())
		return 0;
	const FVector2D Place = Hills->Along(ToEarth(Out));
	const double Reach = Hills->Get()->reachM(), Rim = RimM();
	if (Place.Size() > Reach)
		return 0;
	// Level around a crater, whose shape is for level ground.
	const double Apart = impact::kEarthRadiusM * FMath::Atan2(FVector2D(Out.X, Out.Y).Size(), Out.Z);
	return Hills->Get()->groundM(Place.X, Place.Y, ZeroM) * FMath::SmoothStep(Rim, 2 * Rim, Apart) * (1 - FMath::SmoothStep(0.8, 1.0, Place.Size() / Reach));
}

bool AImpactScene::IsBehindHill(const FVector& Eye, const FVector& There) const
{
	if (!HasHills())
		return false;
	// In steps that grow with the distance from the place, for it is mostly the slope right before it that hides it.
	const double Apart = FVector::Distance(Eye, There);
	for (double Step = 150, Along = Step; Along < Apart; Step = FMath::Max(Step, 0.05 * Along), Along += Step)
	{
		const FVector Here = FMath::Lerp(There, Eye, Along / Apart);
		const double High = Here.Size(), Above = High - impact::kEarthRadiusM;
		if (Above + ZeroM > 8900) // nothing on Earth reaches up here, and the line only climbs from now on
			return false;
		if (HillM(Here / High) > Above + 20)
			return true;
	}
	return false;
}

// The globe is made of flat pieces up to hundreds of kilometres wide, which dip well below a true sphere. Somebody
// standing on it needs rounder ground around them, out past the horizon. It also has the hills.
void AImpactScene::UpdateHomeGround()
{
	const impact::Terrain* Land = HasHills() ? Hills->Get() : nullptr;
	if (Land)
	{
		const FVector2D Zero = Hills->Along(ToEarth(FVector::UpVector));
		ZeroM = Zero.Size() < 0.1 * Land->reachM() ? Land->heightM(Zero.X, Zero.Y) : Land->placeM();
	}
	HomeGround->SetVisibility(bLookFromHome || Land);
	const FVector Up = Land ? FromEarth(Hills->Place()) : ObserverOut(), Centre(0, 0, -impact::kEarthRadiusM);
	const double Shaped = RimM(), Flood = FloodM();
	SunkM = FMath::Max(0.0, Shaped - ObserverM); // out of the way where the ground has a shape of its own
	if (HomeLaid.Hills != Land || HomeLaid.ZeroM != ZeroM)
		bGroundDirty = true;
	if (!HomeGround->IsVisible())
	{
		HomeLaid = {};
		return;
	}
	if (HomeLaid.Out == Up && HomeLaid.ShapedM == Shaped && (HomeLaid.FloodM > 0) == (Flood > 0) && HomeLaid.Hills == Land && HomeLaid.ZeroM == ZeroM)
	{
		// The sea is smooth, so with the tide all of it only goes up and down.
		if (const FVector There = Up * ((Flood - HomeLaid.FloodM) * Cm); !HomeGround->GetRelativeLocation().Equals(There, 0.1))
			HomeGround->SetRelativeLocation(There);
		return;
	}
	HomeLaid = {Up, Shaped, Flood, ZeroM, Land};
	HomeGround->SetRelativeLocation(FVector::ZeroVector);
	const FVector Side = FVector::CrossProduct(Up, FMath::Abs(Up.X) < 0.9 ? FVector::ForwardVector : FVector::RightVector).GetSafeNormal(), Front = FVector::CrossProduct(Up, Side); // the other way round it would only be seen from below
	const double Furthest = Land ? Land->reachM() : 500e3;
	TArray<FVector> Points, Normals;
	Points.SetNumUninitialized(HomeRings * (HomeSegments + 1)), Normals.SetNumUninitialized(Points.Num());
	ParallelFor(HomeRings, [&](int32 Row) {
		const double Angle = Row == 0 ? 0 : 10 * FMath::Pow(Furthest / 10, static_cast<double>(Row) / (HomeRings - 1)) / impact::kEarthRadiusM;
		for (int32 Column = 0; Column <= HomeSegments; ++Column)
		{
			const double Around = UE_DOUBLE_TWO_PI * (Column % HomeSegments) / HomeSegments;
			const FVector Out = Up * FMath::Cos(Angle) + (Side * FMath::Cos(Around) + Front * FMath::Sin(Around)) * FMath::Sin(Angle);
			const double Away = impact::kEarthRadiusM * FMath::Atan2(FVector2D(Out.X, Out.Y).Size(), Out.Z);
			Points[Row * (HomeSegments + 1) + Column] = (Centre + Out * (impact::kEarthRadiusM + (Flood > 0 ? Flood : HillM(Out) - FMath::Max(0.0, Shaped - Away)))) * Cm;
			Normals[Row * (HomeSegments + 1) + Column] = Out;
		}
	});
	HomeGround->UpdateMeshSection(0, Points, Normals, {}, {}, {});
}

void AImpactScene::UpdateTrail(const impact::Frame& Frame, const FVector& Eye, double ViewM)
{
	const bool bSeen = IsRock() && Time < 3 * FMath::Loge(255.0); // it fades away
	Trail->SetVisibility(bSeen);
	if (!bSeen)
		return;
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
		const uint8 Alpha = static_cast<uint8>(255 * FMath::Clamp(Heat, 0.0, 1.0) * FMath::Exp(-FMath::Max(Time, 0.0) / 3));
		Points.Append({Centre - Side, Centre + Side});
		Colours.Append({FColor(255, 170, 90, Alpha), FColor(255, 170, 90, Alpha)});
	}
	Trail->UpdateMeshSection(0, Points, {}, {}, Colours, {});
}

// How thick the trail is, how much dust there is in it and how long it takes to come follow from the energy that goes into each metre
// of the path. How it spreads and rises afterwards, and its billows, are drawn.
void AImpactScene::UpdateWake()
{
	const bool bThere = IsRock() && Setup == ESetup::None && !bFromAbove && Simulation->summary().outcome == impact::Outcome::Airburst;
	Wake->SetVisibility(bThere);
	if (!bThere)
		return;
	if (WakeOf != Simulation.Get() || WakeShortM != Simulation->summary().blastShortM)
	{
		WakeOf = Simulation.Get(), WakeShortM = Simulation->summary().blastShortM;
		Wake->ClearAllMeshSections();
		const std::vector<impact::Simulation::Wake> Path = Simulation->wake();
		TArray<FVector> Points, Normals;
		TArray<int32> Triangles;
		TArray<FVector2D> Across, Along, Own, Slopes;
		double Most = 0, Metres = 0;
		WakeWideM = 0;
		for (const impact::Simulation::Wake& W : Path)
			Most = FMath::Max(Most, W.joulesPerM);
		FVector Behind = FVector::ZeroVector;
		const double Lean = FMath::DegreesToRadians(Scenario.angleDeg);
		for (const impact::Simulation::Wake& W : Path)
		{
			const FVector At(-W.downrangeM, 0, W.altitudeM);
			if (W.joulesPerM < 0.004 * Most || (Points.Num() && FVector::Distance(At, Behind) < 300))
				continue;
			Metres += Points.Num() ? FVector::Distance(At, Behind) : 0;
			Behind = At, WakeWideM = FMath::Max(WakeWideM, W.radiusM);
			constexpr double StopsM2Kg = 200; // light stopped by a kilogram of grains some micrometres wide
			for (const double Side : {-1.0, 1.0})
			{
				Points.Add(At * Cm);
				Normals.Add(FVector::UpVector);
				Across.Add(FVector2D(Side, W.radiusM));
				Along.Add(FVector2D(Metres, StopsM2Kg * W.dustKgPerM / (2 * W.radiusM)));
				Own.Add(FVector2D(W.joulesPerM / Most, W.timeSeconds));
				Slopes.Add(FVector2D(FMath::Cos(Lean), -FMath::Sin(Lean)));
			}
			if (const int32 V = Points.Num() - 2; V > 0)
				Triangles.Append({V - 2, V - 1, V + 1, V - 2, V + 1, V});
		}
		if (!Triangles.IsEmpty())
		{
			Wake->CreateMeshSection(0, Points, Triangles, Normals, Across, Along, Own, Slopes, {}, {}, false);
			Wake->SetMaterial(0, WakeMaterial);
		}
	}
	const FVector Shines = ToLight();
	WakeMaterial->SetVectorParameterValue(TEXT("Along"), FLinearColor(1, 0, 0, 0));
	WakeMaterial->SetVectorParameterValue(TEXT("Up"), FLinearColor(0, 0, 1, static_cast<float>(Time)));
	// Where the cloud of the explosion is simulated, it is made of the same dust.
	const double Taken = Setup == ESetup::None && !IsOverlayOn() ? CloudShare(Simulation->frameAt(Time)) : 0;
	WakeMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(Shines.X, Shines.Y, Shines.Z, static_cast<float>(1 - Taken)));
}

double AImpactScene::ShineOn(const FVector& Out, FVector& ToFire) const
{
	if (!IsRock() || Setup != ESetup::None)
		return 0;
	const impact::Simulation::Shine S = Simulation->shineAt(Time);
	const FVector There = FVector(-S.downrangeM, 0, S.altitudeM) - (Out * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM));
	ToFire = There.GetSafeNormal(1e-6, FVector::UpVector);
	return S.watts > 0 && FVector::DotProduct(ToFire, Out) > 0 ? S.wattsPerM2(FMath::Max(There.Size(), 100.0)) / 1000 : 0;
}

// Eqs. 32-35: a 3000 K ball that fades as its heat is spent.
FLinearColor AImpactScene::FireballLight(const impact::Frame& Frame) const
{
	const impact::Colour Hot = impact::glowColour(3000);
	return FLinearColor(Hot.r, Hot.g, Hot.b) * static_cast<float>(FMath::Pow(2, DazzledStops) * 1.2 * Frame.fireballHeat * (1 - CloudShare(Frame)));
}

void AImpactScene::UpdateCurtain(const impact::Frame& Frame)
{
	const impact::Summary& S = Simulation->summary();
	const std::vector<impact::Debris> Sheet = bShowDebris && IsRock() && !bFromAbove && !Fluid->IsRunning() && !(bHours && ObserverM > 2500e3) ? Simulation->debrisAt(Time) : std::vector<impact::Debris>();
	Curtain->SetVisibility(Sheet.size() >= 2);
	if (Sheet.size() < 2)
		return;
	TArray<FVector> Points;
	TArray<FColor> Colours;
	TArray<FVector2D> Marks; // what a piece of the sheet keeps while it flies: its direction, and where it came from
	const impact::Splash* Splash = Simulation->splash();
	const double Edge = FMath::Max(Splash ? Splash->radiusM() : S.transientDiameterM.best / 2, 1.0);
	Points.Reserve(CurtainRings * (CurtainSegments + 1));
	Colours.Reserve(CurtainRings * (CurtainSegments + 1));
	for (int32 Row = 0; Row < CurtainRings; ++Row)
	{
		// The mesh has a fixed number of rings, so any that are not needed collapse onto the last one.
		const impact::Debris& D = Sheet[FMath::Min<size_t>(Row, Sheet.size() - 1)];
		const impact::Colour Hot = impact::glowColour(D.temperatureK);
		const auto Byte = [](double V) { return static_cast<uint8>(255 * FMath::Clamp(V, 0.0, 1.0)); };
		const FColor Colour(Byte(Hot.r), Byte(Hot.g), Byte(Hot.b), Byte(FMath::Loge(1 + FMath::Min(-FMath::Loge(FMath::Max(1 - D.opacity, 1e-16)), 36.0)) / FMath::Loge(37.0)));
		for (int32 Column = 0; Column <= CurtainSegments; ++Column)
		{
			const double Around = UE_DOUBLE_TWO_PI * Column / CurtainSegments;
			Points.Add(OnGlobe(D.distanceM, D.heightM, FMath::Cos(Around), FMath::Sin(Around)));
			Colours.Add(Colour);
			Marks.Add(FVector2D(static_cast<double>(Column) / CurtainSegments, D.launchM / Edge));
		}
	}
	Curtain->UpdateMeshSection(0, Points, {}, Marks, Colours, {});
	const FVector ToSun = ToLight();
	DustMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(static_cast<float>(ToSun.X), static_cast<float>(ToSun.Y), static_cast<float>(ToSun.Z)));
	// A crater is dug out of the uppermost third of what will be its depth, and that third is a tenth of its width:
	// Melosh (1989), Impact Cratering. So much of what flies is water.
	DustMaterial->SetScalarParameterValue(TEXT("Wet"), Splash ? 1.f : static_cast<float>(FMath::Clamp(Scenario.waterDepthM / (0.1 * 2 * Edge), 0.0, 1.0)));
	DustMaterial->SetScalarParameterValue(TEXT("Inner"), static_cast<float>(Sheet.back().launchM / Edge));
	DustMaterial->SetScalarParameterValue(TEXT("Outer"), static_cast<float>(Sheet.front().launchM / Edge));
	FLinearColor Fire = FireballLight(Frame);
	Fire.A = static_cast<float>(Frame.fireballHeat > 0 ? FireballDrawnM(Frame) * Cm : 0);
	DustMaterial->SetVectorParameterValue(TEXT("Fire"), Fire);
	DustMaterial->SetScalarParameterValue(TEXT("Shines"), static_cast<float>(Frame.fireballHeat));
}

void AImpactScene::UpdateSpheres(const impact::Frame& Frame, const FVector& Eye, double ViewM)
{
	const impact::Summary& S = Simulation->summary();
	const impact::EntryPoint& P = Frame.impactor;
	FVector Head = AsteroidAt(Time);
	const bool bAirburst = S.outcome == impact::Outcome::Airburst;

	// After first contact the asteroid ploughs on at its impact speed until it is buried.
	const double Lean = FMath::DegreesToRadians(Scenario.angleDeg);
	if (Time > 0 && !bAirburst)
		Head += FVector(FMath::Cos(Lean), 0, -FMath::Sin(Lean)) * S.finalSpeedMps * Time;
	double Hidden = Time < (bAirburst ? 0 : -SurfaceContactTime()) ? 1 : 0;
	double Width = P.widthM;
	if (Fluid->IsRunning())
	{
		// The back of the asteroid flies on unchanged until the shock from the front arrives, so the cratered
		// surface stays on for that long. It is drawn a little larger to cover the simulated ball inside it.
		Hidden = FluidSeconds() < 0.6 * Scenario.diameterM / Scenario.speedMps ? 1 : 0;
		Width = Scenario.diameterM * 1.12;
	}
	Rock->SetVisibility(Hidden > 0);
	Rock->SetWorldLocationAndRotation(Head * Cm, FRotator(Time * 0.4, 35, 20));
	Rock->SetWorldScale3D(FVector(Width * 0.5 * Cm));
	// Iron, stone, dark rubble, or a comet's soot with ice showing through.
	const double Density = Scenario.densityKgM3;
	const FLinearColor Dark = Density > 6000 ? FLinearColor(0.16f, 0.13f, 0.11f) : Density > 2200 ? FLinearColor(0.10f, 0.092f, 0.082f) : Density > 1250 ? FLinearColor(0.035f, 0.032f, 0.03f) : FLinearColor(0.03f, 0.03f, 0.035f);
	const FLinearColor Light = Density > 6000 ? FLinearColor(0.5f, 0.45f, 0.4f) : Density > 2200 ? FLinearColor(0.36f, 0.34f, 0.31f) : Density > 1250 ? FLinearColor(0.13f, 0.12f, 0.11f) : FLinearColor(0.55f, 0.62f, 0.7f);
	RockMaterial->SetVectorParameterValue(TEXT("Dark"), Dark);
	RockMaterial->SetVectorParameterValue(TEXT("Light"), Light);
	RockMaterial->SetScalarParameterValue(TEXT("Metal"), Density > 6000 ? 0.8f : 0.f);
	RockMaterial->SetScalarParameterValue(TEXT("Rough"), Density > 6000 ? 0.55f : 0.95f);
	const double Heat = FMath::Pow(P.depositionJPerM / PeakDeposition, 0.35);
	// A marker for bodies too small to see, as bright as the energy being released. The model does not
	// calculate this for bodies of 1 km or more, so they get none.
	const bool bMark = Setup == ESetup::None && Time < 0 && Time > Orbit.back().seconds && P.depositionJPerM > 0;
	// The glare reaches six times as far as its core. Drawn at a tenth of the way it looks the same and does not get into the ground.
	const auto Dazzle = [&](const FVector& At, double CoreM) {
		constexpr double Nearer = 0.1;
		DazzleAt = At, DazzleM = CoreM;
		SetSphere(Glow, FMath::Lerp(Eye / Cm, At, Nearer), FVector(6 * CoreM * Nearer));
	};
	Dazzle(Head, bMark ? FMath::Max(P.widthM, ViewM * 0.008 * (0.35 + 0.65 * Heat)) : 0);
	GlowMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, 0.62f, 0.3f) * static_cast<float>(2 + 14 * Heat));
	// How brightly it shines comes from the model. One that falls apart in the air goes on until its energy is gone. It is brighter than any
	// screen: its glare grows with the root of the light.
	if (const impact::Simulation::Shine Now = Setup == ESetup::None ? Simulation->shineAt(Time) : impact::Simulation::Shine(); Now.watts > 0)
	{
		const double Suns = Now.wattsPerM2(FMath::Max(bAirburst ? S.burstAltitudeM : 0.0, 1000.0)) / 1000, Glare = FMath::Sqrt(FMath::Min(Suns, 150.0));
		Dazzle(FVector(-Now.downrangeM, 0, Now.altitudeM), Suns < 1e-3 ? 0.0 : FMath::Max(P.widthM, ViewM * 0.012 * FMath::Min(Glare, 4.0) + ViewM * 0.002));
		GlowMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(1, 0.86f, 0.66f) * static_cast<float>(FMath::Pow(2, DazzledStops) * (3 + 30 * Glare)));
	}

	SetSphere(Fireball, FVector::ZeroVector, FVector(Frame.fireballHeat > 0 && !Fluid->IsRunning() ? FireballDrawnM(Frame) : 0));
	// It is thousands of times as bright as the sky. Close up it is shown as by a camera that is set for it, but not to somebody at home.
	FireballMaterial->SetVectorParameterValue(TEXT("Color"), FireballLight(Frame) * (bLookFromHome ? 16.f : 1.f));
	FireballMaterial->SetScalarParameterValue(TEXT("Boil"), static_cast<float>(FMath::Max(Time, 1e-3)));
	FireballMaterial->SetScalarParameterValue(TEXT("Soft"), static_cast<float>(8 * Frame.fireballRadiusM)); // centimetres

	// A sphere that meets the ground at the blast front. It shows how strongly the shock compresses the air
	// and thins out with the atmosphere above it.
	double Reach = 2 * impact::kEarthRadiusM * FMath::Sin(Frame.blastRadiusM / impact::kEarthRadiusM / 2);
	if (bAirburst)
		Reach = Frame.blastBallM;
	const double Before = bAirburst ? S.blastAltitudeM / FMath::Tan(FMath::DegreesToRadians(Scenario.angleDeg)) - S.blastShortM : 0;
	SetSphere(Blast, FVector(-Before, 0, bAirburst ? S.blastAltitudeM : 0), FVector(bShowBlast && !Fluid->IsRunning() ? Reach : 0));
	BlastMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.78f, 1) * static_cast<float>(2 * (Frame.shockCompression - 1) / 5));
}

// The furthest place where the simulated air blast has raised the pressure by 1 kPa, and how far behind it the pressure is back to normal.
static FVector2D BlastFront(const impact::Air* Air, double Seconds)
{
	FVector2D Front(0, 0);
	double Calm = 0;
	if (Air)
		for (const impact::AirRing& Ring : Air->rings(Seconds))
		{
			if (FMath::Abs(Ring.overpressurePa) > 1000)
				Front = FVector2D(Ring.distanceM, Ring.distanceM - Calm);
			if (Ring.overpressurePa <= 0)
				Calm = Ring.distanceM;
		}
	return Front;
}

double AImpactScene::BlastNowM() const { return !IsRock() && !IsNuclear() ? 0 : IsNuclear() ? Bombs.Bomb().frameAt(SinceBurst()).blastRadiusM.value_or(0) : Fluid->IsRunning() ? BlastFront(Fluid->Air().get(), FluidSeconds()).X : Simulation->frameAt(Time).blastRadiusM; }
double AImpactScene::ShakingNowM() const { return Simulation->frameAt(Time).seismicRadiusM; }

void AImpactScene::UpdateMaterials(const impact::Frame& Frame)
{
	const impact::Summary& S = Simulation->summary();
	const auto Metres = [](double V) { return static_cast<float>(V); };
	const impact::Splash* Splash = IsRock() ? Simulation->splash() : nullptr;
	GroundMaterial->SetVectorParameterValue(TEXT("Fronts"),
		FLinearColor(Metres(Frame.blastRadiusM), Metres(Frame.seismicRadiusM), bFromAbove ? -1e6f : Metres(ObserverM), Splash ? 0.f : Metres(S.transientDiameterM.best)));
	GroundMaterial->SetVectorParameterValue(TEXT("Foam"), Splash && Time > 0 && !bFromAbove && !Fluid->IsRunning() ? FLinearColor(Metres(2 * Splash->radiusM()), Metres(Frame.sprayRadiusM), Metres(Time), Metres(Splash->openingSeconds())) : FLinearColor(0, 0, 0, 0));
	// Damage zones appear as the blast passes.
	const bool bPaint = bShowDamage && !bFromAbove; // the map has rings instead, and leaves the ground to be seen
	const auto Zone = [&](double Pascals) { return bPaint && Time > 0 ? Metres(Simulation->radiusOfOverpressure(Pascals)) : 0.f; };
	Shock->Apply(GroundMaterial, *Simulation, Time, IsRock() && !Fluid->IsRunning());
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"),
		FLinearColor(Zone(26800), Zone(impact::kWindowBreakPa), bPaint ? Metres(Frame.ignitionRadiusM) : 0.f, bShowClouds && !bFromAbove ? 1.f : 0.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Look"), FLinearColor(bShowPlaces ? 1.f : 0.f, bFromAbove ? 0.f : Metres(Frame.ejectaRadiusM), Metres(ClearedM()), 0));
	const double Opening = S.excavationSeconds > 0 ? FMath::Pow(FMath::Clamp(Time / S.excavationSeconds, 0.0, 1.0), 0.36) : 0;
	GroundMaterial->SetVectorParameterValue(TEXT("Melt"), FLinearColor(Frame.meltTemperatureK > 0 && !Splash ? static_cast<float>(impact::kMeltK) : 0.f, Metres(FMath::Max(Time, 0.0)), 0, Metres(S.transientDiameterM.best / 2 * Opening)));

	if (Fluid->IsRunning())
	{
		// Everything the quick model would paint on the ground gives way to the simulation.
		const FVector2D Front = bShowBlast ? BlastFront(Fluid->Air().get(), FluidSeconds()) : FVector2D::ZeroVector;
		const FLinearColor Fronts(Metres(Front.X), Metres(Frame.seismicRadiusM), bFromAbove ? -1e6f : Metres(ObserverM), 0);
		const FLinearColor Zones(0, 0, 0, bShowClouds && !bFromAbove ? 1.f : 0.f);
		for (UMaterialInstanceDynamic* Material : {GroundMaterial.Get(), Fluid->SurfaceMaterial.Get()})
		{
			Material->SetVectorParameterValue(TEXT("Fronts"), Fronts);
			Material->SetVectorParameterValue(TEXT("Since"), FLinearColor(0, 0, Metres(Front.Y), 0));
			Material->SetVectorParameterValue(TEXT("Zones"), Zones);
			Material->SetVectorParameterValue(TEXT("Look"), FLinearColor(bShowPlaces ? 1.f : 0.f, 0, Metres(ClearedM()), bFromAbove ? 0.f : static_cast<float>(Fluid->Bury(Material))));
			Material->SetVectorParameterValue(TEXT("Melt"), FLinearColor(0, 0, 0, 0));
		}
		Fluid->SurfaceMaterial->SetVectorParameterValue(TEXT("View"), FLinearColor(bCutaway ? 1.f : 0.f, FMath::Max(0.f, Metres(FluidSeconds())), 0, 0));
		Fluid->SetSun(ToLight(), FluidSeconds());
	}

	// For looking up the map. The material takes the scene's +X, -Y and +Z, which it calls East, North and Up
	// because that is what they are when the asteroid travels east.
	FLinearColor Towards(-Sun->GetForwardVector());
	Towards.A = static_cast<float>(IsWarmth() && !bFromAbove ? FMath::SmoothStep(2.0, 4.0, -FMath::LogX(10, FMath::Max(Lamps().All(), impact::kStarlight))) + 1 - PeopleLeft() : 0);
	for (UMaterialInstanceDynamic* Material : {GroundMaterial.Get(), Fluid->SurfaceMaterial.Get()})
	{
		Material->SetVectorParameterValue(TEXT("Sun"), Towards);
		Material->SetVectorParameterValue(TEXT("East"), FLinearColor(ToEarth(FVector(1, 0, 0))));
		Material->SetVectorParameterValue(TEXT("North"), FLinearColor(ToEarth(FVector(0, -1, 0))));
		Material->SetVectorParameterValue(TEXT("Up"), FLinearColor(ToEarth(FVector(0, 0, 1))));
		Imagery->Apply(Material, [this](const FVector& Direction) { return FromEarth(Direction); });
		Ocean->Apply(Material);
		Hills->Apply(Material, [this](const FVector& Direction) { return FromEarth(Direction); }, HasHills());
	}
	for (UMaterialInstanceDynamic* Material : {Houses->GetMaterial(), City->GetMaterial()})
	{
		Material->SetVectorParameterValue(TEXT("East"), FLinearColor(ToEarth(FVector(1, 0, 0))));
		Material->SetVectorParameterValue(TEXT("North"), FLinearColor(ToEarth(FVector(0, -1, 0))));
		Material->SetVectorParameterValue(TEXT("Up"), FLinearColor(ToEarth(FVector(0, 0, 1))));
		Imagery->Apply(Material, [this](const FVector& Direction) { return FromEarth(Direction); });
	}
}

// How far from ground zero the air has become too warm for clouds. Drops at 0.3 g per kg of air, as in ordinary clouds, are
// gone once it is about 1.2 K warmer: half of that heat goes into the drops, the other half into what warmer air can hold.
// A shock leaves the air that much warmer where its overpressure was above 70% of an atmosphere (Rankine-Hugoniot, then
// back to the old pressure without loss). The debris of a large impact does the same all around the world, but later.
double AImpactScene::ClearedM() const
{
	constexpr double Warmer = 1.2, Pascals = 0.7 * 101325;
	if (Time <= 0 || (!IsRock() && !IsNuclear()))
		return 0;
	double Far = FMath::Min(BlastNowM(), IsNuclear() ? Bombs.Bomb().radiusOfOverpressure(Pascals) : IsFluid() ? 0.0 : Simulation->radiusOfOverpressure(Pascals));
	if (const std::shared_ptr<const impact::Air> Air = GetAir())
		for (double M = FMath::Max(Far, 1e4); M < 2.001e7; M *= 1.08)
			if (const std::optional<impact::AirRing> Ring = Air->airAt(M, IsFluid() ? FluidSeconds() : Time))
			{
				if (Ring->temperatureK < impact::kCalmAirK + Warmer)
					break;
				Far = M;
			}
	return Far > 1.8e7 ? 3e7 : Far;
}

FString AImpactScene::ExportRoot()
{
#if WITH_EDITOR
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Exports"));
#else
	const TCHAR* Name = TEXT("Common Apocalypse Simulator");
#if PLATFORM_MAC
	// From the App Store it may not touch the Documents. It would get a folder of that name of its own, where nobody looks.
	if (!FPlatformMisc::GetEnvironmentVariable(TEXT("APP_SANDBOX_CONTAINER_ID")).IsEmpty())
		return FString(FPlatformProcess::UserHomeDir()) / TEXT("Downloads") / Name;
#endif
	return FString(FPlatformProcess::UserDir()) / Name; // an installed app may not write next to itself
#endif
}

FString AImpactScene::Export() const
{
	const FString Folder = ExportRoot() / FString(FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M-%S")));
	std::vector<double> Distances = impact::logDistances(100, 1e7, 251);
	const auto Save = [&Folder](const TCHAR* Name, const std::string& Text) {
		return FFileHelper::SaveStringToFile(FString(UTF8_TO_TCHAR(Text.c_str())), *(Folder / Name), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	};
	const auto SaveWaves = [&] {
		if (Ocean->Places().IsEmpty())
			return;
		std::vector<impact::SeaPlace> Places;
		for (const UImpactOcean::FPlace& P : Ocean->Places())
			Places.push_back({P.Name.IsEmpty() ? "your location" : TCHAR_TO_UTF8(*P.Name), P.LatitudeDeg, P.LongitudeDeg, P.Sea});
		Save(TEXT("tsunamis.csv"), impact::seaCsv(Places));
	};
	if (IsNuclear())
	{
		const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
		const FVector2D Here = ObserverPlace();
		if (const FImpactWinter::FKnown* After = YearsAfter(); After && After->Matters())
			Save(TEXT("years_after.csv"), impact::monthsCsv(*After->Years, Here.X, Here.Y));
		return Save(TEXT("summary.json"), impact::toJson(Bombs.Strike(), Bombs.IsReachCurrent() ? Bombs.Reach()->Whole : Bombs.Strike().reach(People.get()), Here.X, Here.Y)) && Save(TEXT("explosions.csv"), impact::burstsCsv(Bombs.Strike())) &&
					   Save(TEXT("effects_by_distance.csv"), impact::effectsCsv(Bombs.Bomb(), impact::logDistances(100, 1e6, 201)))
				   ? Folder
				   : FString();
	}
	if (GetsDark())
		Save(TEXT("years_after.csv"), impact::monthsCsv(DarkYears()->Years, ObserverPlace().X, ObserverPlace().Y));
	if (IsQuake())
	{
		const std::shared_ptr<const impact::People> People = FImpactPlaces::People();
		const std::shared_ptr<const impact::Countries> Lands = FImpactQuake::Countries();
		const FVector2D Here = ObserverPlace();
		if (!Save(TEXT("summary.json"), impact::toJson(Fault.Quake(), Fault.IsReachCurrent() ? Fault.Reach()->Whole : Fault.Quake().reach(People.get(), Lands.get()), Lands.get(), Here.X, Here.Y)) ||
			!Save(TEXT("fault.csv"), impact::patchesCsv(Fault.Quake())) || !Save(TEXT("shaking_by_distance.csv"), impact::shakingCsv(Fault.Quake(), impact::logDistances(1000, 1e7, 201))))
			return FString();
		SaveWaves();
		return Folder;
	}
	if (IsStar())
	{
		const FVector2D Here = ObserverPlace();
		return Save(TEXT("summary.json"), impact::toJson(Bright.Star(), Here.X, Here.Y)) && Save(TEXT("months.csv"), impact::monthsCsv(Bright.Star(), Here.X, Here.Y)) ? Folder : FString();
	}
	if (IsVolcano())
	{
		const FImpactVolcano::FKnown* Known = Mountain.Known();
		const std::shared_ptr<const impact::Weather> Air = FImpactVolcano::Weather();
		const FVector2D Here = ObserverPlace();
		return Known && Air && Save(TEXT("summary.json"), impact::toJson(*Known->Volcano, *Air, Known->bPeople ? &Known->Toll : nullptr, Here.X, Here.Y)) && Save(TEXT("months.csv"), impact::monthsCsv(*Known->Volcano, *Air, Here.X, Here.Y)) ? Folder : FString();
	}
	if (IsSolar())
	{
		const FVector2D Here = ObserverPlace();
		return Save(TEXT("summary.json"), impact::toJson(Gale.Storm(), Here.X, Here.Y)) && Save(TEXT("hours.csv"), impact::hoursCsv(Gale.Storm(), Here.X, Here.Y)) ? Folder : FString();
	}
	if (IsPass())
	{
		const FImpactPass::FKnown* Known = Wanderer.Known();
		const FVector2D Here = ObserverPlace();
		return Known && Save(TEXT("summary.json"), impact::toJson(*Known->Pass, Here.X, Here.Y)) && Save(TEXT("months.csv"), impact::monthsCsv(*Known->Pass, Here.X, Here.Y)) ? Folder : FString();
	}
	if (IsSunlight())
	{
		const FVector2D Here = ObserverPlace();
		return Dimmer.IsCurrent() && Save(TEXT("summary.json"), impact::toJson(*Dimmer.Known()->Years, Here.X, Here.Y)) && Save(TEXT("months.csv"), impact::monthsCsv(*Dimmer.Known()->Years, Here.X, Here.Y)) ? Folder : FString();
	}
	if (IsStill())
	{
		const FImpactStill::FKnown* Known = Brake.Known();
		const FVector2D Here = ObserverPlace();
		return Known && (!Brake.Slowing().sudden || Brake.Rush()) && Save(TEXT("summary.json"), impact::toJson(*Known->Earth, Brake.Slowing(), FImpactPlaces::People().get(), Here.X, Here.Y)) && Save(Brake.Slowing().sudden ? TEXT("first_days.json") : TEXT("years.csv"), Brake.Slowing().sudden ? impact::toJson(*Brake.Rush(), Brake.Toll() ? &*Brake.Toll() : nullptr, Brake.Slowing().turning, Here.X, Here.Y) : impact::yearsCsv(*Known->Earth, Brake.Slowing(), Here.X, Here.Y)) &&
					   (!Brake.Slowing().sudden || Save(TEXT("hours.csv"), impact::hoursCsv(*Brake.Rush(), Here.X, Here.Y))) ? Folder : FString();
	}
	if (IsMoon())
	{
		const FVector2D Here = ObserverPlace();
		return Orbiter.Sea() && Orbiter.Sea()->extremes() && Save(TEXT("summary.json"), impact::toJson(*Orbiter.Sea(), Orbiter.Toll() ? &*Orbiter.Toll() : nullptr, Here.X, Here.Y)) && Save(TEXT("hours.csv"), impact::hoursCsv(*Orbiter.Sea(), Here.X, Here.Y)) ? Folder : FString();
	}
	const impact::Site Place{LatitudeDeg, LongitudeDeg, HeadingDeg, ObserverBearing()};
	if (HasCounted())
		Save(TEXT("pieces.csv"), impact::piecesCsv(*AllPieces()->Comet, AllPieces()->Toll)); // the other files are about the one that is shown
	const bool bSaved = Save(TEXT("summary.json"), impact::toJson(*Simulation, {ObserverM}, &Place)) &&
						Save(TEXT("effects_by_distance.csv"), impact::effectsCsv(*Simulation, Distances)) &&
						Save(TEXT("entry.csv"), impact::entryCsv(*Simulation));
	if (bSaved && Fluid->IsRunning())
	{
		const std::shared_ptr<const impact::Air> Air = Fluid->Air();
		Save(TEXT("fluid.json"), impact::fluidJson(Scenario, Fluid->Settings(), Fluid->Progress(), Air.get()));
		if (Air)
		{
			Save(TEXT("air_and_sky.csv"), impact::airCsv(*Air, {1e6, 2e6, 3e6, 5e6, 7.5e6, 1e7, 1.5e7, 2e7}));
			Save(TEXT("whole_world.csv"), impact::worldCsv(*Air));
			Save(TEXT("your_location.csv"), impact::placeCsv(*Air, ObserverM, ObserverBearing()));
		}
	}
	if (bSaved)
		SaveWaves();
	return bSaved ? Folder : FString();
}
