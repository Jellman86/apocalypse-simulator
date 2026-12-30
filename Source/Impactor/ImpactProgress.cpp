#include "ImpactProgress.h"

#include "ImpactBlast.h"
#include "ImpactCloud.h"
#include "ImpactHills.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactScene.h"
#include "ImpactText.h"

using ImpactText::Say;

void FImpactProgress::Follow(const AImpactScene& Scene)
{
	TArray<FTask> Now;
	if (Scene.IsNuclear() && !Scene.Attack().IsReachCurrent())
		Now.Add({"people", Say(TEXT("Counting the people in the area")), Say(TEXT("The number of deaths appears when it is done.")), Scene.Attack().GetProgress()});
	if (Scene.IsComet() && Scene.GetSetup() == AImpactScene::ESetup::None && !Scene.Comet().IsCurrent())
		Now.Add({"people", Say(TEXT("Counting the people in the area")), Say(TEXT("The number of deaths appears when it is done.")), Scene.Comet().GetProgress()});
	if (Scene.IsQuake() && !Scene.Tremor().IsReachCurrent())
		Now.Add({"people", Say(TEXT("Counting the people in the area")), Say(TEXT("The number of deaths appears when it is done.")), Scene.Tremor().GetProgress()});
	if (Scene.IsVolcano() && !Scene.Vent().IsCurrent())
	{
		if (Scene.Vent().IsCounting())
			Now.Add({"people", Say(TEXT("Counting the people in the area")), Say(TEXT("The number of deaths appears when it is done.")), Scene.Vent().GetProgress()});
		else
			Now.Add({"ash", Say(TEXT("Tracking the ash in the wind")), Say(TEXT("The map and the numbers appear when it is done.")), Scene.Vent().GetProgress()});
	}
	if (Scene.IsPass() && !Scene.Passing().IsCurrent())
		Now.Add({"pass", Say(TEXT("Tracking the star and planets")), Say(TEXT("The picture and the numbers appear when it is done.")), Scene.Passing().GetProgress()});
	if (Scene.IsSunlight() && !Scene.Sunlight().IsCurrent())
		Now.Add({"sunlight", Say(TEXT("Working out the temperatures")), Say(TEXT("The picture and the numbers appear when it is done.")), Scene.Sunlight().GetProgress()});
	if (Scene.IsStill() && !Scene.Slowed().Known())
		Now.Add({"still", Say(TEXT("Working out where the sea goes")), Say(TEXT("The picture and the numbers appear when it is done.")), Scene.Slowed().GetProgress()});
	else if (const impact::SuddenStop* Rush = Scene.IsStill() ? Scene.Slowed().Rush() : nullptr; Rush && !Rush->progress().finished)
		Now.Add({"rush", Say(TEXT("Simulating the sea and the air")), Say(TEXT("The picture and the numbers follow as it runs.")), Rush->progress().seconds / Rush->progress().until});
	else if (Scene.IsStill() && (!Scene.Slowed().Lives(0) || (Rush && !Scene.Slowed().Toll())))
		Now.Add({"people", Say(TEXT("Counting the people of the world")), Say(TEXT("The number of people who must leave appears when it is done.")), 0});
	if (const impact::Tides* Sea = Scene.IsMoon() ? Scene.Nearing().Sea() : nullptr; Sea && !Sea->progress().finished)
		Now.Add({"tides", Say(TEXT("Simulating the tides")), Say(TEXT("The picture and the numbers follow as it runs.")), Sea->progress().seconds / Sea->progress().until});
	else if (Sea && !Scene.Nearing().Toll())
		Now.Add({"people", Say(TEXT("Counting the people of the world")), Say(TEXT("The number of people the water reaches appears when it is done.")), 0});
	const bool bRuns = Scene.GetSetup() == AImpactScene::ESetup::None;
	if (bRuns && Scene.IsFluid() && Scene.GetFluidProgress() < 1)
		Now.Add({"rock", Say(TEXT("Simulating the impact")), Say(TEXT("The picture and the numbers follow as it runs.")), Scene.GetFluidProgress()});
	if (bRuns && Scene.IsRock() && Scene.GetBlast()->IsWorking())
		Now.Add({"blast", Say(TEXT("Simulating the blast in 3D")), Scene.Sim().simulatedBlast() ? Say(TEXT("The numbers come from a rougher run until it is done.")) : Say(TEXT("The numbers are quick estimates until it is done.")), Scene.GetBlast()->Progress().share});
	if (const TOptional<double> Air = Scene.GetSkyProgress(); bRuns && Air)
		Now.Add({"air", Say(TEXT("Working out how hot the air gets")), Say(TEXT("The temperatures appear when it is done.")), *Air});
	if (const TOptional<double> Dark = Scene.GetDarkProgress(); bRuns && Dark)
		Now.Add({"dark", Say(TEXT("Working out the years after")), Say(TEXT("Cooling appears once the simulation finishes.")), *Dark});
	if (bRuns && Scene.GetCloud()->IsWorking())
		Now.Add({"cloud", Say(TEXT("Simulating the mushroom cloud")), Scene.GetCloud()->IsReady() ? Say(TEXT("The close-up shows a rougher cloud until it is done.")) : Say(TEXT("The close-up shows the cloud once a first version is ready.")), Scene.GetCloud()->GetProgress()});
	if (const impact::SeaProgress Sea = Scene.GetOcean()->Progress(); bRuns && Scene.GetOcean()->IsRunning() && !Sea.finished)
		Now.Add({"sea", Say(TEXT("Simulating the tsunami")), Say(TEXT("The waves reach further as it runs.")), Sea.until > 0 ? Sea.seconds / Sea.until : 0});
	if (Scene.GetHouses()->IsWorking())
		Now.Add({"houses", Say(TEXT("Loading the streets around you")), Say(TEXT("The houses appear when it is done.")), 0});
	if (Scene.GetCity()->IsWorking())
		Now.Add({"city", Say(TEXT("Loading the streets of the town")), Say(TEXT("The houses appear when it is done.")), 0});
	if (Scene.GetHills()->IsLoading())
		Now.Add({"hills", Say(TEXT("Loading hills and mountains")), Say(TEXT("The ground is level until then.")), Scene.GetHills()->GetProgress()});
	if (Scene.GetImagery()->IsLoading())
		Now.Add({"map", Say(TEXT("Loading satellite pictures")), Say(TEXT("The map is blurred until then.")), Scene.GetImagery()->GetProgress()});

	const double Clock = FPlatformTime::Seconds();
	for (auto It = Paces.CreateIterator(); It; ++It)
		if (!Now.ContainsByPredicate([&](const FTask& T) { return T.Kind == It.Key(); }))
			It.RemoveCurrent();
	Shown.Reset(), All.Reset();
	for (FTask& Task : Now)
	{
		FPace& Pace = Paces.FindOrAdd(Task.Kind);
		Task.Share = FMath::Clamp(Task.Share, 0.0, 1.0);
		if (Pace.Began == 0 || Task.Share < Pace.Share - 0.02) // it has started again
			Pace = {Clock, Clock, Task.Share};
		if (const double Passed = Clock - Pace.Seen; Passed > 0)
		{
			// The speed of about the last ten seconds, because the computer may be busy with other things for a while.
			const double Newer = 1 - FMath::Exp(-Passed / 10);
			Pace.Speed += Newer * (FMath::Max(0.0, Task.Share - Pace.Share) / Passed - Pace.Speed);
			Pace.Weight += Newer * (1 - Pace.Weight);
			Pace.Seen = Clock;
			Pace.Share = FMath::Max(Pace.Share, Task.Share);
		}
		Task.Share = Pace.Share;
		if (Clock - Pace.Began > 3 && Pace.Share > 0.03 && Pace.Speed > 0)
			Task.LeftSeconds = (1 - Pace.Share) * Pace.Weight / Pace.Speed;
		All.Add(Task);
		if (Clock - Pace.Began > (Task.Kind == "map" ? 2 : 0.5) && Shown.Num() < Most) // nobody needs to hear of less
			Shown.Add(MoveTemp(Task));
	}
}

FString FImpactProgress::Left(double Seconds)
{
	if (Seconds < 0)
		return FString();
	if (Seconds < 8)
		return Say(TEXT("A few seconds left."));
	if (Seconds < 55)
		return Say(TEXT("About {0} seconds left."), {10 * FMath::CeilToInt32(Seconds / 10)});
	if (Seconds < 100)
		return Say(TEXT("About a minute left."));
	return Seconds < 5400 ? Say(TEXT("About {0} minutes left."), {FMath::RoundToInt32(Seconds / 60)}) : Say(TEXT("About {0} hours left."), {FMath::RoundToInt32(Seconds / 3600)});
}
