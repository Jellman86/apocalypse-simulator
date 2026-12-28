#pragma once

#include "CoreMinimal.h"

// The sky over the observer's place: what time of day it is there when it happens, and how many clouds there are. It changes what
// one sees from the ground and none of the numbers. Remembered from one start to the next.
struct FImpactSky
{
	enum class ECover
	{
		Clear,
		Some,
		Overcast
	};
	double Hour = 14; // by the Sun: it stands highest at 12
	ECover Cover = ECover::Clear;

	static FImpactSky Remembered();
	void Remember() const;
	double Share() const { return Cover == ECover::Clear ? 0 : Cover == ECover::Some ? 0.45 : 1; } // of the sky that is covered
	static TOptional<double> ReadHour(const FString& Text);
	static FString WriteHour(double Hour);
	// The day of the year and the hour in Greenwich, as a fraction of a day, when a real event happened, where that is known.
	static TOptional<double> DayOf(const char* Id);
	static constexpr double Imagined = 80; // the day of the year for all others, when day and night are equally long
};
