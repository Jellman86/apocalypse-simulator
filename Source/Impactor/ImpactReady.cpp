#include "ImpactReady.h"

#include "ImpactProgress.h"
#include "ImpactScene.h"
#include "ImpactText.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
constexpr const TCHAR* Section = TEXT("CommonApocalypse.Play");
TOptional<bool> Wish;
bool IsTest() { return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")); }

// How long something takes of which nothing is known yet.
constexpr double Guess = 15;
// Nobody should have to wait for a slow connection. Those pictures come later as well.
constexpr double Patience = 12;
} // namespace

bool FImpactReady::IsWanted()
{
	if (!Wish)
	{
		bool bFirst = !IsTest(); // the automated checks watch it grow, except for those of this very thing
		if (!IsTest())
			GConfig->GetBool(Section, TEXT("WorkFirst"), bFirst, GGameUserSettingsIni);
		Wish = bFirst;
	}
	return *Wish;
}

void FImpactReady::Want(bool bFirst)
{
	Wish = bFirst;
	if (!IsTest())
	{
		GConfig->SetBool(Section, TEXT("WorkFirst"), bFirst, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

void FImpactReady::Begin()
{
	State = EState::Working;
	All.Reset();
	Began = Busy = BusyFor = Last = FPlatformTime::Seconds();
	Shown = 0, Left = -1;
}

void FImpactReady::Follow(const AImpactScene& Scene)
{
	if (!IsWorking())
		return;
	const double Clock = FPlatformTime::Seconds(), Passed = Clock - Last;
	Last = Clock;
	const TArray<FImpactProgress::FTask>& Tasks = Scene.GetProgress().Everything();
	double Longest = 0;
	bool bKnown = true, bBusyNow = false;
	for (const FImpactProgress::FTask& Task : Tasks)
	{
		FPart* Part = All.FindByPredicate([&](const FPart& P) { return P.Kind == Task.Kind; });
		if (!Part)
			Part = &All.Add_GetRef({Task.Kind, Task.Name, 0, false, Clock});
		Part->Name = Task.Name;
		if (Part->bDone) // the same kind of work can come twice
			Part->Share = 0, Part->bDone = false, Part->Began = Clock;
		Part->Share = FMath::Max(Part->Share, Task.Share);
		const bool bPicture = Task.Kind == "map" || Task.Kind == "houses";
		if (State == EState::Working || Task.Kind == "rock" || Task.Kind == "rush" || Task.Kind == "tides")
			Busy = Clock, bBusyNow = true;
		if (!bPicture)
		{
			BusyFor = Clock;
			bKnown &= Task.LeftSeconds >= 0;
			const double Spent = Clock - Part->Began;
			Longest = FMath::Max(Longest, Task.LeftSeconds >= 0 ? Task.LeftSeconds : Part->Share > 0.01 ? Spent * (1 - Part->Share) / Part->Share : FMath::Max(Guess, 3 * Spent));
		}
	}
	// Shown from the start, or the total would run ahead and then stand still.
	if (Scene.AwaitsWaves() && State == EState::Working)
	{
		if (FPart* Waves = All.FindByPredicate([](const FPart& P) { return P.Kind == "sea"; }))
			Waves->Began = Clock;
		else
			All.Add({"sea", ImpactText::Say(TEXT("Simulating the tsunami")), 0, false, Clock});
		bKnown = false;
		Longest += Guess;
	}
	const bool bPending = State == EState::Working && Scene.HasPendingWork();
	if (bPending)
	{
		Busy = BusyFor = Clock;
		bBusyNow = true;
		if (Tasks.IsEmpty())
			bKnown = false, Longest = FMath::Max(Longest, Guess);
	}
	for (FPart& Part : All)
		if (!Tasks.ContainsByPredicate([&](const FImpactProgress::FTask& T) { return T.Kind == Part.Kind; }) && !(Part.Kind == "sea" && Scene.AwaitsWaves()))
			Part.Share = 1, Part.bDone = true;

	// By the time that has passed and the time that is left, which is what somebody waiting wants to know. All of it runs side by side.
	// One of them without a time of its own does not matter once enough of the whole is done to tell by.
	Left = BusyFor == Clock && (bKnown || (Shown > 0.15 && Seconds() > 8 && !Scene.AwaitsWaves())) ? Longest : -1;
	const double Now = BusyFor == Clock ? FMath::Min(0.99, Seconds() / FMath::Max(Seconds() + Longest, 1e-6)) : Shown;
	if (Now > Shown || Now < Shown - 0.1)
		Shown = FMath::Lerp(Shown, Now, FMath::Min(1.0, (Now > Shown ? 3 : 1) * Passed));

	if (State == EState::Stopping ? Clock - Busy > 0.1 : !bBusyNow || Clock - BusyFor > Patience)
		State = EState::Done;
}
