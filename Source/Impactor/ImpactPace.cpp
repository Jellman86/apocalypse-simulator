#include "ImpactPace.h"

#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GenericPlatform/GenericPlatformSurvey.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "RHI.h"
#include "SynthBenchmark.h"

FImpactPace::EWish FImpactPace::Chosen = EWish::Automatic;
float FImpactPace::Now = 1;
int32 FImpactPace::Card = 2;
double FImpactPace::Busy = 0, FImpactPace::Times = 1, FImpactPace::Since = 0;
bool FImpactPace::bRuns = false;

namespace
{
constexpr const TCHAR* Section = TEXT("CommonApocalypse.Picture");
constexpr float Least = 0.12f, Most = 3; // of the effort
constexpr double FrameMs = 1000 / 60.0;
TArray<double> Recent; // milliseconds for each of the last frames
int32 Place = 0;
constexpr int32 Frames = 100;

bool HasWord(const TCHAR* Word) { return FParse::Param(FCommandLine::Get(), Word); }
bool IsTest() { return GIsEditor || HasWord(TEXT("ImpactShots")) || HasWord(TEXT("ImpactControls")) || HasWord(TEXT("RenderOffscreen")); }

int32 SizeOf(float Index) { return Index < 60 ? 0 : Index < 110 ? 1 : Index < 260 ? 2 : 3; }

// Unreal's test of the card does not work on Apple's, where it finds an M5 to be 300 times as fast as an RTX 4070. Their names say it all.
bool IsApple() { return GRHIAdapterName.StartsWith(TEXT("Apple")); }
int32 SizeOfApple()
{
	if (GRHIAdapterName.Contains(TEXT("Max")) || GRHIAdapterName.Contains(TEXT("Ultra")))
		return 3;
	return !GRHIAdapterName.StartsWith(TEXT("Apple M")) ? 0 : PLATFORM_IOS ? 1 : 2;
}
} // namespace

float FImpactPace::Measure()
{
	FSynthBenchmarkResults Found;
	FModuleManager::LoadModuleChecked<ISynthBenchmark>("SynthBenchmark").Run(Found, true, 5);
	return Found.ComputeGPUPerfIndex();
}

void FImpactPace::Open()
{
	if (IsTest())
		return;
	bRuns = true;
	FString Wished, Name;
	GConfig->GetString(Section, TEXT("Wish"), Wished, GGameUserSettingsIni);
	Chosen = Wished == TEXT("Light") ? EWish::Light : Wished == TEXT("Fine") ? EWish::Fine : EWish::Automatic;
	float Index = 0;
	if (IsApple())
		Card = SizeOfApple();
	else if (!GConfig->GetString(Section, TEXT("Card"), Name, GGameUserSettingsIni) || Name != GRHIAdapterName || !GConfig->GetFloat(Section, TEXT("Speed"), Index, GGameUserSettingsIni))
	{
		Index = Measure();
		GConfig->SetString(Section, TEXT("Card"), *GRHIAdapterName, GGameUserSettingsIni);
		GConfig->SetFloat(Section, TEXT("Speed"), Index, GGameUserSettingsIni);
		GConfig->RemoveKey(Section, TEXT("Effort"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	if (!IsApple())
		Card = SizeOf(Index);
	// Where it ended last time.
	if (!GConfig->GetFloat(Section, TEXT("Effort"), Now, GGameUserSettingsIni))
	{
		// Not far from where it will end, with this many million pixels in a sixtieth of a second.
		static constexpr float Millions[] = {0.6f, 1.2f, 2.2f, 9};
		const FViewport* View = GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
		const FIntPoint Screen = View ? View->GetSizeXY() : FIntPoint(1920, 1080);
		Now = FMath::Min(1.f, 1e6f * Millions[Card] / FMath::Max(1, Screen.X * Screen.Y));
	}
	Now = FMath::Clamp(Now, Least, Most);
	UE_LOG(LogTemp, Display, TEXT("Graphics: %s, speed %.0f, size %d, starting at %.2f"), *GRHIAdapterName, Index, Card, Now);
	Apply();
}

void FImpactPace::Choose(EWish To)
{
	Chosen = To;
	if (!IsTest())
	{
		GConfig->SetString(Section, TEXT("Wish"), To == EWish::Light ? TEXT("Light") : To == EWish::Fine ? TEXT("Fine") : TEXT("Automatic"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Now = To == EWish::Fine ? Most : FMath::Min(Now, 1.f);
	Apply();
}

void FImpactPace::Pretend(double As, int32 OfSize)
{
	bRuns = As > 0;
	Card = OfSize;
	Times = bRuns ? As : 1;
	Now = 1;
	Since = 0;
	Recent.Reset();
	Apply();
}

// A phone's pixels are so small that fewer of them will do.
float FImpactPace::Pixels() { return FMath::Clamp(FMath::Sqrt(FMath::Min(Now, 1.f)), Card == 0 ? 0.35f : 0.45f, 1.f); }

float FImpactPace::Strides()
{
	static constexpr float Longest[] = {2.4f, 1.8f, 1.4f, 1.4f};
	return Now < 1 ? FMath::Lerp(Longest[Card], 1.f, Now) : FMath::Pow(Now, -0.6f);
}

double FImpactPace::UsualMs()
{
	TArray<double> Sorted = Recent;
	Sorted.Sort();
	return Sorted.IsEmpty() ? 0 : Sorted[Sorted.Num() / 2];
}

void FImpactPace::Apply()
{
	const auto Give = [](const TCHAR* Name, int32 To) {
		if (IConsoleVariable* Setting = IConsoleManager::Get().FindConsoleVariable(Name); Setting && Setting->GetInt() != To)
			Setting->Set(To, ECVF_SetByCode);
	};
	static constexpr int32 Shadows[] = {1024, 2048, 2048, 4096};
	Give(TEXT("r.Shadow.MaxCSMResolution"), Shadows[Card]);
	Give(TEXT("r.Shadow.CSM.MaxCascades"), Card == 0 ? 2 : 3);
	// In steps of a twentieth, because every new size has the card set up its pictures again.
	static IConsoleVariable* Share = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	const float To = 5 * FMath::RoundToFloat(20 * Pixels());
	if (Share && Share->GetFloat() != To)
		Share->Set(To, ECVF_SetByCode);
	// Smooth edges, and a sharp picture out of fewer pixels. Unreal's newest way does it best, and takes a third of all the time on
	// a laptop. With the older way an M5 can work out 71% of the pixels along each side of its whole screen instead of 45%.
	static constexpr int32 Newest = 4, Older = 2;
	const int32 Kind = Card == 3 && Chosen != EWish::Light ? 3 : Chosen == EWish::Fine ? 2 : 1;
	Give(TEXT("r.AntiAliasingMethod"), Kind == 1 ? Older : Newest);
	Give(TEXT("sg.AntiAliasingQuality"), Kind);
	// Shade in corners, which only shows between houses. -1 is Unreal's own choice.
	Give(TEXT("r.AmbientOcclusionLevels"), Card < 2 ? 0 : -1);
}

void FImpactPace::Tick(float DeltaSeconds, bool bCovered, bool bStill)
{
	if (bCovered)
	{
		if (bRuns && !IsTest() && GEngine->GetMaxFPS() != 40) // and leave the computer to the work
			GEngine->SetMaxFPS(40);
		return;
	}
	const double Ms = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()) * Times;
	if (Ms > 0 && Ms < 2000)
	{
		if (Recent.Num() < Frames)
			Recent.Add(Ms);
		else
			Recent[Place++ % Frames] = Ms;
		Busy = Busy > 0 ? FMath::Lerp(Busy, Ms, FMath::Clamp(6 * DeltaSeconds, 0.05, 0.5)) : Ms;
	}
	if (!bRuns)
		return;
	// A picture that hardly changes needs no thousand frames a second, and fewer still when it stands or is behind another window.
	if (!IsTest())
	{
		const float Rate = bStill || !FApp::HasFocus() ? 30 : Chosen == EWish::Light ? 40 : 120;
		if (GEngine->GetMaxFPS() != Rate)
			GEngine->SetMaxFPS(Rate);
	}
	if (bStill && !IsTest()) // the card slows down as well, so its times say nothing about what it can do. In a test nobody ever touches anything
		return;
	Since += DeltaSeconds;
	if (Chosen == EWish::Fine || Busy <= 0 || Since < 0.3)
		return;
	// The card may be busy for most of a sixtieth of a second. Down at once, and up again only when it has been idle for a while.
	const double May = FrameMs * (Chosen == EWish::Light ? 0.45 : 0.82);
	const float Before = Now;
	if (Busy > 1.08 * May)
		Now *= FMath::Max(0.5, FMath::Pow(May / Busy, 0.9));
	else if (Busy < 0.75 * May && Since > 1.5)
		Now *= FMath::Min(1.25, 0.95 * May / Busy);
	else
		return;
	Now = FMath::Clamp(Now, Least, Chosen == EWish::Light ? 1.f : Most);
	Since = 0;
	if (Now == Before)
		return;
	Apply();
	if (!IsTest())
		GConfig->SetFloat(Section, TEXT("Effort"), Now, GGameUserSettingsIni); // written when the app closes
}
