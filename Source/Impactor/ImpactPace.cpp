#include "ImpactPace.h"

#include "DynamicRHI.h"
#include "Engine/Engine.h"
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
constexpr float Least = 0.2f, Most = 3; // of the effort
constexpr double FrameMs = 1000 / 60.0;

bool HasWord(const TCHAR* Word) { return FParse::Param(FCommandLine::Get(), Word); }
bool IsTest() { return GIsEditor || HasWord(TEXT("ImpactShots")) || HasWord(TEXT("ImpactControls")) || HasWord(TEXT("RenderOffscreen")); }

// 100 is a card of 2013 with 2.5 teraflops, a GeForce GTX 670.
int32 SizeOf(float Index) { return Index < 60 ? 0 : Index < 110 ? 1 : Index < 260 ? 2 : 3; }
} // namespace

void FImpactPace::Open()
{
	if (IsTest())
		return;
	bRuns = true;
	FString Wished, Name;
	GConfig->GetString(Section, TEXT("Wish"), Wished, GGameUserSettingsIni);
	Chosen = Wished == TEXT("Light") ? EWish::Light : Wished == TEXT("Fine") ? EWish::Fine : EWish::Automatic;
	float Index = 0;
	if (!GConfig->GetString(Section, TEXT("Card"), Name, GGameUserSettingsIni) || Name != GRHIAdapterName || !GConfig->GetFloat(Section, TEXT("Speed"), Index, GGameUserSettingsIni))
	{
		FSynthBenchmarkResults Found;
		FModuleManager::LoadModuleChecked<ISynthBenchmark>("SynthBenchmark").Run(Found, true, 5);
		Index = Found.ComputeGPUPerfIndex();
		GConfig->SetString(Section, TEXT("Card"), *GRHIAdapterName, GGameUserSettingsIni);
		GConfig->SetFloat(Section, TEXT("Speed"), Index, GGameUserSettingsIni);
		GConfig->RemoveKey(Section, TEXT("Effort"), GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	Card = SizeOf(Index);
	static constexpr int32 Shadows[] = {1024, 2048, 2048, 4096};
	if (IConsoleVariable* Finest = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.MaxCSMResolution")))
		Finest->Set(Shadows[Card], ECVF_SetByCode);
	// Where it ended last time.
	if (!GConfig->GetFloat(Section, TEXT("Effort"), Now, GGameUserSettingsIni))
		Now = Card == 0 ? 0.4f : Card == 1 ? 0.7f : 1;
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
	Apply();
}

float FImpactPace::Pixels() { return FMath::Clamp(FMath::Sqrt(FMath::Min(Now, 1.f)), 0.45f, 1.f); }

float FImpactPace::Strides() { return Now < 1 ? FMath::Lerp(1.4f, 1.f, Now) : FMath::Pow(Now, -0.6f); }

void FImpactPace::Apply()
{
	// In steps of a twentieth, because every new size has the card set up its pictures again.
	static IConsoleVariable* Share = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	const float To = 5 * FMath::RoundToFloat(20 * Pixels());
	if (Share && Share->GetFloat() != To)
		Share->Set(To, ECVF_SetByCode);
	// Smooth edges, and a sharp picture out of fewer pixels. Unreal's newest way does it best, and takes a third of all the time on
	// a laptop, whatever share of the pixels is worked out. So the smaller ones get a plainer kind of it, or the older way.
	static constexpr int32 Newest = 4, Older = 2;
	static IConsoleVariable* Way = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	static IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.AntiAliasingQuality"));
	const int32 Kind = FMath::Clamp(Card + (Chosen == EWish::Fine ? 1 : Chosen == EWish::Light ? -1 : 0), 0, 3), Method = Kind == 0 ? Older : Newest;
	if (Way && Way->GetInt() != Method)
		Way->Set(Method, ECVF_SetByCode);
	if (Quality && Quality->GetInt() != FMath::Max(Kind, 1))
		Quality->Set(FMath::Max(Kind, 1), ECVF_SetByCode);
}

void FImpactPace::Tick(float DeltaSeconds)
{
	const double Ms = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()) * Times;
	if (Ms > 0 && Ms < 2000)
		Busy = Busy > 0 ? FMath::Lerp(Busy, Ms, FMath::Clamp(6 * DeltaSeconds, 0.05, 0.5)) : Ms;
	if (!bRuns)
		return;
	// A picture that hardly changes needs no thousand frames a second, and fewer still behind another window.
	if (!IsTest())
	{
		const float Rate = !FApp::HasFocus() ? 30 : Chosen == EWish::Light ? 40 : 120;
		if (GEngine->GetMaxFPS() != Rate)
			GEngine->SetMaxFPS(Rate);
	}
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
