#pragma once

#include "CoreMinimal.h"
#include "ImpactCore/Air.h"
#include "ImpactCore/Zones.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Text/STextBlock.h"

// How the panel looks and writes its numbers.
namespace ImpactText
{
inline const FLinearColor Ink(0.88f, 0.90f, 0.93f);
inline const FLinearColor Muted(0.45f, 0.50f, 0.56f);
inline const FLinearColor Accent(1.0f, 0.42f, 0.12f);
inline const FLinearColor BlastBlue(0.35f, 0.65f, 1.0f);
inline const FLinearColor Warning(1.0f, 0.22f, 0.16f);

// One for each kind of harm, the same on the map and in the list. Told apart by colour-blind eyes too, as far as
// seven colours can be; the names on the rings do the rest.
inline FLinearColor RingColour(impact::ZoneKind Kind)
{
	static const FColor Colours[impact::kZoneKinds] = {FColor(240, 240, 240), FColor(74, 144, 255), FColor(224, 80, 42), FColor(63, 192, 138), FColor(240, 200, 60), FColor(255, 155, 224), FColor(240, 200, 60)};
	return FLinearColor::FromSRGBColor(Colours[static_cast<int32>(Kind)]);
}

// For a height of the sea in metres above its normal level. The same as in the ground's material: see SEA in
// Art/materials.py.
inline FLinearColor SeaColour(double Metres)
{
	const float S = static_cast<float>(FMath::Clamp(FMath::LogX(10, FMath::Max(FMath::Abs(Metres), 0.1) / 0.1) / 3.48, 0.0, 1.0));
	if (Metres < 0)
		return FMath::Lerp(FLinearColor(0.01f, 0.10f, 0.34f), FLinearColor(0.015f, 0.01f, 0.07f), S);
	return FMath::Lerp(FMath::Lerp(FLinearColor(0.02f, 0.30f, 0.42f), FLinearColor(0.20f, 0.85f, 0.80f), FMath::Clamp(S * 2, 0.f, 1.f)), FLinearColor(1, 1, 0.94f), FMath::Clamp(S * 2 - 1, 0.f, 1.f));
}

inline FSlateFontInfo Font(int32 Size, bool bBold = false) { return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size); }

inline double ThreeFigures(double V)
{
	const double Unit = V == 0 ? 1 : FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, FMath::Abs(V))) - 2);
	return FMath::RoundToDouble(V / Unit) * Unit;
}

// Three significant figures, with separators for large values.
inline FString Num(double V)
{
	const double Size = FMath::Abs(V);
	if (Size == 0)
		return TEXT("0");
	const int32 Digits = FMath::Clamp(2 - FMath::FloorToInt32(FMath::LogX(10, Size)), 0, 4);
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(Digits);
	return FText::AsNumber(Size >= 1000 ? ThreeFigures(V) : V, &Options).ToString();
}

inline FString Metres(double V) { return V >= 1000 ? Num(V / 1000) + TEXT(" km") : V >= 1 ? Num(V) + TEXT(" m") : V >= 0.01 ? Num(V * 100) + TEXT(" cm") : Num(V * 1000) + TEXT(" mm"); }
inline FString Seconds(double V) { return V >= 5400 ? Num(V / 3600) + TEXT("\u00A0h") : V >= 120 ? Num(V / 60) + TEXT("\u00A0min") : Num(V) + TEXT("\u00A0s"); } // no-break spaces keep the unit on the same line
inline FString Wind(double Mps) { return Num(Mps) + TEXT(" m/s (") + Num(Mps * 3.6) + TEXT(" km/h)"); }
inline FString Heat(double Wm2) { return Num(Wm2 / 1000) + TEXT(" kW/m²"); }
inline FString Reach(double M) { return M > 3.1 * impact::kEarthRadiusM ? FString(TEXT("everywhere")) : Metres(M); }
inline FString Kilometres(double M) { return FText::AsNumber(FMath::RoundToInt64(M / 1000)).ToString() + TEXT(" km"); }

// The air model works with the average of the whole column. Its change is put on top of today's average at the ground.
inline double GroundC(double ColumnK) { return 15 + ColumnK - impact::kCalmAirK; }
inline FString Celsius(double C) { return Num(FMath::RoundToDouble(C)) + TEXT(" °C"); }

inline FString Clock(double V)
{
	const int64 S = FMath::RoundToInt64(V);
	return V < 120 ? FString::Printf(TEXT("%.1f s"), V) : S < 7200 ? FString::Printf(TEXT("%lld min %02lld s"), S / 60, S % 60) : FString::Printf(TEXT("%lld h %02lld min"), S / 3600, S / 60 % 60);
}

inline FString Compass(double Degrees)
{
	static const TCHAR* Names[] = {TEXT("north"), TEXT("northeast"), TEXT("east"), TEXT("southeast"), TEXT("south"), TEXT("southwest"), TEXT("west"), TEXT("northwest")};
	return Names[(FMath::RoundToInt32(Degrees / 45) % 8 + 8) % 8];
}

inline FString Energy(double Mt) { return Mt >= 1e6 ? Num(Mt / 1e6) + TEXT(" million Mt") : Mt >= 1 ? Num(Mt) + TEXT(" Mt") : Num(Mt * 1000) + TEXT(" kt"); }
inline FString Many(double V) { return V >= 1e9 ? Num(V / 1e9) + TEXT(" billion") : V >= 1e6 ? Num(V / 1e6) + TEXT(" million") : Num(FMath::RoundToDouble(V)); }
inline FString Years(double V) { return V >= 1e6 ? Num(V / 1e6) + TEXT(" million years") : V >= 1 ? Num(V) + TEXT(" years") : Num(V * 365.25) + TEXT(" days"); }
inline FString Pressure(double Pa) { return Pa >= 1e5 ? Num(Pa / 1e5) + TEXT(" bar") : Pa >= 100 ? Num(Pa / 1000) + TEXT(" kPa") : Num(Pa) + TEXT(" Pa"); }
inline FString Spread(const impact::Range& R, TFunctionRef<FString(double)> Format) { return FString::Printf(TEXT("%s  (%s to %s)"), *Format(R.best), *Format(R.low), *Format(R.high)); }

// Inputs show what was typed, up to six significant figures.
inline FString Exact(double V, int32 MostDecimals = 6)
{
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(V == 0 ? 0 : FMath::Clamp(5 - FMath::FloorToInt32(FMath::LogX(10, FMath::Abs(V))), 0, MostDecimals));
	return FText::AsNumber(V, &Options).ToString();
}
inline FString Latitude(double V) { return Exact(FMath::Abs(V), 4) + (V < 0 ? TEXT("° S") : TEXT("° N")); }
inline FString Longitude(double V) { return Exact(FMath::Abs(V), 4) + (V < 0 ? TEXT("° W") : TEXT("° E")); }

inline TSharedRef<STextBlock> Heading(const TCHAR* Text)
{
	return SNew(STextBlock).Text(FText::FromString(Text)).Font(Font(10, true)).ColorAndOpacity(Accent);
}
} // namespace ImpactText
