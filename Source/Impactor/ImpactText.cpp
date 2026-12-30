#include "ImpactText.h"

#include "ImpactMap.h"

#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/LocKeyFuncs.h"
#include "Internationalization/Text.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"

namespace ImpactText
{
FSlateFontInfo Font(float Size, bool bBold)
{
	// Letters that it lacks come from the engine's own font.
	static const TSharedRef<const FCompositeFont> Franklin = [] {
		const FString Folder = FPaths::ProjectContentDir() / TEXT("Fonts");
		const TSharedRef<FStandaloneCompositeFont> Out = MakeShared<FStandaloneCompositeFont>(FName("Regular"), Folder / TEXT("LibreFranklin-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		Out->DefaultTypeface.Fonts.Emplace(FName("SemiBold"), Folder / TEXT("LibreFranklin-SemiBold.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		// Japanese and Chinese write some characters differently, so each has a font of its own.
		for (const TCHAR* Code : {TEXT("ja"), TEXT("zh")})
		{
			FCompositeSubFont Sub;
			for (const TCHAR* Weight : {TEXT("Regular"), TEXT("SemiBold")})
				Sub.Typeface.Fonts.Emplace(FName(Weight), Folder / FString::Printf(TEXT("NotoSans-%s-%s.ttf"), Code, Weight), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
			// What the language calls itself is in the list of languages whichever of them is in use.
			for (const TCHAR C : FString(FCString::Strcmp(Code, TEXT("ja")) == 0 ? TEXT("日本語") : TEXT("简体中文")))
				Sub.CharacterRanges.Add(FInt32Range(C, C + 1));
			Out->SubTypefaces.Add(Sub);
			Sub.Cultures = Code;
			Sub.CharacterRanges = {FInt32Range(0x2e80, 0x9fff), FInt32Range(0xf900, 0xfaff), FInt32Range(0xff00, 0xffef)};
			Out->SubTypefaces.Add(Sub);
		}
		Out->FallbackTypeface.Typeface = FCoreStyle::GetDefaultFont()->DefaultTypeface;
		return Out;
	}();
	return FSlateFontInfo(Franklin, Size * 0.75f, bBold ? FName("SemiBold") : FName("Regular")); // Slate counts in points of 1/72 inch
}

// ---- Words ---------------------------------------------------------------------------------------------------

using FTranslations = TMap<FString, FString, FDefaultSetAllocator, FLocKeyMapFuncs<FString>>; // upper and lower case differ

static FString LanguageFolder() { return FPaths::ProjectContentDir() / TEXT("Data/Languages"); }

static FTranslations ReadLanguage(const FString& Code)
{
	FTranslations Out;
	for (const FString& Folder : {LanguageFolder() / TEXT("Countries"), LanguageFolder() / TEXT("Seas"), LanguageFolder()})
	{
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(Folder / Code + TEXT(".tsv")));
		for (const FString& Line : Lines)
			if (FString English, Theirs; !Line.StartsWith(TEXT("#")) && Line.Split(TEXT("\t"), &English, &Theirs) && !Theirs.IsEmpty())
				Out.Add(MoveTemp(English), MoveTemp(Theirs));
	}
	return Out;
}

const TArray<FLanguage>& Languages()
{
	static const TArray<FLanguage> All = [] {
		TArray<FLanguage> Out = {{TEXT("en"), TEXT("English")}};
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(LanguageFolder() / TEXT("*.tsv")), true, false);
		Files.Sort();
		for (const FString& File : Files)
		{
			const FTranslations Known = ReadLanguage(FPaths::GetBaseFilename(File));
			if (const FString* Name = Known.Find(TEXT("English"))) // what it calls itself
				Out.Add({FPaths::GetBaseFilename(File), *Name});
		}
		return Out;
	}();
	return All;
}

// The language of the interface, and what has been asked for and is not in its file.
static struct FSpoken
{
	int32 Index = INDEX_NONE;
	FTranslations Words;
	TSet<FString, FLocKeySetFuncs> Missing;
	bool bListing = false;
} Spoken;

static const TCHAR* TextSection = TEXT("Impactor.Text");
static bool IsAutomated() { return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")); }

static void Use(const FString& Code)
{
	Spoken.Index = FMath::Max(0, Languages().IndexOfByPredicate([&Code](const FLanguage& L) { return Code == L.Code || Code.StartsWith(L.Code + TEXT("-")); }));
	const FString& Found = Languages()[Spoken.Index].Code;
	Spoken.Words = Spoken.Index == 0 ? FTranslations() : ReadLanguage(Found);
	Spoken.Missing.Reset();
	// This sets how numbers are written, and which characters Chinese and Japanese use. English stays that of the computer.
	const FString Default = FInternationalization::Get().GetDefaultLocale()->GetName();
	FInternationalization::Get().SetCurrentLanguageAndLocale(Default.StartsWith(Found) ? Default : Found);
}

const FLanguage& Language()
{
	if (Spoken.Index == INDEX_NONE)
	{
		Spoken.bListing = FParse::Param(FCommandLine::Get(), TEXT("ImpactWords"));
		FString Code = TEXT("en");
		if (!FParse::Value(FCommandLine::Get(), TEXT("ImpactLanguage="), Code) && !IsAutomated() && !GConfig->GetString(TextSection, TEXT("Language"), Code, GGameUserSettingsIni))
			Code = FInternationalization::Get().GetDefaultLanguage()->GetName();
		Use(Code);
	}
	return Languages()[Spoken.Index];
}

void Speak(const FString& Code)
{
	Use(Code);
	if (IsAutomated())
		return;
	GConfig->SetString(TextSection, TEXT("Language"), *Code, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

// What the English text is in the language of the interface.
static FString Translated(const TCHAR* English)
{
	const bool bEnglish = Language().Code == TEXT("en");
	FString Key = English;
	if (const FString* Theirs = bEnglish ? nullptr : Spoken.Words.Find(Key))
		return *Theirs;
	if (Spoken.bListing && !Key.IsEmpty() && !Spoken.Missing.Contains(Key))
	{
		Spoken.Missing.Add(Key);
		UE_LOG(LogTemp, Display, TEXT("WORDS %s\t%s"), *Language().Code, *Key);
	}
	return Key;
}

FString Say(const TCHAR* English, std::initializer_list<FStringFormatArg> Parts)
{
	const FString Text = Translated(English);
	return Parts.size() == 0 ? Text : FString::Format(*Text, FStringFormatOrderedArguments(Parts));
}
FString Say(const char* English, std::initializer_list<FStringFormatArg> Parts) { return Say(*FString(UTF8_TO_TCHAR(English)), Parts); }

FString SayPlace(const FString& Place)
{
	if (FString Town = Place; Town.RemoveFromStart(TEXT("Near "), ESearchCase::CaseSensitive))
		return Say(TEXT("Near {0}"), {SayPlace(Town)});
	if (const FImpactPlaces* Places = FImpactPlaces::Get())
		if (const FString Theirs = Places->Shown(Place); !Theirs.IsEmpty())
			return Theirs;
	// Some other place, such as a volcano. The country is at the end, and some have a comma of their own. City states have nothing before it.
	for (int32 From = 0; From != INDEX_NONE;)
	{
		if (const FString* Theirs = Spoken.Words.Find(Place.Mid(From)))
			return Place.Left(From) + *Theirs;
		const int32 Comma = Place.Find(TEXT(", "), ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
		From = Comma == INDEX_NONE ? INDEX_NONE : Comma + 2;
	}
	return Place;
}

FString CountryOf(const FString& Place)
{
	int32 Comma;
	const FString Country = Place.FindLastChar(TEXT(','), Comma) ? Place.Mid(Comma + 1).TrimStartAndEnd() : Place;
	const FString* Theirs = Spoken.Words.Find(Country);
	return Theirs ? *Theirs : Country;
}

// Some languages have more than one form after a number. Their files have them all, with a | between them.
// Polish has one after 2, 3 and 4, 22, 23 and 24 and so on, one for other whole numbers, and maybe one for parts such as 2.5.
// The others have one for a single thing and one for more. In French and Portuguese everything below 2 is single.
static FString FormFor(double V, const FString& Text)
{
	TArray<FString> Forms;
	Text.ParseIntoArray(Forms, TEXT("|"));
	if (Forms.Num() < 2)
		return Text;
	const FString& Code = Language().Code;
	if (Code == TEXT("pl"))
	{
		const int64 N = FMath::RoundToInt64(V);
		if (FMath::Abs(V - static_cast<double>(N)) > 1e-9)
			return Forms.Last();
		return N % 10 >= 2 && N % 10 <= 4 && (N % 100 < 12 || N % 100 > 14) ? Forms[0] : Forms[1];
	}
	const bool bSingle = Code == TEXT("fr") || Code == TEXT("pt") ? FMath::Abs(V) < 2 : Num(V) == TEXT("1");
	return bSingle ? Forms[0] : Forms[1];
}

FString Some(double V, const TCHAR* One, const TCHAR* Many)
{
	const FString Number = Num(V);
	if (Number == TEXT("1") && One)
		return Say(One);
	return FString::Format(*FormFor(V, Translated(Many)), FStringFormatOrderedArguments({Number}));
}

FString Then(const FString& First, const FString& Second) { return First.IsEmpty() ? Second : Second.IsEmpty() ? First : Say(TEXT("{0} {1}"), {First, Second}); }
FString Join(const FString& First, const FString& Second) { return First.IsEmpty() ? Second : Second.IsEmpty() ? First : Say(TEXT("{0}. {1}"), {First, Second}); }
FString List(const FString& First, const FString& Second) { return First.IsEmpty() ? Second : Second.IsEmpty() ? First : Say(TEXT("{0}, {1}"), {First, Second}); }

TArray<FString> UnitsIn(const TCHAR* Many)
{
	TArray<FString> Out;
	Translated(Many).ParseIntoArray(Out, TEXT("|"));
	for (FString& Form : Out)
	{
		Form = Form.Replace(TEXT("{0}"), TEXT("")).ToLower();
		for (int32 i = Form.Len() - 1; i >= 0; --i)
			if (FChar::IsWhitespace(Form[i]) || Form[i] == TEXT('\u00A0'))
				Form.RemoveAt(i);
	}
	return Out;
}

FString Lower(const FString& Text)
{
	// Not in front of another capital: "US: Trident". And German has capitals in the middle of a sentence too.
	if (Text.Len() < 2 || FChar::IsUpper(Text[1]) || Language().Code == TEXT("de"))
		return Text;
	return Text.Left(1).ToLower() + Text.Mid(1);
}
FString Upper(const FString& Text) { return FText::FromString(Text.Left(1)).ToUpper().ToString() + Text.Mid(1); } // the one of FString leaves umlauts as they are

// ---- Numbers -------------------------------------------------------------------------------------------------

static double Figures(double V, int32 Count)
{
	const double Unit = V == 0 ? 1 : FMath::Pow(10, FMath::FloorToDouble(FMath::LogX(10, FMath::Abs(V))) - (Count - 1));
	return FMath::RoundToDouble(V / Unit) * Unit;
}
double ThreeFigures(double V) { return Figures(V, 3); }
double TwoFigures(double V) { return Figures(V, 2); }

// French puts a narrow space between thousands, which the font lacks.
static FString Written(double V, const FNumberFormattingOptions& Options)
{
	FString Out = FText::AsNumber(V, &Options).ToString().Replace(TEXT("\u202F"), TEXT("\u00A0"));
	// Polish leaves out the gap when there is only one digit before it: 2150, but 21 500.
	int32 First, Last;
	if (Language().Code == TEXT("pl") && Out.FindChar(TEXT('\u00A0'), First) && Out.FindLastChar(TEXT('\u00A0'), Last) && First == Last && First == (V < 0 ? 2 : 1))
		Out.RemoveAt(First);
	return Out;
}
static FString Whole(double V)
{
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(0);
	return Written(FMath::RoundToDouble(V), Options);
}

FString Num(double V)
{
	const double Size = FMath::Abs(V);
	if (Size == 0)
		return TEXT("0");
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(FMath::Clamp(2 - FMath::FloorToInt32(FMath::LogX(10, Size)), 0, 4));
	return Written(Size >= 1000 ? ThreeFigures(V) : V, Options);
}

FString Exact(double V, int32 MostDecimals)
{
	FNumberFormattingOptions Options;
	Options.SetMaximumFractionalDigits(V == 0 ? 0 : FMath::Clamp(5 - FMath::FloorToInt32(FMath::LogX(10, FMath::Abs(V))), 0, MostDecimals));
	return Written(V, Options);
}

FString Fixed(double V, int32 Decimals)
{
	FNumberFormattingOptions Options;
	Options.SetMinimumFractionalDigits(Decimals).SetMaximumFractionalDigits(Decimals);
	return Written(V, Options);
}

// A no-break space keeps the unit on the same line.
static FString With(double V, const TCHAR* Unit) { return Num(V) + TEXT("\u00A0") + Unit; }

FString Metres(double V) { return V >= 1000 ? With(V / 1000, TEXT("km")) : V >= 1 || V <= 0 ? With(V, TEXT("m")) : V >= 0.01 ? With(V * 100, TEXT("cm")) : With(V * 1000, TEXT("mm")); }
FString Rough(double V) { return Metres(TwoFigures(V)); }
FString Kilometres(double M) { return Whole(M / 1000) + TEXT("\u00A0km"); }
FString Reach(double M) { return M > 3.1 * impact::kEarthRadiusM ? Say(TEXT("everywhere")) : Rough(M); }

FString Between(const impact::Range& R, TFunctionRef<FString(double)> Write)
{
	const FString Low = Write(R.low), High = Write(R.high);
	if (Low == High)
		return Low;
	// "3 to 5 km" when both have the same unit.
	int32 Cut = INDEX_NONE;
	if (High.FindLastChar(TEXT('\u00A0'), Cut) && Low.EndsWith(High.Mid(Cut)))
		return Say(TEXT("{0} to {1}"), {Low.LeftChop(High.Len() - Cut), High});
	return Say(TEXT("{0} to {1}"), {Low, High});
}

// Days, months and years, for what takes that long.
static FString Long(double V, int32 Decimals)
{
	constexpr double Day = 86400, Year = 365.25 * Day, Month = Year / 12;
	const auto Round = [Decimals](double Of) { const double Tens = FMath::Pow(10.0, Decimals); return FMath::RoundToDouble(Of * Tens) / Tens; };
	return V < 59.5 * Day ? Some(FMath::RoundToDouble(V / Day), TEXT("1 day"), TEXT("{0} days")) : V < 23.5 * Month ? Some(Round(V / Month), TEXT("1 month"), TEXT("{0} months")) : Some(FMath::RoundToDouble(V / Year * 10) / 10, TEXT("1 year"), TEXT("{0} years"));
}

FString Seconds(double V)
{
	if (V < 99.5)
		return Say(TEXT("{0}\u00A0s"), {Num(V < 10 ? Figures(V, 2) : FMath::RoundToDouble(V))});
	if (V < 3570)
		return Say(TEXT("{0}\u00A0min"), {Whole(V / 60)});
	if (V >= 47.5 * 3600 && V < 9.95 * 86400)
		return Some(FMath::RoundToDouble(V / 8640) / 10, TEXT("1 day"), TEXT("{0} days"));
	if (V >= 47.5 * 3600)
		return Long(V, 0);
	const int64 Minutes = FMath::RoundToInt64(V / 60);
	const FString Hours = Whole(static_cast<double>(Minutes / 60));
	return Minutes % 60 && Minutes < 600 ? Say(TEXT("{0}\u00A0h\u00A0{1}\u00A0min"), {Hours, FString::FromInt(static_cast<int32>(Minutes % 60))}) : Say(TEXT("{0}\u00A0h"), {Hours});
}

FString Clock(double V)
{
	// In the first two weeks hours matter: for the tides, or for the night that comes.
	if (const int64 Hours = FMath::RoundToInt64(V / 3600); Hours >= 48)
		return Hours >= 14 * 24 ? Long(V, 1) : Some(static_cast<double>(Hours / 24), TEXT("1 day"), TEXT("{0} days")) + (Hours % 24 ? TEXT(" ") + Say(TEXT("{0}\u00A0h"), {FString::FromInt(static_cast<int32>(Hours % 24))}) : FString());
	const int64 S = FMath::RoundToInt64(V);
	const auto Two = [](int64 N) { return FString::Printf(TEXT("%02lld"), N); };
	return V < 120 ? Say(TEXT("{0}\u00A0s"), {Fixed(V, 1)}) : S < 7200 ? Say(TEXT("{0}\u00A0min\u00A0{1}\u00A0s"), {FString::FromInt(static_cast<int32>(S / 60)), Two(S % 60)})
		: Say(TEXT("{0}\u00A0h\u00A0{1}\u00A0min"), {FString::FromInt(static_cast<int32>(S / 3600)), Two(S / 60 % 60)});
}

FString DayLong(double Hours)
{
	const double H = FMath::Abs(Hours);
	return H < 100 ? Some(H < 30 ? FMath::RoundToDouble(10 * H) / 10 : TwoFigures(H), nullptr, TEXT("{0} hours")) : H > 0.8 * 365.25 * 24 ? Say(TEXT("a whole year")) : Seconds(3600 * H);
}

FString Wind(double Mps) { return With(Mps * 3.6 >= 10 ? TwoFigures(Mps * 3.6) : Figures(Mps * 3.6, 1), TEXT("km/h")); }
// Two figures are all that a model is good for.
FString Pressure(double Pa) { Pa = TwoFigures(Pa); return Pa >= 100 ? With(Pa / 1000, TEXT("kPa")) : With(Pa, TEXT("Pa")); }
FString AirKPa(double Pa) { return With(FMath::RoundToDouble(Pa / 1000), TEXT("kPa")); } // whole ones, to tell 103 from the 101 of today
FString Heat(double Wm2) { Wm2 = Wm2 < 10 ? FMath::RoundToDouble(Wm2) : TwoFigures(Wm2); return Wm2 >= 100 ? With(Wm2 / 1000, TEXT("kW/m²")) : With(Wm2, TEXT("W/m²")); }

TConstArrayView<TPair<const TCHAR*, double>> Myriads()
{
	static const TPair<const TCHAR*, double> Japanese[] = {{TEXT("兆"), 1e12}, {TEXT("億"), 1e8}, {TEXT("万"), 1e4}}, Chinese[] = {{TEXT("万亿"), 1e12}, {TEXT("亿"), 1e8}, {TEXT("万"), 1e4}};
	const FString& Code = Language().Code;
	return Code == TEXT("ja") ? MakeArrayView(Japanese) : Code == TEXT("zh") ? MakeArrayView(Chinese) : TConstArrayView<TPair<const TCHAR*, double>>();
}
// "4100万" where English has "41 million". Nothing for other languages and for small numbers.
static TOptional<FString> InMyriads(double V)
{
	if (V >= 1e5)
		for (const TPair<const TCHAR*, double>& Step : Myriads())
			if (ThreeFigures(V) >= Step.Value)
				return Exact(ThreeFigures(V) / Step.Value, 2).Replace(TEXT(","), TEXT("")) + Step.Key;
	return {};
}
static FString Scaled(double V, const TCHAR* Plain, std::initializer_list<TPair<const TCHAR*, double>> Steps)
{
	if (const TOptional<FString> Text = InMyriads(V))
		return Say(Plain, {*Text}).Replace(*(*Text + TEXT(" ")), **Text); // "7万亿吨", though it is "7 吨"
	for (const TPair<const TCHAR*, double>& Step : Steps)
		if (V >= Step.Value)
			return Some(V / Step.Value, nullptr, Step.Key);
	return Some(V, nullptr, Plain);
}

FString Energy(double Mt) { return Mt >= 1e5 ? Scaled(Mt, TEXT("{0} megatons"), {{TEXT("{0} trillion megatons"), 1e12}, {TEXT("{0} billion megatons"), 1e9}, {TEXT("{0} million megatons"), 1e6}}) : Mt >= 1 ? Some(Mt, TEXT("1 megaton"), TEXT("{0} megatons")) : Mt >= 1e-3 ? Some(Mt * 1000, TEXT("1 kiloton"), TEXT("{0} kilotons")) : Some(Mt * 1e6, TEXT("1 ton"), TEXT("{0} tons")); }
FString Many(double V)
{
	if (const TOptional<FString> Text = InMyriads(V))
		return *Text;
	return V >= 1e12 ? Some(ThreeFigures(V) / 1e12, nullptr, TEXT("{0} trillion")) : V >= 1e9 ? Some(ThreeFigures(V) / 1e9, nullptr, TEXT("{0} billion")) : V >= 1e6 ? Some(ThreeFigures(V) / 1e6, nullptr, TEXT("{0} million")) : Num(FMath::RoundToDouble(V));
}
FString Bare(double V)
{
	FString Text = Many(V);
	for (const TCHAR* Of : {TEXT(" de"), TEXT(" di")}) // French, Spanish, Portuguese and Italian
		Text.RemoveFromEnd(Of);
	return Text;
}
FString Big(double V) { return V >= 1e6 ? Many(V) : Num(V); }
FString About(double V) { return V < 0.5 ? Say(TEXT("nobody")) : V < 1.5 ? Say(TEXT("1 person")) : V < 10 ? Say(TEXT("a few people")) : Say(TEXT("about {0} people"), {Many(TwoFigures(V))}); }
FString Years(double V)
{
	const double Round = TwoFigures(V);
	return Round >= 1.5 ? Scaled(Round, TEXT("{0} years"), {{TEXT("{0} billion years"), 1e9}, {TEXT("{0} million years"), 1e6}}) : Round >= 0.75 ? Say(TEXT("year")) : Some(FMath::Max(1.0, FMath::RoundToDouble(V * 52)), TEXT("week"), TEXT("{0} weeks"));
}
FString FlareClass(double X) { return X < 0.995 ? TEXT("M") + Exact(TwoFigures(10 * X)) : TEXT("X") + Exact(ThreeFigures(X)); }
FString AsStrongAsQuebec(double Share)
{
	return Share >= 1.15 ? Say(TEXT("{0} times as strong as the one that blacked out Quebec in 1989"), {Num(TwoFigures(Share))})
		: Share >= 0.85 ? Say(TEXT("about as strong as the one that blacked out Quebec in 1989")) : Say(TEXT("{0} as strong as the one that blacked out Quebec in 1989"), {Percent(FMath::RoundToInt32(100 * Share))});
}
FString LightYears(double V) { return Scaled(TwoFigures(V), TEXT("{0} light years"), {{TEXT("{0} billion light years"), 1e9}, {TEXT("{0} million light years"), 1e6}}); }
FString MillionKm(double Au)
{
	const double Million = TwoFigures(Au * 149.5978707);
	if (const TOptional<FString> Text = InMyriads(1e6 * Million))
		return *Text + TEXT("\u00A0km");
	return Million >= 1000 ? Some(Million / 1000, nullptr, TEXT("{0} billion km")) : Some(Million, nullptr, TEXT("{0} million km"));
}
FString Speed(double Rate) { return Rate == 1 ? Say(TEXT("real time")) : Rate >= 86400 ? Say(TEXT("{0} a second"), {Seconds(Rate)}) : Num(TwoFigures(Rate)) + TEXT("×"); }
FString Tonnes(double Kg)
{
	const double T = Kg / 1000;
	return T >= 1e5 ? Scaled(T, TEXT("{0} tonnes"), {{TEXT("{0} trillion tonnes"), 1e12}, {TEXT("{0} billion tonnes"), 1e9}, {TEXT("{0} million tonnes"), 1e6}}) : Some(T, TEXT("1 tonne"), TEXT("{0} tonnes"));
}
FString Degrees(double K, bool bPlus) { const double V = FMath::Abs(K) < 10 ? FMath::RoundToDouble(K * 10) / 10 : FMath::Abs(K) < 100 ? FMath::RoundToDouble(K) : TwoFigures(K); return (V > 0 && bPlus ? TEXT("+") : V < 0 ? TEXT("−") : TEXT("")) + Num(FMath::Abs(V)) + TEXT("\u00A0°C"); }
// The model of a passing star knows nothing of the steam that comes after this.
FString Warmth(double C) { return C > 60 ? Say(TEXT("above {0}"), {Celsius(60)}) : Celsius(C); }
FString Celsius(double C) { const double V = FMath::RoundToDouble(C); return (V < 0 ? TEXT("−") : TEXT("")) + Num(FMath::Abs(V)) + TEXT("\u00A0°C"); }

FString Compass(double Degrees)
{
	static const TCHAR* Names[] = {TEXT("north"), TEXT("north-east"), TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west"), TEXT("west"), TEXT("north-west")};
	return Say(Names[(FMath::RoundToInt32(Degrees / 45) % 8 + 8) % 8]);
}
FString Toward(double Metres, double Degrees)
{
	// Whole texts, because most languages need another form of the word here.
	static const TCHAR* Names[] = {TEXT("{0} to the north"), TEXT("{0} to the north-east"), TEXT("{0} to the east"), TEXT("{0} to the south-east"), TEXT("{0} to the south"), TEXT("{0} to the south-west"), TEXT("{0} to the west"), TEXT("{0} to the north-west")};
	return Say(Names[(FMath::RoundToInt32(Degrees / 45) % 8 + 8) % 8], {Rough(Metres)});
}
static FString NorthOrSouth(double V, const FString& Angle) { return V < 0 ? Say(TEXT("{0}° S"), {Angle}) : Say(TEXT("{0}° N"), {Angle}); }
static FString EastOrWest(double V, const FString& Angle) { return V < 0 ? Say(TEXT("{0}° W"), {Angle}) : Say(TEXT("{0}° E"), {Angle}); }
FString Latitude(double V) { return NorthOrSouth(V, Exact(FMath::Abs(V), 4)); }
FString Longitude(double V) { return EastOrWest(V, Exact(FMath::Abs(V), 4)); }
FString Coordinates(double LatitudeDeg, double LongitudeDeg) { return NorthOrSouth(LatitudeDeg, Fixed(FMath::Abs(LatitudeDeg), 2)) + TEXT(", ") + EastOrWest(LongitudeDeg, Fixed(FMath::Abs(LongitudeDeg), 2)); }
TArray<FString> SideNames(const TCHAR* English)
{
	TArray<FString> Out = UnitsIn(*FString::Printf(TEXT("{0}° %s"), English));
	for (FString& Name : Out)
		Name.ReplaceInline(TEXT("°"), TEXT(""));
	Out.AddUnique(Say(English).ToLower());
	return Out;
}
bool IsSide(const FString& Letter, const TCHAR* English)
{
	// "O" is east in German and west in Spanish, so the language goes first.
	for (const TCHAR* Other : {TEXT("N"), TEXT("S"), TEXT("E"), TEXT("W")})
		if (SideNames(Other).Contains(Letter.ToLower()))
			return FCString::Strcmp(Other, English) == 0;
	return Letter.Equals(English, ESearchCase::IgnoreCase);
}
FString Percent(int32 V) { return Say(TEXT("{0}%"), {V}); }

FString OneIn(double Share)
{
	const auto OnOneLine = [](const FString& Text) { return Text.Replace(TEXT(" "), TEXT("\u00A0")); };
	const double P = FMath::Clamp(Share, 1e-9, 1.0);
	if (P < 0.15)
		return OnOneLine(Say(TEXT("1 in {0}"), {Num(TwoFigures(1 / P))}));
	static constexpr int32 Parts[][2] = {{1, 6}, {1, 5}, {1, 4}, {1, 3}, {2, 5}, {1, 2}, {3, 5}, {2, 3}, {3, 4}, {4, 5}, {9, 10}, {19, 20}, {49, 50}, {99, 100}};
	int32 Best = 0;
	const auto Off = [P](int32 i) { const double Q = static_cast<double>(Parts[i][0]) / Parts[i][1]; return FMath::Abs(FMath::Loge(P / FMath::Max(1 - P, 1e-4)) - FMath::Loge(Q / (1 - Q))); };
	for (int32 i = 1; i < UE_ARRAY_COUNT(Parts); ++i)
		if (Off(i) < Off(Best))
			Best = i;
	return OnOneLine(Say(TEXT("{0} in {1}"), {Parts[Best][0], Parts[Best][1]}));
}

FString Dose(double Gray) { Gray = TwoFigures(Gray); return Gray >= 0.1 ? With(Gray, TEXT("Gy")) : With(Gray * 1000, TEXT("mGy")); }
FString Yield(double Kt) { return Kt >= 1000 ? Exact(Kt / 1000) + TEXT("\u00A0Mt") : Kt >= 1 ? Exact(Kt) + TEXT("\u00A0kt") : Exact(Kt * 1000) + TEXT("\u00A0t"); }

// ---- What a map can be coloured by ---------------------------------------------------------------------------

using impact::Inside;
using impact::Layer;

FString NameOf(Layer Of, EImpactEvent Event)
{
	switch (Of)
	{
	case Layer::Pressure: return Say(TEXT("Blast pressure"));
	case Layer::Wind: return Say(TEXT("Wind"));
	case Layer::Warming: return Say(TEXT("Air temperature"));
	case Layer::Flash: return Say(TEXT("Heat flash"));
	case Layer::SkyHeat: return Say(TEXT("Heat from the sky"));
	case Layer::Shaking: return Say(TEXT("Shaking"));
	case Layer::Debris: return Say(TEXT("Fallen debris"));
	case Layer::Tsunami: return Say(TEXT("Tsunami"));
	case Layer::Radiation: return Say(TEXT("Radiation"));
	case Layer::Fallout: return Say(TEXT("Fallout"));
	case Layer::Death: return Say(TEXT("Chance of dying"));
	case Layer::Moved: return Say(TEXT("Ground shift"));
	case Layer::Ozone: return Say(TEXT("Ozone lost"));
	case Layer::Sunburn: return Say(TEXT("Sunburn"));
	case Layer::Ash: return Say(TEXT("Volcanic ash"));
	case Layer::Cooling: return Say(TEXT("Cold"));
	case Layer::Lights: return Say(TEXT("Northern and southern lights"));
	case Layer::Radio: return Say(TEXT("Radio silence"));
	case Layer::Power: return Say(TEXT("Voltage on power lines"));
	case Layer::Celsius: return Say(TEXT("Temperature"));
	case Layer::Change: return Say(TEXT("Warmer or colder"));
	case Layer::Height: return Say(TEXT("Height and depth"));
	case Layer::Breath: return Say(TEXT("Air to breathe"));
	case Layer::Level: return Say(TEXT("Sea level"));
	case Layer::Flood: return Say(TEXT("Floods"));
	case Layer::People: return Say(TEXT("People"));
	default: return Event == EImpactEvent::Quake ? Say(TEXT("When shaking starts")) : Event == EImpactEvent::Volcano ? Say(TEXT("When the ash arrives")) : Say(TEXT("When the blast arrives"));
	}
}

FString About(Layer Of, bool bNow, EImpactEvent Event)
{
	switch (Of)
	{
	case Layer::Pressure: return bNow ? Say(TEXT("Extra air pressure from the blast, right now")) : Say(TEXT("Highest extra air pressure from the blast"));
	case Layer::Wind: return bNow ? Say(TEXT("Wind at this moment")) : Say(TEXT("Strongest wind on the first day"));
	case Layer::Warming: return bNow ? Say(TEXT("How much warmer the air is than before, at this moment")) : Say(TEXT("How much warmer the air gets, at its hottest"));
	case Layer::Flash: return Say(TEXT("Total heat from the fireball per square metre"));
	case Layer::SkyHeat: return bNow ? Say(TEXT("Heat from glowing debris and hot air overhead, at this moment")) : Say(TEXT("Heat from debris glowing as it falls back into the atmosphere. Strong sunshine is 1 kW/m²"));
	case Layer::Shaking: return bNow ? Say(TEXT("Strongest shaking so far, on a scale from 1 to 12")) : Say(TEXT("Strongest shaking, on a scale from 1 to 12"));
	case Layer::Debris: return bNow ? Say(TEXT("Depth of fallen debris right now")) : Say(TEXT("Depth of fallen debris by the end"));
	case Layer::Tsunami: return bNow ? Say(TEXT("Height of the sea above normal, at this moment")) : Say(TEXT("Highest sea level above normal"));
	case Layer::Radiation: return Say(TEXT("Radiation dose outdoors in the first minute"));
	case Layer::Fallout: return Say(TEXT("Radiation dose outdoors over the first day"));
	case Layer::Moved: return Say(TEXT("How far the ground shifts for good, sideways, up or down"));
	case Layer::Ozone: return bNow ? Say(TEXT("How much of the ozone layer is gone right now")) : Say(TEXT("How much of the ozone layer is gone at the worst time"));
	case Layer::Sunburn: return bNow ? Say(TEXT("UV index at noon under a clear sky, at this moment. 11 or more is called extreme")) : Say(TEXT("UV index at noon on the worst day, under a clear sky. 11 or more is called extreme"));
	case Layer::Ash: return bNow ? Say(TEXT("Depth of volcanic ash on the ground right now")) : Say(TEXT("Depth of volcanic ash by the end"));
	case Layer::Cooling: return Event == EImpactEvent::Weapon ? Say(TEXT("How much colder the coldest month gets, if all of the smoke rises high")) : Event == EImpactEvent::Asteroid ? Say(TEXT("How much colder than usual the coldest month gets")) : bNow ? Say(TEXT("How much colder than usual it is this month")) : Say(TEXT("How much colder than usual the coldest month gets"));
	case Layer::Lights: return bNow ? Say(TEXT("How high the northern and southern lights reach right now, where it is dark")) : Say(TEXT("How high the northern and southern lights reach at the storm's peak, if it is dark"));
	case Layer::Radio: return bNow ? Say(TEXT("Short-wave radio below this frequency is dead at this moment")) : Say(TEXT("Short-wave radio below this frequency is dead when the flare is at its brightest"));
	case Layer::Power: return Say(TEXT("Voltage the storm drives along each kilometre of power line at its peak. The ground beneath can triple it or cut it to a third"));
	case Layer::Celsius: return Say(TEXT("Air near the ground right now, averaged over day and night"));
	case Layer::Change: return Say(TEXT("Compared with what is usual for this time of year"));
	case Layer::Height: return Say(TEXT("How far above or below the sea the ground is right now"));
	case Layer::Breath: return Say(TEXT("Air pressure at ground level right now. At sea level it is 101 kPa today"));
	case Layer::Level: return Say(TEXT("Sea level right now compared with today"));
	case Layer::Flood: return Say(TEXT("Deepest floodwater on land so far"));
	case Layer::People: return Say(TEXT("How many people live on each square kilometre"));
	case Layer::Death: return Event == EImpactEvent::Volcano ? Say(TEXT("By the eruption itself, if nobody leaves")) : Event == EImpactEvent::Quake ? Say(TEXT("From the shaking alone, not from tsunamis, fires or landslides")) : Event == EImpactEvent::Weapon ? Say(TEXT("On the first day, if it happens at night")) : Say(TEXT("On the first day"));
	default: return Event == EImpactEvent::Quake ? Say(TEXT("Time until the strong shaking arrives")) : Event == EImpactEvent::Volcano ? Say(TEXT("Time until ash begins to fall")) : Say(TEXT("Time until the blast arrives"));
	}
}

FString Write(Layer Of, double V)
{
	switch (Of)
	{
	case Layer::Pressure: return Pressure(V);
	case Layer::Wind: return Wind(V);
	case Layer::Warming: return V < 0.05 ? Say(TEXT("No warmer")) : Degrees(V);
	case Layer::Flash: V = TwoFigures(V); return V >= 1e6 ? With(V / 1e6, TEXT("MJ/m²")) : With(V / 1000, TEXT("kJ/m²"));
	case Layer::SkyHeat: return Heat(V);
	case Layer::Shaking: return Say(TEXT("{0} out of 12"), {FString::Printf(TEXT("%.0f"), V)});
	case Layer::Ash:
	case Layer::Debris:
	case Layer::Moved:
	case Layer::Tsunami: return Rough(V);
	case Layer::Radiation:
	case Layer::Fallout: return Dose(V);
	case Layer::Death: return V < 0.0005 ? Say(TEXT("Nobody dies here")) : V > 0.995 ? Say(TEXT("Everybody dies here")) : Say(TEXT("{0} people die"), {OneIn(V)});
	case Layer::Ozone: return V < 0.005 ? Say(TEXT("Hardly any")) : Percent(FMath::RoundToInt32(100 * V));
	case Layer::Sunburn: return FString::Printf(TEXT("%.0f"), V);
	case Layer::Cooling: return V < 0.05 ? Say(TEXT("No colder")) : Degrees(-V);
	case Layer::Lights: return V < 0.5 ? Say(TEXT("Not visible")) : V > 89 ? Say(TEXT("Overhead")) : FString::Printf(TEXT("%.0f°"), V);
	case Layer::Radio: return V < 1 ? Say(TEXT("Radio works")) : With(TwoFigures(V), TEXT("MHz"));
	case Layer::Power: return With(TwoFigures(V), TEXT("V/km"));
	case Layer::Celsius: return Warmth(V);
	case Layer::Flood: return Rough(V);
	case Layer::People: return Say(TEXT("{0} people per km²"), {Num(TwoFigures(V))});
	case Layer::Level:
	case Layer::Height: return (V < 0 ? TEXT("−") : TEXT("")) + Rough(FMath::Abs(V));
	case Layer::Breath: return AirKPa(V);
	case Layer::Change: return FMath::Abs(V) < 0.05 ? Say(TEXT("as usual")) : Degrees(V);
	default: return Say(TEXT("After {0}"), {Seconds(V)});
	}
}

FString Stop(Layer Of, double V)
{
	if (Of == Layer::People)
		return Num(V);
	if (Of == Layer::Death && V < 0.01)
		return Language().Code == TEXT("en") ? Say(TEXT("1 in {0}"), {Num(1 / V)}) : TEXT("1/") + Num(1 / V); // there is no room for "1 person in 1,000"
	if (Of == Layer::Celsius || Of == Layer::Change)
		return (V < 0 ? TEXT("−") : Of == Layer::Change ? TEXT("+") : TEXT("")) + Num(FMath::Abs(V)) + TEXT("°");
	return Of == Layer::Shaking ? FString::Printf(TEXT("%.0f"), V) : Of == Layer::Death ? Percent(FMath::RoundToInt32(100 * V)) : Of == Layer::Arrival ? Seconds(V) : Write(Of, V);
}

FString NameOf(Inside What)
{
	switch (What)
	{
	case Inside::Heat: return Say(TEXT("Temperature"));
	case Inside::Rise: return Say(TEXT("Rising and sinking air"));
	case Inside::Swirl: return Say(TEXT("Turbulence"));
	case Inside::Dust: return Say(TEXT("Dust and smoke"));
	case Inside::Drops: return Say(TEXT("Water droplets"));
	default: return Say(TEXT("Brown gas"));
	}
}

FString About(Inside What)
{
	switch (What)
	{
	case Inside::Heat: return Say(TEXT("How hot the air is. The streaks show which way it moves."));
	case Inside::Rise: return Say(TEXT("How fast the air goes up (orange) or down (blue). The streaks show which way it moves."));
	case Inside::Swirl: return Say(TEXT("How fast the small eddies spin. They stir in cold air, which cools the cloud."));
	case Inside::Dust: return Say(TEXT("How much dust and smoke hangs in a cubic metre of air"));
	case Inside::Drops: return Say(TEXT("How much water hangs in a cubic metre of air as droplets. They make the cloud white."));
	default: return Say(TEXT("How much nitrogen dioxide is in a cubic metre of air. The heat makes it out of the air itself."));
	}
}

static FString Weight(double Kg)
{
	Kg = TwoFigures(Kg);
	return Kg >= 1e-3 ? With(Kg * 1e3, TEXT("g/m³")) : Kg >= 1e-6 ? With(Kg * 1e6, TEXT("mg/m³")) : With(Kg * 1e9, TEXT("µg/m³"));
}

FString Write(Inside What, double V)
{
	switch (What)
	{
	case Inside::Heat: return Celsius(FMath::Abs(V) < 100 ? V : TwoFigures(V));
	case Inside::Rise: return FMath::Abs(V) < 0.3 ? Say(TEXT("Neither up nor down")) : Say(V > 0 ? TEXT("{0} upwards") : TEXT("{0} downwards"), {Wind(FMath::Abs(V))});
	case Inside::Swirl: return V < 0.3 ? Say(TEXT("Calm")) : Wind(V);
	default: return V < 1e-3 * impact::scale(What).stops.front() ? Say(TEXT("Hardly any")) : Weight(V);
	}
}

FString Stop(Inside What, double V)
{
	switch (What)
	{
	case Inside::Heat: return (V < 0 ? TEXT("−") : TEXT("")) + Num(FMath::Abs(V)) + TEXT("°");
	case Inside::Rise:
	case Inside::Swirl: return V == impact::scale(What).stops.back() ? Wind(V) : (V < 0 ? TEXT("−") : TEXT("")) + Num(FMath::RoundToDouble(FMath::Abs(V) * 3.6));
	default: return Weight(V);
	}
}

FString Deadly(impact::Harm Harm) { return Harm == impact::Harm::Most ? Say(TEXT("Most people die")) : Harm == impact::Harm::Some ? Say(TEXT("People start to die")) : FString(); }

FString Deadly(Layer Of, const impact::Danger& Danger, impact::Harm Harm)
{
	const double Limit = Harm == impact::Harm::Most ? Danger.most : Danger.some;
	if (!FMath::IsFinite(Limit))
		return FString();
	const FString Value = Of == Layer::Shaking ? Say(TEXT("{0} out of 12"), {FString::Printf(TEXT("%.0f"), Limit)}) : Of == Layer::Celsius ? Warmth(Limit) : Write(Of, TwoFigures(Limit));
	return Harm == impact::Harm::Most ? Say(Danger.below ? TEXT("{0} or less: most people die") : TEXT("{0} or more: most people die"), {Value})
		: Say(Danger.below ? TEXT("{0} or less: people start to die") : TEXT("{0} or more: people start to die"), {Value});
}
} // namespace ImpactText
