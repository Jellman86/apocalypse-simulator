#include "ImpactMode.h"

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
	YawDeg += Yaw;
	PitchDeg = FMath::Clamp(PitchDeg + Pitch, 2.0, 88.0);
}

void AImpactPawn::Zoom(double Steps)
{
	bFollow = false;
	DistanceM = FMath::Clamp(DistanceM * FMath::Pow(0.88, Steps), 50.0, 6.0e7);
}

void AImpactPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AImpactMode* Mode = GetWorld()->GetAuthGameMode<AImpactMode>();
	if (!Mode || !Mode->Scene)
		return;
	const double Ease = bSnap ? 1.0 : 1 - FMath::Exp(-DeltaSeconds * 2.0);
	if (bFollow || bSnap)
	{
		// Zoom feels even when eased on a log scale.
		const double Distance = bPlanet ? 2.35 * impact::kEarthRadiusM : Mode->Scene->SuggestedDistance();
		const FVector Target = bPlanet ? FVector(0, 0, -0.42 * impact::kEarthRadiusM) : Mode->Scene->SuggestedTarget();
		DistanceM *= FMath::Pow(Distance / DistanceM, Ease);
		TargetM += (Target - TargetM) * Ease;
	}
	else
		TargetM = TargetM.GetClampedToMaxSize(DistanceM * 0.45);
	bSnap = false;

	const FRotator Look(-PitchDeg, YawDeg, 0);
	const FVector Eye = TargetM - Look.Vector() * DistanceM;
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
}

void AImpactController::PlayerTick(float DeltaSeconds)
{
	Super::PlayerTick(DeltaSeconds);
	if (!bDragging || !Rig())
		return;
	double X = 0, Y = 0;
	GetInputMouseDelta(X, Y);
	Rig()->Orbit(X * 3, -Y * 3);
}

static AImpactScene* FindScene(const AActor* From)
{
	const AImpactMode* Mode = From->GetWorld()->GetAuthGameMode<AImpactMode>();
	return Mode ? Mode->Scene.Get() : nullptr;
}

void AImpactController::StartDrag() { bDragging = true; }
void AImpactController::StopDrag() { bDragging = false; }
void AImpactController::ZoomIn() { if (Rig()) Rig()->Zoom(1); }
void AImpactController::ZoomOut() { if (Rig()) Rig()->Zoom(-1); }
void AImpactController::FollowAction() { if (Rig()) Rig()->Follow(); }
void AImpactController::PlanetView() { if (Rig()) Rig()->ShowPlanet(); }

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
		Viewport->AddViewportWidgetContent(SNew(SImpactPanel).Scene(Scene.Get()));
	if (FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")))
		Shot = 0;
}

void AImpactMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Shot >= 0)
		TickCaptures();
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
	};
	static const FMoment Moments[] = {
		{"barringer", -1.0, false, 5},	{"barringer", 1.5, false, 5},	{"barringer", 0, true, 5},
		{"tunguska", -0.4, false, 20},	{"tunguska", 60, false, 20},	{"ries", 3, false, 100},
		{"ries", 40, false, 100},		{"chicxulub", 60, false, 1000}, {"chicxulub", 0, true, 1000},
		{"chicxulub", 200, false, 1000}, {"giant", -40, false, 5000, true}, {"giant", 4, false, 5000, true},
		{"giant", 150, false, 5000, true}, {"chicxulub", 90, false, 1000, true}, {"giant", 0, true, 5000, true},
	};
	if (Shot >= UE_ARRAY_COUNT(Moments))
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	const FMoment& Moment = Moments[Shot];
	if (ShotFrames == 0)
	{
		for (const impact::Preset& Preset : impact::presets())
			if (!FCStringAnsi::Strcmp(Preset.id, Moment.Preset))
				Scene->LoadPreset(Preset);
		Scene->ObserverM = Moment.ObserverKm * 1000;
		Scene->SetTime(Moment.bSettled ? Scene->Sim().summary().settledSeconds : Moment.Seconds);
		Scene->bPlaying = false;
		ShotSeconds = GetWorld()->GetRealTimeSeconds();
	}
	if (AImpactPawn* Pawn = Cast<AImpactPawn>(GetWorld()->GetFirstPlayerController()->GetPawn()))
	{
		Moment.bPlanet ? Pawn->ShowPlanet() : Pawn->Follow();
		Pawn->Snap();
	}
	++ShotFrames;
	if (ShotFrames > 20)
		FrameSeconds += FApp::GetDeltaTime();
	// Wait for shaders, then for anti-aliasing and the sky capture to settle.
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
		ShotSeconds = GetWorld()->GetRealTimeSeconds();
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
