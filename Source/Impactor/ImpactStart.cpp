// The first screen: what should happen, or which event of the past to watch.
#include "ImpactEars.h"
#include "ImpactLog.h"
#include "ImpactPace.h"
#include "ImpactPanel.h"

#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Quake.h"
#include "ImpactCore/Simulation.h"
#include "ImpactCore/SolarStorm.h"
#include "ImpactCore/Star.h"
#include "ImpactCore/StarPass.h"
#include "ImpactCore/Volcano.h"
#include "ImpactScene.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

TSharedRef<SWidget> SImpactPanel::StartScreen()
{
	struct FListed
	{
		const char* Id; // of the preset
		const TCHAR *When, *Name, *About;
	};
	static constexpr FListed Happened[] = {
		{"may2024", TEXT("2024"), TEXT("The lights of May 2024"), TEXT("The strongest storm from the Sun in twenty years")},
		{"turkey2023", TEXT("2023"), TEXT("Turkey and Syria"), TEXT("A 300 km fault broke, killing over 50,000")},
		{"burst2022", TEXT("2022"), TEXT("The brightest gamma-ray burst"), TEXT("From 2 billion light years away, and still it stirred the upper air")},
		{"nepal2015", TEXT("2015"), TEXT("Nepal"), TEXT("It lifted the hills around Kathmandu by a metre")},
		{"chelyabinsk", TEXT("2013"), TEXT("Chelyabinsk, Russia"), TEXT("A 20 m stone that broke windows in six cities")},
		{"tohoku2011", TEXT("2011"), TEXT("Japan"), TEXT("Magnitude 9.1 under the sea, then a tsunami")},
		{"haiti2010", TEXT("2010"), TEXT("Haiti"), TEXT("One of the deadliest ever, though not one of the strongest")},
		{"sumatra2004", TEXT("2004"), TEXT("Indian Ocean"), TEXT("Its tsunami killed people all around the Indian Ocean")},
		{"flare2004", TEXT("2004"), TEXT("The flare of a dead star"), TEXT("The strongest flash ever to reach us from outside the solar system")},
		{"pinatubo", TEXT("1991"), TEXT("Pinatubo, Philippines"), TEXT("A volcano that made the whole world colder for two years")},
		{"quebec1989", TEXT("1989"), TEXT("The Quebec blackout"), TEXT("A storm from the Sun left six million people without power")},
		{"alaska1964", TEXT("1964"), TEXT("Alaska"), TEXT("The strongest in North America, magnitude 9.2")},
		{"tsar_bomba", TEXT("1961"), TEXT("Tsar Bomba, Novaya Zemlya"), TEXT("The largest bomb ever tested, 50 megatons")},
		{"valdivia1960", TEXT("1960"), TEXT("Chile"), TEXT("The strongest ever measured, magnitude 9.5")},
		{"castle_bravo", TEXT("1954"), TEXT("Castle Bravo, Bikini Atoll"), TEXT("A nuclear test whose fallout made islanders ill")},
		{"nagasaki", TEXT("1945"), TEXT("Nagasaki, Japan"), TEXT("The last nuclear bomb used in war")},
		{"hiroshima", TEXT("1945"), TEXT("Hiroshima, Japan"), TEXT("The first nuclear bomb used in war, 16 kilotons")},
		{"tunguska", TEXT("1908"), TEXT("Tunguska, Siberia"), TEXT("An asteroid that flattened 2,000 km² of forest")},
		{"sanfrancisco1906", TEXT("1906"), TEXT("San Francisco"), TEXT("470 km of the San Andreas Fault broke in one go")},
		{"carrington", TEXT("1859"), TEXT("The Carrington storm"), TEXT("The most famous storm from the Sun, and one of the strongest")},
		{"tambora", TEXT("1815"), TEXT("Tambora, Indonesia"), TEXT("The next year is remembered as the year without a summer")},
		{"barringer", TEXT("50,000 years ago"), TEXT("Meteor Crater, Arizona"), TEXT("A 40 m iron asteroid")},
		{"toba", TEXT("74,000 years ago"), TEXT("Toba, Indonesia"), TEXT("The largest volcanic eruption of the last two million years")},
		{"eltanin", TEXT("2.5 million years ago"), TEXT("Eltanin, off Cape Horn"), TEXT("The only asteroid known to have hit the deep ocean")},
		{"ries", TEXT("15 million years ago"), TEXT("Ries, Germany"), TEXT("A town now stands in its crater")},
		{"chicxulub", TEXT("66 million years ago"), TEXT("Chicxulub, Mexico"), TEXT("The asteroid that ended the dinosaurs")},
	};
	static constexpr FListed Imagined[] = {
		{"cascadia", TEXT("Any day"), TEXT("The next big one, Pacific Northwest"), TEXT("Magnitude 9, as in the year 1700")},
		{"shakeout", TEXT("Any day"), TEXT("The next big one, California"), TEXT("The southern San Andreas Fault, magnitude 7.8")},
		{"nankai", TEXT("Any day"), TEXT("The next big one, Japan"), TEXT("The worst case the Japanese government plans for")},
		{"miss2012", TEXT("2012"), TEXT("The solar storm that missed us"), TEXT("It crossed our path nine days too late")},
		{"2024yr4", TEXT("2032"), TEXT("Asteroid 2024 YR4, if it hit"), TEXT("It will miss, but for a while nobody could be sure")},
		{"wr104", TEXT("One day, perhaps"), TEXT("WR 104 points at us"), TEXT("A gamma-ray burst that strips a third of the ozone layer")},
		{"yellowstone", TEXT("One day, perhaps"), TEXT("Yellowstone erupts again"), TEXT("As large as 640,000 years ago, with ash over most of North America")},
		{"betelgeuse", TEXT("One day"), TEXT("Betelgeuse explodes"), TEXT("The star in Orion's shoulder. You could see it by day")},
		{"levy", TEXT("Hardly ever"), TEXT("Shoemaker-Levy 9 hits the Earth"), TEXT("Twenty hits in five and a half days, as on Jupiter in 1994")},
		{"swarm", TEXT("Hardly ever"), TEXT("A comet breaks up on its way"), TEXT("Thirteen hits within minutes, from Newfoundland to the Indian Ocean")},
		{"dark", TEXT("Hardly ever"), TEXT("Alone in the dark"), TEXT("A passing star throws the Earth out of the solar system")},
		{"taken", TEXT("Hardly ever"), TEXT("A new sun"), TEXT("A passing star takes the Earth along")},
		{"oval", TEXT("Hardly ever"), TEXT("Years of extremes"), TEXT("A passing star leaves the Earth on an oval orbit")},
		{"furnace", TEXT("Hardly ever"), TEXT("Too close to the Sun"), TEXT("A passing star pushes the Earth inwards")},
		{"moon", TEXT("Hardly ever"), TEXT("The Moon falls"), TEXT("Two years after a star has passed")},
		{"planet", TEXT("Hardly ever"), TEXT("A lost planet"), TEXT("Ten times as heavy as Jupiter, dark, and closer to the Sun than Venus")},
		{"slow", TEXT("Never"), TEXT("A day of 30 hours"), TEXT("The sea moves, and a billion people have to move too")},
		{"still", TEXT("Never"), TEXT("The Earth stands still"), TEXT("The sea runs to the poles and leaves the tropics dry")},
		{"sudden", TEXT("Never"), TEXT("The Earth stops at once"), TEXT("Within hours the sea runs over most of the land")},
		{"quarter", TEXT("Never"), TEXT("The Moon at a quarter of the distance"), TEXT("It pulls at the sea fifty times as hard")},
		{"hangs", TEXT("Never"), TEXT("The Moon hangs still"), TEXT("Always over the same place, with the sea piled up below it")},
		{"near", TEXT("Never"), TEXT("The Moon as near as it can be"), TEXT("Any nearer and the Earth would pull it to pieces")},
		{"brighter", TEXT("In a billion years"), TEXT("A brighter Sun"), TEXT("A tenth more light, the most the sea can take")},
		{"dimmer", TEXT("Never"), TEXT("A tenth less sunlight"), TEXT("Enough to freeze the whole sea")},
		{"sunout", TEXT("Never"), TEXT("The Sun goes out"), TEXT("It gets dark at once, and then colder every day")},
		{"giant", TEXT("Never"), TEXT("A 500 km asteroid"), TEXT("Big enough to scorch the whole planet")},
	};

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words(Say(TEXT("Common Apocalypse Simulator")), 30, true));
	Put(Box, Words(Say(TEXT("Set off an asteroid impact, an earthquake, a volcano or a nuclear explosion anywhere on Earth. Blow up a star, send one through the solar system, put out the Sun, stop the Earth from turning, or pull the Moon closer. See what it does, and whether you would live through it.")), 16, false, Soft), 6);
	Put(Box, Choice(Say(TEXT("An asteroid or comet")), Say(TEXT("From the size of a car to a small moon")), [this] { Take(EKind::Asteroid); }, "Start asteroid"), 20);
	Put(Box, Choice(Say(TEXT("A comet in pieces")), Say(TEXT("One hit after another, all around the Earth")), [this] { Take(EKind::Comet); }, "Start comet"), 9);
	Put(Box, Choice(Say(TEXT("An earthquake")), Say(TEXT("With a tsunami, if it moves the sea floor")), [this] { Take(EKind::Quake); }, "Start quake"), 9);
	Put(Box, Choice(Say(TEXT("A volcano")), Say(TEXT("Ash over whole countries, and years of cold")), [this] { Take(EKind::Volcano); }, "Start volcano"), 9);
	Put(Box, Choice(Say(TEXT("An exploding star")), Say(TEXT("What its rays do to the ozone layer, and to you")), [this] { Take(EKind::Star); }, "Start star"), 9);
	Put(Box, Choice(Say(TEXT("A storm from the Sun")), Say(TEXT("Northern lights far to the south, and power cuts")), [this] { Take(EKind::Solar); }, "Start solar"), 9);
	Put(Box, Choice(Say(TEXT("A passing star")), Say(TEXT("It can pull the Earth away from the Sun")), [this] { Take(EKind::Pass); }, "Start pass"), 9);
	Put(Box, Choice(Say(TEXT("The Earth stops turning")), Say(TEXT("The days grow longer, and the sea runs to the poles")), [this] { Take(EKind::Still); }, "Start still"), 9);
	Put(Box, Choice(Say(TEXT("The Sun goes out")), Say(TEXT("Or fades by a tenth, which is enough to freeze the sea")), [this] { Take(EKind::Sunlight); }, "Start sunlight"), 9);
	Put(Box, Choice(Say(TEXT("The Moon comes closer")), Say(TEXT("Tides that run over whole countries")), [this] { Take(EKind::Moon); }, "Start moon"), 9);
	Put(Box, Choice(Say(TEXT("A nuclear weapon")), Say(TEXT("One bomb, or hundreds")), [this] { Take(EKind::Weapon); }, "Start weapon"), 9);
	Put(Box, Choice(Say(TEXT("A nuclear war")), Say(TEXT("Cold War exercises, plans and studies")), [this] { Take(EKind::War); }, "Start war"), 9);

	const auto List = [&](TConstArrayView<FListed> All) {
		for (const FListed& One : All)
		{
			FAct Go;
			for (const Preset& P : presets())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const NuclearPreset& P : nuclearPresets())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const FamousQuake& P : famousQuakes())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const FamousStar& P : famousStars())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const FamousSolarStorm& P : famousSolarStorms())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const ImaginedPass& P : imaginedPasses())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const ImaginedSun& P : imaginedSuns())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const ImaginedMoon& P : imaginedMoons())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const ImaginedComet& P : imaginedComets())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const ImaginedStop& P : imaginedStops())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			for (const FamousEruption& P : famousEruptions())
				if (!FCStringAnsi::Strcmp(P.id, One.Id))
					Go = [this, &P] { Watch(P); };
			check(Go);
			Put(Box, Rule());
			Put(Box, SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(0, 9)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(FName(One.Id))
				.OnClicked_Lambda([Go] { Go(); return FReply::Handled(); })
				[ SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(104).Padding(FMargin(0, 0, 10, 0))[ Words(Say(One.When), 15, false, Soft) ] ]
					+ SHorizontalBox::Slot()
					[ SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()[ Words(Say(One.Name), 15, true) ]
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[ Words(Say(One.About), 14, false, Soft) ] ] ]);
		}
	};
	Put(Box, Words(Say(TEXT("Or watch a real event")), 17, true), 24);
	Put(Box, SNew(SBox), 10);
	List(Happened);
	Put(Box, Words(Say(TEXT("Or one that has not happened")), 17, true), 18);
	Put(Box, SNew(SBox), 10);
	List(Imagined);
	Put(Box, SNew(SBox), 20);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1)[ Scrolling(Box) ]
		+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 13, 0, 15)
		[ SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(20, 7))
			// In its own words, for somebody who cannot read the rest.
			+ SWrapBox::Slot()[ Small(Language().Name, [this] { Part = EPart::Languages; }, "Language") ]
			+ SWrapBox::Slot()[ Small(Say(TEXT("Settings")), [this] { Part = EPart::Picture; }, "Picture") ]
			+ SWrapBox::Slot()[ Small(Say(TEXT("About and credits")), [this] { Part = EPart::About; }, "About") ] ];
}

TSharedRef<SWidget> SImpactPanel::LanguageScreen()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words(Say(TEXT("Language")), 24, true));
	Put(Box, SNew(SBox), 14);
	for (const FLanguage& L : Languages())
		Put(Box, Choice(L.Name, FString(), [this, Code = L.Code] { Tell(Code); }, FName(TEXT("Language ") + L.Code), [Code = L.Code] { return Language().Code == Code; }), 9);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Back")), [this] { Part = EPart::Whole; }, "Language back") ], 18);
	return Scrolling(Box);
}

// How finely to draw. Most people never need this.
TSharedRef<SWidget> SImpactPanel::PictureScreen()
{
	using EWish = FImpactPace::EWish;
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Offer = [&](const FString& Name, const FString& About, EWish Wish, FName Tag) {
		Put(Box, Choice(Name, About, [Wish] { FImpactPace::Choose(Wish); }, Tag, [Wish] { return FImpactPace::Wish() == Wish; }), 9);
	};
	Put(Box, Words(Say(TEXT("Settings")), 24, true));
	Put(Box, Words(Say(TEXT("Picture")), 17, true), 24);
	Put(Box, Words(Say(TEXT("How finely the pictures are drawn. The numbers stay the same.")), 15, false, Soft), 6);
	Put(Box, SNew(SBox), 10);
	Offer(Say(TEXT("Automatic")), Say(TEXT("As fine as this device can draw without stuttering")), EWish::Automatic, "Picture automatic");
	Offer(Say(TEXT("Save power")), Say(TEXT("Coarser, so that the battery lasts longer")), EWish::Light, "Picture light");
	Offer(Say(TEXT("Finest")), Say(TEXT("Everything in full, even if it stutters")), EWish::Fine, "Picture fine");
	Put(Box, Words(Say(TEXT("Sound")), 17, true), 24);
	Put(Box, Words(Say(TEXT("When you look from your place, you hear what would reach you there: blasts, wind, shaking and falling stones. In reality all of it would be far louder.")), 15, false, Soft), 6);
	Put(Box, ImpactUi::Tick([Text = Say(TEXT("Play sound"))] { return Text; }, [] { UImpactEars::Want(!UImpactEars::IsWanted()); }, [] { return UImpactEars::IsWanted(); }, "Play sound"), 10);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Back")), [this] { Part = EPart::Whole; }, "Picture back") ], 18);
	return Scrolling(Box);
}

TSharedRef<SWidget> SImpactPanel::AboutScreen()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Lead = [&](const FString& Text) { Put(Box, Words(Text, 17, true), 24); };
	const auto Open = [&](const FString& Text, const TCHAR* Address, FName Tag) {
		Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Link(Text, [Address] { FPlatformProcess::LaunchURL(Address, nullptr, nullptr); }, Tag) ], 8);
	};
	Put(Box, Words(Say(TEXT("About")), 24, true));
	Put(Box, Words(Say(TEXT("The numbers come from published research and from simulations that run on your own device. They are estimates. A real event could easily be half or twice as bad, and a few of the numbers can be much further off.")), 15, false, Soft), 10);
	Open(Say(TEXT("How it compares with real events")), TEXT("https://github.com/Jellman86/common-apocalypse-simulator/blob/main/Docs/EVIDENCE.md"), "About evidence");
	Open(Say(TEXT("How it works")), TEXT("https://github.com/Jellman86/common-apocalypse-simulator"), "About source");

#if !PLATFORM_IOS // where nobody can look into the folder
	Lead(Say(TEXT("If something goes wrong")));
	Put(Box, Words(Say(TEXT("The app keeps a log of how fast it runs and what it is working on. It stays on this device, and it does not say where you are.")), 15, false, Soft), 6);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Link(Say(TEXT("Show the log")), [] { FPlatformProcess::ExploreFolder(*FImpactLog::Folder()); }, "Show log") ], 8);
#endif

	Lead(Say(TEXT("Your privacy")));
	Put(Box, Words(Say(TEXT("Your place is kept on this device only. The satellite pictures come from the internet, from a company called EOX, and the streets and buildings around your place from a project called OpenFreeMap. Their servers can see which areas you look at.")), 15, false, Soft), 6);
	Put(Box, ImpactUi::Tick([Text = Say(TEXT("Load satellite pictures and streets"))] { return Text; }, [this] { if (Scene.IsValid()) Scene->ShowSatellite(!Scene->bSatellite); }, [this] { return Scene.IsValid() && Scene->bSatellite; }, "Load satellite"), 6);

	Open(Say(TEXT("More about your privacy")), TEXT("https://github.com/Jellman86/common-apocalypse-simulator/blob/main/Docs/PRIVACY.md"), "About privacy");

	Lead(Say(TEXT("Maps and data")));
	// The licences ask for these, in the words of their owners.
	static constexpr TPair<const TCHAR*, const TCHAR*> Credits[] = {
		{TEXT("Satellite pictures"), TEXT("EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016), CC BY 4.0")},
		{TEXT("Streets and buildings"), TEXT("OpenFreeMap, https://openfreemap.org © OpenMapTiles. Data from OpenStreetMap, https://www.openstreetmap.org/copyright, ODbL")},
		{TEXT("World map"), TEXT("NASA Blue Marble Next Generation, and Black Marble 2016 for the lights at night (Joshua Stevens, Miguel Román), from NASA Global Imagery Browse Services")},
		{TEXT("Towns"), TEXT("GeoNames, https://www.geonames.org, CC BY 4.0, shortened")},
		{TEXT("Names of countries"), TEXT("Unicode CLDR, © Unicode, Inc., Unicode License v3")},
		{TEXT("Population"), TEXT("GHS-POP R2023A, European Commission, Joint Research Centre. © European Union, CC BY 4.0, rounded")},
		{TEXT("Land and sea floor"), TEXT("ETOPO 2022, NOAA National Centers for Environmental Information")},
		{TEXT("Borders and coasts"), TEXT("Natural Earth, https://www.naturalearthdata.com, and for the names of the seas")},
		{TEXT("Earthquakes"), TEXT("Slab2 (Hayes et al. 2018) for the shapes of the plates and PAGER for how often shaking kills, US Geological Survey")},
		{TEXT("Edges of the plates"), TEXT("Bird 2003, by way of Hugo Ahlenius, Nordpil, https://github.com/fraxen/tectonicplates, Open Data Commons Attribution License 1.0")},
		{TEXT("Ozone layer"), TEXT("After exploding stars: read from Fig. 6 of Thomas et al. 2005, Astrophysical Journal 634, 509")},
		{TEXT("Volcanoes"), TEXT("FlowDat for the reach of ash flows, US Geological Survey")},
		{TEXT("Storms from the Sun"), TEXT("International Geomagnetic Reference Field, 14th generation, IAGA. Radio blackouts after D-RAP, NOAA Space Weather Prediction Center")},
		{TEXT("Planets"), TEXT("Horizons system, NASA Jet Propulsion Laboratory")},
		{TEXT("Moon"), TEXT("CGI Moon Kit, NASA's Scientific Visualization Studio")},
		{TEXT("Cold after a nuclear war"), TEXT("Xia et al. 2022, Nature Food 3, 586, CC BY 4.0")},
		{TEXT("Humidity and winds"), TEXT("NCEP-NCAR Reanalysis 1, NOAA PSL, Boulder, Colorado, USA")},
		{TEXT("Typeface"), TEXT("Libre Franklin, Noto Sans and STIX Two, SIL Open Font License 1.1")},
	};
	for (const auto& [What, Whom] : Credits)
	{
		Put(Box, Words(Say(What), 14, true), 12);
		Put(Box, Words(FString(Whom), 13, false, Soft), 2);
	}
	Put(Box, Words(FString(TEXT("Common Apocalypse Simulator uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.")), 13, false, Soft), 20);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Back")), [this] { Part = EPart::Whole; }, "About back") ], 20);
	Put(Box, SNew(SBox), 20);
	return Scrolling(Box);
}
