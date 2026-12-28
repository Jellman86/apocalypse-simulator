#pragma once

#include "CoreMinimal.h"

class AImpactScene;

// Everything is worked out before it is played, unless the user would rather watch while it grows. Until then the loading screen,
// ImpactWaiting.cpp, covers the picture, and the clock of the scene stands still.
class FImpactReady
{
public:
	static bool IsWanted(); // the user's wish, which is remembered
	static void Want(bool bFirst);

	enum class EState
	{
		Off,
		Working,
		Stopping, // the user has seen enough, and what has begun is being brought to an end
		Done,	  // and waits for the user to press Play
	};
	struct FPart
	{
		FName Kind;
		FString Name;
		double Share = 0;
		bool bDone = false;
		double Began = 0;
	};
	void Begin();
	void Stop() { State = State == EState::Working ? EState::Stopping : State; }
	void End() { State = EState::Off; }
	void Follow(const AImpactScene& Scene); // every frame

	EState GetState() const { return State; }
	bool IsOn() const { return State != EState::Off; }
	bool IsWorking() const { return State == EState::Working || State == EState::Stopping; }
	const TArray<FPart>& Parts() const { return All; } // in the order in which they began
	// Of all of it, by the time that has passed and the time that is left. Goes back only when something takes much longer than it seemed to.
	double Share() const { return State == EState::Done ? 1 : Shown; }
	double LeftSeconds() const { return State == EState::Working ? Left : -1; } // less than 0 while nobody can say
	double Seconds() const { return FPlatformTime::Seconds() - Began; }

private:
	EState State = EState::Off;
	TArray<FPart> All;
	double Began = 0, Busy = 0, BusyFor = 0; // when something was last at work, and something other than pictures from the internet
	double Shown = 0, Left = -1, Last = 0;
};
