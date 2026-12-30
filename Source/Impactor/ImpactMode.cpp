#include "ImpactMode.h"
#include "Framework/Application/NavigationConfig.h"

#include "ImpactControls.h"
#include "ImpactFluid.h"
#include "ImpactLog.h"
#include "ImpactMap.h"
#include "ImpactPace.h"
#include "ImpactPanel.h"
#include "ImpactScene.h"

#include "AssetCompilingManager.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

// Half of the screen's height over the distance. Unreal keeps this whatever the shape of the window, and takes the 60
// degrees from side to side to be for one of 16 by 9.
static const double HalfHeight = FMath::Tan(FMath::DegreesToRadians(30.0)) * 9 / 16;
static constexpr double WholeGlobeM = 2.6 * impact::kEarthRadiusM; // height that fits all of Earth on screen

static AImpactScene* FindScene(const AActor* From)
{
	const AImpactMode* Mode = From->GetWorld()->GetAuthGameMode<AImpactMode>();
	return Mode ? Mode->Scene.Get() : nullptr;
}

AImpactPawn::AImpactPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	RootComponent = Camera;
	Camera->SetFieldOfView(60);
}

void AImpactPawn::Show(EView Which)
{
	Which == EView::Planet ? ShowPlanet() : Which == EView::Orbits ? ShowOrbits() : Which == EView::Map ? ShowMap() : Which == EView::Home ? LookFromHome() : Follow();
}

void AImpactPawn::ShowPlanet()
{
	bFollow = bMoved = bByItself = true;
	View = EView::Planet;
	YawDeg = -90;
	Settle();
	// Low over the horizon to see what rises from an impact, and nearly from above to see all of the lights. What happens to the
	// whole Earth is seen with the viewer's own place well inside the picture.
	const AImpactScene* Scene = FindScene(this);
	PitchDeg = Scene && (Scene->IsSolar() || Scene->IsStar()) ? 68 : Scene && Scene->IsEverywhere() ? 62 : 24;
}

void AImpactPawn::ShowOrbits()
{
	ShowPlanet();
	View = EView::Orbits;
}

void AImpactPawn::LookFromHome()
{
	bMoved = bByItself = true;
	View = EView::Home;
	Settle();
	const AImpactScene* Scene = FindScene(this);
	UpDeg = Scene && Scene->IsQuake() ? 5 : 14; // there is nothing in the sky to see
	FieldDeg = WideDeg;
	// The curtains of the lights hang across the way to the pole. A little from the side one sees along them.
	TurnDeg = Scene && Scene->IsSolar() ? 35 : 0;
}

void AImpactPawn::Orbit(double Yaw, double Pitch)
{
	if (View == EView::Map)
	{
		// The middle of the globe keeps up with the mouse, whatever the zoom and the size of the window.
		int32 Width = 0, Height = 0;
		double Share = 1; // of the window that the picture takes up
		if (const APlayerController* Player = GetController<APlayerController>())
		{
			Player->GetViewportSize(Width, Height);
			if (const ULocalPlayer* User = Player->GetLocalPlayer())
				Share = User->Size.Y;
		}
		const double Turn = FMath::RadiansToDegrees(2 * HalfHeight * GlobeHeightM / impact::kEarthRadiusM) / FMath::Max(FMath::Min(Height, 1000) * Share, 1.0) / 0.21; // a pixel is 0.21, of 1000 at most, as in Fine()
		const FVector2D Way = FVector2D(Yaw, Pitch).GetRotated(BearingDeg); // up on the screen need not be north
		TurnMap(Way.Y * Turn, -Way.X * Turn / FMath::Cos(FMath::DegreesToRadians(MiddleLatitude)));
		return;
	}
	bByItself = false;
	bTurned = true;
	if (View == EView::Home)
	{
		TurnDeg -= Yaw * FieldDeg / 150;
		UpDeg = FMath::Clamp(UpDeg + Pitch * FieldDeg / 150, -60.0, 89.0);
		return;
	}
	YawDeg += Yaw;
	PitchDeg += Pitch;
}

void AImpactPawn::Lean(double Yaw, double Pitch)
{
	bLeaned = true;
	if (View == EView::Home)
	{
		Orbit(Yaw, Pitch);
		return;
	}
	if (View == EView::Map)
	{
		BearingDeg = FMath::UnwindDegrees(BearingDeg - Yaw);
		TiltDeg = FMath::Clamp(TiltDeg - Pitch, 0.0, MostTiltDeg);
		return;
	}
	bTurned = true;
	if (IsFarOff())
	{
		HeadDeg.X = FMath::Clamp(HeadDeg.X - 0.35 * Yaw, -70.0, 70.0), HeadDeg.Y = FMath::Clamp(HeadDeg.Y + 0.35 * Pitch, -70.0, 70.0);
		return;
	}
	// The ground under the pointer goes with it, and is seen from the side. A pixel is 0.21, and there are 1,000 from top to bottom.
	const double Metres = 2 * HalfHeight * DistanceM / 210, Slant = 1 / FMath::Max(0.35, FMath::Sin(FMath::DegreesToRadians(FMath::Max(PitchDeg, 0.0))));
	const FVector Ahead = FRotator(0, YawDeg, 0).Vector(), Right(-Ahead.Y, Ahead.X, 0);
	const FVector By = (Ahead * Pitch * Slant - Right * Yaw) * Metres;
	const FQuat Next = (Strolled * FQuat::FindBetweenVectors(FVector::UpVector, FVector(0, 0, impact::kEarthRadiusM) + By)).GetNormalized();
	// As far as there is something to see, which is near the place where it happens.
	const double Most = FMath::Min(3 * DistanceM / impact::kEarthRadiusM, 1.0);
	const FVector To = Next.RotateVector(FVector::UpVector);
	const double Away = FMath::Acos(FMath::Clamp(To.Z, -1.0, 1.0));
	Strolled = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(FVector::UpVector, To), Away > Most ? Most / Away : 1.0);
}

bool AImpactPawn::IsFarOff() const
{
	const AImpactScene* Scene = FindScene(this);
	return View == EView::Planet || View == EView::Orbits || (View == EView::CloseUp && Scene && Scene->IsStar()); // which has no place to be close to
}

void AImpactPawn::Round(double Yaw, double Pitch) { View == EView::Map ? Lean(Yaw, Pitch) : Orbit(Yaw, Pitch); }

void AImpactPawn::Straighten()
{
	if (View != EView::Map)
	{
		Show(View);
		return;
	}
	bMoved = true;
	TiltDeg = BearingDeg = 0;
}

bool AImpactPawn::IsTiltedMost(double Sign) const { return View == EView::Map && (Sign > 0 ? TiltDeg <= 0 : TiltDeg >= MostTiltDeg); }

double AImpactPawn::FacesDeg() const
{
	const FVector Out = View == EView::Map && !IsFlying() ? Stood : Last.Eye.GetSafeNormal(); // a tilted map may be seen from beyond the pole
	const FVector East = FVector(-Out.Y, Out.X, 0).GetSafeNormal(1e-12, FVector::RightVector), North = FVector::CrossProduct(Out, East);
	// Looking straight down it is the upper edge of the picture that says so, at the horizon the middle, and straight up the lower edge.
	const FVector Ahead = (Last.Forward | Out) > 0 ? Last.Forward - Last.Up : Last.Forward + Last.Up;
	return FMath::RadiansToDegrees(FMath::Atan2(Ahead | East, Ahead | North));
}

void AImpactPawn::TurnMap(double Latitude, double Longitude)
{
	bFit = false;
	MiddleLatitude = FMath::Clamp(MiddleLatitude + Latitude, -85.0, 85.0);
	MiddleLongitude = FMath::UnwindDegrees(MiddleLongitude + Longitude);
}

void AImpactPawn::Slide(const FVector2D& Held, const FVector2D& Seen)
{
	bFit = false;
	// Where Seen stands, from the middle of the map: to the east, to the north, and up. The camera keeps its place there, however much it is
	// tilted, so what is under the pointer keeps this place too.
	const FVector Out = Stood, Place = FRotator(Seen.X, Seen.Y, 0).Vector();
	const FVector East = FVector(-Out.Y, Out.X, 0).GetSafeNormal(1e-12, FVector::RightVector);
	const double E = Place | East, N = Place | FVector::CrossProduct(Out, East), O = Place | Out;
	// Held has to stand there. Its height above the equator says how far north the middle is, and its longitude does the rest.
	const double Latitude = FMath::Asin(FMath::Clamp(FMath::Sin(FMath::DegreesToRadians(Held.X)) / FMath::Max(FMath::Sqrt(O * O + N * N), 1e-9), -1.0, 1.0)) - FMath::Atan2(N, O);
	MiddleLatitude = FMath::Clamp(FMath::RadiansToDegrees(Latitude), -85.0, 85.0);
	MiddleLongitude = FMath::UnwindDegrees(Held.Y - FMath::RadiansToDegrees(FMath::Atan2(E, O * FMath::Cos(Latitude) - N * FMath::Sin(Latitude))));
}

void AImpactPawn::HoldMap()
{
	bFit = false;
	if (!IsFlying())
		return;
	// Caught on its way somewhere, if it looks straight down already.
	const FVector Out = Last.Eye.GetSafeNormal();
	if (FVector::DotProduct(Last.Forward, -Out) < 0.99999)
		return;
	Stood = Out;
	const FRotator Place = Out.Rotation();
	MiddleLatitude = FMath::Clamp(Place.Pitch, -85.0, 85.0), MiddleLongitude = Place.Yaw;
	GlobeHeightM = Last.Eye.Size() - impact::kEarthRadiusM;
	Flight = 0;
	bMoved = false;
}

void AImpactPawn::LookDownOn(double Latitude, double Longitude, double ReachM)
{
	View = EView::Map;
	bFit = false;
	bMoved = true;
	Settle();
	MiddleLatitude = FMath::Clamp(Latitude, -85.0, 85.0), MiddleLongitude = Longitude;
	GlobeHeightM = FMath::Clamp(ReachM / HalfHeight + impact::kEarthRadiusM * (1 - FMath::Cos(ReachM / impact::kEarthRadiusM)), 1.0e3, WholeGlobeM);
}

void AImpactPawn::Zoom(double Steps)
{
	if (View == EView::Map)
	{
		bFit = false;
		GlobeHeightM = FMath::Clamp(GlobeHeightM * FMath::Pow(0.88, Steps), 1.0e3, 6.0e7);
		return;
	}
	if (View == EView::Home)
	{
		bByItself = false;
		bTurned = true;
		FieldDeg = FMath::Clamp(FieldDeg * FMath::Pow(0.88, Steps), 2.0, 100.0); // like binoculars
		return;
	}
	bFollow = false;
	bTurned = true;
	DistanceM = FMath::Clamp(DistanceM * FMath::Pow(0.88, Steps), 50.0, 6.0e7);
}

bool AImpactPawn::HasJumped(const AImpactScene& Scene)
{
	const bool bNew = bSnap || bMoved || !(Scene.bPlaying || bRan || Scene.GetTime() == SeenS);
	SeenS = Scene.GetTime(), bRan = Scene.bPlaying;
	return bNew;
}

void AImpactPawn::FollowCloud(const AImpactScene& Scene, float DeltaSeconds)
{
	const double Ease = HasJumped(Scene) ? 1 : 1 - FMath::Exp(-2 * DeltaSeconds), High = Scene.HighFromHomeDeg();
	if (!bByItself)
		return;
	constexpr double Roofs = 7.5; // those of the town stay in the picture below it, or nothing would show how big it is
	const double Field = WideDeg + 24 * FMath::SmoothStep(35.0, 50.0, High), Half = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Field / 2)) * 0.625)); // up and down
	UpDeg += Ease * (FMath::Clamp(High + 2 - Half, 14.0, Half - Roofs) - UpDeg), FieldDeg += Ease * (Field - FieldDeg);
}

// Whoever watches a Moon that comes closer wants to see it. When they go to a moment, or while it moves slowly on the clock of the viewer, the
// eye turns to it. When it races round, the eye keeps still: from space on the day side, and at home where the Moon is highest or comes up.
// Whoever stops the clock then sees the picture turn as far as it takes to bring the Moon in.
void AImpactPawn::FollowMoon(const AImpactScene& Scene, float DeltaSeconds)
{
	const bool bNew = HasJumped(Scene);
	if (!bByItself)
		return;
	const bool bRests = !bNew && !Scene.bPlaying;
	const double Ease = bNew ? 1 : 1 - FMath::Exp((bRests ? -2.5 : -4) * DeltaSeconds), Radii = Scene.MoonAway() / impact::kEarthRadiusM, Month = Scene.MoonMonthS();
	const auto Slow = [&](double RoundS) { return Scene.bPlaying ? 1 - FMath::SmoothStep(8.0, 20.0, 360 / RoundS * Scene.Rate) : 1.0; };
	if (View == EView::Planet)
	{
		// As near to the day side as it can be with the Moon in the picture: beside the Earth beyond it, or in front of it if the eye is farther away.
		// A Moon that would often be behind the eye takes the eye along when it races, so that day and night go over the Earth.
		constexpr double Wide = 18, High = 10; // degrees from the middle of the picture
		const double Away = Scene.MoonEyeRadii(), Eastward = Scene.MoonFromEyeDeg(), Now = FMath::Abs(AsideDeg);
		const auto Seen = [&](double Degrees) { return FMath::RadiansToDegrees(FMath::Asin(FMath::Min(1.0, Away * FMath::Sin(FMath::DegreesToRadians(Degrees)) / Radii))); };
		const double Hidden = FMath::RadiansToDegrees(FMath::Asin(1 / Away)) + 4, Angle = FMath::DegreesToRadians(Now), Off = FMath::RadiansToDegrees(FMath::Atan2(Radii * FMath::Sin(Angle), Away - Radii * FMath::Cos(Angle)));
		// It goes up to 28 degrees to the north and to the south of the equator, so the eye goes to the other side when the Moon is beyond the Earth.
		const double North = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Scene.ToMoon(), Scene.FromEarth(FVector::UpVector)), -1.0, 1.0)));
		const auto Above = [&](double Aside) {
			const bool bFar = FMath::Abs(Aside) > 90;
			const double Level = bFar ? -North : North, Give = High * FMath::Max(bFar ? Away + Radii : Away - Radii, 0.0) / Radii;
			return FVector2D(Level - Give, Level + Give);
		};
		const FVector2D Reach = Above(AsideDeg);
		if (bRests && Off < Wide + 1 && (Now < 90 || Off > Hidden - 1) && AboveDeg > Reach.X - 1 && AboveDeg < Reach.Y + 1)
			return;
		const bool bStays = Slow(Month) < 0.5, bAlong = bStays && Radii > 0.5 * Away;
		const double Best = bAlong ? 180 : FMath::Abs(Eastward), Side = (bAlong ? AsideDeg : Eastward) < 0 ? -1 : 1;
		const double Beyond = FMath::Clamp(Best, 180 - Wide - Seen(Wide), 180 - Hidden - Seen(Hidden)), Before = FMath::Min(Best, Seen(Wide) - Wide);
		const bool bBefore = Radii < 0.9 * Away && FMath::Abs(Best - Before) + (Now < 90 ? 0 : 30) < FMath::Abs(Best - Beyond) + (Now < 90 ? 30 : 0);
		// A new Moon beyond the Earth is as dark as the side of the Earth that one would see with it, so then the day side is the better view.
		const double Dark = FMath::Abs(FMath::UnwindDegrees(Eastward - Side * (bBefore ? Before : Beyond) + AImpactScene::MoonAside));
		const bool bDay = bStays ? !bAlong : Dark > 125;
		if (bDay)
			AsideDeg = FMath::UnwindDegrees(Eastward - (1 - Ease) * BesideDeg);
		else
			AsideDeg = FMath::UnwindDegrees(AsideDeg + Ease * FMath::UnwindDegrees(Side * (bBefore ? Before : Beyond) - AsideDeg));
		BesideDeg = FMath::UnwindDegrees(Eastward - AsideDeg);
		const FVector2D Between = Above(AsideDeg);
		AboveDeg += Ease * ((bDay ? 8 : FMath::Clamp(8.0, Between.X, Between.Y)) - AboveDeg);
		return;
	}
	const FVector Up = Scene.ObserverOut(), Level = Scene.ObserverLook(), There = (Scene.ToMoon() * Radii - Up).GetSafeNormal(), Pole = Scene.FromEarth(FVector::UpVector);
	const auto HighOf = [&Up](const FVector& To) { return FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Up, To), -1.0, 1.0))); };
	const auto TurnTo = [&](const FVector& To) { return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(To, FVector::CrossProduct(Up, Level)), FVector::DotProduct(To, Level))); };
	// How high it gets above the equator. Where it goes overhead, it is only in the picture as it comes up: in the east, or in the west if it
	// goes round faster than the Earth turns.
	const double Across = FMath::Asin(FMath::Clamp(FVector::DotProduct(Up, Pole), -1.0, 1.0)), Highest = FMath::RadiansToDegrees(FMath::Atan2(FMath::Cos(Across) * Radii - 1, FMath::Abs(FMath::Sin(Across)) * Radii));
	double Turn = 0, High = Highest;
	if (Highest > 58)
		Turn = TurnTo(Scene.FromEarth(FRotator(0, Scene.ObserverPlace().Y + (Month > 86164 ? 90 : -90), 0).Vector())), High = 30;
	if (const double Now = HighOf(There); Now > -3 && Slow(Scene.MoonSkyS()) > 0.5)
		Turn = TurnTo(There), High = Now;
	else if (!Scene.bPlaying) // the town, as on any other day
		Turn = High = 0;
	if (bRests)
	{
		const FVector Flat = Level.RotateAngleAxis(TurnDeg, Up), Ahead = Flat * FMath::Cos(FMath::DegreesToRadians(UpDeg)) + Up * FMath::Sin(FMath::DegreesToRadians(UpDeg));
		const double Deep = FVector::DotProduct(There, Ahead), Reach = 0.8 * FMath::Tan(FMath::DegreesToRadians(FieldDeg / 2)) * Deep;
		if (HighOf(There) < 0 || (Deep > 0 && FMath::Abs(FVector::DotProduct(There, FVector::CrossProduct(Up, Flat))) < Reach && FMath::Abs(FVector::DotProduct(There, FVector::CrossProduct(Ahead, FVector::CrossProduct(Up, Flat)))) < 0.625 * Reach))
			return;
	}
	const double Field = WideDeg + 20 * FMath::SmoothStep(35.0, 50.0, High), Half = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Field / 2)) * 0.625)); // up and down
	const double Raise = FMath::Max(FMath::Clamp(0.6 * High + 6, 14.0, Half - 4), High + 9 - Half); // with the horizon, as long as that is possible
	TurnDeg += Ease * FMath::UnwindDegrees(Turn - TurnDeg), UpDeg += Ease * (Raise - UpDeg), FieldDeg += Ease * (Field - FieldDeg);
}

void AImpactPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AImpactScene* Scene = FindScene(this);
	if (!Scene)
		return;
	Scene->bLookFromHome = View == EView::Home;
	Scene->bFromAbove = View == EView::Map;
	Scene->GetCloud()->bMayOpen = View == EView::CloseUp;
	if (Scene->IsMoon() && Scene->GetSetup() == AImpactScene::ESetup::None && (View == EView::Home || View == EView::Planet))
		FollowMoon(*Scene, DeltaSeconds);
	else
	{
		BesideDeg = 0;
		if (View == EView::Home && Scene->GetSetup() == AImpactScene::ESetup::None && (Scene->IsRock() || Scene->IsNuclear() || Scene->IsVolcano()))
			FollowCloud(*Scene, DeltaSeconds);
	}
	Camera->SetFieldOfView(static_cast<float>(View == EView::Home ? FieldDeg : 60.0));
	constexpr double R = impact::kEarthRadiusM, Over = 0.035; // how high above the ground the eye stays at least, as a share of its distance
	const FVector Centre(0, 0, -R);
	if (View == EView::Map && bFit)
	{
		// Half of the screen's height shows this much ground.
		double Reach;
		FVector2D Middle = Scene->MapMiddle(Reach);
		Middle.X = FMath::Clamp(Middle.X, -85.0, 85.0);
		Reach = FMath::Clamp(1.2 * Reach, 1000.0, (Scene->IsRock() && !Scene->IsComet() ? 0.55 : 0.8) * R);
		double Away = Reach / HalfHeight + R * (1 - FMath::Cos(Reach / R));
		if (Scene->GetSetup() == AImpactScene::ESetup::Path)
		{
			// All of Earth, to choose a place on.
			Away = WholeGlobeM;
			Middle.X = FMath::Clamp(Middle.X, -50.0, 50.0);
		}
		// Fly there when the place changes or the rings have grown by a lot.
		if (bMoved || MiddleLatitude != Middle.X || MiddleLongitude != Middle.Y || FMath::Abs(Away / GlobeHeightM - 1) > 0.02)
		{
			bMoved = true;
			GlobeHeightM = Away;
			MiddleLatitude = Middle.X;
			MiddleLongitude = Middle.Y;
		}
	}
	if (bMoved && !bSnap)
	{
		From = Last;
		Flight = 1;
	}
	if (bSnap)
		Flight = 0;

	FVector Eye;
	FQuat Look;
	if (View == EView::Map)
	{
		const FVector Out = Scene->FromEarth(FRotator(MiddleLatitude, MiddleLongitude, 0).Vector());
		// Round the place in the middle, as far away from it as before.
		const FVector North = (Scene->FromEarth(FVector::UpVector) - Out * (Scene->FromEarth(FVector::UpVector) | Out)).GetSafeNormal();
		const FVector Upper = North.RotateAngleAxis(BearingDeg, Out);
		const double Tilt = FMath::DegreesToRadians(TiltDeg);
		const FVector Ahead = Upper * FMath::Sin(Tilt) - Out * FMath::Cos(Tilt);
		Eye = Centre + Out * R - Ahead * GlobeHeightM;
		Look = FRotationMatrix::MakeFromXZ(Ahead, Upper * FMath::Cos(Tilt) + Out * FMath::Sin(Tilt)).ToQuat();
		// To the corners of the screen, or all the way round to the horizon.
		Scene->ViewMiddle = FVector2D(MiddleLatitude, MiddleLongitude);
		Stood = FRotator(MiddleLatitude, MiddleLongitude, 0).Vector();
		Scene->ViewReachM = FMath::Min(2.1 * HalfHeight * GlobeHeightM * FMath::Min(1 / FMath::Cos(Tilt), 2.5), UE_DOUBLE_HALF_PI * R);
	}
	else if (View == EView::Home)
	{
		const FVector Up = Scene->ObserverOut();
		Eye = Centre + Scene->ObserverEye();
		const FVector Level = Scene->ObserverLook().RotateAngleAxis(TurnDeg, Up);
		// Up to a star or to the lights, but not so far that nothing of the ground is left to be seen.
		const double Raised = FMath::DegreesToRadians(FMath::Min(89.0, UpDeg + (Scene->IsStar() ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Up, FVector::UpVector), -1.0, 1.0))) - 14, 0.0, 40.0) : Scene->IsSolar() ? FMath::Clamp(Scene->SolarAtHome().seenDeg - 14, 0.0, 3.0) : Scene->IsMoon() ? 0.0 : Scene->IsEverywhere() ? FMath::Clamp(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Up, Scene->ToLamp(impact::Orb::Earth)), -1.0, 1.0))) - 26, 0.0, 3.0) : 0)));
		Look = FRotationMatrix::MakeFromXZ(Level * FMath::Cos(Raised) + Up * FMath::Sin(Raised), Up).ToQuat();
		// Like a camera on legs whose feet move with the ground while it stays where it is. The motion is drawn, out of a few
		// swings around the main one, but how far and how fast it goes is that of the model.
		Scene->Watches = Look.GetForwardVector();
		Look = Scene->JoltAtHome() * Look;
		if (const impact::Swing Ground = Scene->SwingAtHome(); Scene->bShakeView && Scene->bPlaying && Ground.metres > 0)
		{
			constexpr double LegsM = 1.7;
			ShakenS += DeltaSeconds;
			const auto Sway = [&](double Shift) {
				const double T = 2 * UE_DOUBLE_PI * Ground.hertz * ShakenS + Shift;
				return Ground.metres / LegsM * (0.5 * FMath::Sin(T) + 0.3 * FMath::Sin(1.62 * T + 2 * Shift) + 0.2 * FMath::Sin(0.38 * T + 3 * Shift));
			};
			Look = Look * FQuat(FVector::RightVector, Sway(0)) * FQuat(FVector::ForwardVector, Sway(2)) * FQuat(FVector::UpVector, 0.5 * Sway(4));
		}
	}
	else
	{
		if (bFollow || bMoved || bSnap)
		{
			// Zoom feels even when eased on a log scale. While its size is being chosen, the asteroid stays in view.
			const double Ease = bMoved || bSnap ? 1.0 : 1 - FMath::Exp(-DeltaSeconds * 2.0);
			const bool bWayIn = Scene->GetSetup() == AImpactScene::ESetup::Path;
			const bool bGlobe = View == EView::Planet || View == EView::Orbits, bWhole = Scene->IsSolar() || Scene->IsEverywhere();
			const double Distance = bGlobe ? (bWayIn ? 2.7 : Scene->IsMoon() ? Scene->MoonEyeRadii() : bWhole ? 2.95 : 2.35) * R : Scene->SuggestedDistance();
			const FVector Target = bGlobe ? (bWayIn ? -0.08 : bWhole ? 0.98 : 0.42) * Centre : Scene->SuggestedTarget();
			if (Distance > 0 && FMath::IsFinite(Distance) && !Target.ContainsNaN())
			{
				DistanceM *= FMath::Pow(Distance / DistanceM, Ease);
				TargetM += (Target - TargetM) * Ease;
			}
			// On the way from the whole Earth to one place, or back, the middle of the picture is deep in the ground for a while. The eye
			// keeps so far away from it that it stays outside, as in the triangle below.
			if (TargetM.Z < 0)
			{
				const double Deep = R + TargetM.Z, Half = Deep * FMath::Sin(FMath::DegreesToRadians(PitchDeg)) - Over * R, Square = 1 - Over * Over;
				DistanceM = FMath::Max(DistanceM, (FMath::Sqrt(Half * Half + Square * (R * R - Deep * Deep)) - Half) / Square);
			}
			if (Scene->IsMoon() && View == EView::Planet)
				PitchDeg = 90 + AboveDeg - Scene->LatitudeDeg; // from a little above the way of the Moon, so that it passes in front and behind
			if (Scene->IsVolcano() && View != EView::Planet) // its cloud gets so wide that it has to be seen from higher up
				PitchDeg += (FMath::Max(PitchDeg, FMath::GetMappedRangeValueClamped(FVector2D(FMath::Loge(2e5), FMath::Loge(3e6)), FVector2D(24, 60), FMath::Loge(Distance))) - PitchDeg) * Ease;
		}
		else
		{
			TargetM = TargetM.GetClampedToMaxSize(DistanceM * 0.45);
			TargetM.Z = FMath::Max(TargetM.Z, -0.18 * DistanceM);
		}
		// The lowest view that stays above the curved ground, from the triangle of Earth's centre, target and eye.
		const double Side = R + TargetM.Z, Clear = R + Over * DistanceM;
		const double Lowest = FMath::Asin(FMath::Clamp((Clear * Clear - Side * Side - DistanceM * DistanceM) / (2 * Side * DistanceM), -1.0, 1.0));
		// Nobody looks at a place when the Moon comes, so there the eye may go on to the other side of it, as far as 75 degrees north.
		PitchDeg = FMath::Clamp(PitchDeg, FMath::Clamp(FMath::RadiansToDegrees(Lowest), -88.0, 88.0), Scene->IsMoon() && View == EView::Planet ? FMath::Max(165 - Scene->LatitudeDeg, 88.0) : 88.0);
		// The planet stays north up whichever way the asteroid travels.
		Look = FRotator(-PitchDeg, View == EView::Planet || View == EView::Orbits ? YawDeg + 90 - Scene->HeadingDeg : YawDeg, 0).Quaternion();
		Eye = TargetM - Look.Vector() * DistanceM;
		if (!IsFarOff())
		{
			Eye = Centre + Strolled.RotateVector(Eye - Centre);
			Look = Strolled * Look;
			Scene->CloseTo = Strolled.RotateVector(FVector::UpVector), Scene->CloseReachM = 2 * HalfHeight * DistanceM;
		}
		else
		{
			Look = Look * FRotator(HeadDeg.Y, HeadDeg.X, 0).Quaternion();
			Scene->CloseTo = FVector::UpVector, Scene->CloseReachM = 1e30;
		}
		if (const double Spin = View == EView::Planet ? Scene->SpinDeg() + BesideDeg : 0; Spin != 0)
		{
			const auto Around = [&](const FVector& V) { return Scene->FromEarth(FRotator(0, Spin, 0).RotateVector(Scene->ToEarth(V))); };
			Eye = Centre + Around(Eye - Centre);
			Look = FRotationMatrix::MakeFromXZ(Around(Look.GetForwardVector()), Around(Look.GetUpVector())).ToQuat();
		}
	}
	bMoved = bSnap = false;
	if (Flight > 0.001)
	{
		// Around the planet and down through the atmosphere at an even pace, never through the ground.
		const FVector End = Eye - Centre, Start = Scene->FromEarth(From.Eye);
		// The way sideways is covered while high up, so that the end of the flight comes straight down on a small target.
		const double Low = FMath::Max(End.Size() - R, 10.0), High = FMath::Max(Start.Size() - R, 10.0);
		const double Height = FMath::Exp(FMath::Lerp(FMath::Loge(Low), FMath::Loge(High), Flight));
		const double Sideways = FMath::Abs(High / Low - 1) > 0.01 ? (Height - Low) / (High - Low) : Flight;
		const FQuat Around = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(End, Start), Sideways);
		Eye = Centre + Around.RotateVector(End.GetSafeNormal()) * (R + Height);
		// From one place on the map to another it looks straight down all the way, so that one can take hold of the map at any time.
		if (View == EView::Map && FVector::DotProduct(From.Forward, -From.Eye.GetSafeNormal()) > 0.99999 && (From.Up | FVector::VectorPlaneProject(FVector::UpVector, From.Eye.GetSafeNormal()).GetSafeNormal()) > 0.99999)
			Look = FRotationMatrix::MakeFromXZ(Centre - Eye, Scene->FromEarth(FVector::UpVector)).ToQuat();
		else
			Look = FQuat::Slerp(Look, FRotationMatrix::MakeFromXZ(Scene->FromEarth(From.Forward), Scene->FromEarth(From.Up)).ToQuat(), Flight);
		Flight *= FMath::Exp(-DeltaSeconds * 3.0);
	}
	if (View != EView::Map && (!IsFarOff() || Flight > 0.001))
	{
		// Above the hills too, also on the way there and back.
		const FVector Out = Eye - Centre;
		Eye += Out.GetSafeNormal() * FMath::Max(0.0, R + Scene->HillM(Out.GetSafeNormal()) + (View == EView::Home || IsFarOff() ? 3 : FMath::Max(3.0, 0.01 * DistanceM)) - Out.Size());
	}
	// The camera remembers where it was, so without this a single bad number would leave the screen black for good.
	if (Eye.ContainsNaN() || Look.ContainsNaN() || !FMath::IsFinite(DistanceM) || DistanceM <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("The camera got lost: view %d, distance %g m, map %g m up over %g, %g"), static_cast<int32>(View), DistanceM, GlobeHeightM, MiddleLatitude, MiddleLongitude);
		TargetM = FVector::ZeroVector, YawDeg = -90, PitchDeg = 16, DistanceM = 2e5, GlobeHeightM = WholeGlobeM, MiddleLatitude = Scene->LatitudeDeg, MiddleLongitude = Scene->LongitudeDeg;
		Settle();
		TurnDeg = 0, UpDeg = 14, FieldDeg = WideDeg, ShakenS = 0, Flight = 0;
		bSnap = true;
		return;
	}
	Last = {Scene->ToEarth(Eye - Centre), Scene->ToEarth(Look.GetForwardVector()), Scene->ToEarth(Look.GetUpVector())};
	AboveGroundM = (Eye - Centre).Size() - R - Scene->HillM((Eye - Centre).GetSafeNormal());
	SetActorLocationAndRotation(Eye * 100, Look);
	Camera->SetWorldRotation(Look);
}

AImpactController::AImpactController()
{
	bShowMouseCursor = true;
}

namespace
{
// Tab goes from one text box to the next. Without this Unreal goes from the picture into a text box too, and with the arrow keys as well,
// and all of those keys do something else there.
class FTypingOnly : public FNavigationConfig
{
public:
	virtual EUINavigation GetNavigationDirectionFromKey(const FKeyEvent& Event) const override
	{
		const TSharedPtr<SWidget> Holds = FSlateApplication::Get().GetKeyboardFocusedWidget();
		return Event.GetKey() == EKeys::Tab && Holds && Holds->GetType() == TEXT("SEditableText") ? FNavigationConfig::GetNavigationDirectionFromKey(Event) : EUINavigation::Invalid;
	}
};
} // namespace

void AImpactController::BeginPlay()
{
	Super::BeginPlay();
	if (FSlateApplication::IsInitialized() && !GIsEditor)
		FSlateApplication::Get().SetNavigationConfig(MakeShared<FTypingOnly>());
	FInputModeGameAndUI Input;
	Input.SetHideCursorDuringCapture(false);
	SetInputMode(Input);
}

void AImpactController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AImpactController::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AImpactController::ZoomOut);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AImpactController::TogglePlay);
	InputComponent->BindKey(EKeys::Enter, IE_Pressed, this, &AImpactController::PlayWaiting);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AImpactController::RestartEvent);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &AImpactController::PlanetView);
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &AImpactController::FollowAction);
	InputComponent->BindKey(EKeys::H, IE_Pressed, this, &AImpactController::HomeView);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &AImpactController::MapView);
	InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AImpactController::FoldPanels);
	for (const FKey& More : {EKeys::Equals, EKeys::Add})
		InputComponent->BindKey(More, IE_Pressed, this, &AImpactController::ZoomIn);
	for (const FKey& Less : {EKeys::Hyphen, EKeys::Subtract})
		InputComponent->BindKey(Less, IE_Pressed, this, &AImpactController::ZoomOut);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AImpactController::StopPicking);
}

void AImpactController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	const AImpactScene* Scene = FindScene(this);
	const bool bChoosing = Scene && Rig() && Rig()->IsMap() && (Scene->bPlacing || Scene->bPickingHome);
	CurrentMouseCursor = IsDragging() ? EMouseCursor::GrabHandClosed : bChoosing ? EMouseCursor::Crosshairs : PieceUnderCursor() >= 0 ? EMouseCursor::Hand : EMouseCursor::Default;
	Steer(DeltaSeconds);
	if (!bDragging || !Rig())
		return;
	FVector2D Mouse;
	if (!Pointer(Mouse) || FVector2D::Distance(Mouse, PressedAt) > (bTouched ? 12 : 4) * Fine()) // a fingertip is never quite still
		bClick = false;
	if (!bClick) // or it may still turn out to be a click, so hold the view still
		Turn(Mouse);
}

void AImpactController::Turn(const FVector2D& To)
{
	if (Rig()->IsMap() && !bLeaning)
	{
		TurnGlobe();
		return;
	}
	const FVector2D By = (To - DraggedTo) * 0.21 / Fine();
	bLeaning ? Rig()->Lean(By.X, By.Y) : Rig()->Orbit(By.X, By.Y);
	DraggedTo = To;
}

bool AImpactController::IsLeaning() const { return IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift); }

// The view goes to the side of the arrow, and up or down with it. With Shift it does what the other mouse button does.
void AImpactController::Steer(float DeltaSeconds)
{
	// Three degrees for a short press, and then on and on.
	const auto Pushed = [this, Step = 50 * FMath::Min(DeltaSeconds, 0.1f)](const FKey& Arrow) { return WasInputKeyJustPressed(Arrow) ? 3.0 : IsInputKeyDown(Arrow) ? static_cast<double>(Step) : 0.0; };
	const double Yaw = Pushed(EKeys::Left) - Pushed(EKeys::Right), Pitch = Pushed(EKeys::Up) - Pushed(EKeys::Down);
	if ((Yaw == 0 && Pitch == 0) || !Rig() || !IsListening())
		return;
	Panel()->Learn();
	if (Rig()->IsOrbits())
		Panel()->TurnOrbits(Yaw, Pitch, 0);
	else
		IsLeaning() ? Rig()->Lean(Yaw, Pitch) : Rig()->Orbit(Yaw, Pitch);
}

void AImpactController::FoldPanels()
{
	if (IsListening())
		Panel()->FoldAll();
}

SImpactPanel* AImpactController::Panel() const
{
	const AImpactMode* Mode = GetWorld()->GetAuthGameMode<AImpactMode>();
	return Mode ? Mode->Panel.Get() : nullptr;
}

// Not while somebody types, and not behind the loading screen.
bool AImpactController::IsListening() const
{
	const AImpactScene* Scene = FindScene(this);
	return Panel() && Scene && !Scene->Readying().IsOn() && !FSlateApplication::Get().HasFocusedDescendants(Panel()->AsShared());
}

bool AImpactController::IsSteering() const
{
	return IsInputKeyDown(EKeys::Left) || IsInputKeyDown(EKeys::Right) || IsInputKeyDown(EKeys::Up) || IsInputKeyDown(EKeys::Down);
}

// How many times as many pixels as on a screen of 1000 lines a movement takes. Small ones count for no more than one.
double AImpactController::Fine() const
{
	int32 Wide = 0, High = 0;
	GetViewportSize(Wide, High);
	return FMath::Max(1.0, High / 1000.0);
}

bool AImpactController::Pointer(FVector2D& At) const
{
	if (!bTouched && !bDragging)
		return GetMousePosition(At.X, At.Y);
	At = Finger[0];
	return true;
}

bool AImpactController::InputTouch(const FTouchId Touch, const ETouchType::Type Type, const FVector2D& At, const float Force, const uint64 Timestamp)
{
	const int32 Which = static_cast<int32>(Touch.GetIndex());
	if (Which < 0 || Which > 1 || !Rig())
		return true;
	bTouched = true;
	const FVector2D Was = Finger[Which];
	Finger[Which] = At;
	if (Type == ETouchType::Began)
	{
		bDown[Which] = true;
		bLeaning = false;
		if (bDown[0] && bDown[1])
			bDragging = bClick = false;
		else if (Which == 0)
			StartDrag();
	}
	else if (Type == ETouchType::Ended)
	{
		const bool bBoth = bDown[0] && bDown[1];
		bDown[Which] = false;
		if (Which == 0 && !bBoth && bDragging)
			StopDrag();
	}
	else if (Type == ETouchType::Moved && bDown[0] && bDown[1])
	{
		// Each finger reports on its own, and moves the middle between the two by half as much as itself.
		const FVector2D Other = Finger[1 - Which], Middle = (At + Other) / 2, Before = (Was + Other) / 2;
		const double Wide = FVector2D::Distance(At, Other), Narrow = FVector2D::Distance(Was, Other);
		if (Wide > 1 && Narrow > 1)
			Rig()->Zoom(FMath::Loge(Wide / Narrow) / -FMath::Loge(0.88));
		Rig()->Orbit((Middle.X - Before.X) * 0.21 / Fine(), (Middle.Y - Before.Y) * 0.21 / Fine());
		// And the map turns with them.
		const FVector2D Now = At - Other, Then = Was - Other;
		if (Rig()->IsMap() && Wide > 1 && Narrow > 1)
			Rig()->Lean(FMath::RadiansToDegrees(FMath::Atan2(Then.X * Now.Y - Then.Y * Now.X, Then | Now)), 0);
	}
	return true;
}

// Two fingers on the trackpad of a Mac.
bool AImpactController::InputGesture(const FInputDeviceId Device, EGestureEvent Gesture, EGesturePhase Phase, const FVector2D& Delta, bool bInverted, const uint64 Timestamp)
{
	if (Gesture == EGestureEvent::Rotate && Rig())
	{
		if (IsListening() && Rig()->IsOrbits())
			Panel()->TurnOrbits(-Delta.X, 0, 0);
		else if (IsListening())
			Rig()->Round(-Delta.X, 0);
		return true;
	}
	if (Gesture != EGestureEvent::Magnify || !Rig())
		return Super::InputGesture(Device, Gesture, Phase, Delta, bInverted, Timestamp);
	ZoomBy(FMath::Loge(FMath::Max(1 + Delta.X, 0.1)) / -FMath::Loge(0.88)); // by what share of its size
	return true;
}

// Goes by where the cursor is, because the movements that Unreal reports are smoothed over time.
void AImpactController::TurnGlobe()
{
	FVector2D Mouse;
	if (!Pointer(Mouse))
		return;
	double Latitude, Longitude;
	if (bHeld && !Rig()->IsFlying() && PlaceAt(Mouse, Latitude, Longitude))
		Rig()->Slide(FVector2D(HeldLatitude, HeldLongitude), FVector2D(Latitude, Longitude));
	else
		Rig()->Orbit((Mouse.X - DraggedTo.X) * 0.21 / Fine(), (Mouse.Y - DraggedTo.Y) * 0.21 / Fine());
	DraggedTo = Mouse;
}

void AImpactController::Press(const FVector2D& At, bool bPlaces, bool bLean)
{
	bTouched = false;
	bLeaning = bLean;
	bDragging = true;
	Finger[0] = At;
	StartDrag();
	bClick &= bPlaces;
}

void AImpactController::Pull(const FVector2D& To)
{
	Finger[0] = To;
	if (FVector2D::Distance(To, PressedAt) > 4 * Fine())
		bClick = false; // even if it comes back before the next frame
}

void AImpactController::LetGo(bool bPlaces)
{
	bClick &= bPlaces;
	if (bDragging)
		StopDrag();
}

void AImpactController::StartDrag()
{
	bDragging = true;
	const AImpactScene* Scene = FindScene(this);
	bClick = Pointer(PressedAt) && (!Scene || Scene->bPickingHome || FPlatformTime::Seconds() >= Scene->PlacingFrom);
	if (Rig() && Rig()->IsMap() && Rig()->IsFlying())
		Rig()->HoldMap();
	DraggedTo = PressedAt;
	bHeld = PlaceAt(PressedAt, HeldLatitude, HeldLongitude);
}

void AImpactController::StopDrag()
{
	AImpactScene* Scene = FindScene(this);
	FVector2D Last;
	const bool bThere = Pointer(Last);
	if (bThere && !bClick && Rig())
		Turn(Last); // the last stretch
	double Latitude = 0, Longitude = 0;
	const int32 Piece = bThere && bClick ? PieceUnderCursor() : -1;
	const bool bPlace = bThere && bClick && Scene && Rig() && Rig()->IsMap() && (Scene->bPickingHome || Scene->bPlacing) && PlaceUnderCursor(Latitude, Longitude);
	bDragging = false;
	if (bPlace)
	{
		Rig()->HoldMap(); // so that it does not slip away from under the cursor
		if (Scene->bPickingHome)
			Scene->SetHome({AImpactScene::NameOf(Latitude, Longitude), Latitude, Longitude});
		else
			Scene->SetGroundZero(Latitude, Longitude);
		Scene->bPickingHome = false;
	}
	else if (const AImpactMode* Mode = GetWorld()->GetAuthGameMode<AImpactMode>(); Piece >= 0 && Mode && Mode->Panel)
		Mode->Panel->ShowPiece(Piece);
}

int32 AImpactController::PieceUnderCursor() const
{
	const AImpactScene* Scene = FindScene(this);
	FVector2D Mouse;
	if (!Scene || !Scene->IsComet() || Scene->GetSetup() != AImpactScene::ESetup::None || Scene->bPickingHome || !Rig() || !Rig()->IsMap() || !IsOverPicture() || !Pointer(Mouse))
		return -1;
	const FVector Eye = Rig()->GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM);
	int32 Found = -1;
	double Nearest = (bTouched ? 24 : 12) * Fine();
	for (int32 i = 0; i < static_cast<int32>(Scene->Comet().Pieces().size()); ++i)
	{
		const impact::CometPiece& P = Scene->Comet().Pieces()[i];
		const FVector Out = Scene->FromEarth(FRotator(P.latitudeDeg, P.longitudeDeg, 0).Vector());
		FVector2D At;
		if (i == Scene->Comet().Shown || FVector::DotProduct(Eye, Out) < impact::kEarthRadiusM || !ProjectWorldLocationToScreen((Out * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM)) * 100, At))
			continue;
		if (const double Away = FVector2D::Distance(At, Mouse); Away < Nearest)
			Nearest = Away, Found = i;
	}
	return Found;
}

bool AImpactController::PlaceAt(const FVector2D& Pixel, double& Latitude, double& Longitude, double* PixelM) const
{
	const AImpactScene* Scene = FindScene(this);
	FVector Eye, Ray, NextEye, NextRay;
	if (!Scene || !DeprojectScreenPositionToWorld(Pixel.X, Pixel.Y, Eye, Ray) || !DeprojectScreenPositionToWorld(Pixel.X + 1, Pixel.Y, NextEye, NextRay))
		return false;
	const double Distance = Scene->FindPlace(Eye / 100, Ray, Latitude, Longitude);
	if (PixelM)
		*PixelM = Distance * FVector::Distance(Ray, NextRay);
	return Distance >= 0;
}

bool AImpactController::PlaceUnderCursor(double& Latitude, double& Longitude) const
{
	FVector2D Mouse;
	double PixelM = 0;
	if (!Pointer(Mouse) || !PlaceAt(Mouse, Latitude, Longitude, &PixelM))
		return false;
	// Keep only the decimals that a pixel can tell apart.
	const double Pixel = FMath::RadiansToDegrees(PixelM / impact::kEarthRadiusM);
	const double Step = FMath::Pow(10, FMath::Clamp(FMath::FloorToDouble(FMath::LogX(10, Pixel)), -4.0, 0.0));
	Latitude = FMath::GridSnap(Latitude, Step);
	Longitude = FMath::GridSnap(Longitude, Step);
	return true;
}

TOptional<UImpactCloud::FReading> AImpactController::InsideUnderCursor() const
{
	const AImpactScene* Scene = FindScene(this);
	FVector2D Mouse;
	FVector Eye, Ray;
	if (!Scene || !Scene->GetCloud()->IsOpen() || !IsOverPicture() || !Pointer(Mouse) || !DeprojectScreenPositionToWorld(Mouse.X, Mouse.Y, Eye, Ray))
		return {};
	return Scene->GetCloud()->At(Eye / 100, Ray);
}

void AImpactController::PickHome(bool bPick)
{
	if (bPick && Panel())
		Panel()->bSide = true; // which has the answer
	AImpactScene* Scene = FindScene(this);
	if (!Scene || !Rig())
		return;
	Scene->bPickingHome = bPick;
	if (!bPick && bFromOrbits && Scene->IsPass() && Rig()->IsMap())
		Rig()->ShowOrbits();
	bFromOrbits = bPick && (bFromOrbits || Rig()->IsOrbits());
	if (bPick && !Rig()->IsMap())
		Rig()->ShowMap();
}

void AImpactController::StopPicking()
{
	const AImpactScene* Scene = FindScene(this);
	const AImpactMode* Mode = GetWorld()->GetAuthGameMode<AImpactMode>();
	if (Scene && Scene->Readying().IsOn() && Mode && Mode->Panel)
		Mode->Panel->Cancel();
	else
		PickHome(false);
}
void AImpactController::ZoomIn() { ZoomBy(1); }
void AImpactController::ZoomOut() { ZoomBy(-1); }
void AImpactController::ZoomBy(double Steps)
{
	if (!Rig() || !IsListening())
		return;
	if (Rig()->IsOrbits())
		Panel()->TurnOrbits(0, 0, Steps);
	else
		Rig()->Zoom(Steps);
}

// Storms from the Sun and passing stars are seen from far away only, and most other events from nearby.
void AImpactController::FollowAction() { PlanetOr(false); }
void AImpactController::PlanetView() { PlanetOr(true); }
void AImpactController::PlanetOr(bool bFar)
{
	const AImpactScene* Scene = FindScene(this);
	if (!Scene || !Rig())
		return;
	if (Scene->IsPass() && !bFar)
		Rig()->ShowOrbits();
	else if (Scene->IsSolar() || Scene->IsEverywhere() || (bFar && Scene->IsRock()))
		Rig()->ShowPlanet();
	else
		Rig()->Follow();
}
void AImpactController::MapView() { if (Rig()) Rig()->ShowMap(); }
void AImpactController::HomeView() { if (Rig()) Rig()->LookFromHome(); }

// What is ready on the loading screen, as with the button there.
void AImpactController::PlayWaiting()
{
	if (AImpactScene* Scene = FindScene(this); Scene && Scene->Readying().IsOn() && !Scene->Readying().IsWorking())
		Scene->Play();
}

void AImpactController::TogglePlay()
{
	if (AImpactScene* Scene = FindScene(this))
	{
		if (Scene->Readying().IsOn())
		{
			if (!Scene->Readying().IsWorking())
				Scene->Play();
			return;
		}
		if (!Scene->bPlaying && Scene->GetTime() >= Scene->EndTime())
			Scene->Restart();
		else
			Scene->bPlaying = !Scene->bPlaying;
	}
}

void AImpactController::RestartEvent()
{
	if (AImpactScene* Scene = FindScene(this); Scene && !Scene->Readying().IsOn())
		Scene->Restart();
}

AImpactMode::AImpactMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AImpactPawn::StaticClass();
	PlayerControllerClass = AImpactController::StaticClass();
}

void AImpactMode::StartPlay()
{
	Super::StartPlay();
	FImpactPace::Open();
	FImpactLog::Open();
	Scene = GetWorld()->SpawnActor<AImpactScene>();
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		Viewport->AddViewportWidgetContent(SAssignNew(Panel, SImpactPanel).Scene(Scene.Get()));
	if (FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")))
		Shot = 0;
	if (FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")))
		Controls = MakeShared<FImpactControls>(*this);
}

void AImpactMode::EndPlay(const EEndPlayReason::Type Reason)
{
	FImpactLog::Close();
	Super::EndPlay(Reason);
}

void AImpactMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const AImpactPawn* Viewer = Player ? Cast<AImpactPawn>(Player->GetPawn()) : nullptr;
	const bool bStands = Scene && (!Scene->bPlaying || Scene->bNothingYet || Scene->GetSetup() != AImpactScene::ESetup::None) && !(Viewer && Viewer->IsFlying());
	const AImpactController* Listens = Cast<AImpactController>(Player);
	const bool bUntouched = FSlateApplication::IsInitialized() && FSlateApplication::Get().GetCurrentTime() - FSlateApplication::Get().GetLastUserInteractionTime() > 1.5 && !(Panel && Panel->IsTurning()) && !(Listens && Listens->IsSteering());
	FImpactPace::Tick(DeltaSeconds, Scene && Scene->Readying().IsWorking(), bStands && bUntouched);
	FImpactLog::Follow(*this, DeltaSeconds);
	if (Shot >= 0)
		TickCaptures();
	if (Controls)
		Controls->Tick();
}

void AImpactMode::TickCaptures()
{
	using EPage = SImpactPanel::EPage;
	struct FMoment
	{
		const char* Preset;
		double Seconds; // negative counts back from impact; "settled" is the end of crater formation
		bool bSettled;
		double ObserverKm;
		bool bPlanet = false;
		bool bCutaway = false;
		EPage Page = EPage::Place;
		const TCHAR* Home = nullptr; // observer's town, instead of the distance
		bool bFromHome = false;
	};
	static const FMoment Moments[] = {
		{"barringer", -1.0, false, 5},	{"barringer", 1.5, false, 5},	{"barringer", 0, true, 5},
		{"tunguska", -0.4, false, 20},	{"tunguska", 60, false, 20},	{"ries", 3, false, 100},
		{"ries", 40, false, 100},		{"chicxulub", 60, false, 1000}, {"chicxulub", 0, true, 1000},
		{"chicxulub", 200, false, 1000}, {"chicxulub", 90, false, 1000, true},
		// Fluid simulation
		{"giant", -40, false, 5000, true}, {"giant", 4, false, 5000}, {"giant", 40, false, 5000}, {"giant", 110, false, 5000},
		{"giant", 110, false, 5000, true}, {"giant", 60, false, 5000, false, true}, {"giant", 250, false, 5000, false, true}, {"giant", 300, false, 5000}, {"giant", 600, false, 5000, true},
		{"giant", 1100, false, 5000}, {"giant", 3600, false, 5000, true}, {"giant", 9000, false, 5000, true},
		{"giant", 6000, false, 0, true, false, EPage::World}, {"giant", 6000, false, 0, true, false, EPage::Place, TEXT("London")}, {"giant", 6000, false, 0, false, false, EPage::Place, TEXT("London"), true},
		// The same page and place for a small one
		{"ries", 40, false, 0, false, false, EPage::Place, TEXT("Munich")}, {"ries", 40, false, 0, false, false, EPage::Place, TEXT("Munich"), true}, {"chicxulub", 90, false, 1000, true, false, EPage::World},
	};
	static const FString Only = [] { FString Name; FParse::Value(FCommandLine::Get(), TEXT("ShotsOnly="), Name); return Name; }();
	// Presets or shot numbers, joined with +.
	static const TArray<FString> Chosen = [] { TArray<FString> Parts; Only.ParseIntoArray(Parts, TEXT("+")); return Parts; }();
	while (!Chosen.IsEmpty() && Shot < UE_ARRAY_COUNT(Moments) && !Chosen.Contains(FString(Moments[Shot].Preset)) && !Chosen.Contains(FString::FromInt(Shot)))
		++Shot;
	if (Shot >= UE_ARRAY_COUNT(Moments))
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	const FMoment& Moment = Moments[Shot];
	if (ShotFrames == 0)
	{
		// Loading a large impact starts its simulation again, so keep the one already there.
		if (ShotPreset != Moment.Preset)
			for (const impact::Preset& Preset : impact::presets())
				if (!FCStringAnsi::Strcmp(Preset.id, Moment.Preset))
					Panel->Watch(Preset);
		ShotPreset = Moment.Preset;
		Scene->bCutaway = Moment.bCutaway;
		Panel->ShowPage(Moment.Page);
		const TArray<const FImpactPlaces::FPlace*> Homes = Moment.Home && FImpactPlaces::Get() ? FImpactPlaces::Get()->Find(Moment.Home, 1) : TArray<const FImpactPlaces::FPlace*>();
		if (Homes.Num() > 0)
			Scene->SetHome({FImpactPlaces::Get()->FullName(*Homes[0]), Homes[0]->LatitudeDeg, Homes[0]->LongitudeDeg});
		else
			Scene->SetObserver(FMath::Max(Moment.ObserverKm, 1.0) * 1000);
		Scene->SetTime(Moment.bSettled ? Scene->Sim().summary().settledSeconds : Moment.Seconds);
		Scene->bPlaying = false;
		ShotSeconds = GetWorld()->GetRealTimeSeconds();
	}
	if (AImpactPawn* Pawn = Cast<AImpactPawn>(GetWorld()->GetFirstPlayerController()->GetPawn()))
	{
		Moment.bFromHome ? Pawn->LookFromHome() : Moment.bPlanet ? Pawn->ShowPlanet() : Pawn->Follow();
		Pawn->Snap();
	}
	++ShotFrames;
	if (ShotFrames > 20)
		FrameSeconds += FApp::GetDeltaTime();
	// Wait for shaders, then for anti-aliasing and the sky capture to settle.
	if ((GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) || FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
		ShotSeconds = GetWorld()->GetRealTimeSeconds();
	if (!FImpactPlaces::Get() || (Scene->GetImagery() && Scene->GetImagery()->IsLoading()))
		ShotSeconds = GetWorld()->GetRealTimeSeconds();
	if (Scene->IsFluid())
	{
		// The whole run, so that every capture has the final sky and results.
		if (!Scene->GetFluid()->Progress().finished || !Scene->GetFluid()->IsPictureCurrent())
			ShotSeconds = GetWorld()->GetRealTimeSeconds();
	}
	const bool bReady = ShotFrames > 40 && GetWorld()->GetRealTimeSeconds() - ShotSeconds > 1.5;
	if (bReady)
	{
		const FString Name = FString::Printf(TEXT("%02d_%hs.png"), Shot, Moment.Preset);
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / Name, true, false);
		UE_LOG(LogTemp, Display, TEXT("SHOT %02d %hs: %.1f ms per frame"), Shot, Moment.Preset, 1000 * FrameSeconds / FMath::Max(1, ShotFrames - 20));
		FrameSeconds = 0;
		++Shot;
		ShotFrames = -3; // let the request finish before the scene changes
	}
}
