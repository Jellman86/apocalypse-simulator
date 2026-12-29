#pragma once

#include "CoreMinimal.h"
#include "ImpactWidgets.h"

// Pictures that stand for a number: a hundred people, two things side by side to scale, and energies on one line. Each draws
// nothing but what the simulation says.
namespace ImpactUi
{
// A hundred people, and in red those of them who die. Takes no room without a value, or when not even one of them does.
TSharedRef<SWidget> Hundred(TFunction<TOptional<double>()> Share, FName Tag);
int32 OfHundred(double Share); // all of them only if nobody lives

// Things on one line of ground, each as large as it would look beside the others.
struct FThing
{
	enum class EShape : uint8
	{
		Rock,
		Cube,
		Person,
		Bus,
		Tower,	  // the Eiffel Tower
		Mountain, // Everest, from the sea up
		Moon,	  // its edge, if it does not fit
		Cloud,	  // of a nuclear explosion. Its cap and its stem
	};
	EShape Shape = EShape::Rock;
	double HeightM = 1, WidthM = 1;
	FString Name; // written below it
	bool bThis = false; // what all this is about, and not what it is compared with
};
TSharedRef<SWidget> ToScale(TFunction<TArray<FThing>()> Things, FName Tag, float Height = 104);
FThing BesideFor(double HeightM); // something that everybody knows, of about that size

// How far something reaches, from 0 to 1 of the furthest, and where the user is on the same line. Less than zero for not on it.
TSharedRef<SWidget> Reach(TFunction<double()> Share, TFunction<FLinearColor()> Colour, TFunction<double()> You);

// Two discs as they look in the sky, one beside the other.
TSharedRef<SWidget> TwoMoons(TFunction<double()> Times, FName Tag); // how many times as wide as today

// Where an amount of energy stands among others that people have heard of. Every step along the line is ten times as much.
struct FRung
{
	double Mt = 0;
	FString Name;
};
TSharedRef<SWidget> Ladder(TFunction<double()> Mt, TArray<FRung> Rungs, FName Tag);
} // namespace ImpactUi
