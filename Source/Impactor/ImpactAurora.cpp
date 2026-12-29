// The part of the scene that shows storms from the Sun.
#include "ImpactPace.h"
#include "ImpactScene.h"

#include "Engine/TextureRenderTarget2D.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

void AImpactScene::LaySolar(const impact::SolarScenario& Next, FImpactSun::EWhen When)
{
	Gale.Set(Next, When, Home.LongitudeDeg);
	GaleFor = FVector2D(Home.LatitudeDeg, Home.LongitudeDeg);
	// It concerns the whole Earth, so the scene is laid around the place with the best view of the lights.
	const FVector2D Best = Gale.BestPlace(!Home.Name.IsEmpty() && Home.LatitudeDeg < 0);
	LatitudeDeg = Best.X;
	LongitudeDeg = Best.Y;
	bZonesOld = true;
	SetTime(Time);
}

void AImpactScene::SetSolar(const impact::SolarScenario& Next, FImpactSun::EWhen When, bool bRestart)
{
	if (!FImpactSun::Problem(Next).IsEmpty())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	// There is no night or day at a place that nobody has named.
	LaySolar(Next, Home.Name.IsEmpty() ? FImpactSun::EWhen::AsGiven : When);
	if (bRestart)
		Restart();
	else if (bAtEnd)
		SetTime(EndTime());
}

void AImpactScene::LoadSolar(const impact::FamousSolarStorm& Famous)
{
	SetEvent(EEvent::Solar);
	SetSolar(Famous.scenario, FImpactSun::EWhen::AsGiven, true);
}

const impact::SolarHere& AImpactScene::SolarAtHome() const
{
	const FVector2D Here = ObserverPlace();
	if (GaleBy != Gale.Version() || !Here.Equals(GaleAt, 1e-7))
	{
		GaleBy = Gale.Version();
		GaleAt = Here;
		GaleHere = Gale.Storm().at(Here.X, Here.Y);
	}
	return GaleHere;
}

void AImpactScene::TickSolar()
{
	if (GaleFor != FVector2D(Home.LatitudeDeg, Home.LongitudeDeg))
		LaySolar(impact::SolarScenario(Gale.Scenario()), Home.Name.IsEmpty() ? FImpactSun::EWhen::AsGiven : Gale.When());
}

// The flare within some seconds, the way of the cloud too, and the storm itself in about a minute.
double AImpactScene::SolarRate() const
{
	const impact::SolarStorm& S = Gale.Storm();
	const double Radio = FMath::Max(S.radioSeconds(), 1800.0), Hits = S.arrivalSeconds(), Worst = S.strongestSeconds();
	if (Time < 0)
		return FMath::Max(1.0, -Time / 1.2 + 20);
	if (Time < Radio)
		return Radio / 9;
	if (Time < Hits)
		return FMath::Clamp((Hits - Time) / 1.5, (Worst - Hits) / 18, (Hits - Radio) / 7); // slowing down as it comes near
	if (Time < Worst + 6 * 3600)
		return (Worst - Hits) / 18;
	return (S.endSeconds() - Worst) / 18;
}

double AImpactScene::SolarDistance(FVector& Target) const
{
	Target = FVector(0, 0, -impact::kEarthRadiusM);
	return 2.6 * impact::kEarthRadiusM;
}

// While the flare lasts the view from space shows the day side. It goes around to the night side while the cloud is on its
// way, and stays there with the Earth turning underneath, as it would for somebody far out in space.
double AImpactScene::SpinDeg() const
{
	if (IsStill())
		return StillSpin();
	if (IsMoon())
		return MoonSpin();
	if (!IsSolar() || Setup != ESetup::None)
		return 0;
	const impact::SolarStorm& S = Gale.Storm();
	const double Hits = S.arrivalSeconds(), Around = 180 * FMath::SmoothStep(FMath::Min(S.radioSeconds(), 0.4 * Hits), 0.95 * Hits, Time);
	const double Noon = 180 - 360 * FMath::Frac(S.dayOf(Time)); // the longitude under the Sun
	return FMath::UnwindDegrees(Noon + Around - LongitudeDeg);
}

FVector AImpactScene::ToSun() const { return FromEarth(Gale.ToSun(Time)); }

FVector AImpactScene::ToLights() const
{
	const FVector Pole = FromEarth(FImpactSun::ToMagneticPole());
	return FVector::DotProduct(Pole, ObserverOut()) < 0 ? -Pole : Pole;
}

// Where the lights stand comes from the model, and so does how much of the Earth they cover. How bright they look and
// their curtains are drawn: see M_Aurora. An eye on the ground at night gets used to the dark, so there they look brighter
// and faint ones do not fall behind as much.
void AImpactScene::UpdateSolar(double Space, const FVector& Eye)
{
	const impact::SolarStorm& S = Gale.Storm();
	const double Strength = -S.strengthNt(Time), Edge = S.lightsEdge(-Strength);
	Lights->SetVisibility(IsSolar() && !bFromAbove && bShowSky);
	if (!Lights->IsVisible())
		return;
	Lights->SetWorldLocation(FVector(0, 0, -impact::kEarthRadiusM) * 100);
	Lights->SetWorldScale3D(FVector((impact::kEarthRadiusM + 500e3) * 100));
	const FVector Pole = FromEarth(FImpactSun::ToMagneticPole()), Sunwards = ToSun();
	LightsMaterial->SetVectorParameterValue(TEXT("Axis"), FLinearColor(static_cast<float>(Pole.X), static_cast<float>(Pole.Y), static_cast<float>(Pole.Z), static_cast<float>(DanceS)));
	LightsMaterial->SetVectorParameterValue(TEXT("Day"), FLinearColor(Sunwards));
	DrawCurtains(Pole, Eye);
	// The side towards the pole hardly moves. There is always a little to see, and never more than the eye can take.
	const double Inner = FMath::Clamp(FMath::Max(Edge + 7, 73.0), 0.0, 85.0), Shines = FMath::Clamp(0.16 + Strength / 500, 0.16, 1.6), Dark = FMath::Clamp(0.5 + Strength / 900, 0.5, 1.4);
	LightsMaterial->SetScalarParameterValue(TEXT("Strides"), FImpactPace::Strides());
	LightsMaterial->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(FMath::Lerp(0.4 * Dark / Shines, 0.08, Space)));
	LightsMaterial->SetVectorParameterValue(TEXT("Band"), FLinearColor(static_cast<float>(FMath::DegreesToRadians(Edge)), static_cast<float>(FMath::DegreesToRadians(Inner)), static_cast<float>(Shines), static_cast<float>(FMath::Clamp(0.25 + Strength / 700, 0.25, 1.0))));
}

// The finest rays are about a kilometre apart, and 13,000 of them go around the pole. From the ground only a part of that circle can be seen, and that part
// gets all the columns. From space it is the whole circle, and then the finest are too small to be seen anyway.
void AImpactScene::DrawCurtains(const FVector& Pole, const FVector& Eye)
{
	constexpr int32 kColumns = 16384, kRows = 32;
	if (!Curves)
	{
		Curves = NewObject<UTextureRenderTarget2D>(this);
		Curves->ClearColor = FLinearColor::Black;
		Curves->AddressX = TA_Wrap;
		Curves->AddressY = TA_Clamp;
		Curves->InitCustomFormat(kColumns, kRows, PF_FloatRGBA, true);
		Curves->UpdateResourceImmediate();
		LightsMaterial->SetTextureParameterValue(TEXT("Curves"), Curves);
	}
	// The same two directions as in the material.
	const FVector X = FVector::CrossProduct(Pole, FMath::Abs(Pole.Z) < 0.9 ? FVector::ZAxisVector : FVector::YAxisVector).GetSafeNormal(), Y = FVector::CrossProduct(Pole, X);
	const FVector From = Eye / 100 + FVector(0, 0, impact::kEarthRadiusM);
	const double AwayM = FMath::Max(From.Size(), impact::kEarthRadiusM), FromPole = FVector::CrossProduct(Pole, From).Size() / AwayM;
	// Lights 430 km up can be seen as far as this, seen from the middle of the Earth.
	const double Reach = 1.02 * (FMath::Acos(impact::kEarthRadiusM / AwayM) + FMath::Acos(impact::kEarthRadiusM / (impact::kEarthRadiusM + 430e3)));
	const bool bAllAround = Reach >= UE_DOUBLE_HALF_PI || FMath::Sin(Reach) >= FromPole;
	const double Middle = bAllAround ? 0 : FMath::Atan2(FVector::DotProduct(From, Y), FVector::DotProduct(From, X)), Width = bAllAround ? UE_DOUBLE_TWO_PI : 2.04 * FMath::Asin(FMath::Sin(Reach) / FromPole);
	const FLinearColor Arc(static_cast<float>(Middle), static_cast<float>(Width), static_cast<float>(DanceS), kColumns);
	CurvesMaterial->SetVectorParameterValue(TEXT("Arc"), Arc);
	LightsMaterial->SetVectorParameterValue(TEXT("Arc"), Arc);
	UKismetRenderingLibrary::DrawMaterialToRenderTarget(this, Curves, CurvesMaterial);
}
