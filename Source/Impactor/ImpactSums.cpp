#include "ImpactSums.h"

#include "ImpactAttack.h"
#include "ImpactOcean.h"
#include "ImpactPass.h"
#include "ImpactQuake.h"
#include "ImpactScene.h"
#include "ImpactStar.h"
#include "ImpactStill.h"
#include "ImpactSun.h"
#include "ImpactVolcano.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Star.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"

// ---- Setting -------------------------------------------------------------------------------------------------

namespace
{
FSlateFontInfo FormulaFont(float Size, bool bSlanted)
{
	static const TSharedRef<const FCompositeFont> Stix = [] {
		const FString Folder = FPaths::ProjectContentDir() / TEXT("Fonts");
		const TSharedRef<FStandaloneCompositeFont> Out = MakeShared<FStandaloneCompositeFont>(FName("Upright"), Folder / TEXT("Formulas-Upright.ttf"), EFontHinting::None, EFontLoadingPolicy::LazyLoad);
		Out->DefaultTypeface.Fonts.Emplace(FName("Slanted"), Folder / TEXT("Formulas-Slanted.ttf"), EFontHinting::None, EFontLoadingPolicy::LazyLoad);
		return Out;
	}();
	return FSlateFontInfo(Stix, Size * 0.75f, bSlanted ? FName("Slanted") : FName("Upright"));
}

const TSharedRef<FSlateFontMeasure> Ruler() { return FSlateApplication::Get().GetRenderer()->GetFontMeasureService(); }

bool IsLetter(TCHAR C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || (C >= 0x3b1 && C <= 0x3c9); } // capital Greek stands upright
bool IsBetween(TCHAR C) { return FCString::Strchr(TEXT("=+−≈≤≥<>→∝×±"), C) != nullptr; }
} // namespace

void FImpactSum::Write(const FString& Text, const FSlateFontInfo& Formula)
{
	const float Size = Formula.Size / 0.75f;
	const bool bEastern = Text.GetCharArray().ContainsByPredicate([](TCHAR C) { return C >= 0x2e80; }); // which a font for formulas lacks
	const FSlateFontInfo Letters = bEastern ? ImpactText::Font(Size) : Formula;
	Runs.Add({Text, Letters, {Wide, 0}});
	Wide += static_cast<float>(Ruler()->Measure(Text, Letters).X);
	Up = FMath::Max(Up, 0.7f * Size), Down = FMath::Max(Down, 0.22f * Size);
}

void FImpactSum::Add(const FImpactSum& Other, FVector2f At)
{
	for (FRun Run : Other.Runs)
		Run.At += At, Runs.Add(MoveTemp(Run));
	for (FStroke Stroke : Other.Strokes)
	{
		for (FVector2f& P : Stroke.Points)
			P += At;
		Strokes.Add(MoveTemp(Stroke));
	}
	Wide = FMath::Max(Wide, At.X + Other.Wide), Up = FMath::Max(Up, Other.Up - At.Y), Down = FMath::Max(Down, Other.Down + At.Y);
}

// One thing: what is in brackets, or else a single letter.
FImpactSum FImpactSum::Group(const TCHAR*& P, float Size, bool bUpright, bool bSmall)
{
	FImpactSum Out;
	if (*P == '{')
	{
		Out = Row(++P, Size, bUpright, bSmall);
		if (*P == '}')
			++P;
	}
	else if (*P)
	{
		Out.Write(FString::Chr(*P), FormulaFont(Size, !bUpright && IsLetter(*P)));
		++P;
	}
	return Out;
}

FImpactSum FImpactSum::Row(const TCHAR*& P, float Size, bool bUpright, bool bSmall)
{
	constexpr float Script = 0.68f;
	FImpactSum Out;
	FImpactSum Last; // what an index or a power would belong to
	const auto Thing = [&](const FImpactSum& What) {
		Out.Append(What);
		Last = What;
	};
	while (*P && *P != '}')
	{
		if (*P == '^' || *P == '_')
		{
			// Both may follow one after the other, and stand above each other.
			const float From = Out.Wide;
			while (*P == '^' || *P == '_')
			{
				const bool bPower = *P == '^';
				const FImpactSum What = Group(++P, Script * Size, bUpright, true);
				Out.Add(What, {From + 0.04f * Size, bPower ? -FMath::Max(0.34f * Size, Last.Up - 0.36f * Size) : FMath::Max(0.2f * Size, Last.Down - 0.02f * Size)});
			}
			Out.Wide += 0.05f * Size;
			continue;
		}
		if (*P == '\\')
		{
			FString Name;
			while (FChar::IsAlpha(*++P))
				Name += *P;
			if (Name == TEXT("frac"))
			{
				const float Of = bSmall ? 0.85f * Size : 0.92f * Size;
				const FImpactSum Above = Group(P, Of, bUpright, bSmall), Below = Group(P, Of, bUpright, bSmall);
				const float Side = 0.1f * Size, Broad = FMath::Max(Above.Wide, Below.Wide) + 2 * Side, Middle = -0.25f * Size, Gap = 0.12f * Size;
				FImpactSum Both;
				Both.Add(Above, {(Broad - Above.Wide) / 2, Middle - Gap - Above.Down});
				Both.Add(Below, {(Broad - Below.Wide) / 2, Middle + Gap + Below.Up});
				Both.Strokes.Add({{{0, Middle}, {Broad, Middle}}, 0.05f * Size});
				Both.Wide = Broad + 0.06f * Size;
				Thing(Both);
			}
			else if (Name == TEXT("sqrt"))
			{
				const FImpactSum In = Group(P, Size, bUpright, bSmall);
				const float Start = 0.52f * Size, Top = -In.Up - 0.12f * Size, End = Start + In.Wide + 0.06f * Size;
				FImpactSum Root;
				Root.Add(In, {Start, 0});
				Root.Strokes.Add({{{0.02f * Size, -0.22f * Size}, {0.13f * Size, -0.28f * Size}}, 0.045f * Size});
				Root.Strokes.Add({{{0.13f * Size, -0.28f * Size}, {0.29f * Size, In.Down}}, 0.085f * Size});
				Root.Strokes.Add({{{0.29f * Size, In.Down}, {0.48f * Size, Top}, {End, Top}}, 0.045f * Size});
				Root.Wide = End + 0.06f * Size, Root.Up = -Top + 0.05f * Size;
				Thing(Root);
			}
			else if (Name == TEXT("par"))
			{
				const FImpactSum In = Group(P, Size, bUpright, bSmall);
				// The brackets of the font, as large as they have to be. Their middle is a quarter of their size above the line.
				const float Tall = FMath::Max(Size, 1.02f * (In.Up + In.Down)), Middle = (In.Up - In.Down) / 2;
				FImpactSum Bracket;
				for (const TCHAR* Which : {TEXT("("), TEXT(")")})
				{
					FImpactSum One;
					One.Write(Which, FormulaFont(Tall, false));
					Bracket.Add(One, {Bracket.Wide, 0.25f * Tall - Middle});
					if (*Which == '(')
						Bracket.Add(In, {Bracket.Wide, 0});
				}
				Bracket.Up = In.Up + 0.05f * Size, Bracket.Down = In.Down + 0.05f * Size;
				Thing(Bracket);
			}
			else if (Name == TEXT("text"))
				Thing(Group(P, Size, true, bSmall));
			else if (Name == TEXT("hot"))
			{
				FImpactSum In = Group(P, Size, bUpright, bSmall);
				for (FRun& Run : In.Runs)
					Run.bHot = true;
				Thing(In);
			}
			else if (Name == TEXT("int") || Name == TEXT("sum"))
			{
				const float Large = (Name == TEXT("int") ? 1.7f : 1.45f) * Size;
				FImpactSum Sign, One;
				One.Write(Name == TEXT("int") ? TEXT("∫") : TEXT("∑"), FormulaFont(Large, false));
				Sign.Add(One, {0.04f * Size, 0.25f * Large - 0.25f * Size});
				Thing(Sign);
			}
			else // sin, log and the like
			{
				FImpactSum Word;
				Word.Wide = Out.Wide > 0 ? 0.14f * Size : 0;
				Word.Write(Name, FormulaFont(Size, false));
				Word.Wide += *P == '^' || *P == '_' ? 0 : 0.12f * Size;
				Thing(Word);
			}
			continue;
		}
		const TCHAR C = *P;
		if (IsBetween(C) && !bUpright)
		{
			const float Room = bSmall ? 0.03f * Size : 0.24f * Size;
			FImpactSum Sign;
			Sign.Wide = Out.Wide > 0 ? Room : 0; // or it only says whether something is negative
			Sign.Write(FString::Chr(C), FormulaFont(Size, false));
			Sign.Wide += Out.Wide > 0 ? Room : 0.02f * Size;
			Thing(Sign);
			++P;
			continue;
		}
		const bool bSlanted = !bUpright && IsLetter(C);
		FString Text;
		while (*P && !FCString::Strchr(TEXT("{}^_\\"), *P) && (bUpright || (!IsBetween(*P) && IsLetter(*P) == bSlanted)))
		{
			// A power belongs to the last letter alone.
			Text += *P++;
			if (bSlanted && (*P == '^' || *P == '_'))
				break;
		}
		if (Text.IsEmpty()) // a bracket on its own
		{
			++P;
			continue;
		}
		FImpactSum Plain;
		Plain.Write(Text, FormulaFont(Size, bSlanted));
		Plain.Wide += bSlanted ? 0.03f * Size : 0;
		Thing(Plain);
	}
	return Out;
}

FImpactSum::FImpactSum(const FString& Written, float Size)
{
	const TCHAR* P = *Written;
	*this = Row(P, Size, false, false);
}

void FImpactSum::Line(TArray<FVector2f> Points, float Thick, bool bDashed)
{
	if (!bDashed)
	{
		Strokes.Add({MoveTemp(Points), Thick});
		return;
	}
	constexpr float Dash = 7, Gap = 5;
	float Left = Dash;
	bool bOn = true;
	TArray<FVector2f> Now = {Points[0]};
	for (int32 i = 1; i < Points.Num(); ++i)
	{
		FVector2f From = Points[i - 1];
		for (float Long = FVector2f::Distance(From, Points[i]); Long > 0;)
		{
			const float Step = FMath::Min(Long, Left);
			From += (Points[i] - From).GetSafeNormal() * Step;
			Now.Add(From);
			Long -= Step, Left -= Step;
			if (Left <= 0)
			{
				if (bOn)
					Strokes.Add({Now, Thick});
				bOn = !bOn, Left = bOn ? Dash : Gap, Now = {From};
			}
		}
	}
	if (bOn && Now.Num() > 1)
		Strokes.Add({Now, Thick});
}

void FImpactSum::Letters(const FString& Written, float Size, FVector2f Middle)
{
	const FImpactSum What(Written, Size);
	const float Room = Wide; // Add() takes the widest so far
	Add(What, Middle + FVector2f(-What.Wide / 2, 0.25f * Size));
	Wide = Room;
}

void FImpactSum::Settle()
{
	FBox2f All(ForceInit);
	for (const FStroke& S : Strokes)
		for (const FVector2f& P : S.Points)
			All += P;
	for (const FRun& R : Runs)
	{
		const float Size = R.Font.Size / 0.75f;
		All += R.At - FVector2f(0, 0.7f * Size);
		All += R.At + FVector2f(static_cast<float>(Ruler()->Measure(R.Text, R.Font).X), 0.22f * Size);
	}
	const FVector2f By(-All.Min.X, -All.Max.Y);
	for (FStroke& S : Strokes)
		for (FVector2f& P : S.Points)
			P += By;
	for (FRun& R : Runs)
		R.At += By;
	Wide = All.GetSize().X, Up = All.GetSize().Y, Down = 0;
}

void FImpactSum::Paint(FSlateWindowElementList& Out, int32 Layer, const FGeometry& Within, const FVector2f& At, const FLinearColor& Colour, float Share, const FLinearColor* Found) const
{
	const float End = Share >= 1 ? TNumericLimits<float>::Max() : Share * Wide;
	const FVector2f Origin = At + FVector2f(0, Up);
	for (const FRun& Run : Runs)
	{
		if (Run.At.X > End)
			continue;
		const float Tall = static_cast<float>(Ruler()->GetMaxCharacterHeight(Run.Font)), Foot = static_cast<float>(Ruler()->GetBaseline(Run.Font)); // below the line, so less than 0
		const FVector2f Corner = Origin + Run.At - FVector2f(0, Tall + Foot);
		FSlateDrawElement::MakeText(Out, Layer, Within.ToPaintGeometry(FVector2f(4000, Tall), FSlateLayoutTransform(Corner)), Run.Text, Run.Font, ESlateDrawEffect::NoPixelSnapping, Run.bHot && Found ? *Found : Colour); // or it would tremble as it drifts
	}
	for (const FStroke& Stroke : Strokes)
	{
		TArray<FVector2f> Points;
		for (const FVector2f& P : Stroke.Points)
			if (P.X <= End)
				Points.Add(Origin + P);
		if (Points.Num() > 2 || (Points.Num() == 2 && !Points[0].Equals(Points[1], 0.01f))) // Unreal stops with an error at a line without any length
			FSlateDrawElement::MakeLines(Out, Layer, Within.ToPaintGeometry(), MoveTemp(Points), ESlateDrawEffect::None, Colour, true, FMath::Max(1.f, Stroke.Thick));
	}
}

// ---- What to write -------------------------------------------------------------------------------------------

namespace
{
// 1.23×10^{45}, or an ordinary number where that is shorter.
FString Num(double Value, int32 Figures = 3)
{
	if (Value == 0 || !FMath::IsFinite(Value))
		return Value == 0 ? TEXT("0") : TEXT("∞");
	int32 Power = FMath::FloorToInt32(FMath::LogX(10.0, FMath::Abs(Value)));
	double Front = Value / FMath::Pow(10.0, Power);
	if (FMath::Abs(FMath::RoundToDouble(Front * FMath::Pow(10.0, Figures - 1))) >= FMath::Pow(10.0, Figures))
		Front /= 10, ++Power;
	const auto Written = [](double What, int32 Places) {
		FString Out = FString::Printf(TEXT("%.*f"), FMath::Max(0, Places), What);
		if (Out.Contains(TEXT(".")))
		{
			while (Out.EndsWith(TEXT("0")))
				Out.LeftChopInline(1);
			Out.RemoveFromEnd(TEXT("."));
		}
		return Out.Replace(TEXT("-"), TEXT("−"));
	};
	if (Power >= -2 && Power < 5)
		return Written(Value, Figures - 1 - Power);
	return Written(Front, Figures - 1) + TEXT("×10^{") + FString::FromInt(Power).Replace(TEXT("-"), TEXT("−")) + TEXT("}");
}
// What the simulator has found, and not only what it goes by.
FString Hot(const FString& Text) { return TEXT("\\hot{") + Text + TEXT("}"); }
FString In(double Value, const TCHAR* Unit, int32 Figures = 3) { return Hot(Num(Value, Figures) + TEXT("\\text{ ") + Unit + TEXT("}")); }

// An ordinary function on two axes.
FImpactSum Curve(const TCHAR* Across, const TCHAR* Upwards, TFunction<double(double)> Of, float Wide = 210, float High = 130)
{
	FImpactSum Out;
	Out.Line({{0, -High - 14}, {0, 0}, {Wide + 14, 0}});
	Out.Line({{-4, -High - 6}, {0, -High - 14}, {4, -High - 6}});
	Out.Line({{Wide + 6, -4}, {Wide + 14, 0}, {Wide + 6, 4}});
	TArray<FVector2f> Points;
	for (int32 i = 0; i <= 60; ++i)
		Points.Add({Wide * i / 60, static_cast<float>(-High * FMath::Clamp(Of(i / 60.0), 0.0, 1.0))});
	Out.Line(MoveTemp(Points), 2.6f);
	Out.Letters(Across, 20, {Wide + 4, 18});
	Out.Letters(Upwards, 20, {-24, -High});
	Out.Settle();
	return Out;
}

TArray<FVector2f> Arc(FVector2f Middle, float Across, float High, double FromDeg, double ToDeg)
{
	TArray<FVector2f> Out;
	const int32 Steps = FMath::Max(4, FMath::CeilToInt32(FMath::Abs(ToDeg - FromDeg) / 6));
	for (int32 i = 0; i <= Steps; ++i)
	{
		const float A = static_cast<float>(FMath::DegreesToRadians(FMath::Lerp(FromDeg, ToDeg, static_cast<double>(i) / Steps)));
		Out.Add(Middle + FVector2f(Across * FMath::Cos(A), -High * FMath::Sin(A)));
	}
	return Out;
}

// The path of something that comes in at an angle: the triangle every textbook has.
FImpactSum WayDown(double AngleDeg)
{
	FImpactSum Out;
	const float A = static_cast<float>(FMath::DegreesToRadians(FMath::Clamp(AngleDeg, 12.0, 78.0))), Long = 210;
	const FVector2f Top(-Long * FMath::Cos(A), -Long * FMath::Sin(A));
	Out.Line({{Top.X - 24, 0}, {30, 0}});
	Out.Line({Top, {0, 0}}, 2.6f);
	Out.Line({Top, {Top.X, 0}}, 1.4f, true);
	Out.Line({{Top.X, -12}, {Top.X + 12, -12}, {Top.X + 12, 0}}, 1.2f);
	Out.Line(Arc({0, 0}, 52, 52, 180 - FMath::RadiansToDegrees(A), 180), 1.6f);
	Out.Line(Arc(Top, 13, 13, 0, 360), 2.2f);
	Out.Letters(TEXT("θ = ") + Num(AngleDeg) + TEXT("°"), 20, {-104, -14});
	Out.Letters(TEXT("v"), 22, Top / 2 + FVector2f(16, -14));
	Out.Letters(TEXT("m"), 22, Top + FVector2f(26, -10));
	Out.Letters(TEXT("v\\sin θ"), 20, {Top.X - 40, Top.Y / 2});
	Out.Settle();
	return Out;
}

// A hole in the ground, from the side.
FImpactSum Hole()
{
	FImpactSum Out;
	TArray<FVector2f> Ground;
	for (int32 i = -64; i <= 64; ++i)
	{
		const float X = i / 40.f;
		const float Y = FMath::Abs(X) < 1 ? 62 * (1 - X * X) - 14 * X * X : -14 / FMath::Pow(FMath::Abs(X), 3.f);
		Ground.Add({100 * X, Y});
	}
	Out.Line(MoveTemp(Ground), 2.6f);
	Out.Line({{-160, 0}, {160, 0}}, 1.2f, true);
	Out.Line({{-100, -34}, {100, -34}}, 1.4f);
	Out.Line({{-93, -38}, {-100, -34}, {-93, -30}}, 1.4f);
	Out.Line({{93, -38}, {100, -34}, {93, -30}}, 1.4f);
	Out.Letters(TEXT("D_{tc}"), 22, {0, -52});
	Out.Line({{0, 0}, {0, 60}}, 1.4f);
	Out.Letters(TEXT("\\frac{D_{tc}}{2\\sqrt{2}}"), 18, {34, 28});
	Out.Settle();
	return Out;
}

// A globe of lines, with whatever is marked on it.
FImpactSum Globe(const TCHAR* Radius, bool bMagnet = false)
{
	FImpactSum Out;
	constexpr float R = 84;
	Out.Line(Arc({0, 0}, R, R, 0, 360), 2.2f);
	for (const float Part : {0.35f, 0.74f})
		Out.Line(Arc({0, 0}, Part * R, R, 0, 360), 1.1f);
	for (const double Latitude : {-50.0, -25.0, 0.0, 25.0, 50.0})
	{
		const float Y = static_cast<float>(-R * FMath::Sin(FMath::DegreesToRadians(Latitude))), X = static_cast<float>(R * FMath::Cos(FMath::DegreesToRadians(Latitude)));
		Out.Line(Arc({0, Y}, X, 0.16f * X, 180, 360), 1.1f);
	}
	if (bMagnet) // the lines of a dipole: r = L cos²
		for (const float L : {1.7f, 2.4f})
			for (const float Side : {-1.f, 1.f})
			{
				TArray<FVector2f> Points;
				const int32 End = FMath::FloorToInt32(FMath::RadiansToDegrees(FMath::Acos(FMath::Sqrt(1 / L))));
				for (int32 A = -End; A <= End; A += 3)
				{
					const float C = FMath::Cos(FMath::DegreesToRadians(static_cast<float>(A))), Far = R * L * C * C;
					Points.Add({Side * Far * C, -Far * FMath::Sin(FMath::DegreesToRadians(static_cast<float>(A)))});
				}
				Out.Line(MoveTemp(Points), 1.4f);
			}
	Out.Line({{0, 0}, {R * 0.8f, -R * 0.6f}}, 1.8f);
	Out.Letters(Radius, 20, {R * 0.3f, -R * 0.45f});
	Out.Settle();
	return Out;
}

// Spreading from one point over a sphere.
FImpactSum Spreading(const TCHAR* Label)
{
	FImpactSum Out;
	Out.Line(Arc({0, 0}, 6, 6, 0, 360), 2.4f);
	for (const float R : {60.f, 110.f, 160.f})
		Out.Line(Arc({0, 0}, R, R, -20, 20), R > 150 ? 2.4f : 1.4f);
	for (const double A : {-20.0, 0.0, 20.0})
		Out.Line({{6, 0}, {static_cast<float>(160 * FMath::Cos(FMath::DegreesToRadians(A))), static_cast<float>(-160 * FMath::Sin(FMath::DegreesToRadians(A)))}}, 1.2f, true);
	Out.Letters(Label, 20, {200, 0});
	Out.Settle();
	return Out;
}

FImpactSum Wave()
{
	FImpactSum Out;
	TArray<FVector2f> Points;
	for (int32 i = 0; i <= 90; ++i)
		Points.Add({2.8f * i, -26 * FMath::Sin(i * PI / 22.5f)});
	Out.Line(MoveTemp(Points), 2.6f);
	Out.Line({{0, 0}, {262, 0}}, 1.2f, true);
	Out.Line({{32, -36}, {158, -36}}, 1.4f);
	Out.Letters(TEXT("λ"), 22, {95, -50});
	TArray<FVector2f> Floor;
	for (int32 i = 0; i <= 40; ++i)
		Floor.Add({6.5f * i, 92 - 0.02f * i * i});
	Out.Line(MoveTemp(Floor), 1.8f);
	Out.Line({{200, 4}, {200, 84}}, 1.4f);
	Out.Letters(TEXT("h"), 22, {214, 44});
	Out.Settle();
	return Out;
}

// Where a wave lands: the ground slips along a fault.
FImpactSum Slip()
{
	FImpactSum Out;
	Out.Line({{0, 0}, {120, 0}, {60, 100}, {0, 100}, {0, 0}});
	Out.Line({{134, -22}, {250, -22}, {250, 78}, {74, 78}, {134, -22}});
	Out.Line({{104, 78}, {134, 28}}, 1.8f);
	Out.Line({{126, 32}, {134, 28}, {133, 38}}, 1.8f);
	Out.Letters(TEXT("D"), 22, {158, 36});
	Out.Letters(TEXT("μ"), 22, {36, 56});
	Out.Settle();
	return Out;
}

FImpactSum Orbit()
{
	FImpactSum Out;
	Out.Line(Arc({0, 0}, 110, 62, 0, 360), 1.6f);
	Out.Line(Arc({52, 0}, 9, 9, 0, 360), 2.6f);
	TArray<FVector2f> Points; // one that comes only once
	for (int32 i = -40; i <= 40; ++i)
	{
		const float T = i / 16.f;
		Points.Add({52 + 46 * (2.1f - FMath::Cosh(T)), -40 * FMath::Sinh(T)});
	}
	Points.RemoveAll([](const FVector2f& P) { return FMath::Abs(P.Y) > 120; });
	Out.Line(MoveTemp(Points), 2.4f);
	Out.Letters(TEXT("r_{ij}"), 20, {-30, -18});
	Out.Line({{52, 0}, {-88, -36}}, 1.3f, true);
	Out.Settle();
	return Out;
}

constexpr const TCHAR* Flow[] = {TEXT("\\frac{∂ρ}{∂t} + ∇·(ρu) = 0"), TEXT("\\frac{∂(ρu)}{∂t} + ∇·(ρu⊗u) + ∇p = ρg"), TEXT("\\frac{∂E}{∂t} + ∇·((E + p)u) = ρg·u")};
constexpr const TCHAR* Water[] = {TEXT("\\frac{∂h}{∂t} + ∇·(hu) = 0"), TEXT("\\frac{∂(hu)}{∂t} + ∇·(hu⊗u) = −gh∇(h + b)"), TEXT("c = \\sqrt{gh}")};
} // namespace

FImpactSums FImpactSums::About(const AImpactScene& Scene)
{
	FImpactSums Out;
	TArray<FString>& F = Out.Formulas;
	TArray<FImpactSum>& D = Out.Drawings;
	const auto Shock = [&] {
		F.Add(TEXT("u = \\frac{5p}{7P_0}\\frac{c_0}{\\sqrt{1 + 6p/7P_0}}"));
		D.Add(Curve(TEXT("r"), TEXT("p(r)"), [](double X) { return FMath::Min(1.0, 0.04 / FMath::Pow(X + 0.04, 1.35) * 0.35); }));
	};
	if (Scene.IsNuclear())
	{
		const impact::Nuclear& Bomb = Scene.Attack().Bomb();
		const impact::NuclearScenario& S = Scene.Attack().Plan().Weapon;
		const auto& Known = Bomb.summary();
		F.Add(TEXT("E = 4.184×10^{12}W = ") + In(Known.energyJ, TEXT("J")));
		F.Add(TEXT("Δp = \\frac{10.47}{r^{a}} + \\frac{b}{r^{c}} + \\frac{de}{1 + fr^{g}} + h + \\frac{j}{r^{k}}"));
		const double Usual = 0.0417 * FMath::Pow(S.yieldKt, 0.44); // near the ground, where the air is as thick as it gets
		F.Add(TEXT("t_{max} = 0.0417W^{0.44}") + (FMath::IsNearlyEqual(Known.brightestSeconds, Usual, 0.01 * Usual) ? TEXT(" = ") + In(Usual, TEXT("s")) : FString()));
		F.Add(TEXT("\\frac{P(t)}{P_{max}} = \\frac{2t^2}{1 + t^4}"));
		F.Add(TEXT("Q = \\frac{τfE}{4πR^2}"));
		F.Add(TEXT("q = \\frac{5}{2}\\frac{p^2}{7P_0 + p}"));
		F.Add(TEXT("P = \\frac{1}{\\sqrt{2π}}\\int_{−∞}^{x}e^{−t^2/2}dt"));
		F.Add(TEXT("N = \\sum_{i}P_in_i"));
		for (const TCHAR* One : Flow)
			F.Add(One);
		if (Scene.Attack().HasFallout())
			F.Add(TEXT("\\ln σ_0 = 0.7 + \\frac{\\ln W}{3} − \\frac{3.25}{4 + (\\ln W + 5.4)^2}"));
		Shock();
		D.Add(Curve(TEXT("t"), TEXT("P(t)"), [](double X) { const double T = 5 * X; return 2 * T * T / (1 + T * T * T * T); }));
		D.Add(Spreading(TEXT("\\frac{E}{4πR^2}")));
		if (S.burstHeightM > 0)
			D.Add(Curve(TEXT("x"), TEXT("Δp"), [](double X) { return 0.95 / (1 + FMath::Pow(2.2 * X, 2.6)); }));
	}
	else if (Scene.IsQuake())
	{
		const impact::Quake& Q = Scene.Tremor().Quake();
		const double M = Scene.Tremor().Scenario().magnitude;
		F.Add(TEXT("M_0 = 10^{1.5M + 9.1} = ") + In(Q.momentNm(), TEXT("N m")));
		F.Add(TEXT("M_0 = μAD, D = ") + In(Q.slipM(), TEXT("m")));
		F.Add(TEXT("I = 3.95 + 0.913M − 1.107\\ln \\sqrt{R^2 + (1 + 0.813e^{M−5})^2}"));
		F.Add(TEXT("σ = 0.72 + \\frac{0.23}{1 + (R/44.7)^2}"));
		F.Add(TEXT("I = −1.60 + 3.70\\log_{10}a_{max}"));
		F.Add(TEXT("λ(t) = 10^{a + b(M − M_c)}(t + c)^{−p}"));
		F.Add(TEXT("T = 2.03×10^{−9}M_0^{1/3} = ") + In(2.03e-9 * std::cbrt(Q.momentNm() * 1e7), TEXT("s")));
		F.Add(TEXT("P(I) = Φ\\par{\\frac{\\ln (I/θ)}{β}}"));
		F.Add(TEXT("E = 10^{1.5M + 4.8} = ") + In(FMath::Pow(10.0, 1.5 * M + 4.8), TEXT("J")));
		F.Add(TEXT("N = \\sum_{i}P(I_i)n_i"));
		D.Add(Slip());
		D.Add(Curve(TEXT("t"), TEXT("λ(t)"), [](double X) { return 0.05 / FMath::Pow(X + 0.05, 1.08); }));
		if (Scene.Tremor().MovesSea())
		{
			for (const TCHAR* One : Water)
				F.Add(One);
			D.Add(Wave());
		}
	}
	else if (Scene.IsStar())
	{
		const impact::StarScenario& S = Scene.Shine().Scenario();
		F.Add(TEXT("F = \\frac{E}{4πd^2} = ") + In(Scene.Shine().Star().raysJm2(), TEXT("J/m²")).Replace(TEXT("²"), TEXT("^2")));
		F.Add(TEXT("d = ") + Num(S.distanceLy) + TEXT("·c·1\\text{ yr} = ") + In(S.distanceLy * 9.4607e15, TEXT("m")));
		F.Add(TEXT("UVI = 12.5μ_0^{2.42}\\par{\\frac{Ω}{300}}^{−1.23}"));
		F.Add(TEXT("Ω = 235 + (150 + 40\\sin 0.9865(D − 30) + 20\\sin 3λ)\\sin^2 1.28φ"));
		F.Add(TEXT("\\text{NO} + \\text{O}_3 → \\text{NO}_2 + \\text{O}_2"));
		F.Add(TEXT("\\text{NO}_2 + \\text{O} → \\text{NO} + \\text{O}_2"));
		F.Add(TEXT("μ_0 = \\cos (φ − δ)"));
		F.Add(TEXT("t = \\frac{250}{0.025UVI}"));
		D.Add(Spreading(TEXT("\\frac{E}{4πd^2}")));
		D.Add(Globe(TEXT("φ")));
		D.Add(Curve(TEXT("t"), TEXT("Ω"), [](double X) { return 0.95 - 0.6 * FMath::Exp(-4 * X) * (1 - FMath::Exp(-30 * X)); }));
	}
	else if (Scene.IsVolcano())
	{
		const impact::VolcanoScenario& S = Scene.Vent().Scenario();
		F.Add(TEXT("R^2\\frac{dR}{dt} = \\frac{λNV}{π}"));
		F.Add(TEXT("\\frac{d}{dz}(ρur^2) = 2αρ_aur"));
		F.Add(TEXT("\\frac{d}{dz}(ρu^2r^2) = (ρ_a − ρ)gr^2"));
		F.Add(TEXT("C_D = \\frac{24}{\\text{Re}}F^{−0.828} + 2\\sqrt{1.07 − F}"));
		F.Add(TEXT("\\frac{dβ}{dt} = \\frac{m}{τ_{+}} − \\frac{β}{τ_{−}}"));
		F.Add(TEXT("ΔF = −65e^{−(2246/m)^{0.23}}"));
		F.Add(TEXT("C\\frac{∂T}{∂t} = F − λT + ∇·(D∇T)"));
		F.Add(TEXT("m = ") + Num(S.sulphurMt) + TEXT("\\text{ Mt SO}_2"));
		F.Add(TEXT("t = ") + In(S.hours * 3600, TEXT("s")));
		F.Add(TEXT("\\frac{∂c}{∂t} + u·∇c = w_s\\frac{∂c}{∂z}"));
		D.Add(Curve(TEXT("t"), TEXT("R(t)"), [](double X) { return 0.95 * FMath::Pow(X, 0.667); }));
		D.Add(Globe(TEXT("φ")));
		D.Add(Curve(TEXT("t"), TEXT("ΔT"), [](double X) { return 1 - 0.85 * (FMath::Exp(-3.2 * X) - FMath::Exp(-14 * X)) / 0.55; }));
	}
	else if (Scene.IsSolar())
	{
		const impact::SolarStorm& S = Scene.Solar().Storm();
		F.Add(TEXT("T = 151.0×0.998625^{v} + 11.6 = ") + In(S.arrivalSeconds() / 3600, TEXT("h")));
		F.Add(TEXT("V = 0.775\\frac{1\\text{ au}}{T} − 40 = ") + In(S.arrivalKmS(), TEXT("km/s")));
		F.Add(TEXT("D_{st} = 12 − 2200\\cos^6Λ"));
		F.Add(TEXT("L = \\frac{1}{\\cos^2Λ}"));
		F.Add(TEXT("\\sin h = \\sin φ\\sin δ + \\cos φ\\cos δ\\cos H"));
		F.Add(TEXT("1\\text{ au} = 1.496×10^{11}\\text{ m}"));
		F.Add(TEXT("r = LR_E\\cos^2λ"));
		F.Add(TEXT("f = (10\\log_{10}F_X + 65)\\sin^{0.75}h"));
		D.Add(Globe(TEXT("Λ"), true));
		D.Add(Curve(TEXT("t"), TEXT("D_{st}"), [](double X) { return X < 0.18 ? 0.9 : X < 0.36 ? 0.9 - 4.4 * (X - 0.18) : 0.9 - 0.79 * FMath::Exp(-4 * (X - 0.36)); }));
		D.Add(Spreading(TEXT("V")));
	}
	else if (Scene.IsPass())
	{
		F.Add(TEXT("\\frac{d^2r_i}{dt^2} = −\\sum_{j≠i}\\frac{Gm_j(r_i − r_j)}{|r_i − r_j|^3}"));
		F.Add(TEXT("E = \\sum_{i}\\frac{1}{2}m_iv_i^2 − \\sum_{i<j}\\frac{Gm_im_j}{r_{ij}}"));
		F.Add(TEXT("S = \\frac{L}{4πr^2}"));
		F.Add(TEXT("C\\frac{∂T}{∂t} = S(1 − A) − I(T) + ∇·(D∇T)"));
		F.Add(TEXT("GM = 1.327×10^{20}\\text{ m}^3/\\text{s}^2"));
		F.Add(TEXT("v^2 = v_∞^2 + \\frac{2GM}{r}"));
		D.Add(Orbit());
		D.Add(Spreading(TEXT("\\frac{L}{4πr^2}")));
		D.Add(Curve(TEXT("t"), TEXT("T"), [](double X) { return 0.1 + 0.85 * FMath::Exp(-3 * X); }));
	}
	else if (Scene.IsSunlight())
	{
		F.Add(TEXT("S = xS_0 = ") + In(1361 * Scene.Sunlight().Change().share, TEXT("W/m^2")));
		F.Add(TEXT("C\\frac{∂T}{∂t} = S(1 − A) − I(T) + ∇·(D∇T)"));
		F.Add(TEXT("h = \\sqrt{\\frac{2kΔTt}{ρL}}"));
		F.Add(TEXT("L(t) = \\frac{L_0}{1 + 0.4\\par{1 − \\frac{t}{4.57\\text{ Gyr}}}}"));
		F.Add(TEXT("t = \\frac{r}{c} = 499\\text{ s}"));
		F.Add(TEXT("T = \\par{\\frac{q}{σ}}^{1/4} = 36\\text{ K}"));
		D.Add(Spreading(TEXT("\\frac{L}{4πr^2}")));
		D.Add(Curve(TEXT("t"), TEXT("T"), [](double X) { return 0.1 + 0.85 * FMath::Exp(-3 * X); }));
	}
	else if (Scene.IsMoon())
	{
		F.Add(TEXT("d = ") + In(Scene.Nearing().Moon().distanceM, TEXT("m")));
		F.Add(TEXT("W = \\frac{GMR^2}{d^3}\\par{\\frac{3}{2}\\cos^2ψ − \\frac{1}{2}}"));
		F.Add(TEXT("T = 2π\\sqrt{\\frac{d^3}{G(M + m)}}"));
		F.Add(TEXT("L = Iω + μ\\sqrt{G(M + m)d}"));
		F.Add(TEXT("d_R = 2.44R\\par{\\frac{ρ_E}{ρ_M}}^{1/3}"));
		F.Add(TEXT("m = 7.35×10^{22}\\text{ kg}"));
		for (const TCHAR* One : Water)
			F.Add(One);
		D.Add(Wave());
		D.Add(Orbit());
	}
	else if (Scene.IsStill())
	{
		F.Add(TEXT("v = ωR\\cos φ = ") + In(465.1 * FMath::Cos(FMath::DegreesToRadians(Scene.LatitudeDeg)), TEXT("m/s")));
		F.Add(TEXT("a = ω^2R\\cos φ"));
		F.Add(TEXT("W = Φ + \\frac{1}{2}ω^2r^2\\cos^2φ"));
		F.Add(TEXT("p = p_0\\par{1 − \\frac{h}{44331}}^{5.256}"));
		F.Add(TEXT("ω = 7.292×10^{−5}\\text{ s}^{−1}"));
		F.Add(TEXT("1\\text{ d} = \\frac{2π}{ω − n}"));
		if (Scene.Slowed().Slowing().sudden)
		{
			for (const TCHAR* One : Water)
				F.Add(One);
			F.Add(TEXT("τ = ρC_D|u|u"));
			F.Add(FString(TEXT("E = \\frac{1}{2}mv^2")) + (Scene.Slowed().Slowing().turning <= 0 ? TEXT(" = 1.07×10^{26}\\text{ J}") : TEXT("")));
			D.Add(Wave());
		}
		D.Add(Globe(TEXT("R")));
		D.Add(Curve(TEXT("φ"), TEXT("v"), [](double X) { return 0.95 * FMath::Cos(X * PI / 2); }));
	}
	else
	{
		const impact::Scenario& S = Scene.Sim().scenario();
		const impact::Summary& Known = Scene.Sim().summary();
		F.Add(TEXT("E = \\frac{1}{2}mv^2 = ") + In(Known.entryEnergyJ, TEXT("J")));
		F.Add(TEXT("m = \\frac{π}{6}ρ_iL^3 = ") + In(Known.massKg, TEXT("kg")));
		F.Add(TEXT("\\frac{dv}{dt} = −\\frac{3ρ(z)C_D}{4ρ_iL}v^2"));
		F.Add(TEXT("ρ(z) = ρ_0e^{−z/H}"));
		F.Add(TEXT("\\log_{10}Y_i = 2.107 + 0.0624\\sqrt{ρ_i}"));
		F.Add(TEXT("p(r) = \\frac{p_xr_x}{4r}\\par{1 + 3\\par{\\frac{r_x}{r}}^{1.3}}"));
		D.Add(WayDown(S.angleDeg));
		Shock();
		if (Scene.IsFluid())
		{
			// Of the simulation of the rock: FluidRun.
			F.Add(TEXT("\\frac{dv_i}{dt} = g − \\sum_{j}m_j\\par{\\frac{p_i}{ρ_i^2} + \\frac{p_j}{ρ_j^2}}∇W_{ij}"));
			F.Add(TEXT("W(q) = \\frac{21}{16πh^3}\\par{1 − \\frac{q}{2}}^4(2q + 1)"));
			F.Add(TEXT("p = \\par{a + \\frac{b}{\\frac{e}{e_0η^2} + 1}}ρe + Aμ + Bμ^2"));
		}
		if (Known.transientDiameterM.best > 0)
		{
			F.Add(TEXT("D_{tc} = 1.161\\par{\\frac{ρ_i}{ρ_t}}^{1/3}L^{0.78}v_i^{0.44}g^{−0.22}\\sin^{1/3}θ"));
			F.Add(TEXT("D_{fr} = 1.17\\frac{D_{tc}^{1.13}}{D_c^{0.13}}"));
			F.Add(TEXT("t_e = \\frac{D_{tc}^4}{112r^3}"));
			D.Add(Hole());
		}
		if (Known.hasSeismic)
			F.Add(TEXT("M = 0.67\\log_{10}E − 5.87 = ") + Hot(Num(Known.seismicMagnitude.best, 2)));
		if (Known.fireballRadiusM > 0)
			F.Add(TEXT("R_f = 0.002E^{1/3} = ") + In(Known.fireballRadiusM / 1000, TEXT("km")));
		if (UImpactOcean::CanRaise(Scene.Sim()))
		{
			for (const TCHAR* One : Water)
				F.Add(One);
			D.Add(Wave());
		}
		else if (!Scene.IsFluid())
			for (const TCHAR* One : Flow)
				F.Add(One);
		F.Add(TEXT("P = \\frac{1}{1 + e^{−b(p − p_0)}}"));
		if (Known.outcome == impact::Outcome::Crater && Known.entryEnergyMt >= 200)
		{
			// Of the haze that stays: Veil.
			F.Add(TEXT("\\frac{dn_k}{dt} = \\frac{1}{2}\\sum_{i+j=k}K_{ij}n_in_j − n_k\\sum_{i}K_{ik}n_i"));
			F.Add(TEXT("v = \\frac{2ρ_pgr^2}{9η}C_c"));
		}
	}
	return Out;
}
