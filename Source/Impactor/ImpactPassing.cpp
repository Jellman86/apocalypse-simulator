// The part of the scene that shows a star passing through the solar system.
#include "ImpactScene.h"

#include "ImpactPicture.h"

#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

using impact::Orb;

namespace
{
constexpr double DayS = 86400, YearDays = 365.25;
constexpr double DiscDeg = 0.533; // of the Sun, seen from the Earth today
} // namespace

// It concerns the whole Earth, so the scene is laid around the observer. Until somebody says where that is, it is a city by the sea.
void AImpactScene::LayPass()
{
	WandererFor = FVector2D(Home.LatitudeDeg, Home.LongitudeDeg);
	if (Home.Name.IsEmpty())
		Stand = IsStill() ? FHome{TEXT("London"), 51.51, -0.13} : FHome{TEXT("New York"), 40.71, -74.01};
	LatitudeDeg = Home.Name.IsEmpty() ? Stand.LatitudeDeg : Home.LatitudeDeg;
	LongitudeDeg = Home.Name.IsEmpty() ? Stand.LongitudeDeg : Home.LongitudeDeg;
	StandsFor = FVector2D(LatitudeDeg, LongitudeDeg);
	SnowedAt = -1e9;
	bZonesOld = true;
}

void AImpactScene::SetPass(const impact::PassingStar& Next, bool bRestart)
{
	if (!FImpactPass::Problem(Next).IsEmpty())
		return;
	Wanderer.Set(Next);
	if (bRestart)
		Restart();
}

void AImpactScene::LoadPass(const impact::ImaginedPass& Pass)
{
	SetEvent(EEvent::Pass);
	SetPass(Pass.star, true);
}

void AImpactScene::TickPass()
{
	if (WandererFor != FVector2D(Home.LatitudeDeg, Home.LongitudeDeg))
		LayPass();
	Wanderer.Tick();
}

double AImpactScene::PassDays() const
{
	const FImpactPass::FKnown* Known = Wanderer.Known();
	return Known ? FMath::Clamp(Time / DayS + Known->Pass->passage().closestDays(), 0.0, Known->Pass->lastDays()) : 0;
}

// From when the star is half as far again as Neptune. Before that there is nothing to see.
double AImpactScene::PassStart() const
{
	const double Days = 45 * impact::kAuM / (Wanderer.Star().speedKmS * 1000) / DayS;
	return -DayS * (Wanderer.Known() ? FMath::Min(Days, Wanderer.Known()->Pass->passage().closestDays()) : Days);
}

double AImpactScene::PassEnd() const { return DayS * (Wanderer.Known() ? Wanderer.Known()->Pass->lastDays() - Wanderer.Known()->Pass->passage().closestDays() : impact::StarPass::kAfterYears * YearDays); }

// Two weeks a second while the star is close, and then ever faster, up to two years a second.
double AImpactScene::PassRate() const { return DayS * FMath::Clamp(FMath::Abs(Time) / DayS / 4.5, 14.0, 2 * YearDays); }

double AImpactScene::PassDistance(FVector& Target) const
{
	Target = FVector(0, 0, -impact::kEarthRadiusM);
	return 2.6 * impact::kEarthRadiusM;
}

double AImpactScene::DaylightLeft() const
{
	if (!Wanderer.Known())
		return 1;
	const impact::StarPass::Moment Now = Wanderer.Known()->Pass->at(PassDays());
	return Now.sun.share + Now.star.share;
}

// Days go by too fast to be shown, so it is always the middle of the afternoon where the observer is. How high the Sun and the star stand
// then, and how far apart, is that of the model.
FVector AImpactScene::ToLamp(Orb Which) const
{
	constexpr double Hour = 15;
	FVector Sunny = FVector::ForwardVector, Other = Sunny, Both = Sunny;
	if (const FImpactPass::FKnown* Known = IsPass() ? Wanderer.Known() : nullptr)
	{
		const double Days = PassDays();
		const auto From = [&](Orb Of) {
			// From the plane of the Earth's orbit to that of its equator.
			const FVector V = (Known->Place(Of, Days) - Known->Place(Orb::Earth, Days)).GetSafeNormal();
			double Sin, Cos;
			FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(23.4393));
			return FVector(V.X, V.Y * Cos - V.Z * Sin, V.Y * Sin + V.Z * Cos);
		};
		const impact::StarPass::Moment Now = Known->Pass->at(Days);
		Sunny = From(Orb::Sun), Other = From(Orb::Visitor);
		Both = (Sunny * Now.sun.share + Other * Now.star.share).GetSafeNormal(1e-12, Sunny);
	}
	const double Below = ObserverPlace().Y - 15 * (Hour - 12) + (IsStill() ? StillSpin() : 0); // the longitude where it is noon
	const FRotator Turn(0, Below - FMath::RadiansToDegrees(FMath::Atan2(Both.Y, Both.X)), 0);
	return FromEarth(Turn.RotateVector(Which == Orb::Sun ? Sunny : Which == Orb::Visitor ? Other : Both));
}

// Drawn where it is cold enough, from a little above freezing down to four degrees below.
double AImpactScene::SnowAt(double Latitude, double Longitude) const { return Wanderer.Known() ? 1 - FMath::SmoothStep(-4.0, 1.0, Wanderer.Known()->Pass->celsius(Latitude, Longitude, SnowedAt)) : 0; }

void AImpactScene::UpdatePass(double Space)
{
	if (!IsPass())
	{
		if (bTwoSuns)
		{
			bTwoSuns = false;
			Sun->SetIntensity(5);
			Sun->SetLightSourceAngle(static_cast<float>(DiscDeg));
			Flare->SetVisibility(false);
			Flare->SetAtmosphereSunLight(false);
			Flare->SetLightColor(FLinearColor(1, 0.93f, 0.82f));
			GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, 0, 0));
		}
		return;
	}
	bTwoSuns = true;
	const FImpactPass::FKnown* Known = Wanderer.Known();
	const double Days = PassDays();
	impact::StarPass::Moment Now;
	if (Known && Setup == ESetup::None)
		Now = Known->Pass->at(Days);

	// The light falls to a thousandth or less, and an eye or a camera makes up for most of that. How much is our own: at a thousandth the
	// ground looks an eighth as bright, and from space more than that so that there is something to see.
	const impact::StarFacts Facts = impact::starOf(Wanderer.Star());
	const double All = FMath::Max(Now.sun.share + Now.star.share, 1e-8), Gain = bFromAbove ? 1 / FMath::Max(Now.sun.share, 1e-8) : FMath::Pow(All, -FMath::Lerp(0.7, 0.86, Space));
	Sun->SetIntensity(static_cast<float>(5 * Now.sun.share * Gain));
	Daylight->SetIntensity(Sun->Intensity);
	Sun->SetLightSourceAngle(static_cast<float>(FMath::Clamp(DiscDeg / Now.sunAu, 0.1, 30.0))); // never too small to be drawn
	const double Starry = bFromAbove ? 0 : 5 * Now.star.share * Gain;
	Flare->SetVisibility(Starry > 1e-4);
	if (Flare->IsVisible())
	{
		if (const bool bInAir = bLookFromHome; bInAir != Flare->IsUsedAsAtmosphereSunLight())
		{
			Flare->SetAtmosphereSunLightIndex(1);
			Flare->SetAtmosphereSunLight(bInAir);
		}
		Flare->SetRelativeRotation((-ToLamp(Orb::Visitor)).Rotation());
		Flare->SetIntensity(static_cast<float>(Starry));
		Flare->SetLightSourceAngle(static_cast<float>(FMath::Clamp(DiscDeg * Facts.radiusSuns / FMath::Max(Now.starAu, 1e-3), 0.1, 30.0)));
		Flare->SetDynamicShadowDistanceMovableLight(Sun->DynamicShadowDistanceMovableLight);
		// Its colour against that of the Sun.
		const impact::Colour C = impact::glowColour(Facts.kelvin), White = impact::glowColour(5772);
		const FLinearColor Tint(static_cast<float>(C.r / White.r), static_cast<float>(C.g / White.g), static_cast<float>(C.b / White.b));
		Flare->SetLightColor(Tint / FMath::Max3(Tint.R, Tint.G, Tint.B));
	}
	if (!bFromAbove && Space < 0.5) // from there they can be seen anyway
		StarMaterial->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(FMath::Max(Space, FMath::SmoothStep(2.3, 4.0, -FMath::LogX(10, All)))));

	// Snow and ice. Ice on the sea is that of the model. Clouds go when there is no more water in the air.
	if (Known && (SnowedBy != Known->Of || FMath::Abs(Days - SnowedAt) > 6))
	{
		constexpr int32 Columns = 144, Rows = 72;
		SnowedBy = Known->Of, SnowedAt = Days;
		TArray<FFloat16> Cover;
		Cover.SetNumUninitialized(2 * Columns * Rows);
		ParallelFor(Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const double Latitude = (Row + 0.5) / Rows * 180 - 90, Longitude = (Column + 0.5) / Columns * 360 - 180;
				Cover[2 * (Row * Columns + Column)] = static_cast<float>(SnowAt(Latitude, Longitude));
				// Lakes and inland seas are not in the model. They freeze over when it stays far below freezing.
				Cover[2 * (Row * Columns + Column) + 1] = static_cast<float>(FMath::Clamp(FMath::Max(Known->Pass->iceM(Latitude, Longitude, Days) / 0.3, -(Known->Pass->celsius(Latitude, Longitude, Days) + 5) / 10), 0.0, 1.0));
			}
		});
		ImpactPicture::Send(Snow, Cover);
	}
	const bool bWhite = Known && Setup == ESetup::None;
	if (bWhite)
		GroundMaterial->SetTextureParameterValue(TEXT("Buried"), Snow);
	GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, bWhite ? 1.f : 0.f, 0, 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(0, 0, 0, bShowClouds && !bFromAbove ? static_cast<float>(FMath::SmoothStep(-55.0, -15.0, bWhite ? Now.world : 15.0)) : 0.f));
}
