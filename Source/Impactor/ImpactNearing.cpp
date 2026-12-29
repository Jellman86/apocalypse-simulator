// The part of the scene that shows a Moon that comes closer.
#include "ImpactScene.h"

#include "ImpactOcean.h"
#include "ImpactPicture.h"
#include "ImpactWork.h"

#include "Async/ParallelFor.h"
#include "Components/DirectionalLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

using impact::NearMoon;

namespace
{
constexpr double WholeS = 60; // that it takes to watch it all
constexpr double SunLit = 5;  // Unreal's strength of full sunlight in this scene
constexpr double FullMoon = 0.12;		 // of sunlight that the full Moon sends straight back, its geometric albedo: Allen (1976), Astrophysical Quantities
constexpr double EarthShine = 0.2;	 // the same for the Earth: two thirds of 0.3, as of any matt ball
} // namespace

void AImpactScene::SetMoon(const NearMoon& Next, bool bRestart)
{
	if (!FImpactMoon::Problem(Next).IsEmpty())
		return;
	Orbiter.Set(Next);
	if (bRestart)
		Restart();
	else
		SetTime(Time);
}

void AImpactScene::LoadMoon(const impact::ImaginedMoon& One)
{
	SetEvent(EEvent::Moon);
	SetMoon(One.moon, true);
}

void AImpactScene::TickMoon()
{
	if (WandererFor != FVector2D(Home.LatitudeDeg, Home.LongitudeDeg))
		LayPass();
	Orbiter.Tick(Setup == ESetup::None);
}

double AImpactScene::MoonEnd() const { return Orbiter.Sea() && Orbiter.Sea()->progress().cut ? Orbiter.Sea()->progress().until : Orbiter.Moon().days * 86400; }

// Evenly, but not so fast that the Moon is a blur, and whoever stands on the ground wants to see the sea come.
double AImpactScene::MoonRate() const
{
	constexpr double RoundS = 6, PassS = 12; // that it takes to go round once, and that it or the Sun takes to come back to the same place in the sky
	const double Usual = FMath::Min(Orbiter.Moon().days * 86400 / WholeS, bLookFromHome ? FMath::Min(MoonSkyS(), 86400.0) / PassS : MoonMonthS() / RoundS);
	const double Comes = bLookFromHome ? SeaComesS() : -1;
	return Comes < 0 ? Usual : FMath::Clamp(FMath::Abs(Time - Comes) / 3, 900.0, Usual);
}

double AImpactScene::MoonAway() const { return Orbiter.Moon().distance(Setup == ESetup::None ? Time : 1e9); }

FVector AImpactScene::ToMoon() const
{
	const NearMoon::Overhead At = Orbiter.Moon().moon(Setup == ESetup::None ? Time : 0);
	return FromEarth(FRotator(At.latitudeDeg, At.longitudeDeg, 0).Vector());
}

// The Sun always shines from the same side: the Earth turns below the eye, and the Moon goes round behind it and in front of it.
double AImpactScene::MoonSpin() const
{
	if (Setup != ESetup::None || bLookFromHome || bFromAbove)
		return 0;
	return FMath::UnwindDegrees(Orbiter.Moon().sunAt(Time).longitudeDeg + MoonAside - LongitudeDeg);
}

double AImpactScene::MoonEyeRadii() const
{
	const double Radii = MoonAway() / impact::kEarthRadiusM;
	return FMath::Lerp(FMath::Clamp(2.4 * Radii, 5.0, 7.5), 5.0, FMath::SmoothStep(5.0, 10.0, Radii));
}

double AImpactScene::MoonMonthS() const { return NearMoon::monthS(MoonAway()); }

double AImpactScene::MoonSkyS() const
{
	constexpr double TurnS = 86164.1; // the Earth, against the stars
	return 1 / FMath::Max(FMath::Abs(1 / MoonMonthS() - 1 / TurnS), 1e-9);
}

// How far east of the eye that looks from space the Moon stands.
double AImpactScene::MoonFromEyeDeg() const { return FMath::UnwindDegrees(Orbiter.Moon().moon(Time).longitudeDeg - LongitudeDeg - MoonSpin()); }

// What the observer sees by: sunlight or what is left of it at dusk, less what the Moon hides, and the light of the Moon. As shares of
// the light that reaches the Earth from the Sun.
AImpactScene::FMoonlight AImpactScene::MoonlightAtHome() const
{
	const NearMoon& M = Orbiter.Moon();
	const FVector2D Here = ObserverPlace();
	const FVector Out = ObserverOut(), There = ToMoon() * MoonAway() - Out * impact::kEarthRadiusM;
	const auto High = [&Out](const FVector& To) { return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Out, To.GetSafeNormal()), -1.0, 1.0))); };
	FMoonlight Now;
	Now.ToMoon = There.GetSafeNormal();
	Now.Hidden = M.hides(Here.X, Here.Y, Time);
	Now.Above = FullMoon * FMath::Square(NearMoon::kRadiusM / There.Size()) * NearMoon::dims(M.phaseRad(Time));
	Now.Sun = (1 - Now.Hidden) * impact::clearAir(High(ToLamp(impact::Orb::Sun)));
	const double MoonHigh = High(There);
	Now.Moon = MoonHigh > -1 ? Now.Above * impact::clearAir(MoonHigh) : 0;
	return Now;
}

// The sea at the moment shown, over the land and off its own floor.
void AImpactScene::UpdateTides()
{
	if (!SeaFloor && UImpactOcean::Relief())
	{
		// Where there is sea today, and how high the ground lies in kilometres.
		const impact::Relief& Floor = *UImpactOcean::Relief();
		constexpr int32 Columns = 2160, Rows = 1080;
		TArray<FFloat16> Cells;
		Cells.SetNumZeroed(4 * Columns * Rows);
		ParallelFor(Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const impact::Place There = Floor.at((Row + 0.5) / Rows * 180 - 90, (Column + 0.5) / Columns * 360 - 180);
				FFloat16* Out = &Cells[4 * (Row * Columns + Column)];
				Out[0] = There.ocean ? 1.f : 0.f, Out[2] = static_cast<float>(There.heightM / 1000);
			}
		});
		SeaFloor = ImpactPicture::Make(Columns, Rows, PF_FloatRGBA, true);
		ImpactPicture::Send(SeaFloor, Cells);
	}
	const impact::Tides* Sea = Orbiter.Sea();
	if (Rushed.IsValid() && Rushed.IsReady())
	{
		if (!RushSea)
			RushSea = ImpactPicture::Make(RushWide, RushWide / 2, PF_R16F, true);
		ImpactPicture::Send(RushSea, Rushed.Consume());
		bRushShown = RushedOf == Sea;
	}
	if (Sea && Sea->progress().seconds > 0 && !Rushed.IsValid() && (RushedOf != Sea || RushedAt != Time))
	{
		RushedOf = Sea, RushedAt = Time;
		Rushed = FImpactWork::Start([Sea = Orbiter.SharedSea(), Seconds = Time] {
			std::vector<float> Metres;
			Sea->waters(Seconds, RushWide, RushWide / 2, Metres);
			TArray<FFloat16> Out;
			Out.SetNumUninitialized(static_cast<int32>(Metres.size()));
			for (int32 i = 0; i < Out.Num(); ++i)
				Out[i] = FMath::Max(Metres[i] / 1000, -60.f); // where there is none it is far below any ground
			return Out;
		});
	}
	const bool bShown = SeaFloor && bRushShown && Setup == ESetup::None && Time > 0;
	if (bShown)
	{
		GroundMaterial->SetTextureParameterValue(TEXT("Buried"), SeaFloor);
		GroundMaterial->SetTextureParameterValue(TEXT("Waves"), RushSea);
	}
	GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, bShown ? 1.f : 0.f, bShown && bLookFromHome && FloodM() > 0 ? 5.f : 4.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(0, 0, 0, bShowClouds && !bFromAbove ? 1.f : 0.f));
}

// The Moon at its true place and size, and what its light and its shadow do.
void AImpactScene::UpdateMoon()
{
	if (!IsMoon())
	{
		if (bMoonlit)
		{
			Luna->SetVisibility(false);
			Flare->SetVisibility(false);
			Flare->SetAtmosphereSunLight(false);
			Flare->SetAtmosphereSunDiskColorScale(FLinearColor::White);
			Flare->SetLightColor(FLinearColor(1, 0.93f, 0.82f));
			Sun->SetIntensity(static_cast<float>(SunLit));
			Sun->SetAtmosphereSunDiskColorScale(FLinearColor::White);
			GroundMaterial->SetVectorParameterValue(TEXT("Eclipse"), FLinearColor(0, 0, 0, 0));
		}
		bMoonlit = false;
		return;
	}
	bMoonlit = true;
	const NearMoon& M = Orbiter.Moon();
	const FVector Up = ToMoon(), Sunwards = ToLamp(impact::Orb::Sun);
	const double Away = MoonAway(), Radii = Away / impact::kEarthRadiusM, Wide = NearMoon::kRadiusM / impact::kEarthRadiusM;

	// The light falls to a millionth and less at night, and an eye or a camera makes up for most of that: how much is our own, the same
	// as when the Sun fades. While the Moon hides the Sun it is no more than that of dusk, so that it can be seen to get dark.
	double Gain = 1;
	const bool bGround = bLookFromHome && Setup == ESetup::None;
	if (bGround)
	{
		const FMoonlight Now = MoonlightAtHome();
		Gain = FMath::Pow(FMath::Clamp(Now.Sun + Now.Moon, 1e-6, 1.0), -0.7);
		const double Bare = FMath::Max(1 - Now.Hidden, 1e-4);
		Sun->SetIntensity(static_cast<float>(SunLit * Bare * FMath::Min(Gain, FMath::Max(30.0, FMath::Pow(FMath::Clamp(Now.Sun / Bare, 1e-6, 1.0), -0.7)))));
		// What is still to be seen of the Sun shines as brightly as all of it did.
		if (const float Glares = static_cast<float>(1 / FMath::Max(Bare, 1e-3)); FMath::Abs(Glares / Sun->AtmosphereSunDiskColorScale.R - 1) > 0.05f)
			Sun->SetAtmosphereSunDiskColorScale(FLinearColor(Glares, Glares, Glares));
		Flare->SetIntensity(static_cast<float>(SunLit * Now.Above * Gain));
		Flare->SetRelativeRotation((-Now.ToMoon).Rotation());
		Flare->SetLightColor(FLinearColor(1, 0.96f, 0.88f));
		Flare->SetLightSourceAngle(static_cast<float>(FMath::Clamp(NearMoon::widthDeg(Away), 0.1, 30.0)));
		Flare->SetDynamicShadowDistanceMovableLight(Sun->DynamicShadowDistanceMovableLight);
		if (!Flare->IsUsedAsAtmosphereSunLight())
		{
			Flare->SetAtmosphereSunDiskColorScale(FLinearColor::Black); // the Moon itself is there to be seen
			Flare->SetAtmosphereSunLightIndex(1);
			Flare->SetAtmosphereSunLight(true);
		}
		MoonMaterial->SetScalarParameterValue(TEXT("Hides"), static_cast<float>(1 - FMath::SmoothStep(1e-4, 3e-2, Now.Sun))); // by day one sees the sky in front of it
	}
	else
	{
		Sun->SetIntensity(static_cast<float>(SunLit));
		Sun->SetAtmosphereSunDiskColorScale(FLinearColor::White);
		MoonMaterial->SetScalarParameterValue(TEXT("Hides"), 1);
	}
	Flare->SetVisibility(bGround && Flare->Intensity > 1e-4);

	Luna->SetVisibility(!bFromAbove && bShowSky && !IsOverlayOn());
	Luna->SetWorldLocation((FVector(0, 0, -impact::kEarthRadiusM) + Up * Away) * 100);
	Luna->SetWorldScale3D(FVector(NearMoon::kRadiusM * 100));
	// It always turns the same side to us. Its north is that of its path.
	const FVector2D Path = [&] { const NearMoon::Overhead A = M.moon(Time); return FVector2D(A.latitudeDeg, A.longitudeDeg); }();
	const FVector Towards = -FRotator(Path.X, Path.Y, 0).Vector(), Pole = (FVector::UpVector - Towards * Towards.Z).GetSafeNormal();
	const auto Of = [this](const FVector& Direction, double Last = 0) { FLinearColor Out(FromEarth(Direction)); Out.A = static_cast<float>(Last); return Out; };
	MoonMaterial->SetVectorParameterValue(TEXT("Towards"), Of(Towards, Radii));
	MoonMaterial->SetVectorParameterValue(TEXT("North"), Of(Pole, Wide));
	MoonMaterial->SetVectorParameterValue(TEXT("East"), Of(FVector::CrossProduct(Pole, Towards)));
	MoonMaterial->SetVectorParameterValue(TEXT("Sun"), FLinearColor(Sunwards));
	// Its surface throws light straight back, so it gets darker faster away from full than the lit part of it gets smaller.
	const double Phase = M.phaseRad(Time), Half = 0.5 * Phase;
	const double Evenly = Half < 1e-3 ? 1 : 1 - FMath::Sin(Half) * FMath::Tan(Half) * FMath::Loge(1 / FMath::Tan(0.5 * Half)); // Lommel & Seeliger's law over the whole disc
	const double Rough = FMath::Clamp(NearMoon::dims(Phase) / FMath::Max(Evenly, 1e-3), 0.05, 1.0);
	MoonMaterial->SetScalarParameterValue(TEXT("Strength"), static_cast<float>(FullMoon * SunLit / UE_DOUBLE_PI * Rough));
	// The Earth is as good as full for the Moon when the Moon is new for us. Nobody could see the dark side by day. By night the eye makes
	// up for some of the missing light, but no more than if this were all there is to see: it stays much darker than a lit Moon.
	const double FromUs = EarthShine / FMath::Square(Radii) * (1 - M.lit(Time)), Helped = FMath::Min(Gain, FMath::Pow(FMath::Max(FromUs, 1e-6), -0.7));
	MoonMaterial->SetScalarParameterValue(TEXT("Earthlight"), static_cast<float>(FullMoon * SunLit / UE_DOUBLE_PI * FromUs * Helped));

	FLinearColor Shadow(Up * Radii);
	Shadow.A = bGround || bFromAbove || Setup != ESetup::None || IsOverlayOn() ? 0.f : static_cast<float>(Wide);
	GroundMaterial->SetVectorParameterValue(TEXT("Eclipse"), Shadow);
}
