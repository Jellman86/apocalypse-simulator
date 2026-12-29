#pragma once

#include "CoreMinimal.h"

// How finely to draw, so that it stays smooth on whatever machine this is. No number that the app tells depends on it.
// While it runs, the share of pixels that are worked out follows how busy the graphics card is. What is made once, such as
// the houses of a town, goes by a short test of the card on the first start.
class FImpactPace
{
public:
	enum class EWish
	{
		Automatic,
		Light, // spares the battery
		Fine   // every pixel, however long that takes
	};
	static void Open();
	// Covered by the loading screen there is nothing to go by. Still: nothing moves, and nobody has touched anything for a moment.
	static void Tick(float DeltaSeconds, bool bCovered = false, bool bStill = false);

	static EWish Wish() { return Chosen; }
	static void Choose(EWish To);

	static float Effort() { return Now; }	   // 1 is every pixel, and more makes the steps through a cloud shorter
	static float Pixels();					   // the share of them along each side
	static float Strides();					   // through a cloud, 1 being the usual ones
	static int32 Size() { return Card; }	   // 0 for a phone, 1 for a tablet, 2 for a laptop and 3 for a large graphics card
	static float Measure();					   // how fast this card is, 100 being one of 2013 with 2.5 teraflops, a GeForce GTX 670
	static double GpuMs() { return Busy; }	   // for one frame, on average over the last few
	static double UsualMs();				   // the middle one of the last hundred frames, whatever else the machine does now and then

	// For the tests: draw as on a machine of that size that takes so many times as long, or 0 to leave it alone at the usual 1.
	static void Pretend(double Times, int32 OfSize);

private:
	static void Apply();
	static EWish Chosen;
	static float Now;
	static int32 Card;
	static double Busy, Times, Since;
	static bool bRuns;
};
