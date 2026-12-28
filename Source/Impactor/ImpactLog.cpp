#include "ImpactLog.h"

#include "ImpactMode.h"
#include "ImpactPace.h"
#include "ImpactPanel.h"
#include "ImpactProgress.h"
#include "ImpactScene.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "RHI.h"
#include "UnrealClient.h"

namespace
{
constexpr const TCHAR* Ending = TEXT("Closed as it should be");
constexpr int64 Longest = 1 << 20;
constexpr double Every = 10; // seconds between lines about how it is running

FCriticalSection Door;
TUniquePtr<IFileHandle> File;
double Began = 0;

// Since the last of those lines.
struct FStretch
{
	double Since = 0, Slowest = 0;
	int32 Frames = 0;
};
FStretch Lately;

struct FWork
{
	double Began = 0, Share = 0;
};
TMap<FName, FWork> Working;
FString WasAbout, WasWaiting;

FString About(const AImpactScene& Scene)
{
	if (Scene.IsRock())
	{
		const impact::Scenario& S = Scene.GetScenario();
		return (Scene.IsComet() ? FString::Printf(TEXT("piece %d of %d of a comet, "), Scene.Comet().Shown + 1, static_cast<int32>(Scene.Comet().Pieces().size())) : FString()) +
			FString::Printf(TEXT("asteroid of %.4g km, %.0f kg/m3, %.4g km/s, %.0f degrees, sea %.0f m deep%s"), S.diameterM / 1000, S.densityKgM3, S.speedMps / 1000, S.angleDeg, S.waterDepthM, Scene.IsFluid() ? TEXT(", simulated in full") : TEXT(""));
	}
	return Scene.IsNuclear() ? FString::Printf(TEXT("%d nuclear bombs"), static_cast<int32>(Scene.Attack().Strike().bursts().size())) : FString(Scene.IsQuake() ? TEXT("earthquake") : Scene.IsStar() ? TEXT("exploding star") : Scene.IsVolcano() ? TEXT("volcano") : Scene.IsSolar() ? TEXT("solar storm")
		: Scene.IsPass() ? TEXT("passing star") : Scene.IsSunlight() ? TEXT("change of sunlight") : Scene.IsMoon() ? TEXT("Moon comes closer") : Scene.IsStill() ? TEXT("Earth stops turning") : TEXT("something else"));
}

FString Waits(FImpactReady::EState State)
{
	using EState = FImpactReady::EState;
	return State == EState::Working ? TEXT("Loading screen") : State == EState::Stopping ? TEXT("Loading screen, stopping") : State == EState::Done ? TEXT("Loading screen, all worked out") : TEXT("Loading screen gone");
}
} // namespace

FString FImpactLog::Folder() { return FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir()); }

void FImpactLog::Open()
{
	if (File)
		return;
	const FString Path = Folder() / TEXT("Simulator.log"), Before = Folder() / TEXT("Simulator, last time.log");
	FString Old;
	const bool bHad = FFileHelper::LoadFileToString(Old, *Path);
	if (bHad)
		IFileManager::Get().Move(*Before, *Path, true, true);
	IFileManager::Get().MakeDirectory(*Folder(), true);
	Began = Lately.Since = FPlatformTime::Seconds();
	{
		const FScopeLock Hold(&Door);
		File.Reset(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path, false, true));
	}
	FString Version, Osv, Oss;
	GConfig->GetString(TEXT("/Script/EngineSettings.GeneralProjectSettings"), TEXT("ProjectVersion"), Version, GGameIni);
	FPlatformMisc::GetOSVersions(Osv, Oss);
	Write(FString::Printf(TEXT("Common Apocalypse Simulator %s, %s"), *Version, *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"))));
	Write(FString::Printf(TEXT("%s %s, %s, %d cores, %.0f GB, %s"), *Osv, *Oss, *FPlatformMisc::GetCPUBrand().TrimStartAndEnd(), FPlatformMisc::NumberOfCoresIncludingHyperthreads(), FPlatformMemory::GetConstants().TotalPhysical / 1073741824.0, *GRHIAdapterName));
	if (bHad && !Old.Contains(Ending))
		Write(TEXT("Last time the app did not close as it should. Its log is in the file beside this one."));
}

void FImpactLog::Write(const FString& Line)
{
	const FScopeLock Hold(&Door);
	if (!File || File->Tell() > Longest)
		return;
	const FTCHARToUTF8 Text(*FString::Printf(TEXT("%8.1f s  %s\n"), FPlatformTime::Seconds() - Began, *Line));
	File->Write(reinterpret_cast<const uint8*>(Text.Get()), Text.Length());
	File->Flush(); // so that it is there if the app is ended by force
}

void FImpactLog::Close()
{
	if (!File)
		return;
	Write(Ending);
	const FScopeLock Hold(&Door);
	File.Reset();
}

void FImpactLog::Follow(const AImpactMode& Mode, float DeltaSeconds)
{
	const AImpactScene* Scene = Mode.Scene;
	if (!File || !Scene)
		return;
	const double Clock = FPlatformTime::Seconds();
	++Lately.Frames, Lately.Slowest = FMath::Max<double>(Lately.Slowest, DeltaSeconds);

	const bool bRuns = Scene->GetSetup() == AImpactScene::ESetup::None;
	if (const FString Now = bRuns ? About(*Scene) : FString(TEXT("setting up")); Now != WasAbout)
		Write(FString::Printf(TEXT("Now: %s"), *Now)), WasAbout = Now;
	if (const FString Now = Waits(Scene->Readying().GetState()); Now != WasWaiting)
		Write(FString::Printf(TEXT("%s, total %.0f%%"), *Now, 100 * Scene->Readying().Share())), WasWaiting = Now;

	const TArray<FImpactProgress::FTask>& Tasks = Scene->GetProgress().Everything();
	for (const FImpactProgress::FTask& Task : Tasks)
	{
		if (!Working.Contains(Task.Kind))
			Write(FString::Printf(TEXT("Begins: %s"), *Task.Kind.ToString()));
		FWork& Work = Working.FindOrAdd(Task.Kind, {Clock, 0});
		Work.Share = Task.Share;
	}
	for (auto It = Working.CreateIterator(); It; ++It)
		if (!Tasks.ContainsByPredicate([&](const FImpactProgress::FTask& T) { return T.Kind == It.Key(); }))
		{
			Write(FString::Printf(TEXT("Ends: %s at %.0f%% after %.1f s"), *It.Key().ToString(), 100 * It.Value().Share, Clock - It.Value().Began));
			It.RemoveCurrent();
		}

	if (Clock - Lately.Since < Every)
		return;
	FString Line = FString::Printf(TEXT("%.0f frames a second, slowest %.0f ms, graphics %.0f ms, %.0f%% of the pixels"), Lately.Frames / (Clock - Lately.Since), 1000 * Lately.Slowest, FImpactPace::GpuMs(), 100 * FImpactPace::Pixels());
	if (const UGameViewportClient* View = GEngine->GameViewport; View && View->Viewport)
		Line += FString::Printf(TEXT(" of %d x %d"), View->Viewport->GetSizeXY().X, View->Viewport->GetSizeXY().Y);
	if (const APlayerController* Hand = Mode.GetWorld()->GetFirstPlayerController(); const AImpactPawn* Pawn = Hand ? Cast<AImpactPawn>(Hand->GetPawn()) : nullptr)
	{
		static const TCHAR* const Views[] = {TEXT("close-up"), TEXT("planet"), TEXT("map"), TEXT("from the ground"), TEXT("solar system")};
		Line += FString::Printf(TEXT(", %s at %.0f s"), Views[static_cast<int32>(Pawn->GetView())], Scene->GetTime());
	}
	Line += FString::Printf(TEXT(", %.1f GB"), FPlatformMemory::GetStats().UsedPhysical / 1073741824.0);
	for (const TPair<FName, FWork>& Work : Working)
		Line += FString::Printf(TEXT(", %s %.1f%%"), *Work.Key.ToString(), 100 * Work.Value.Share);
	Write(Line);
	Lately = {Clock, 0, 0};
}
