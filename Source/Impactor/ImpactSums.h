#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

class AImpactScene;
class FSlateWindowElementList;
struct FGeometry;

// A formula, set as in a textbook, or a drawing with a few letters on it. What goes in is a little of LaTeX: ^{} and _{}, \frac{}{},
// \sqrt{}, \par{} for brackets as tall as what is in them, and \text{} for words. Letters slant by themselves, and = and + get their
// room by themselves.
class FImpactSum
{
public:
	FImpactSum() = default;
	FImpactSum(const FString& Written, float Size);

	FVector2f Size() const { return {Wide, Up + Down}; }
	// Its top left corner goes there. Only what lies left of this share of its width is shown, so that it can be written as one watches.
	void Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Within, const FVector2f& At, const FLinearColor& Colour, float Share = 1, const FLinearColor* Found = nullptr) const;

	// For drawings. The first point drawn is not special: everything is moved so that it starts at the left end and stands on the line.
	void Line(TArray<FVector2f> Points, float Thick = 1.6f, bool bDashed = false);
	void Letters(const FString& Written, float Size, FVector2f Middle);
	void Settle();

private:
	struct FRun
	{
		FString Text;
		FSlateFontInfo Font;
		FVector2f At; // the left end of the line it stands on
		bool bHot = false; // in \hot{}: a number that belongs to this event, which can have a colour of its own
	};
	struct FStroke
	{
		TArray<FVector2f> Points;
		float Thick;
	};
	TArray<FRun> Runs;
	TArray<FStroke> Strokes;
	float Wide = 0, Up = 0, Down = 0; // above and below the line

	static FImpactSum Row(const TCHAR*& P, float Size, bool bUpright, bool bSmall);
	static FImpactSum Group(const TCHAR*& P, float Size, bool bUpright, bool bSmall);
	void Write(const FString& Text, const FSlateFontInfo& Font);
	void Add(const FImpactSum& Other, FVector2f At);
	void Append(const FImpactSum& Other) { Add(Other, {Wide, 0}); }
};

// What the simulator works with for what is about to happen, with its own numbers put in. The sources are in the core, next to the code
// that uses each of them.
struct FImpactSums
{
	TArray<FString> Formulas;
	TArray<FImpactSum> Drawings;
	static FImpactSums About(const AImpactScene& Scene);
};
