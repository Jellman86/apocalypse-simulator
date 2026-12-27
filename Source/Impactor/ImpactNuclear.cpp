// The part of the scene that shows nuclear explosions.
#include "ImpactScene.h"

#include "ImpactFluid.h"
#include "ImpactMap.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

static constexpr double UnitsPerMetre = 100;

void AImpactScene::SetNuclear(bool bOn)
{
	if (bNuclear == bOn)
		return;
	bNuclear = bOn;
	bZonesOld = true;
	if (bOn)
		LayBombs(Bombs.Plan(), LatitudeDeg, LongitudeDeg);
	LayRings();
	RestartFluid(); // stops it, or starts it again
	Restart();
}

void AImpactScene::LayBombs(const FImpactAttack::FPlan& Plan, double Latitude, double Longitude)
{
	Bombs.Set(Plan, Latitude, Longitude);
	// A published plan has its own places.
	LatitudeDeg = Bombs.Burst().latitudeDeg;
	LongitudeDeg = Bombs.Burst().longitudeDeg;
	BombsAt = FVector2D(LatitudeDeg, LongitudeDeg);
	LayRings();
	SetTime(Time);
}

void AImpactScene::SetPlan(const FImpactAttack::FPlan& Plan, bool bRestart)
{
	if (!FImpactAttack::Problem(Plan).IsEmpty())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	// Of a published plan, the explosion nearest to the observer is the one to look at.
	const bool bNewWar = Plan.War >= 0 && Plan.War != Bombs.Plan().War && !Home.Name.IsEmpty();
	LayBombs(Plan, bNewWar ? Home.LatitudeDeg : LatitudeDeg, bNewWar ? Home.LongitudeDeg : LongitudeDeg);
	if (bRestart)
		Restart();
	else if (bAtEnd)
		SetTime(EndTime());
}

void AImpactScene::LoadExplosion(const impact::NuclearPreset& Preset)
{
	SetNuclear(true);
	if (Preset.latitudeDeg)
	{
		LatitudeDeg = *Preset.latitudeDeg;
		LongitudeDeg = *Preset.longitudeDeg;
	}
	FImpactAttack::FPlan Plan;
	Plan.Weapon = Preset.scenario;
	Plan.bBestHeight = !Preset.latitudeDeg;
	SetPlan(Plan, true);
}

FVector2D AImpactScene::PlaceOf(const FVector& Out)
{
	return FVector2D(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Out.Z, -1.0, 1.0))), FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)));
}

FVector2D AImpactScene::ObserverPlace() const
{
	return Home.Name.IsEmpty() ? PlaceOf(ToEarth(ObserverOut())) : FVector2D(Home.LatitudeDeg, Home.LongitudeDeg);
}

double AImpactScene::NuclearEnd() const
{
	if (Bombs.HasFallout())
		return FMath::Max(impact::kPlumeSeconds, Bombs.Strike().lastSeconds() + 3600);
	const impact::Nuclear& Bomb = Bombs.Bomb();
	const std::optional<impact::NuclearBlast> Here = Bomb.effectsAt(ObserverM).blast;
	const double Settled = FMath::Max3(1.5 * Bomb.summary().cloudStableSeconds, 60.0, Here ? 1.1 * Here->arrivalSeconds : 0.0);
	return Bombs.Strike().lastSeconds() + FMath::Min(Settled, 4 * 3600.0);
}

// The first seconds as they would be, then ever faster. On the map a drawn-out attack takes about a minute.
double AImpactScene::NuclearRate() const
{
	const double Last = Bombs.Strike().lastSeconds(), Whole = FMath::Max(1.0, FMath::RoundToDouble(Last / 60));
	if (Time < 0)
		return 1;
	if (bFromAbove && Last > 0)
		return Time < Last ? Whole : FMath::RoundToDouble(FMath::Clamp((Time - Last) / 6, Whole, 3000.0));
	const double Since = SinceBurst();
	return FMath::RoundToDouble(Since < 0 ? FMath::Clamp(-Since / 3, 1.0, 4 * Whole) : FMath::Clamp(Since / 6, 1.0, 3000.0));
}

// The whole fireball to begin with, and the cloud as it climbs.
double AImpactScene::NuclearDistance(FVector& Target) const
{
	const impact::NuclearSummary& S = Bombs.Bomb().summary();
	const impact::NuclearFrame Frame = Bombs.Bomb().frameAt(FMath::Max(SinceBurst(), 0.0));
	const double Burst = Bombs.Burst().weapon.burstHeightM;
	const double Height = FMath::Max3(Burst + 2.2 * S.fireballRadiusM, Frame.fireballHeightM + 1.5 * Frame.fireballRadiusM, 1.1 * Frame.cloudTopM);
	Target = FVector(0, 0, 0.44 * Height);
	const double Group = Bombs.War() || Bombs.Plan().Count == 1 ? 0 : 1.7 * Bombs.SpreadM();
	return FMath::Max3(1.9 * Height, 2.2 * Frame.cloudRadiusM, Group);
}

void AImpactScene::TickNuclear()
{
	// The sliders change the place without asking.
	if (BombsAt != FVector2D(LatitudeDeg, LongitudeDeg))
	{
		if (!Bombs.War())
			ChosenPlace = FVector2D(LatitudeDeg, LongitudeDeg);
		LayBombs(Bombs.Plan(), LatitudeDeg, LongitudeDeg);
	}
	Bombs.Tick();
}

static void SetBall(UProceduralMeshComponent* Mesh, double HeightM, double RadiusM)
{
	const bool bVisible = RadiusM > 0.01;
	Mesh->SetVisibility(bVisible);
	if (bVisible)
	{
		Mesh->SetWorldLocation(FVector(0, 0, HeightM) * UnitsPerMetre);
		Mesh->SetWorldScale3D(FVector(RadiusM * UnitsPerMetre));
	}
}

void AImpactScene::UpdateExplosion(const impact::NuclearFrame& Frame)
{
	const double Since = SinceBurst(), Height = Bombs.Burst().weapon.burstHeightM;
	Rock->SetVisibility(false);
	Glow->SetVisibility(false);

	SetBall(Fireball, Frame.fireballHeightM, bShowFireball && Since > 0 && Frame.fireballK > 800 ? Frame.fireballRadiusM : 0);
	const impact::Colour Hot = impact::glowColour(Frame.fireballK);
	FireballMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(Hot.r, Hot.g, Hot.b) * static_cast<float>(0.6 + 24 * Frame.lightShare));

	// The shock wave: a ball around the explosion that meets the ground at the blast front.
	const double AtGround = Frame.blastRadiusM.value_or(0);
	const std::optional<impact::NuclearBlast> Below = Bombs.Bomb().effectsAt(0).blast;
	const double Reach = AtGround > 0 ? FMath::Sqrt(AtGround * AtGround + Height * Height) : Below && Since > 0 && Since < Below->arrivalSeconds ? Height * Since / Below->arrivalSeconds : 0;
	SetBall(Blast, Height, bShowBlast ? Reach : 0);
	const double Strength = OverpressureAt(AtGround) / 101325;
	BlastMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.78f, 1) * static_cast<float>(2 * ((7 + 6 * Strength) / (7 + Strength) - 1) / 5));
}

// Damage appears as the blast passes, and burns with the flash.
void AImpactScene::PaintNuclear(const impact::NuclearFrame& Frame)
{
	const impact::Nuclear& Bomb = Bombs.Bomb();
	const double Front = Frame.blastRadiusM.value_or(0);
	const bool bPaint = bShowDamage && !bFromAbove && SinceBurst() > 0;
	const auto Zone = [&](double Pascals) { return bPaint ? static_cast<float>(FMath::Min(Bomb.radiusOfOverpressure(Pascals), Front)) : 0.f; };
	GroundMaterial->SetVectorParameterValue(TEXT("Fronts"), FLinearColor(static_cast<float>(Front), -1e6f, bFromAbove ? -1e6f : static_cast<float>(ObserverM), 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Oval"), FLinearColor(0, 0, 0, 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(Zone(26800), Zone(impact::kWindowBreakPa),
		bPaint && Frame.heatSent > 0.1 ? static_cast<float>(Bomb.radiusOfBurn(impact::NuclearBurn::Third)) : 0.f, bShowClouds && !IsBare() ? 1.f : 0.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Look"), FLinearColor(bShowPlaces ? 1.f : 0.f, 0, 0, 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Melt"), FLinearColor(0, 0, 0, 0));
}
