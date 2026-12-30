#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "ImpactCore/Danger.h"
#include "ImpactCore/Air.h"
#include "ImpactCore/Inside.h"
#include "ImpactCore/Layers.h"
#include "ImpactCore/Zones.h"

struct FImpactShare;

// What is being simulated.
enum class EImpactEvent : uint8
{
	Asteroid,
	Weapon,
	Quake,
	Star,
	Volcano,
	Solar, // a storm from the Sun
	Pass,  // a star passes through the solar system
	Still, // the Earth turns more and more slowly
	Sunlight,
	Moon, // it comes closer
};

// How the interface looks, and how it writes numbers and words.
namespace ImpactText
{
// ---- Colours. Yellow is only for the user's own place and red only for deaths.
inline FLinearColor Hex(uint32 Rgb, float Opacity = 1) { return FLinearColor(FLinearColor::FromSRGBColor(FColor(Rgb >> 16 & 255, Rgb >> 8 & 255, Rgb & 255))).CopyWithNewOpacity(Opacity); }
inline const FLinearColor Ink = Hex(0xf4f4f2), Soft = Hex(0xb4b4b0), Faint = Hex(0x3a3a38), Dark = Hex(0x161615), Well = Hex(0x262624);
inline const FLinearColor You = Hex(0xffd21f), Bad = Hex(0xff6a5a);

// One for each kind of harm, the same on the map and in the list. Told apart by colour-blind eyes too, as far as
// seven colours can be; the names on the rings do the rest.
inline FLinearColor RingColour(impact::ZoneKind Kind)
{
	static constexpr uint32 Colours[impact::kZoneKinds] = {0xf0f0f0, 0x4a90ff, 0xe0502a, 0x3fc08a, 0xc79a63, 0xff9be0, 0xc79a63};
	return Hex(Colours[static_cast<int32>(Kind)]);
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

// Sizes are in the units that the interface is laid out in, not in points. Nothing smaller than 13 is comfortable to read.
FSlateFontInfo Font(float Size, bool bBold = false);

// ---- Languages. Each has a file in Content/Data/Languages, see the README there.
struct FLanguage
{
	FString Code, Name; // "de", "Deutsch"
};
const TArray<FLanguage>& Languages();
const FLanguage& Language();
void Speak(const FString& Code); // and remember it. Text that is on the screen already has to be made again

// ---- Words. Everything on the screen goes through here, so that it can be translated: the English text is looked up
// in the file of the language. {0}, {1} and so on are filled in afterwards.
FString Say(const TCHAR* English, std::initializer_list<FStringFormatArg> Parts = {});
FString Say(const char* English, std::initializer_list<FStringFormatArg> Parts = {}); // from the physics core
FString CountryOf(const FString& Place); // "Switzerland" for "Geneva, Switzerland", in the language of the interface
FString SayPlace(const FString& Place); // "Geneva, Switzerland" with the country in the language of the interface. Places are remembered in English
FString Some(double V, const TCHAR* One, const TCHAR* Many); // "1 hour" or "{0} hours". One can be null if English needs no other word
FString Then(const FString& First, const FString& Second);   // two sentences, the first with its full stop. Either can be empty
FString Join(const FString& First, const FString& Second);   // the same with a full stop put between them
FString List(const FString& First, const FString& Second);   // with a comma
TArray<FString> UnitsIn(const TCHAR* Many);                  // what stands after the number in "{0} tonnes", as it is typed: lower case, no spaces
TConstArrayView<TPair<const TCHAR*, double>> Myriads();       // Japanese and Chinese count in ten thousands. Empty for the others
FString Lower(const FString& Text); // for the middle of a sentence
FString Upper(const FString& Text); // for the beginning of one

// ---- Numbers, in three figures at most
double ThreeFigures(double V);
double TwoFigures(double V);
FString Num(double V);
FString Exact(double V, int32 MostDecimals = 6); // as it was typed, up to six figures
FString Fixed(double V, int32 Decimals); // always this many decimals
FString Metres(double V);
FString Rough(double Metres); // the same to two figures, which is all that a model is good for
FString Kilometres(double M);
FString Reach(double M);
FString Between(const impact::Range& R, TFunctionRef<FString(double)> Write); // "3 to 5 km", or one of them if they are the same
FString Seconds(double V); // "2 h 5 min"
FString DayLong(double Hours); // of a day: "30 hours", "3 weeks", "a whole year"
FString Clock(double V);   // the same with more detail, for the moment shown
FString Wind(double Mps);
FString Pressure(double Pa);
FString AirKPa(double Pa);
FString Heat(double Wm2);
FString Energy(double Mt);
FString Many(double People); // "1.2 million", to go before a noun: French says "1,2 million de"
FString Bare(double People); // the same to stand on its own: "1,2 million"
FString Big(double V);       // "23 million", "6.3"
FString About(double People); // "about 1.2 million people", "1 person", "nobody"
FString Years(double V);
FString LightYears(double V);
FString MillionKm(double Au); // "150 million km"
FString FlareClass(double X); // "X2.5", or "M5" below that
FString AsStrongAsQuebec(double Share); // "1.6 times as strong as ..."
FString Speed(double Rate); // of time: "real time", "20×" or "3 months a second"
FString Tonnes(double Kg);
FString Degrees(double K, bool bPlus = true); // a change in temperature, with its sign
FString Celsius(double C);
FString Warmth(double C); // the same, but only as far as a model of the climate can be trusted
FString Compass(double Degrees); // "north-east"
FString Toward(double Metres, double Degrees); // "3 m to the north-east"
FString Percent(int32 V);
FString Latitude(double V);
FString Longitude(double V);
FString Coordinates(double LatitudeDeg, double LongitudeDeg); // to two decimals
TArray<FString> SideNames(const TCHAR* English);              // how the language of the interface writes N, S, E or W beside an angle, in lower case: "東経" and "東"
bool IsSide(const FString& Letter, const TCHAR* English);   // whether it stands for N, S, E or W, in English or in the language of the interface
FString OneIn(double Share); // "1 in 40"
FString Dose(double Gray);
FString Yield(double Kt);

inline constexpr double HiroshimaKt = 16; // as in nuclearPresets()

// The air model works with the average of the whole column. Its change is put on top of today's average at the ground.
inline double GroundC(double ColumnK) { return 15 + ColumnK - impact::kCalmAirK; }
inline constexpr double kWorldC = 14; // the whole world on average over the year, as the simulation of the climate has it. OrbitTests.cpp checks that

// ---- What can be seen inside a cloud
FString NameOf(impact::Inside What);
FString About(impact::Inside What);
FString Write(impact::Inside What, double V);
FString Stop(impact::Inside What, double V); // the same, as short as a key needs it

// ---- What a map can be coloured by
FString NameOf(impact::Layer Layer, EImpactEvent Event);
FString About(impact::Layer Layer, bool bNow, EImpactEvent Event); // one line under the key
FString Write(impact::Layer Layer, double Value);
FString Stop(impact::Layer Layer, double Value); // shorter, for the key
FString Deadly(impact::Harm Harm);				 // "People start to die", on the map and in the charts
FString Deadly(impact::Layer Layer, const impact::Danger& Danger, impact::Harm Harm); // with the value from which on that is so. Empty if there is none
} // namespace ImpactText
