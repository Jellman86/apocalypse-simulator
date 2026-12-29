// The debris of a giant impact as it falls back into the air over the observer's place: first shooting stars, then a sky that glows, then
// darkness for as long as it takes the grains to sink to the ground. How much there is, how hot, how bright and for how long comes from
// Reentry in the physics core. The single streaks and the unevenness of the glow are drawn. See Docs/SKY.md.
#include "ImpactScene.h"

#include "ImpactFluid.h"
#include "ImpactWork.h"

#include "Components/DirectionalLightComponent.h"
#include "ImpactCore/Reentry.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double FallsFromM = 80000; // where most of it stops and glows
constexpr int32 FallRings = 26, FallWays = 48;
constexpr double FallReachM = 1040e3; // from there on it is below the horizon
constexpr double SpentM = 70000;      // what comes down from higher than this has lost its speed here, and sinks
constexpr double Largest = 0.05;      // m, of what comes down close to the crater, where Eq. 53 of Collins et al. (2005) does not hold
} // namespace

// How wide the pieces are that come down here. Far away they are droplets that froze out of rock vapour, a quarter of a millimetre wide.
double AImpactScene::DebrisGrainM() const
{
	const impact::Effects& E = EffectsHere();
	const double Droplet = impact::AirSettings().dropletM;
	return E.ejectaFragmentM > 0 ? FMath::Clamp(E.ejectaFragmentM, Droplet, Largest) : ObserverM > Simulation->summary().craterDiameterM.best ? Droplet : Largest;
}

// Thrown out through the air and back into it, they lose their speed high up and sink from there.
double AImpactScene::DebrisSinksFor() const { return IsRock() && impact::Reentry::suits(*Simulation) ? impact::debrisFallSeconds(DebrisGrainM()) : 0; }

AImpactScene::FDebris AImpactScene::DebrisAt(double DistanceM, double Bearing, double GrainM, double Sinks, double Now) const
{
	FDebris Out;
	const std::shared_ptr<const impact::Air> Air = GetAir();
	if (!Air || Now <= 0)
		return Out;
	const std::optional<impact::Sky> S = Air->skyAt(DistanceM, Bearing, FMath::Min(Now, Air->until())), Was = Now > Sinks ? Air->skyAt(DistanceM, Bearing, FMath::Min(Now - Sinks, Air->until())) : std::nullopt;
	if (!S)
		return Out;
	Out.DownKgM2 = Was ? Was->rockKgM2 : 0, Out.AloftKgM2 = FMath::Max(S->rockKgM2 - Out.DownKgM2, 0.0);
	const impact::DebrisGlow Glowing = impact::debrisGlow(S->groundFluxWm2, Out.AloftKgM2, DistanceM);
	Out.CandelaM2 = Glowing.candelaM2, Out.Kelvin = Glowing.kelvin, Out.Through = impact::throughDebris(Out.AloftKgM2, GrainM);
	return Out;
}

const AImpactScene::FDebris& AImpactScene::DebrisAtHome() const
{
	const std::shared_ptr<const impact::Air> Air = GetAir();
	const FVector4 Asked(ObserverM, ObserverBearing(), Time, ScenarioNumber);
	if (FallenOf != Asked || FallenBy != Air.get())
	{
		FallenOf = Asked, FallenBy = Air.get();
		const impact::Effects& E = EffectsHere();
		Fallen = IsRock() ? DebrisAt(ObserverM, ObserverBearing(), DebrisGrainM(), DebrisSinksFor(), FluidSeconds()) : FDebris();
		if (IsRock() && !Air && E.ejectaThicknessM > 0 && Time > E.ejectaArrivalSeconds)
			Fallen.DownKgM2 = E.ejectaThicknessM * 1600; // the density in Eq. 33 of Rumpf et al. (2017)
	}
	return Fallen;
}

FVector2D AImpactScene::DebrisDark() const
{
	const std::shared_ptr<const impact::Air> Air = GetAir();
	const double Sinks = DebrisSinksFor(), Grain = DebrisGrainM();
	if (!Air || Sinks <= 0)
		return FVector2D::ZeroVector;
	constexpr double Dusk = 3.4 / 100000, Step = 120; // as under the ash of a volcano, in Aftermath.cpp
	const double End = FMath::Min(Air->until(), 86400.0);
	if (const FVector4 Asked(ObserverM, ObserverBearing(), ScenarioNumber, End); DarkenedOf != Asked || DarkenedBy != Air.get())
	{
		DarkenedOf = Asked, DarkenedBy = Air.get(), Darkened = FVector2D::ZeroVector;
		// By day, and with the light of the debris itself, which comes from the whole sky.
		const auto IsDarkAt = [&](double T) {
			const FDebris Above = DebrisAt(ObserverM, ObserverBearing(), Grain, Sinks, T);
			return Above.Through + UE_DOUBLE_PI * Above.CandelaM2 / 100000 < Dusk;
		};
		for (double T = Step; T <= End; T += Step)
			if (IsDarkAt(T))
				Darkened = FVector2D(Darkened.X > 0 ? Darkened.X : T, T + Step);
			else if (Darkened.X > 0)
				break;
		if (Darkened.Y > End) // nobody knows yet
			Darkened.Y = 0;
	}
	// Dust and soot stay up for longer.
	const bool bSoot = Darkened.Y > 0 && GetsDark() && DarkYears()->Years.best && DarkYears()->Years.best->light(Darkened.Y / 86400) < Dusk;
	return FVector2D(Darkened.X, bSoot ? 0 : Darkened.Y);
}

void AImpactScene::BuildFalling(TFunctionRef<UMaterialInstanceDynamic*(const TCHAR*)> Instance)
{
	FallingMaterial = Instance(TEXT("/Game/Materials/M_Fall.M_Fall"));
	FallingMaterial->SetVectorParameterValue(TEXT("Ember"), FLinearColor::Black);
	Falling->SetTranslucentSortPriority(-7); // in front of the stars and the Moon, but behind the clouds
	Falling->SetVisibility(false);
	TArray<int32> Triangles;
	for (int32 Ring = 0; Ring + 1 < FallRings; ++Ring)
		for (int32 Turn = 0; Turn < FallWays; ++Turn)
		{
			const int32 A = Ring * (FallWays + 1) + Turn, B = A + FallWays + 1;
			Triangles.Append({A, B, A + 1, A + 1, B, B + 1});
		}
	TArray<FVector> Points;
	TArray<FVector2D> None;
	for (int32 Ring = 0; Ring < FallRings; ++Ring)
		for (int32 Turn = 0; Turn <= FallWays; ++Turn)
		{
			// Closer together straight above, where a kilometre looks widest.
			const double Off = FallReachM * FMath::Pow(static_cast<double>(Ring) / (FallRings - 1), 2) / impact::kEarthRadiusM, To = UE_DOUBLE_TWO_PI * Turn / FallWays, R = impact::kEarthRadiusM + FallsFromM;
			Points.Add(FVector(R * FMath::Sin(Off) * FMath::Cos(To), R * FMath::Sin(Off) * FMath::Sin(To), R * FMath::Cos(Off) - impact::kEarthRadiusM) * 100);
			None.Add(FVector2D::ZeroVector);
		}
	FallPoints = Points;
	Falling->CreateMeshSection(0, Points, Triangles, {}, None, None, None, None, {}, {}, false);
	Falling->SetMaterial(0, FallingMaterial);
}

// `Light` is what the Sun or the Moon sends into the layer from above, and `Gain` how much brighter than by day everything is shown.
void AImpactScene::UpdateFalling(double Light, double Gain)
{
	const FDebris& Here = DebrisAtHome();
	const bool bOn = IsRock() && bShowSky && Time > 0 && GetAir() && impact::Reentry::suits(*Simulation);
	if (!bOn)
	{
		Falling->SetVisibility(false);
		return;
	}
	const FVector Out = ObserverOut(), Away = FVector::VectorPlaneProject(Out - FVector::UpVector, Out).GetSafeNormal(1e-9, FVector::VectorPlaneProject(FVector::ForwardVector, Out).GetSafeNormal()), Across = FVector::CrossProduct(Out, Away);
	Falling->SetWorldLocationAndRotation((Out * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM)) * 100, FMatrix(Away, Across, Out, FVector::ZeroVector).Rotator());

	if (DrawnOf != FallenOf || DrawnBy != FallenBy)
	{
		DrawnOf = FallenOf, DrawnBy = FallenBy;
		const double Grain = DebrisGrainM(), Sinks = DebrisSinksFor();
		TArray<FVector2D> Much, Spots, Often;
		double Most = 0;
		for (const FVector& P : FallPoints)
		{
			const FVector D = (Away * P.X + Across * P.Y + Out * (P.Z + impact::kEarthRadiusM * 100)).GetSafeNormal();
			const double Far = FMath::Acos(FMath::Clamp(D.Z, -1.0, 1.0)) * impact::kEarthRadiusM;
			FDebris There = DebrisAt(Far, FMath::Atan2(D.Y, D.X), Grain, Sinks, FluidSeconds());
			// Thrown at 45 degrees it rises to a quarter of the way that it goes. What lands near the crater never gets up here.
			const double Above = FMath::SmoothStep(0.8, 1.6, Far / 4 / SpentM);
			There.AloftKgM2 *= Above;
			Much.Add(FVector2D((1 - There.Through) * Above, There.CandelaM2 * Above));
			Spots.Add(FVector2D(P.X, P.Y) / 1e5); // km along the way that it flies, and across
			// The first come one by one. As soon as there is a gram of it on every square metre, they are a glow.
			Often.Add(FVector2D(0.7 * FMath::SmoothStep(-7.0, -3.5, FMath::LogX(10, FMath::Max(There.AloftKgM2, 1e-9))), 0));
			Most = FMath::Max(Most, There.AloftKgM2);
		}
		bFalls = Most > 1e-7;
		if (bFalls)
			Falling->UpdateMeshSection(0, FallPoints, {}, Much, Spots, Often, {}, {}, {});
	}
	Falling->SetVisibility(bFalls);
	if (!bFalls)
		return;
	const impact::Colour Hot = impact::glowColour(FMath::Max(Here.Kelvin, 1000.0));
	const FLinearColor Shade(Hot.r, Hot.g, Hot.b);
	// 100,000 lux are SunLit here, which is 5.
	FallingMaterial->SetVectorParameterValue(TEXT("Ember"), Shade * static_cast<float>(5.0 / 1e5 * Gain / FMath::Max(Shade.GetLuminance(), 1e-3f)));
	FallingMaterial->SetVectorParameterValue(TEXT("Through"), FLinearColor(1.f, 0.80f, 0.58f) * static_cast<float>(Light * Here.Through / UE_DOUBLE_PI));
	FallingMaterial->SetScalarParameterValue(TEXT("Streaks"), static_cast<float>(5 * FMath::Min(1.0, Gain / 3000)));
	if (bPlaying)
		FallClock = FMath::Fmod(FallClock + FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1), 600.0);
	FallingMaterial->SetScalarParameterValue(TEXT("Clock"), static_cast<float>(FallClock));
}
