#include "ImpactFluid.h"

#include "ImpactBake.h"
#include "ImpactCore/Bake.h"
#include "ImpactCore/Sea.h"
#include "ImpactPace.h"
#include "ImpactPicture.h"
#include "ImpactReady.h"
#include "ImpactWork.h"

#include "HAL/PlatformMisc.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double Cm = 100.0;
constexpr double SkyM = 80000.0; // where most falling debris stops and glows
constexpr int32 SkyRings = 120;   // twice the detail of the calculated sky
constexpr int32 SkySegments = 144; // three times
// Distances from ground zero to the far side of Earth, closer together near the middle. The ground's code in
// Art/materials.py has the same numbers.
constexpr int32 BuriedRows = 96, BuriedColumns = 72;
constexpr double InnerM = 2000, FurthestM = 2.1e7;

// Temperature in steps of 10 K up to that of rock vapour, then 100 K, and how much is hidden behind. The materials
// work out the colour.
FColor Heat(double Kelvin, double Alpha)
{
	return FColor(static_cast<uint8>(FMath::Clamp(Kelvin, 0.0, impact::kRockVapourK) / 10), static_cast<uint8>(FMath::Clamp((Kelvin - impact::kRockVapourK) / 100, 0.0, 255.0)), 0, static_cast<uint8>(255 * FMath::Clamp(Alpha, 0.0, 1.0)));
}

// Softens a picture of the surroundings over about one place each way. The first direction follows the last.
void Soften(TArray<FVector2f>& Values, int32 Columns)
{
	const TArray<FVector2f> Was = Values;
	const int32 Rows = Values.Num() / Columns;
	for (int32 Row = 0; Row < Rows; ++Row)
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const auto At = [&](int32 Up, int32 Round) { return Was[FMath::Clamp(Row + Up, 0, Rows - 1) * Columns + (Column + Round + Columns) % Columns]; };
			Values[Row * Columns + Column] = 0.25f * At(0, 0) + 0.125f * (At(1, 0) + At(-1, 0) + At(0, 1) + At(0, -1)) + 0.0625f * (At(1, 1) + At(1, -1) + At(-1, 1) + At(-1, -1));
		}
}

// Leaves room for drawing, of which there is little while the loading screen is up.
int32 SolverThreads() { return FMath::Max(1, FPlatformMisc::NumberOfCoresIncludingHyperthreads() - (FImpactReady::IsWanted() ? 1 : 4)); }

bool Same(const impact::Scenario& A, const impact::Scenario& B)
{
	return A.diameterM == B.diameterM && A.densityKgM3 == B.densityKgM3 && A.speedMps == B.speedMps && A.angleDeg == B.angleDeg && A.targetDensityKgM3 == B.targetDensityKgM3 && A.waterDepthM == B.waterDepthM && A.strengthPa == B.strengthPa;
}
} // namespace

UImpactFluid::UImpactFluid()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UImpactFluid::BeginPlay()
{
	Super::BeginPlay();
	const auto Make = [this](const TCHAR* Path, TObjectPtr<UProceduralMeshComponent>& Mesh, TObjectPtr<UMaterialInstanceDynamic>& Material, bool bShadow) {
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, Path);
		if (!Parent)
			UE_LOG(LogTemp, Error, TEXT("Missing %s. Run Tools/unreal.sh materials."), Path);
		Material = UMaterialInstanceDynamic::Create(Parent, this);
		Mesh = NewObject<UProceduralMeshComponent>(GetOwner());
		Mesh->SetupAttachment(this);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(bShadow);
		Mesh->RegisterComponent();
		Mesh->SetVisibility(false);
	};
	Make(TEXT("/Game/Materials/M_Fluid.M_Fluid"), Surface, SurfaceMaterial, true);
	Make(TEXT("/Game/Materials/M_Spray.M_Spray"), Spray, SprayMaterial, false);
	Make(TEXT("/Game/Materials/M_Sky.M_Sky"), Sky, SkyMaterial, false);
	Sky->SetTranslucentSortPriority(-1); // behind the spray
}

void UImpactFluid::EndPlay(const EEndPlayReason::Type Reason)
{
	Stop();
	if (Loading.IsValid())
		Loading.Wait();
	if (Pending.IsValid())
		Pending.Wait();
	Super::EndPlay(Reason);
}

void UImpactFluid::Start(const impact::Scenario& Scenario, double Detail)
{
	Stop();
	if (PLATFORM_IOS || FImpactPace::Size() < 2)
		impact::Sea::clearChartCache();
	Used = impact::FluidRun::settings(Scenario, Detail);
	Used.threads = SolverThreads();
	Of = Scenario, Across = Detail;
	if (Kept && Same(KeptOf, Scenario) && KeptAcross == Detail)
	{
		Run = MoveTemp(Kept);
		bSaved = true;
		return;
	}
	Kept.reset();
	bSaved = false;
	if (impact::BakeStore::global().has(impact::BakeStore::fluidKey(Scenario, Detail)))
	{
		Loading = FImpactWork::Start([Sc = Scenario, Detail] { return impact::BakeStore::global().loadFluid(Sc, Detail); }, EAsyncExecution::Thread);
		return;
	}
	Run = std::make_shared<impact::FluidRun>(Scenario, Used);
	UE_LOG(LogTemp, Display, TEXT("Fluid simulation started: %g km at %g km/s, %g particles across"), Scenario.diameterM / 1000, Scenario.speedMps / 1000, Detail);
}

void UImpactFluid::Poll()
{
	if (Loading.IsValid() && Loading.IsReady())
	{
		std::shared_ptr<impact::FluidRun> Loaded = Loading.Consume();
		if (Loaded)
		{
			Run = MoveTemp(Loaded);
			bSaved = true;
		}
		else
		{
			Run = std::make_shared<impact::FluidRun>(Of, Used);
			bSaved = false;
		}
	}
	if (Run && !bSaved)
	{
		const impact::FluidProgress Now = Run->progress();
		if (Now.finished && !Now.cut)
		{
			bSaved = true;
			if (ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::fluidKey(Of, Across)))
				ImpactBake::SaveAsync([Saved = Run] { impact::BakeStore::global().saveFluid(*Saved, 3); });
		}
	}
}

void UImpactFluid::Stop()
{
	++Generation;
	Hide();
	Loading = {};
	if (!Run)
		return;
	if (const impact::FluidProgress Now = Run->progress(); Now.finished && !Now.cut)
	{
		Kept = MoveTemp(Run), KeptOf = Of, KeptAcross = Across;
		return;
	}
	// Ending a run waits for its current step, so do that elsewhere.
	Run->cancel();
	FImpactWork::Start([Old = MoveTemp(Run)]() mutable { Old.reset(); }, EAsyncExecution::Thread);
	Run.reset();
}

void UImpactFluid::Finish()
{
	if (Run)
		Run->finish();
}

void UImpactFluid::SetSun(const FVector& Direction, double Seconds)
{
	SprayMaterial->SetScalarParameterValue(TEXT("Seconds"), FMath::Max(0.0, Seconds));
	if (Run)
		SprayMaterial->SetScalarParameterValue(TEXT("Fade"), 0.6 * Run->progress().spacingM * Cm);
	for (UMaterialInstanceDynamic* Material : {SprayMaterial.Get(), SkyMaterial.Get()})
		Material->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(Direction));
}

void UImpactFluid::Hide()
{
	bHasPicture = false;
	ShownSeconds = -1;
	for (UProceduralMeshComponent* Mesh : {Surface.Get(), Spray.Get(), Sky.Get()})
		if (Mesh)
			Mesh->SetVisibility(false);
}

bool UImpactFluid::IsFresh(double Seconds) const
{
	return Run && bHasPicture && FMath::IsNearlyEqual(ShownSeconds, Seconds, 1e-3) && ShownAir == Run->air() && !(bShownShort && Run->progress().seconds > ShownKnownTo);
}

void UImpactFluid::Show(double Seconds, const FVector& EyeM, bool bSpray, bool bSky, bool bCutaway)
{
	Poll();
	WantedSeconds = Seconds;
	if (Pending.IsValid())
	{
		if (!Pending.IsReady())
			return;
		const TSharedPtr<FPicture> Picture = Pending.Get();
		Pending.Reset();
		if (const double Took = FPlatformTime::Seconds() - PendingSince; Took > 2)
			UE_LOG(LogTemp, Display, TEXT("Drawing the fluid at %.0f s took %.1f s"), Seconds, Took);
		if (Picture && PendingGeneration == Generation)
			Take(*Picture);
	}
	if (!Run)
		return;
	const bool bMoved = FVector::Dist(EyeM, ShownEyeM) > 0.05 * EyeM.Size();
	if (IsFresh(Seconds) && bShownSpray == bSpray && bShownSky == bSky && bShownCutaway == bCutaway && !(bMoved && bSpray))
		return;
	bShownSpray = bSpray;
	bShownSky = bSky;
	bShownCutaway = bCutaway;
	ShownEyeM = EyeM;
	PendingGeneration = Generation;
	PendingSince = FPlatformTime::Seconds();
	// A thread of its own, because the engine's pool can be busy with loading and shaders for seconds.
	Pending = FImpactWork::Start([Held = Run, Seconds, EyeM, bSpray, bSky, bCutaway] { return Build(*Held, Seconds, EyeM, bSpray, bSky, bCutaway); }, EAsyncExecution::Thread);
}

TSharedPtr<UImpactFluid::FPicture> UImpactFluid::Build(const impact::FluidRun& Run, double Seconds, FVector EyeM, bool bSpray, bool bSky, bool bCutaway)
{
	const impact::FluidProgress Progress = Run.progress();
	const std::shared_ptr<const impact::Air> Air = Run.air();
	impact::FluidMesh Mesh;
	if (Run.mesh(Seconds, Mesh, 3, {.cutaway = bCutaway}) < 0)
		return nullptr;
	TSharedPtr<FPicture> Out = MakeShared<FPicture>();
	Out->Seconds = Seconds;
	Out->KnownTo = Progress.seconds;
	Out->bShort = !Progress.finished && Progress.seconds < Seconds;
	Out->Air = Air;

	const int32 Count = static_cast<int32>(Mesh.vertices.size());
	Out->Points.Reserve(Count);
	Out->Normals.Reserve(Count);
	Out->From.Reserve(Count);
	Out->Rock.Reserve(Count);
	Out->Glow.Reserve(Count);
	for (const impact::FluidMesh::Vertex& V : Mesh.vertices)
	{
		Out->Points.Add(FVector(V.x, V.y, V.z) * Cm);
		Out->Normals.Add(FVector(V.nx, V.ny, V.nz));
		Out->From.Add(FVector2D(V.fromX, V.fromY));
		Out->Rock.Add(FVector2D(V.depth, V.shockPa / 1e9));
		Out->Glow.Add(Heat(V.temperatureK, 1));
	}
	// The simulation's axes are right-handed and Unreal's are not, so faces turn round.
	const int32 Corners = static_cast<int32>(Mesh.triangles.size());
	Out->Triangles.Reserve(Corners);
	for (int32 i = 0; i + 2 < Corners; i += 3)
		Out->Triangles.Append({static_cast<int32>(Mesh.triangles[i]), static_cast<int32>(Mesh.triangles[i + 2]), static_cast<int32>(Mesh.triangles[i + 1])});

	if (bSpray)
	{
		// Soft streaks along the direction of flight, furthest first. Each lump is a cloud of fragments, so it is
		// drawn as several streaks scattered through the space it fills.
		std::vector<impact::FluidMesh::Lump>& Lumps = Mesh.lumps;
		const auto Far = [&EyeM](const impact::FluidMesh::Lump& L) { return FVector::DistSquared(EyeM, FVector(L.x, L.y, L.z)); };
		std::sort(Lumps.begin(), Lumps.end(), [&Far](const auto& A, const auto& B) { return Far(A) > Far(B); });
		int32 Index = 0;
		for (const impact::FluidMesh::Lump& L : Lumps)
		{
			const FVector At(L.x, L.y, L.z);
			// Clear the space right in front of the camera.
			const double Near = FVector::Dist(EyeM, At) / FMath::Max(1.0, EyeM.Size());
			const double Clear = FMath::SmoothStep(0.35, 0.8, Near);
			if (Clear <= 0.01)
				continue;
			const FVector View = (EyeM - At).GetSafeNormal();
			const FVector Flight(L.vx, L.vy, L.vz);
			FVector Long = Flight - View * FVector::DotProduct(Flight, View);
			const double Across = Flight.IsNearlyZero() ? 0 : Long.Size() / Flight.Size();
			Long = Long.IsNearlyZero() ? FVector::CrossProduct(View, FMath::Abs(View.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal() : Long.GetSafeNormal();
			const FVector Wide = FVector::CrossProduct(Long, View);
			const FColor Colour = Heat(L.temperatureK, Clear * FMath::Pow(L.radiusM / L.spreadM, 0.7));
			// The same scatter every time for the same lump.
			FRandomStream Random(L.id);
			for (int32 Streak = 0; Streak < 7; ++Streak)
			{
				const FVector Middle = At + Random.GetUnitVector() * L.spreadM * FMath::Sqrt(Random.FRand());
				const double Size = L.spreadM * Random.FRandRange(0.45, 0.9);
				const FVector Rise = Long * Size * (1 + 1.1 * Across), Side = Wide * Size * (1 - 0.3 * Across);
				const FVector2D Seed(Random.FRand(), Random.FRand());
				for (const FVector2D& C : {FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1)})
				{
					Out->SprayPoints.Add((Middle + Side * C.X + Rise * C.Y) * Cm);
					Out->SprayCorners.Add(C);
					Out->SpraySeeds.Add(Seed);
					Out->SprayGlow.Add(Colour);
				}
				Out->SprayTriangles.Append({Index, Index + 1, Index + 2, Index, Index + 2, Index + 3});
				Index += 4;
			}
		}
	}

	if (bSky && Air)
	{
		// Cover, and temperature times cover, softened over about one cell of the calculated sky so that its cells do
		// not show as blocks.
		TArray<FVector2f> Seen;
		Seen.SetNumUninitialized(SkyRings * SkySegments);
		for (int32 Ring = 0; Ring < SkyRings; ++Ring)
			for (int32 Segment = 0; Segment < SkySegments; ++Segment)
			{
				const std::optional<impact::Sky> S = Air->skyAt(UE_DOUBLE_PI * (Ring + 0.5) / SkyRings * impact::kEarthRadiusM, UE_DOUBLE_TWO_PI * Segment / SkySegments, Seconds);
				// Droplets of 0.25 mm hide what is below them once there is about a kilogram per square metre.
				const double Cover = S ? 1 - FMath::Exp(-1.5 * S->rockKgM2 / (2700 * 250e-6)) : 0;
				Seen[Ring * SkySegments + Segment] = FVector2f(static_cast<float>(Cover), static_cast<float>(S ? Cover * S->temperatureK : 0));
			}
		Soften(Seen, SkySegments);
		Soften(Seen, SkySegments);
		bool bAny = false;
		for (int32 Ring = 0; Ring < SkyRings; ++Ring)
			for (int32 Segment = 0; Segment <= SkySegments; ++Segment)
			{
				const double Angle = UE_DOUBLE_PI * (Ring + 0.5) / SkyRings;
				const double Around = UE_DOUBLE_TWO_PI * (Segment % SkySegments) / SkySegments;
				const double R = impact::kEarthRadiusM + SkyM;
				Out->SkyPoints.Add(FVector(R * FMath::Sin(Angle) * FMath::Cos(Around), R * FMath::Sin(Angle) * FMath::Sin(Around), R * FMath::Cos(Angle) - impact::kEarthRadiusM) * Cm);
				const FVector2f& Here = Seen[Ring * SkySegments + Segment % SkySegments];
				bAny |= Here.X > 0.004;
				Out->SkyGlow.Add(Heat(Here.X > 0 ? Here.Y / Here.X : 0, Here.X));
			}
		if (bAny)
			for (int32 Ring = 0; Ring + 1 < SkyRings; ++Ring)
				for (int32 Segment = 0; Segment < SkySegments; ++Segment)
				{
					const int32 A = Ring * (SkySegments + 1) + Segment, B = A + SkySegments + 1;
					Out->SkyTriangles.Append({A, A + 1, B, A + 1, B + 1, B});
				}
	}

	if (Air)
	{
		// A few centimetres hide the ground. In the sea debris sinks, until it has filled that: 60 m stands for the depth
		// of a sea near land. The air is not followed inside the patch of simulated rock. More comes down there than
		// anywhere outside, and earlier, so it gets the values of its edge.
		Out->Buried.Init(FVector2f::ZeroVector, BuriedRows * BuriedColumns);
		for (int32 Column = 0; Column < BuriedColumns; ++Column)
			for (int32 Row = BuriedRows - 1; Row >= 0; --Row)
			{
				const double Metres = FMath::Min(InnerM * (FMath::Pow(1 + FurthestM / InnerM, static_cast<double>(Row) / (BuriedRows - 1)) - 1), 0.9999 * UE_DOUBLE_PI * impact::kEarthRadiusM);
				const std::optional<impact::Sky> S = Air->skyAt(Metres, UE_DOUBLE_TWO_PI * Column / BuriedColumns, FMath::Min(Seconds, Air->until()));
				FVector2f& Here = Out->Buried[Row * BuriedColumns + Column];
				if (S)
					Here = FVector2f(static_cast<float>(1 - FMath::Exp(-S->rockKgM2 / (2700 * 0.05))), static_cast<float>(1 - FMath::Exp(-S->rockKgM2 / (2700 * 60.0))));
				else if (Row + 1 < BuriedRows)
					Here = Out->Buried[(Row + 1) * BuriedColumns + Column];
			}
		Soften(Out->Buried, BuriedColumns);
		Soften(Out->Buried, BuriedColumns);
	}
	return Out;
}

void UImpactFluid::Take(const FPicture& P)
{
	bHasPicture = true;
	ShownSeconds = P.Seconds;
	ShownKnownTo = P.KnownTo;
	bShownShort = P.bShort;
	ShownAir = P.Air;
	Surface->CreateMeshSection(0, P.Points, P.Triangles, P.Normals, P.From, P.Rock, {}, {}, P.Glow, {}, false);
	Surface->SetMaterial(0, SurfaceMaterial);
	Surface->SetVisibility(P.Triangles.Num() > 0);
	Spray->SetVisibility(P.SprayTriangles.Num() > 0);
	if (P.SprayTriangles.Num() > 0)
	{
		Spray->CreateMeshSection(0, P.SprayPoints, P.SprayTriangles, {}, P.SprayCorners, P.SpraySeeds, {}, {}, P.SprayGlow, {}, false);
		Spray->SetMaterial(0, SprayMaterial);
	}
	bBuried = P.Buried.Num() > 0;
	if (bBuried)
	{
		if (!Buried)
			Buried = ImpactPicture::Make(BuriedColumns, BuriedRows, PF_G16R16F, true);
		TArray<FFloat16> Values;
		Values.Reserve(2 * P.Buried.Num());
		for (const FVector2f& V : P.Buried)
			Values.Append({FFloat16(V.X), FFloat16(V.Y)});
		ImpactPicture::Send(Buried, Values);
	}
	Sky->SetVisibility(P.SkyTriangles.Num() > 0);
	if (P.SkyTriangles.Num() > 0)
	{
		Sky->CreateMeshSection(0, P.SkyPoints, P.SkyTriangles, {}, {}, P.SkyGlow, {}, false);
		Sky->SetMaterial(0, SkyMaterial);
	}
}

int32 UImpactFluid::Bury(UMaterialInstanceDynamic* Material) const
{
	if (!bHasPicture || !bBuried)
		return 0;
	Material->SetTextureParameterValue(TEXT("Buried"), Buried);
	return BuriedColumns;
}
