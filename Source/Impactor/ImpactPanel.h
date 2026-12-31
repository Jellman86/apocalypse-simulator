#pragma once

#include "CoreMinimal.h"
#include "ImpactAttack.h"
#include "ImpactComet.h"
#include "ImpactCore/Air.h"
#include "ImpactCore/Layers.h"
#include "ImpactFate.h"
#include "ImpactReady.h"
#include "ImpactWidgets.h"
#include "Widgets/SCompoundWidget.h"

#include <memory>

class AImpactController;
class AImpactPawn;
class AImpactScene;
namespace impact
{
struct Preset;
struct NuclearPreset;
struct FamousQuake;
struct QuakeScenario;
struct FamousStar;
struct StarScenario;
struct SolarScenario;
struct FamousSolarStorm;
struct PassingStar;
struct ImaginedPass;
struct ImaginedStop;
struct ImaginedSun;
struct SunChange;
struct Slowing;
enum class StarKind;
struct FamousEruption;
struct VolcanoScenario;
}

// The interface. On the left, one of three screens: Start, Setup or Results. Beside them the picture, with what to colour
// the map by at its top right corner and the timeline below it.
class SImpactPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SImpactPanel) {}
		SLATE_ARGUMENT(AImpactScene*, Scene)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, double Now, float DeltaSeconds) override;

	enum class EScreen
	{
		Start,
		Setup,
		Results,
	};
	enum class EKind
	{
		Asteroid,
		Weapon,
		War,
		Quake,
		Star,
		Volcano,
		Solar,
		Pass,
		Still,
		Sunlight,
		Moon,
		Comet,
	};
	enum class EPage // of the results
	{
		Place,
		Damage,
		World,
		Real,
	};
	EScreen GetScreen() const { return Screen; }
	EPage GetPage() const { return Page; }
	void GoTo(EScreen Which);
	void Take(EKind Which); // and go to its settings
	void Watch(const impact::Preset& Event);
	void Watch(const impact::NuclearPreset& Event);
	void Watch(const impact::FamousQuake& Event);
	void Watch(const impact::FamousStar& Event);
	void Watch(const impact::FamousEruption& Event);
	void Watch(const impact::FamousSolarStorm& Event);
	void Watch(const impact::ImaginedPass& Event);
	void Watch(const impact::ImaginedStop& Event);
	void Watch(const impact::ImaginedSun& Event);
	void Watch(const impact::ImaginedMoon& Event);
	void Watch(const impact::ImaginedComet& Event);
	void ShowPiece(int32 Which); // of a comet, from its start. After the last comes the first
	void Simulate();
	void Cancel(); // what is being worked out, and back to where it came from
	void ShowPage(EPage Which) { Page = Which; }
	void Tell(const FString& Code); // in another language

	void FoldAll(); // every panel, or bring them all back
	bool IsTurning() const; // the dial is held
	void TurnOrbits(double Yaw, double Pitch, double Closer); // the solar system
	void Learn(); // that the picture can be turned, so nobody has to say so again
	float BarTall() const { return BarHeight + (bNarrow ? 48 : 0) + (ImpactUi::ForFingers() ? 26 : 0); } // buttons for fingers are taller
	bool bNarrow = false; // no room for everything in one row
	bool bSide = true, bColumn = true, bBar = true; // open, and not folded away

	static constexpr float SideWidth = 404, BarHeight = 86, ColumnWidth = 236, SkyWidth = 300;

private:
	using FWords = ImpactUi::FWords;
	using FTest = ImpactUi::FTest;
	using FAct = ImpactUi::FAct;

	// ---- ImpactLook.cpp: what lies over the picture
	float SideShown() const; // how much of the window the panels take up
	float BarShown() const;
	float Inset() const; // of the picture, where a tablet has a bar of its own along the edge
	bool IsLow() const; // a small tablet, where the card about the aftermath has to be short
	bool IsPlayedOut() const; // and nobody has closed the card that says so
	bool HasColumn() const; // at the top right, and more of it than a button
	TSharedRef<SWidget> Handle(bool SImpactPanel::*Open, const FVector2D& Away, FName Tag, FTest Fits);
	TSharedRef<SWidget> SmallBar();
	TSharedRef<SWidget> LookAround();
	TSharedRef<SWidget> PlayButton(FName Tag, float Wide);
	TSharedPtr<SWidget> Dial;
	TSharedPtr<class SImpactOrbits> Orbits;
	bool bTurnedOnce = false;

	// ---- ImpactPanel.cpp: the layout, and the controls that the screens share
	void Build();
	AImpactController* Controller() const;
	AImpactPawn* Rig() const;
	bool IsRock() const;
	bool IsNuclear() const;
	bool IsWar() const;
	bool IsQuake() const;
	bool IsStar() const;
	bool IsVolcano() const;
	bool IsSolar() const;
	bool IsPass() const;
	bool IsStill() const;
	bool IsSunlight() const;
	bool IsMoon() const;
	bool IsComet() const; // in pieces, which is an asteroid as well
	bool IsWarmth() const { return IsPass() || IsSunlight(); }
	bool IsEverywhere() const { return IsWarmth() || IsStill() || IsMoon(); }
	bool HasPlace() const { return !IsWar() && !IsSolar() && !IsEverywhere(); } // or it happens to the whole Earth
	bool IsDark() const; // an asteroid that dims the sun for years
	bool HasWorld() const; // whether the whole world notices enough of it for a page of its own
	EKind Kind() const;
	static FString KindName(EKind Which);
	FString ImpactPlace() const;
	enum class EPlaceIs { In, Near, Land, Sea }; // a town, somewhere near one, or nothing but coordinates
	EPlaceIs PlaceIs(FString& Name) const;

	// One quantity the user can set: a value that can be typed over, above a slider.
	struct FControl
	{
		FString Label;
		FName Tag;
		double Low = 0, High = 1;
		double Step = 0;	// the slider moves in steps of this; 0 = three significant figures on a log scale
		bool bZero = false; // the far left of a log slider means zero
		TArray<TPair<FString, double>> Units; // accepted after a typed number, and what each multiplies it by
		TFunction<FString(double)> Format;
		FWords Note = nullptr;							 // shown before the value
		TArray<TPair<FString, double>> Marks = {}; // typical values
		TFunction<double()> Read = nullptr;
		TFunction<void(double)> Write = nullptr;
		TFunction<FString(double)> Problem = nullptr; // why a typed value is not allowed, or empty
		TFunction<TOptional<double>(const FString&)> Reads = nullptr; // for what is not a number with a unit

		double PlaceOf(double Value) const; // on the slider, 0 to 1
		double ValueAt(double Place) const;
		FString Type(const FString& Text) const; // applies typed text, or returns what is wrong with it
	};
	TSharedRef<SWidget> Control(FControl Settings);
	TSharedRef<SWidget> Control(FControl Settings, double impact::Scenario::*Field);
	// A box to search for a place in. It shows the one chosen until something else is typed.
	TSharedRef<SWidget> Search(FName Tag, FWords Now, const FString& Hint, TFunction<void(const FString& Name, double Latitude, double Longitude)> Chosen, FWords Side = nullptr);
	TSharedRef<SWidget> HomeSearch(const FString& Hint, FName Tag = "Home");
	void SetImpactPlace(double Latitude, double Longitude);
	FString Mistake; // in what was typed last, and under which control to show it until something changes
	FName MistakeAt;

	// ---- ImpactStart.cpp
	TSharedRef<SWidget> StartScreen();
	TSharedRef<SWidget> ToYou(); // from the first screen straight to what some of them would do to the user
	FAct Awaited; // which of those was asked for before anybody said where the user is
	// In its place while one is open:
	enum class EPart { Whole, Languages, Picture, About } Part = EPart::Whole;
	enum class EShelf { Own, Real, Unreal } Shelf = EShelf::Own; // which list of it is open
	TSharedRef<SWidget> LanguageScreen();
	TSharedRef<SWidget> PictureScreen();
	TSharedRef<SWidget> AboutScreen();

	// ---- ImpactSetup.cpp
	TSharedRef<SWidget> SetupScreen();
	TSharedRef<SWidget> AsteroidSettings();
	TSharedRef<SWidget> WeaponSettings();
	TSharedRef<SWidget> WarSettings();
	TSharedRef<SWidget> QuakeSettings();
	TSharedRef<SWidget> StarSettings();
	TSharedRef<SWidget> VolcanoSettings();
	TSharedRef<SWidget> SolarSettings();
	static TSharedRef<SWidget> Seasons(TFunction<int()> Read, TFunction<void(int)> Pick);
	TSharedRef<SWidget> PlaceSettings();
	TSharedRef<SWidget> HomeRow(const FString& Head); // where the user is
	bool HasHome() const;
	bool HasSky() const; // whether the hour and the clouds can be set beside the picture
	TSharedRef<SWidget> SkySettings(bool bBeside); // the time of day and the clouds there. In the narrow column, or among the settings
	TSharedRef<SWidget> Expander(const FString& Name, const FString& Close, FName Tag, TSharedRef<SWidget> Content);
	TSharedRef<SWidget> Coordinates();
	TSharedRef<SWidget> FromYou(); // so far from the user's own place, and in which direction
	double AwayDeg = 90; // that direction, while the two are at the same place
	TSharedRef<SWidget> DetailControl();
	FString Expectation() const;
	void ChangeRock(TFunctionRef<void(impact::Scenario&)> Change);
	void ChangePlan(TFunctionRef<void(FImpactAttack::FPlan&)> Change);
	void ChangeQuake(TFunctionRef<void(impact::QuakeScenario&)> Change);
	void ChangeStar(TFunctionRef<void(impact::StarScenario&)> Change);
	void ChangeVolcano(TFunctionRef<void(impact::VolcanoScenario&)> Change);
	void ChangeSolar(TFunctionRef<void(impact::SolarScenario&)> Change);
	TSharedRef<SWidget> SolarControl(FControl Settings, double impact::SolarScenario::*Field);
	TSharedRef<SWidget> VolcanoControl(FControl Settings, TFunction<double(const impact::VolcanoScenario&)> Read, TFunction<void(impact::VolcanoScenario&, double)> Write);
	TSharedRef<SWidget> QuakeControl(FControl Settings, TFunction<double(const impact::QuakeScenario&)> Read, TFunction<void(impact::QuakeScenario&, double)> Write);
	TSharedRef<SWidget> PlanControl(FControl Settings, TFunction<double(const FImpactAttack::FPlan&)> Read, TFunction<void(FImpactAttack::FPlan&, double)> Write);

	struct FEvent
	{
		double Seconds;
		FString Short; // for the timeline
		FString Title, Detail;
	};
	static FEvent Boom(double Seconds, double Pa, bool bHeard); // a blast that breaks nothing any more

	// ---- ImpactPassPage.cpp: a passing star
	TSharedRef<SWidget> PassSettings();
	void ChangePass(TFunctionRef<void(impact::PassingStar&)> Change);
	FString PassExpectation() const;
	FString PassHeadline() const;
	FString PassOften() const;
	FString PassVerdict() const;
	void TellPass(TFunctionRef<void(FEvent)> Add) const;
	TSharedRef<SWidget> PassPage();

	// ---- ImpactSunlightPage.cpp: a Sun that fades, brightens or goes out
	TSharedRef<SWidget> SunlightSettings();
	void ChangeSunlight(TFunctionRef<void(impact::SunChange&)> Change);
	FString SunlightExpectation() const;
	FString SunlightHeadline() const;
	FString SunlightOften() const;
	FString SunlightVerdict() const;
	void TellSunlight(TFunctionRef<void(FEvent)> Add) const;
	TSharedRef<SWidget> SunlightPage();

	// ---- ImpactWarmthPage.cpp: the years that follow, for both
	TSharedRef<SWidget> WarmthChart();
	TSharedRef<SWidget> CityWarmth();
	FString WorldWarmth() const;
	FString SeaOfIce() const;
	// What it comes to where the observer is. All days are on the clock of impact::WarmYears, and less than zero for never.
	struct FWarmHere
	{
		struct FPeak
		{
			double C, Days = 0;
		};
		uint32 Of = 0;
		FVector2D At = FVector2D(1e9);
		double Zero = 0, Last = 0; // Zero is where the clock of the app stands at 0
		FPeak Hot = {-1e9}, Cold = {1e9}, WorldHot = {-1e9}, WorldCold = {1e9}; // degrees Celsius
		FPeak Near = {0};														 // au, from the Earth to the star
		double UsualHot = -1e9, UsualCold = 1e9, WorldNow = 0, WorldUsualHot = 0, WorldUsualCold = 0, Most = 0, Brightest = 0, Tide = 0, Frozen = 0;
		double Hotter = -1, Colder = -1, Deep = -1, Sealed = -1, Scorched = -1, Dead = -1, DryIce = -1;
	};
	const FWarmHere* WarmHere() const; // null until it has been worked out
	mutable FWarmHere Warmed;
	void TellWarmth(TFunctionRef<void(FEvent)> Add, const FWarmHere& H) const;
	FString WarmthVerdict(const FWarmHere& H) const; // whether one can live here
	FString WarmthKilled(const FWarmHere& H) const;

	// ---- ImpactStillPage.cpp: an Earth that turns more and more slowly
	TSharedRef<SWidget> StillSettings();
	void ChangeStill(TFunctionRef<void(impact::Slowing&)> Change);
	FString StillExpectation() const;
	FString StillHeadline() const;
	FString StillVerdict() const;
	FString RushVerdict() const; // after a sudden stop
	void TellRush(TFunctionRef<void(FEvent)> Add) const;
	bool IsRush() const;
	void TellStill(TFunctionRef<void(FEvent)> Add) const;
	TSharedRef<SWidget> ShoreChart();
	TSharedRef<SWidget> StillPage();

	// ---- ImpactMoonPage.cpp: a Moon that comes closer
	TSharedRef<SWidget> MoonSettings();
	void ChangeMoon(TFunctionRef<void(impact::NearMoon&)> Change);
	FString MoonExpectation() const;
	FString MoonHeadline() const;
	FString MoonVerdict() const;
	void TellMoon(TFunctionRef<void(FEvent)> Add) const;
	TSharedRef<SWidget> TideChart();
	int32 TideLine = -1;	 // what somebody chose: 0 for the water here and 1 for the coast
	int32 Tide() const;		 // what is drawn: the coast by itself where it stays dry
	mutable TPair<uint32, int32> DryFor = {0, 0};
	TSharedRef<SWidget> MoonPage();
	double HidesAt() const; // when the Moon first hides all of the Sun here, or -1
	mutable TPair<uint32, FVector2D> HidesFor = {0, FVector2D(1e9)};
	mutable double HidesS = -1;

	// ---- ImpactCometPage.cpp: a comet in pieces
	TSharedRef<SWidget> CometSettings();
	void ChangeComet(TFunctionRef<void(FImpactComet::FPlan&)> Change);
	FString CometExpectation() const;
	FString CometHeadline() const;
	FString CometVerdict() const;
	TSharedRef<SWidget> PieceSteps(); // which one is shown, and the way to the others
	TSharedRef<SWidget> WorstPiece();
	TSharedRef<SWidget> CometFacts();

	// ---- ImpactWaiting.cpp: until everything is worked out
	TSharedRef<SWidget> WaitingScreen();
	TSharedRef<SWidget> KnownSoFar(); // while the rest is still being worked out
	void TickWaiting();
	bool IsSolemn() const; // people died of it, or were meant to
	bool IsGrave() const { return IsSolemn() || IsNuclear(); } // where jokes have no place
	TArray<FString> Remarks() const;
	TArray<FString> Said; // one after another
	TSharedPtr<class SImpactScroll> Sheet;
	TSharedPtr<SWidget> Waiting;
	FImpactReady::EState Was = FImpactReady::EState::Off;
	double GoneAt = -1;
	bool bFromList = false; // an event of the start screen, and not one with settings of the user's own
	void Begin(bool bList);
	TFunction<void()> RealAgain; // brings back the real event that the settings started from
	EKind RealKind = EKind::Asteroid;
	bool bRealBomb = false; // the settings of the bomb come from the list
	float Tallest = 0; // what the settings are expected to do has taken this many pixels
	void Real(TFunction<void()> Load);

	// ---- ImpactQuestions.cpp: what people ask about the place where they are
	TSharedRef<SWidget> Questions();
	TSharedRef<SWidget> Question(const FString& Ask, FWords Short, TSharedRef<SWidget> Answer, FName Tag, FTest Fits);
	TSharedRef<SWidget> Towns();
	FName OpenQuestion;
	FImpactFate Fate;
	enum class EThreat : uint8
	{
		Light,	 // the heat of a fireball
		Sky,	 // that of debris coming back
		Blast,
		Shaking,
		Rays,	 // of the first minute
		Roofs,	 // that fall in under ash or rock
		Buried,
		Wave,
		Flows,
	};
	struct FThreat
	{
		EThreat What;
		double Seconds, Share; // when it gets here, and how many it would kill if it were the only one
		double Reached = Share; // of those whom it reaches: light and heat get to nobody behind a wall
	};
	TArray<FThreat> Threats() const;
	FString ComesAs(EThreat What) const; // what to call it in a sentence
	TArray<FThreat> Perils; // the same, as of this frame
	void TickQuestions();
	void TickEnding(); // to the map once it has played out, where the colours are, and back when it starts again
	TOptional<double> EndedAtS; // by itself, and the view is still the one it was watched from
	TOptional<int32> WatchedFrom; // the view before the map came up by itself
	double LastSeconds = 0; // where the clock was
	bool bRanBefore = false;
	TSharedRef<SWidget> Killers();
	TSharedRef<SWidget> NoAdvice();
	static const TCHAR* OfficialAdvice(); // the address of it, for the language of the app
	TSharedRef<SWidget> YearsHere(); // how much colder they are, and what that does to the harvest
	TOptional<double> UninhabitableAfter(FString* Why = nullptr) const;
	TOptional<FVector2D> InAndOut() const;
	// The answers. Short is a word or two, for the line that has the question.
	FString TimeLeft(bool bShort) const;
	FString Indoors(bool bShort) const;
	FString CouldHappen(bool bShort) const;
	FString WaveComes(bool bShort) const;
	FString FalloutTime() const;
	FVector2D DeadlyFallout() const; // after how many seconds of it a stay outdoors kills some, and one in a basement. -1 for never
	mutable struct
	{
		FVector2D Dose = FVector2D(-1, -1); // when it starts to come down, and the dose of a year
		FVector2D Seconds = FVector2D(-1, -1);
	} Ashes; // found by trying, so not in every frame
	FString Drown() const;
	void GoAndSee(const FImpactFate::FTown& Town);
	void MoveTo(double Metres);

	// ---- ImpactResults.cpp
	TSharedRef<SWidget> ResultsScreen();
	TSharedRef<SWidget> PlacePage();
	TSharedRef<SWidget> EventList();
	TSharedRef<SWidget> SunChart(); // after an exploding star, year by year
	TSharedRef<SWidget> LightsChart(); // during a storm from the Sun, hour by hour
	TSharedRef<SWidget> ColdChart(bool bWorld, FName Tag); // after a volcano, year by year
	TSharedRef<SWidget> DoseTable();
	TSharedRef<SWidget> DeathToll(FTest Kind, const FString& Label, FWords Short, TFunction<TOptional<double>()> Killed, FWords Note);
	TSharedRef<SWidget> EnergyLine(TFunction<double()> Mt, FName Tag);
	bool IsDeadly(impact::Layer Of, double Value) const; // to anybody, by the limits that the maps have
	FString Headline() const;
	bool IsClosest() const;
	FString ClockSays() const;
	FString ClockSince() const;
	TSharedRef<SWidget> WorkList(); // what is still being worked out, with how far it has got. With the map's pictures, too
	TSharedRef<SWidget> WorkLine(); // the same in a single line that never changes its height, without the pictures
	FString Verdict() const; // whether people here live, with the number marked up
	TSharedRef<SWidget> VerdictWords(FName Tag);
	TSharedRef<SWidget> Fact(const FString& Label, FWords Value);
	struct FFirst
	{
		FTest Kind; // of event
		FString Label;
		FWords Value;
	};
	TArray<FFirst> Firsts; // what the loading screen says as well, as soon as it is known
	TSharedRef<SWidget> Early(FTest Kind, const FString& Label, FWords Value); // a fact that is one of those

	// ---- ImpactDamage.cpp
	TSharedRef<SWidget> DamagePage();
	static FString Tnt(double Mt); // so much of it, in words
	TSharedRef<SWidget> WorldPage();
	TSharedRef<SWidget> ColdPage(); // that of a volcano
	TSharedRef<SWidget> DarkPage();
	TSharedRef<SWidget> YearsPage(); // and of a nuclear war
	TSharedRef<SWidget> RingList();
	TSharedRef<SWidget> WarNotes();

	// ---- ImpactHistory.cpp
	TSharedRef<SWidget> RealPage(); // the event itself beside its simulation
	bool IsReal() const;
	bool IsGiant() const; // a bomb of more than 100 megatons
	bool IsForecast() const; // of something that has not happened yet
	FString RealPlace() const; // what to call the place of an event of the past
	FString RealAbout() const;

	// ---- ImpactColumn.cpp
	TSharedRef<SWidget> Column();
	TSharedRef<SWidget> ColourList();
	TSharedRef<SWidget> PeopleCount(); // on the map of the people
	TSharedRef<SWidget> ShowList();
	TSharedRef<SWidget> InsideList(); // of the cloud
	bool HasInside() const;			  // whether there is a cloud to look into
	TSharedRef<SWidget> Bar();
	bool bShowOpen = false, bInsideOpen = false; // one at a time
	TSharedRef<SWidget> MapButtons();
	TSharedRef<SWidget> Aftermath(); // what there is to look into, once it has all happened
	void ShowYou(double ReachM = 0); // on the map, with at least this much around it
	void ShowTarget();
	double Around() const; // how much of the ground there one would like to see

	// ---- ImpactStory.cpp: numbers worked out from the models, kept until something they depend on changes
	const TArray<FEvent>& Story() const; // everything that reaches the observer, in the order that it does
	void TellRock(TFunctionRef<void(FEvent)> Add) const;
	void TellSea(TFunctionRef<void(FEvent)> Add) const;
	void TellAttack(TFunctionRef<void(FEvent)> Add) const;
	void TellQuake(TFunctionRef<void(FEvent)> Add) const;
	void TellStar(TFunctionRef<void(FEvent)> Add) const;
	void TellVolcano(TFunctionRef<void(FEvent)> Add) const;
	void TellSolar(TFunctionRef<void(FEvent)> Add) const;
	double StoryStart() const; // on the clock of the scene, because the clock of the air starts at first contact
	const impact::SeaAt* WaveHere() const; // null when no wave comes near enough to care
	static bool IsSeaWorst(const impact::SeaAt& At); // whether it is what people there have to fear most, if little else kills them
	static double SeaRises(const impact::SeaAt& At); // when it gets dangerous there, in seconds from the start
	static double SeaComes(const impact::SeaAt& At);
	TOptional<double> DiesHere() const;
	double KilledByFallout() const;
	FString SeaVerdict(double Share) const; // where the wave is worse than all the rest, which kills this share. Or empty
	bool IsWaveToCome() const;
	mutable TArray<FEvent> Events;
	mutable uint64 StoryFrame = 0;

	struct FMost
	{
		double Value = 0, Seconds = 0, Where = 0;
	};
	static constexpr double TableM[] = {5e5, 1e6, 2.5e6, 5e6, 1e7, 1.5e7}; // see "On the far side" in Docs/PHYSICS.md
	struct FPlanetNumbers
	{
		std::shared_ptr<const impact::Air> Of;
		FMost AirK, HottestK, WindMps, HeatWm2;
		impact::Outlook Far[UE_ARRAY_COUNT(TableM)];
	};
	const FPlanetNumbers& Planet(const std::shared_ptr<const impact::Air>& Around) const;
	mutable FPlanetNumbers Numbers;

	const impact::Outlook& Here(const std::shared_ptr<const impact::Air>& Around) const;
	mutable std::shared_ptr<const impact::Air> HereOf;
	mutable double HereM = 0, HereRad = 0;
	mutable impact::Outlook HereIs;

	const impact::StrikeHere& HereAttacked() const;
	bool IsHit(const impact::Zone& Zone) const; // whether that reaches the observer
	mutable uint32 AttackedBy = 0;
	mutable FVector2D AttackedAt = FVector2D(1e9);
	mutable impact::StrikeHere Attacked;

	TSharedPtr<SWidget> Hand; // which turns the picture
	EScreen Screen = EScreen::Start;
	bool bBegun = false; // once there is a camera to point
	EPage Page = EPage::Place;
	int32 HomeChart = -1, WorldChart = 0, SunLine = 0, LightsLine = 0, WarmthLine = 0, ShoreLine = 0;
	TWeakObjectPtr<AImpactScene> Scene;
	FString Saved; // the folder with the numbers, or what went wrong
	bool bSaved = false, bPhoto = false; // the numbers, or the picture

	// Saves what the screen shows, without the lists and buttons that lie on it. In ImpactPhoto.cpp.
	void TakePicture();
	void TickPicture();
	TSharedRef<SWidget> PictureCaption();
	TSharedPtr<SWidget> PictureArea;
	int32 Posing = 0; // pictures until it is taken. Below zero while it is on its way
	double Posed = 0; // when it was asked for
	FDelegateHandle Taken;
	mutable FString PlaceName, TownName; // "Near Zurich" and "Zurich"
	mutable bool bPlaceNear = false;
	mutable FVector2D NamedAt = FVector2D(1e9);
};
