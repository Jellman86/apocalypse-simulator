// The part of the scene that shows an Earth that turns more and more slowly.
#include "ImpactScene.h"

#include "ImpactOcean.h"
#include "ImpactWork.h"
#include "ImpactPicture.h"

#include "ImpactCore/Ash.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double WholeS = 45; // that it takes to watch it all
constexpr double Turns = 4;	  // that are shown in that time if it goes on turning as today
} // namespace

void AImpactScene::SetStill(const impact::Slowing& Next, bool bRestart)
{
	if (!FImpactStill::Problem(Next).IsEmpty())
		return;
	Brake.Set(Next);
	if (bRestart)
		Restart();
	else
		SetTime(Time);
}

void AImpactScene::LoadStill(const impact::ImaginedStop& Stop)
{
	SetEvent(EEvent::Still);
	SetStill(Stop.slowing, true);
}

void AImpactScene::TickStill()
{
	if (WandererFor != FVector2D(Home.LatitudeDeg, Home.LongitudeDeg))
		LayPass();
	Brake.Tick(Setup == ESetup::None);
}

double AImpactScene::Turning() const { return IsStill() ? Brake.Slowing().at(Time) : 1; }

double AImpactScene::StillEnd() const { return Brake.Slowing().sudden && Brake.Rush() && Brake.Rush()->progress().cut ? Brake.Rush()->progress().until : Brake.Slowing().sudden ? impact::StopSettings().hours * 3600 : 1.05 * Brake.Slowing().years * impact::kYearS; }

// Evenly, but from the observer's place the days around the one on which the sea comes are the ones to see.
double AImpactScene::StillRate() const
{
	if (Brake.Slowing().sudden)
	{
		// Most of it happens in the first hours. From the observer's place the water is worth waiting for as well.
		double Fast = bLookFromHome ? FMath::Clamp(Time / 4, 1.0, StillEnd() / 30) : FMath::Clamp(Time / 12, 400.0, StillEnd() / 30);
		if (const double Comes = bLookFromHome ? SeaComesS() : -1; Comes >= 0)
			Fast = FMath::Min(Fast, FMath::Max(FMath::Abs(Time - Comes) / 3, 20.0));
		return Fast;
	}
	const double Usual = StillEnd() / WholeS;
	if (!bLookFromHome || !Brake.Known())
		return Usual;
	const FVector2D Here = ShorePlace();
	const std::optional<double> When = Brake.Known()->Earth->changesAt(Here.X, Here.Y, true);
	const double Comes = When ? Brake.Slowing().secondsAt(*When) : -1;
	return Comes < 0 ? Usual : FMath::Clamp(FMath::Abs(Time - Comes) / 3, 86400.0, Usual);
}

double AImpactScene::SeaComesS() const
{
	const FVector2D Here = ShorePlace();
	if (IsMoon())
	{
		const impact::Tides* Sea = Orbiter.Sea();
		if (!Sea)
			return -1;
		if (const double By = Sea->progress().seconds; ComesOf != Sea || ComesBy != By || ComesAt != Here)
			ComesOf = Sea, ComesBy = By, ComesAt = Here, ComesS = Sea->story(Here.X, Here.Y).comesS;
		return ComesS;
	}
	const impact::SuddenStop* Rush = Brake.Rush();
	if (!Rush)
		return -1;
	if (const double By = Rush->progress().seconds; ComesOf != Rush || ComesBy != By || ComesAt != Here)
		ComesOf = Rush, ComesBy = By, ComesAt = Here, ComesS = Rush->story(Here.X, Here.Y).comesS;
	return ComesS;
}

double AImpactScene::StillDistance(FVector& Target) const
{
	Target = FVector(0, 0, -impact::kEarthRadiusM);
	return 2.6 * impact::kEarthRadiusM;
}

double AImpactScene::FloodM() const
{
	if (IsMoon())
	{
		const FVector2D At = ShorePlace();
		return Setup == ESetup::None && Orbiter.Sea() && !UImpactOcean::Relief()->at(At.X, At.Y).ocean ? Orbiter.Sea()->at(At.X, At.Y, Time).waterM : 0;
	}
	if (!IsStill() || Setup != ESetup::None || !Brake.Known())
		return 0;
	const FVector2D Here = ShorePlace();
	if (Brake.Slowing().sudden)
		return Brake.Rush() && !UImpactOcean::Relief()->at(Here.X, Here.Y).ocean ? Brake.Rush()->at(Here.X, Here.Y, Time).waterM : 0;
	const impact::StillEarth::Spot There = Brake.Known()->Earth->at(Here.X, Here.Y, Turning(), true);
	return There.water ? FMath::Max(0.0, -There.aboveSeaM) : 0;
}

void AImpactScene::UpdateStill(const FVector& Eye)
{
	if (!IsStill() && !IsMoon())
	{
		Rushed = {}, RushedOf = nullptr, bRushShown = false;
		if (bStilled)
		{
			GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, 0, 0));
			GroundMaterial->SetScalarParameterValue(TEXT("Drift"), 0);
		}
		bStilled = false;
		UpdateDust(Eye);
		return;
	}
	bStilled = true;
	if (IsMoon())
	{
		UpdateTides();
		return;
	}
	const FImpactStill::FKnown* Known = Brake.Known();
	if (Known && !NewSea)
	{
		// When the sea comes to each piece of land, when it leaves each piece of its floor, how high both lie, and how far it rises in the
		// end. The last two are only for how deep it looks. Next to a shore each side takes over what its neighbours have, so that the line
		// between them can be drawn finer than the cells.
		const impact::StillEarth& E = *Known->Earth;
		const impact::Relief& Floor = *UImpactOcean::Relief();
		const int32 Columns = E.columns(), Rows = E.rows();
		constexpr float Never = 2;
		TArray<float> When;
		When.SetNumUninitialized(2 * Columns * Rows);
		ParallelFor(Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const bool bSea = Floor.cell(Column, Row).ocean;
				const float Changes = E.changes(Column, Row);
				float* Out = &When[2 * (Row * Columns + Column)];
				Out[0] = bSea ? -1 : Changes, Out[1] = bSea ? Changes : -1;
			}
		});
		TArray<FFloat16> Cells;
		Cells.SetNumUninitialized(4 * Columns * Rows);
		ParallelFor(Rows, [&](int32 Row) {
			for (int32 Column = 0; Column < Columns; ++Column)
			{
				const float* Own = &When[2 * (Row * Columns + Column)];
				FFloat16* Out = &Cells[4 * (Row * Columns + Column)];
				for (int32 Side = 0; Side < 2; ++Side)
				{
					float Sum = 0, Count = 0;
					if (Own[Side] < 0)
						for (int32 Y = FMath::Max(Row - 1, 0); Y <= FMath::Min(Row + 1, Rows - 1); ++Y)
							for (int32 X = Column - 1; X <= Column + 1; ++X)
								if (const float There = When[2 * (Y * Columns + (X + Columns) % Columns) + Side]; There >= 0)
									Sum += There, ++Count;
					Out[Side] = Own[Side] >= 0 ? Own[Side] : Count > 0 ? Sum / Count : Never;
				}
				const double Latitude = (Row + 0.5) / Rows * 180 - 90, Longitude = (Column + 0.5) / Columns * 360 - 180;
				Out[2] = static_cast<float>(Floor.cell(Column, Row).heightM / 1000);
				Out[3] = static_cast<float>(E.seaRiseM(Latitude, Longitude, 0) / 1000);
			}
		});
		NewSea = ImpactPicture::Make(Columns, Rows, PF_FloatRGBA, true);
		ImpactPicture::Send(NewSea, Cells);
	}
	// The sea that runs over the land, as it is at this moment. Another thread draws one map after the other.
	const bool bRushes = Brake.Slowing().sudden;
	if (Rushed.IsValid() && Rushed.IsReady())
	{
		if (!RushSea)
			RushSea = ImpactPicture::Make(RushWide, RushWide / 2, PF_R16F, true);
		ImpactPicture::Send(RushSea, Rushed.Consume());
		bRushShown = RushedOf == Brake.Rush();
	}
	if (bRushes && Brake.Rush() && Brake.Rush()->progress().seconds > 0 && !Rushed.IsValid() && (RushedOf != Brake.Rush() || RushedAt != Time))
	{
		RushedOf = Brake.Rush(), RushedAt = Time;
		Rushed = FImpactWork::Start([Stop = Brake.SharedRush(), Seconds = Time] {
			std::vector<float> Metres;
			Stop->waters(Seconds, RushWide, RushWide / 2, Metres);
			TArray<FFloat16> Out;
			Out.SetNumUninitialized(static_cast<int32>(Metres.size()));
			for (int32 i = 0; i < Out.Num(); ++i)
				Out[i] = FMath::Max(Metres[i] / 1000, -60.f); // where there is none it is far below any ground
			return Out;
		});
	}
	const bool bShown = NewSea && Setup == ESetup::None && (!bRushes || (bRushShown && Time > 0));
	if (bShown)
		GroundMaterial->SetTextureParameterValue(TEXT("Buried"), NewSea);
	if (bShown && bRushes)
		GroundMaterial->SetTextureParameterValue(TEXT("Waves"), RushSea);
	const double Turns1 = Turning();
	const bool bUnder = bShown && bLookFromHome && FloodM() > 0;
	GroundMaterial->SetVectorParameterValue(TEXT("Dusty"), FLinearColor(0, 0, bShown ? static_cast<float>(FMath::Max(1 - Turns1 * Turns1, 1e-5)) : 0.f, (bUnder ? 1.f : 0.f) + (bRushes ? 2.f : 0.f)));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(0, 0, 0, bShowClouds && !bFromAbove ? 1.f : 0.f));
	GroundMaterial->SetScalarParameterValue(TEXT("Drift"), bShown && bRushes ? static_cast<float>(Brake.Rush()->whole(Time).airAheadRad) : 0.f);
	UpdateDust(Eye);
}

// Whoever stands on the ground in a sudden stop sees the dust that the wind has taken off it, and little else. How far one sees in
// it, how high it reaches and how much daylight comes through follow from how much there is. Elsewhere it is the dust of the houses that
// have fallen around them, and the smoke of those that burn. How far one sees in those is our own.
void AImpactScene::UpdateDust(const FVector& Eye)
{
	impact::SuddenStop::Dust Here;
	FLinearColor Bounced(0.96f, 0.91f, 0.82f); // the share of each colour that its grains send on: between soil and concrete, our own
	const bool bStop = IsStill();
	if (bStop && Brake.Rush() && bLookFromHome && Setup == ESetup::None && Time > 0 && !IsOverlayOn() && Brake.Rush()->progress().seconds > 0)
	{
		const FVector2D At = ShorePlace();
		Here = Brake.Rush()->dust(At.X, At.Y, Time, SeaComesS());
	}
	else if (!bStop && Houses->IsShown() && Setup == ESetup::None && !IsOverlayOn())
	{
		constexpr double DustHighM = 70, SmokeHighM = 900;
		const double Ruins = Houses->Dusty() / 180, Fumes = Houses->Smoky() / 2500;
		if (Ruins + Fumes > 1e-5)
		{
			Here.perM = Ruins + Fumes, Here.highM = (Ruins * DustHighM + Fumes * SmokeHighM) / Here.perM;
			Bounced = FMath::Lerp(Bounced, FLinearColor(0.62f, 0.585f, 0.55f), static_cast<float>(Fumes * SmokeHighM / (Ruins * DustHighM + Fumes * SmokeHighM)));
		}
	}
	const bool bDusty = Here.perM > 0;
	Streaks->SetVisibility(bDusty && bStop);
	if (bDusty != Dust->IsVisible())
	{
		Dust->SetVisibility(bDusty);
		if (!bDusty)
		{
			if (!bShaded && !IsVolcano())
				Sun->SetIntensity(5);
			Sky->SetSkyLuminanceFactor(FLinearColor::White);
			AirLit = 1;
		}
	}
	if (!bDusty)
		return;
	// Unreal's fog halves the light where this says that it loses 63%, and counts in thousandths of a centimetre.
	const double Halves = 10 / FMath::Loge(2.0);
	Dust->SetFogDensity(static_cast<float>(Here.perM * Halves));
	// It thins out with the height over the ground where the observer is, and that lies lower than ground zero because the Earth is round.
	// Unreal's fog lies level with ground zero, though. Far away, where that is a slope, it is the same at all heights up to 15 km from the eye.
	const FVector Out = ObserverOut();
	const double Slope = FMath::Sqrt(FMath::Max(1 - Out.Z * Out.Z, 0.0));
	const FVector Floor(0, 0, ((Out * impact::kEarthRadiusM).Z - impact::kEarthRadiusM) * 100);
	if (!Dust->GetComponentLocation().Equals(Floor, 100))
		Dust->SetWorldLocation(Floor);
	Dust->SetFogHeightFalloff(static_cast<float>(Halves / (Slope < 0.1 ? Here.highM + 1500 * Slope : 1e7)));
	Dust->SetEndDistance(Slope < 0.1 ? 0.f : 15e5f);
	const double High = FMath::Max(-FVector::DotProduct(Sun->GetForwardVector(), Out), 0.05), Depth = Here.depth(), Straight = FMath::Max(FMath::Exp(-Depth / High), 1e-6);
	// Of the light that comes down through it each colour bounces about in it as often as its grains leave it, and red the most. It looks
	// the same in all directions but for the glow around the Sun: Henyey & Greenstein (1941) with 0.6, as in M_Cloud.
	const bool bUnder = bShaded || IsVolcano(); // there may be a cloud overhead, which leaves less for the dust as well
	const FLinearColor Shine = FLinearColor(Daylight->LightColor) * static_cast<float>(5 * ToLight(true).Size() * (bUnder ? UnderAsh : 1.0)); // less by night
	// In a thin layer it goes only once, a quarter of it over pi in every direction, and with it what the ground sends back up, a third of what
	// it gets. How the two take turns is our own.
	// Along a street it meets twice as many grains as it does on the way down.
	const auto Through = [&](double White) { return static_cast<float>(White * FMath::Lerp(High * impact::lightThrough(Depth, White), White * (0.25 + 0.3 * High), Straight) / UE_DOUBLE_PI); };
	const FLinearColor Murk = Shine * FLinearColor(Through(Bounced.R), Through(Bounced.G), Through(Bounced.B));
	Dust->SetFogInscatteringColor(Murk);
	Dust->SetDirectionalInscatteringColor(Shine * Bounced * static_cast<float>(0.8 * Straight));
	// The Sun lights the ground through the dust, but the sky above it as brightly as before.
	Sun->SetIntensity(static_cast<float>((bUnder ? Sun->Intensity : 5.0) * Straight));
	DustClear = Straight;
	if (!HasHours()) // or UpdateHours does it
		Sky->SetSkyLuminanceFactor(FLinearColor::White * static_cast<float>(1 / Straight));
	if (HasHours()) // UpdateHours does the rest. By day it is 3.5 times as bright as a town on every side, and the eyes get used to 0.78 of that, as there.
		EyeStops -= 1.4 * (1 - FMath::Exp(-500 * Here.perM)) * FMath::Min(ToLight(true).Size() * (bUnder ? UnderAsh : 1.0), 1.0);
	else
		EyeStops += FMath::Log2(FMath::Clamp(1 / FMath::Sqrt(FMath::Max(impact::lightThrough(Depth), 1e-9)), 1.0, 30.0)); // as under volcanic ash
	// Towards the Sun it dazzles, by the square root of how much brighter it is than a clear sky, as by the light of a fireball.
	if (const APlayerCameraManager* Seer = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->PlayerCameraManager : nullptr; Seer && !bStop)
	{
		const double Facing = FMath::Pow(FMath::Max(0.0, FVector::DotProduct(Seer->GetCameraRotation().Vector(), -Sun->GetForwardVector())), 8.5);
		const double Glows = (Murk.G + Shine.G * Bounced.G * 0.8 * Straight * Facing) * (1 - FMath::Exp(-1500 * Here.perM));
		EyeStops -= 0.5 * FMath::Log2(FMath::Max(1.0, Glows / 0.5));
	}
	if (!bStop)
		return;
	// It flies as fast as the wind near the ground, on the clock of whoever watches.
	const FVector2D Place = ObserverPlace();
	const impact::SuddenStop::Here Blows = Brake.Rush()->at(Place.X, Place.Y, Time);
	const FVector East = FromEarth(FRotator(0, Place.Y + 90, 0).Vector()), North = FromEarth(FRotator(Place.X + 90, Place.Y, 0).Vector());
	const FVector Towards = (East * Blows.windEastMps + North * Blows.windNorthMps).GetSafeNormal(1e-6, East);
	if (bPlaying)
		StreakM = FMath::Fmod(StreakM + Blows.nearGround * FMath::Sqrt(FMath::Square(Blows.windEastMps) + FMath::Square(Blows.windNorthMps)) * GetWorld()->GetDeltaSeconds(), 1e5);
	Streaks->SetRelativeTransform(FTransform(FQuat::Identity, Eye, FVector(2500)));
	StreakMaterial->SetVectorParameterValue(TEXT("Wind"), FLinearColor(Towards.X, Towards.Y, Towards.Z, Here.perM));
	StreakMaterial->SetVectorParameterValue(TEXT("Tint"), Murk);
	StreakMaterial->SetScalarParameterValue(TEXT("Moved"), static_cast<float>(StreakM));
}

// The Earth goes round thousands of times while one watches, far too fast to show. Each turn that is drawn stands for many, always the
// same number, so it can be seen to slow down. The view and the sunlight stay where they are and the Earth turns to the east.
double AImpactScene::StillSpin() const
{
	if (Setup != ESetup::None || bLookFromHome || bFromAbove)
		return 0;
	if (Brake.Slowing().sudden)
		return -360 * FMath::Frac(Brake.Slowing().turned(Time));
	const double Today = Brake.Slowing().years * impact::kYearS / 86164.1; // in all the time, if nothing changed
	return -360 * FMath::Frac(Turns * Brake.Slowing().turned(Time) / Today);
}
