#include "ImpactReady.h"

#include "ImpactProgress.h"
#include "ImpactScene.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
constexpr const TCHAR* Section = TEXT("CommonApocalypse.Play");
TOptional<bool> Wish;
bool IsTest() { return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")); }

// One piece of work often starts another, up to a second later.
constexpr double Quiet = 1.3;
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
	double Longest = 0, Least = 1;
	bool bKnown = true;
	for (const FImpactProgress::FTask& Task : Tasks)
	{
		FPart* Part = All.FindByPredicate([&](const FPart& P) { return P.Kind == Task.Kind; });
		if (!Part)
			Part = &All.Add_GetRef({Task.Kind, Task.Name});
		Part->Name = Task.Name;
		Part->Share = FMath::Max(Part->bDone ? 0 : Part->Share, Task.Share); // the same kind of work can come twice
		Part->bDone = false;
		const bool bPicture = Task.Kind == "map" || Task.Kind == "houses";
		if (State == EState::Working || Task.Kind == "rock" || Task.Kind == "rush" || Task.Kind == "tides")
			Busy = Clock;
		if (!bPicture)
		{
			BusyFor = Clock;
			bKnown &= Task.LeftSeconds >= 0;
			Longest = FMath::Max(Longest, Task.LeftSeconds), Least = FMath::Min(Least, Task.Share);
		}
	}
	for (FPart& Part : All)
		if (!Tasks.ContainsByPredicate([&](const FImpactProgress::FTask& T) { return T.Kind == Part.Kind; }))
			Part.Share = 1, Part.bDone = true;

	// By the time that has passed and the time that is left, which is what somebody waiting wants to know. All of it runs side by side.
	Left = bKnown && BusyFor == Clock ? Longest : -1;
	const double Now = Left >= 0 ? Seconds() / (Seconds() + Left + Quiet) : BusyFor == Clock ? 0.9 * Least : Shown;
	Shown = FMath::Max(Shown, FMath::Min(0.99, FMath::Lerp(Shown, Now, FMath::Min(1.0, 3 * Passed))));

	if (State == EState::Stopping ? Clock - Busy > 0.1 : Clock - Busy > Quiet || Clock - BusyFor > Patience)
		State = EState::Done;
}
