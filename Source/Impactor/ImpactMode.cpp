#include "ImpactMode.h"

#include "ImpactControls.h"
#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactPanel.h"
#include "ImpactScene.h"

#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Impactor, "Impactor");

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

void AImpactPawn::Orbit(double Yaw, double Pitch)
{
	if (bGlobe)
	{
		// The middle of the globe keeps up with the mouse, whatever the zoom and the size of the window.
		int32 Width = 0, Height = 0;
		if (const APlayerController* Player = GetController<APlayerController>())
			Player->GetViewportSize(Width, Height);
		const double Turn = 0.69 * GlobeHeightM / WholeGlobeM * 1000 / FMath::Max(Height, 1);
		MiddleLongitude -= Yaw * Turn / FMath::Cos(FMath::DegreesToRadians(MiddleLatitude));
		MiddleLatitude = FMath::Clamp(MiddleLatitude + Pitch * Turn, -80.0, 80.0);
		return;
	}
	if (bHome)
	{
		TurnDeg -= Yaw * FieldDeg / 150;
		UpDeg = FMath::Clamp(UpDeg + Pitch * FieldDeg / 150, -60.0, 89.0);
		return;
	}
	YawDeg += Yaw;
	PitchDeg += Pitch;
}

void AImpactPawn::Zoom(double Steps)
{
	if (bGlobe)
	{
		GlobeHeightM = FMath::Clamp(GlobeHeightM * FMath::Pow(0.88, Steps), 1.0e5, 6.0e7);
		return;
	}
	if (bHome)
	{
		FieldDeg = FMath::Clamp(FieldDeg * FMath::Pow(0.88, Steps), 2.0, 100.0); // like binoculars
		return;
	}
	bFollow = false;
	DistanceM = FMath::Clamp(DistanceM * FMath::Pow(0.88, Steps), 50.0, 6.0e7);
}

void AImpactPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AImpactScene* Scene = FindScene(this);
	if (!Scene)
		return;
	Scene->bLookFromHome = bHome;
	Camera->SetFieldOfView(static_cast<float>(bHome ? FieldDeg : 60.0));
	constexpr double R = impact::kEarthRadiusM;
	const FVector Centre(0, 0, -R);
	if (bGlobe != (bPlanet && Scene->bPicking))
	{
		bGlobe = !bGlobe;
		bMoved = true;
		GlobeHeightM = WholeGlobeM;
		MiddleLatitude = FMath::Clamp(Scene->LatitudeDeg, -50.0, 50.0);
		MiddleLongitude = Scene->LongitudeDeg;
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
	if (bGlobe)
	{
		const FVector Out = Scene->FromEarth(FRotator(MiddleLatitude, MiddleLongitude, 0).Vector());
		Eye = Centre + Out * (R + GlobeHeightM);
		Look = FRotationMatrix::MakeFromXZ(-Out, Scene->FromEarth(FVector::UpVector)).ToQuat();
	}
	else if (bHome)
	{
		const FVector Up = Scene->ObserverOut();
		Eye = Centre + Up * (R + Scene->ObserverEyeM());
		const FVector Across = FVector::CrossProduct(Up, FVector::UpVector - Up).GetSafeNormal(1e-12, FVector::RightVector); // to the left of ground zero
		const FVector Level = FVector::CrossProduct(Across, Up).RotateAngleAxis(TurnDeg, Up);
		Look = FRotationMatrix::MakeFromXZ(Level * FMath::Cos(FMath::DegreesToRadians(UpDeg)) + Up * FMath::Sin(FMath::DegreesToRadians(UpDeg)), Up).ToQuat();
	}
	else
	{
		if (bFollow || bMoved || bSnap)
		{
			// Zoom feels even when eased on a log scale. While its size is being chosen, the asteroid stays in view.
			using ESetup = AImpactScene::ESetup;
			const double Ease = bMoved || bSnap || Scene->GetSetup() == ESetup::Asteroid ? 1.0 : 1 - FMath::Exp(-DeltaSeconds * 2.0);
			const bool bWayIn = Scene->GetSetup() == ESetup::Path;
			const double Distance = bPlanet ? (bWayIn ? 2.7 : 2.35) * R : Scene->SuggestedDistance();
			const FVector Target = bPlanet ? (bWayIn ? -0.08 : 0.42) * Centre : Scene->SuggestedTarget();
			DistanceM *= FMath::Pow(Distance / DistanceM, Ease);
			TargetM += (Target - TargetM) * Ease;
		}
		else
		{
			TargetM = TargetM.GetClampedToMaxSize(DistanceM * 0.45);
			TargetM.Z = FMath::Max(TargetM.Z, -0.18 * DistanceM);
		}
		// The lowest view that stays above the curved ground, from the triangle of Earth's centre, target and eye.
		const double Side = R + TargetM.Z, Clear = R + 0.035 * DistanceM;
		const double Lowest = FMath::Asin(FMath::Clamp((Clear * Clear - Side * Side - DistanceM * DistanceM) / (2 * Side * DistanceM), -1.0, 1.0));
		PitchDeg = FMath::Clamp(PitchDeg, FMath::Clamp(FMath::RadiansToDegrees(Lowest), -88.0, 88.0), 88.0);
		// The planet stays north up whichever way the asteroid travels.
		Look = FRotator(-PitchDeg, bPlanet ? YawDeg + 90 - Scene->HeadingDeg : YawDeg, 0).Quaternion();
		Eye = TargetM - Look.Vector() * DistanceM;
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
		Look = FQuat::Slerp(Look, FRotationMatrix::MakeFromXZ(Scene->FromEarth(From.Forward), Scene->FromEarth(From.Up)).ToQuat(), Flight);
		Flight *= FMath::Exp(-DeltaSeconds * 3.0);
	}
	Last = {Scene->ToEarth(Eye - Centre), Scene->ToEarth(Look.GetForwardVector()), Scene->ToEarth(Look.GetUpVector())};
	SetActorLocationAndRotation(Eye * 100, Look);
	Camera->SetWorldRotation(Look);
}

AImpactController::AImpactController()
{
	bShowMouseCursor = true;
}

void AImpactController::BeginPlay()
{
	Super::BeginPlay();
	FInputModeGameAndUI Input;
	Input.SetHideCursorDuringCapture(false);
	SetInputMode(Input);
}

void AImpactController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AImpactController::StartDrag);
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Released, this, &AImpactController::StopDrag);
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &AImpactController::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &AImpactController::ZoomOut);
	InputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AImpactController::TogglePlay);
	InputComponent->BindKey(EKeys::R, IE_Pressed, this, &AImpactController::RestartEvent);
	InputComponent->BindKey(EKeys::P, IE_Pressed, this, &AImpactController::PlanetView);
	InputComponent->BindKey(EKeys::F, IE_Pressed, this, &AImpactController::FollowAction);
	InputComponent->BindKey(EKeys::H, IE_Pressed, this, &AImpactController::HomeView);
	InputComponent->BindKey(EKeys::G, IE_Pressed, this, &AImpactController::TogglePicking);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &AImpactController::StopPicking);
}

void AImpactController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (!bDragging || !Rig())
		return;
	FVector2D Mouse;
	if (!GetMousePosition(Mouse.X, Mouse.Y) || FVector2D::Distance(Mouse, PressedAt) > 4)
		bClick = false;
	if (bClick)
		return; // may still turn out to be a click, so hold the view still
	const AImpactScene* Scene = FindScene(this);
	if (Scene && Scene->bPicking)
	{
		TurnGlobe();
		return;
	}
	double X = 0, Y = 0;
	GetInputMouseDelta(X, Y); // 0.07 per pixel
	Rig()->Orbit(X * 3, -Y * 3);
}

// Goes by where the cursor is, because the movements that Unreal reports are smoothed over time.
void AImpactController::TurnGlobe()
{
	FVector2D Mouse;
	if (!GetMousePosition(Mouse.X, Mouse.Y))
		return;
	Rig()->Orbit((Mouse.X - DraggedTo.X) * 0.21, (Mouse.Y - DraggedTo.Y) * 0.21);
	DraggedTo = Mouse;
}

void AImpactController::StartDrag()
{
	bDragging = true;
	bClick = GetMousePosition(PressedAt.X, PressedAt.Y);
	DraggedTo = PressedAt;
}

void AImpactController::StopDrag()
{
	bDragging = false;
	AImpactScene* Scene = FindScene(this);
	if (!bClick && Scene && Scene->bPicking && Rig())
		TurnGlobe(); // the last stretch
	double Latitude, Longitude;
	if (!bClick || !Scene || !Scene->bPicking || !PlaceUnderCursor(Latitude, Longitude))
		return;
	if (Scene->bPickingHome)
		Scene->SetHome({AImpactScene::NameOf(Latitude, Longitude), Latitude, Longitude});
	else
		Scene->SetGroundZero(Latitude, Longitude);
	SetPicking(false);
}

bool AImpactController::PlaceUnderCursor(double& Latitude, double& Longitude) const
{
	const AImpactScene* Scene = FindScene(this);
	FVector2D Mouse;
	FVector Eye, Ray, NextEye, NextRay;
	if (!Scene || !GetMousePosition(Mouse.X, Mouse.Y) || !DeprojectScreenPositionToWorld(Mouse.X, Mouse.Y, Eye, Ray) ||
		!DeprojectScreenPositionToWorld(Mouse.X + 1, Mouse.Y, NextEye, NextRay))
		return false;
	const double Distance = Scene->FindPlace(Eye / 100, Ray, Latitude, Longitude);
	if (Distance < 0)
		return false;
	// Keep only the decimals that a pixel can tell apart.
	const double Pixel = FMath::RadiansToDegrees(Distance * FVector::Distance(Ray, NextRay) / impact::kEarthRadiusM);
	const double Step = FMath::Pow(10, FMath::Clamp(FMath::FloorToDouble(FMath::LogX(10, Pixel)), -4.0, 0.0));
	Latitude = FMath::GridSnap(Latitude, Step);
	Longitude = FMath::GridSnap(Longitude, Step);
	return true;
}

void AImpactController::SetPicking(bool bPick, bool bHome)
{
	AImpactScene* Scene = FindScene(this);
	if (!Scene || !Rig())
		return;
	Scene->bPickingHome = bHome;
	if (Scene->bPicking == bPick)
		return;
	Scene->bPicking = bPick;
	CurrentMouseCursor = bPick ? EMouseCursor::Crosshairs : EMouseCursor::Default;
	if (bPick)
	{
		bBackToCloseUp = !Rig()->IsPlanet();
		if (bBackToCloseUp)
			Rig()->ShowPlanet();
	}
	else if (bBackToCloseUp && Rig()->IsPlanet())
		Rig()->Follow();
}

void AImpactController::TogglePicking()
{
	if (const AImpactScene* Scene = FindScene(this))
		SetPicking(!Scene->bPicking);
}

void AImpactController::StopPicking() { SetPicking(false); }
void AImpactController::ZoomIn() { if (Rig()) Rig()->Zoom(1); }
void AImpactController::ZoomOut() { if (Rig()) Rig()->Zoom(-1); }
void AImpactController::FollowAction() { if (Rig()) Rig()->Follow(); }
void AImpactController::PlanetView() { if (Rig()) Rig()->ShowPlanet(); }
void AImpactController::HomeView() { if (Rig()) Rig()->LookFromHome(); }

void AImpactController::TogglePlay()
{
	if (AImpactScene* Scene = FindScene(this))
	{
		if (!Scene->bPlaying && Scene->GetTime() >= Scene->EndTime())
			Scene->Restart();
		else
			Scene->bPlaying = !Scene->bPlaying;
	}
}

void AImpactController::RestartEvent()
{
	if (AImpactScene* Scene = FindScene(this))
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
	Scene = GetWorld()->SpawnActor<AImpactScene>();
	if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
		Viewport->AddViewportWidgetContent(SAssignNew(Panel, SImpactPanel).Scene(Scene.Get()));
	if (FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")))
		Shot = 0;
	if (FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")))
		Controls = MakeShared<FImpactControls>(*this);
}

void AImpactMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Shot >= 0)
		TickCaptures();
	if (Controls)
		Controls->Tick();
}

void AImpactMode::TickCaptures()
{
	struct FMoment
	{
		const char* Preset;
		double Seconds; // negative counts back from impact; "settled" is the end of crater formation
		bool bSettled;
		double ObserverKm;
		bool bPlanet = false;
		bool bCutaway = false;
		int32 Page = 0;               // of the results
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
		{"giant", 6000, false, 0, true, false, 1}, {"giant", 6000, false, 0, true, false, 2, TEXT("London")}, {"giant", 6000, false, 0, false, false, 2, TEXT("London"), true},
		// The same page and place for a small one
		{"ries", 40, false, 0, false, false, 2, TEXT("Munich")}, {"ries", 40, false, 0, false, false, 2, TEXT("Munich"), true}, {"chicxulub", 90, false, 1000, true, false, 1},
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
					Scene->LoadPreset(Preset);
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
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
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
