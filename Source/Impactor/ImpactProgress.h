#pragma once

#include "CoreMinimal.h"

class AImpactScene;

// What is being worked out in the background, how much of it is done, and how long the rest may take.
class FImpactProgress
{
public:
	struct FTask
	{
		FName Kind;
		FString Name, Note;		 // what it is, and what there is to see until it is done
		double Share = 0;		 // that is done
		double LeftSeconds = -1; // unknown while less than 0
	};
	void Follow(const AImpactScene& Scene); // every frame
	const TArray<FTask>& Tasks() const { return Shown; } // those that are worth telling somebody who watches
	const TArray<FTask>& Everything() const { return All; }
	static FString Left(double Seconds); // "About 20 seconds left", or empty

	static constexpr int32 Most = 3; // that run at the same time

private:
	struct FPace
	{
		double Began = 0, Seen = 0, Share = 0; // times on the computer's clock
		double Speed = 0, Weight = 0;		   // of late, in shares a second
	};
	TMap<FName, FPace> Paces;
	TArray<FTask> Shown, All;
};
