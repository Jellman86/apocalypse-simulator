// The part of the scene that shows exploding stars.
#include "ImpactScene.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

void AImpactScene::LayStar(const impact::StarScenario& Next)
{
	Bright.Set(Next, LatitudeDeg, LongitudeDeg);
	BrightAt = FVector2D(LatitudeDeg, LongitudeDeg);
	bZonesOld = true;
	SetTime(Time);
}

void AImpactScene::SetStar(const impact::StarScenario& Next, bool bRestart)
{
	if (!FImpactStar::Problem(Next).IsEmpty())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	LayStar(Next);
	if (bRestart)
		Restart();
	else if (bAtEnd)
		SetTime(EndTime());
}

void AImpactScene::LoadStar(const impact::FamousStar& Famous)
{
	SetEvent(EEvent::Star);
	LatitudeDeg = Famous.latitudeDeg;
	LongitudeDeg = Famous.longitudeDeg;
	SetStar(Famous.scenario, true);
}

const impact::StarHere& AImpactScene::StarAtHome() const
{
	const FVector2D Here = ObserverPlace();
	if (ShoneBy != Bright.Version() || !Here.Equals(ShoneAt, 1e-7))
	{
		ShoneBy = Bright.Version();
		ShoneAt = Here;
		ShoneHere = Bright.Star().at(Here.X, Here.Y);
	}
	return ShoneHere;
}

void AImpactScene::TickStar()
{
	// The sliders change the place without asking.
	if (BrightAt != FVector2D(LatitudeDeg, LongitudeDeg))
		LayStar(impact::StarScenario(Bright.Scenario()));
	Bright.Tick();
}

// Until the ozone layer is back, or as long as there is something to see.
double AImpactScene::StarEnd() const
{
	const double Lasts = Bright.Scenario().seconds;
	return Bright.Harms() ? FMath::Clamp(Bright.Star().recoveredSeconds() + impact::kYearS, 3 * impact::kYearS, 15 * impact::kYearS) : FMath::Max(60.0, 1.3 * Lasts);
}

// The rays themselves in real time. After that the years go by in about a minute.
double AImpactScene::StarRate() const
{
	const double Lasts = Bright.Scenario().seconds;
	if (Time < 0)
		return 1;
	if (Lasts >= 86400)
		return FMath::Clamp(Time / 2.5, 43200.0, EndTime() / 40);
	return Time < Lasts + 3 ? 1 : FMath::Clamp((Time - Lasts - 1) / 2, 1.0, FMath::Max(1.0, EndTime() / 40));
}

// The whole Earth, from the side that the star shines on.
double AImpactScene::StarDistance(FVector& Target) const
{
	Target = FVector(0, 0, -impact::kEarthRadiusM);
	return 2.9 * impact::kEarthRadiusM;
}

// The star itself is a point much too small to see, so its size here is drawn, and so is the colour of the glow of the air.
// How bright that is comes from the model: the ultraviolet light of the air above, against sunshine.
void AImpactScene::UpdateStar(const FVector& Eye)
{
	const impact::StarScenario& S = Bright.Scenario();
	const bool bLong = S.seconds >= 86400;
	// As long as its light lasts, and a little longer so that a short one can be seen at all.
	const double Fade = Setup != ESetup::None || Time < 0 ? 0 : bLong ? FMath::Exp(-Time / S.seconds) : FMath::Exp(-FMath::Max(0.0, Time - S.seconds) / 0.5);
	constexpr double FarM = 1.5e8, Wide = 0.004; // half a degree
	const FVector Spot = Eye / 100 + FVector::UpVector * FarM;
	Glow->SetVisibility(Fade > 0.003 && !bFromAbove);
	Glow->SetWorldLocation(Spot * 100);
	Glow->SetWorldScale3D(FVector(6 * FarM * Wide * 100)); // with its glare
	GlowMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.72f, 0.84f, 1) * static_cast<float>(60 * Fade));

	const double Glare = bLong ? 0 : 2e-3 * FMath::Sqrt(20.0) * Bright.Star().raysJm2() / FMath::Max(S.seconds, 0.2); // W/m2, the middle of the range in Star.cpp
	for (UProceduralMeshComponent* Air : {Blast.Get(), Fireball.Get()}) // the inside of the shell, for a view from the ground, and the outside
	{
		Air->SetVisibility(!bFromAbove && Fade > 0.003 && Glare > 0.01);
		Air->SetWorldLocation(FVector(0, 0, -impact::kEarthRadiusM) * 100);
		Air->SetWorldScale3D(FVector((impact::kEarthRadiusM + 35e3) * 100)); // gamma rays stop about that high up
	}
	for (UMaterialInstanceDynamic* Lit : {BlastMaterial.Get(), FireballMaterial.Get()})
		Lit->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.35f, 0.3f, 1) * static_cast<float>(5 * FMath::Min(Glare / 1000, 4.0) * Fade));
}

// The two that draw the air above are otherwise a fireball and a blast wave, which look the same from all sides.
void AImpactScene::LendMeshes()
{
	BlastMaterial->SetScalarParameterValue(TEXT("Rim"), IsStar() ? 0 : 1);
	FireballMaterial->SetScalarParameterValue(TEXT("Boil"), 0);
	for (UMaterialInstanceDynamic* Lit : {BlastMaterial.Get(), FireballMaterial.Get()})
		Lit->SetVectorParameterValue(TEXT("Side"), IsStar() ? FLinearColor(0, 0, 1, 0) : FLinearColor(0, 0, 0, 1));
}
