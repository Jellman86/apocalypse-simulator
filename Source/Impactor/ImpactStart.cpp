// The first screen: what should happen, or which event of the past to watch.
#include "ImpactPanel.h"

#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Simulation.h"
#include "ImpactScene.h"

#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"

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
		{"chelyabinsk", TEXT("2013"), TEXT("Chelyabinsk, Russia"), TEXT("A 20 m stone that broke windows in six cities")},
		{"tsar_bomba", TEXT("1961"), TEXT("Tsar Bomba, Novaya Zemlya"), TEXT("The largest bomb ever tested, 50 megatons")},
		{"castle_bravo", TEXT("1954"), TEXT("Castle Bravo, Bikini Atoll"), TEXT("A nuclear test whose fallout made islanders ill")},
		{"nagasaki", TEXT("1945"), TEXT("Nagasaki, Japan"), TEXT("The last nuclear bomb used in war")},
		{"hiroshima", TEXT("1945"), TEXT("Hiroshima, Japan"), TEXT("The first nuclear bomb used in war, 16 kilotons")},
		{"tunguska", TEXT("1908"), TEXT("Tunguska, Siberia"), TEXT("An asteroid that flattened 2,000 km² of forest")},
		{"barringer", TEXT("50,000 years ago"), TEXT("Meteor Crater, Arizona"), TEXT("A 40 m iron asteroid")},
		{"eltanin", TEXT("2.5 million years ago"), TEXT("Eltanin, off Cape Horn"), TEXT("The only asteroid known to have hit the deep sea")},
		{"ries", TEXT("15 million years ago"), TEXT("Ries, Germany"), TEXT("A town now stands in its crater")},
		{"chicxulub", TEXT("66 million years ago"), TEXT("Chicxulub, Mexico"), TEXT("The asteroid that ended the dinosaurs")},
	};
	static constexpr FListed Imagined[] = {
		{"2024yr4", TEXT("2032"), TEXT("Asteroid 2024 YR4, if it hit"), TEXT("It will miss, but for a while nobody could be sure")},
		{"giant", TEXT("Never"), TEXT("A 500 km asteroid"), TEXT("Big enough to scorch the whole planet")},
	};

	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words(Say(TEXT("Common Apocalypse Simulator")), 30, true));
	Put(Box, Words(Say(TEXT("Set off an asteroid impact or a nuclear explosion anywhere on Earth. See what it does, and whether you would live through it.")), 16, false, Soft), 6);
	Put(Box, Choice(Say(TEXT("An asteroid or comet")), Say(TEXT("From the size of a car to a small moon")), [this] { Take(EKind::Asteroid); }, "Start asteroid"), 20);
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
	Put(Box, Words(Say(TEXT("Or watch an imagined impact")), 17, true), 18);
	Put(Box, SNew(SBox), 10);
	List(Imagined);
	Put(Box, SNew(SBox), 20);
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1)[ Scrolling(Box) ]
		+ SVerticalBox::Slot().AutoHeight()[ Rule() ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 13, 0, 15)
		[ SNew(SHorizontalBox)
			// In its own words, for somebody who cannot read the rest.
			+ SHorizontalBox::Slot().AutoWidth()[ Link(Language().Name, [this] { Part = EPart::Languages; }, "Language") ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(20, 0, 0, 0)[ Link(Say(TEXT("About and credits")), [this] { Part = EPart::About; }, "About") ] ];
}

TSharedRef<SWidget> SImpactPanel::LanguageScreen()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Put(Box, Words(Say(TEXT("Language")), 24, true));
	Put(Box, SNew(SBox), 14);
	for (const FLanguage& L : Languages())
		Put(Box, Choice(L.Name, FString(), [this, Code = L.Code] { Tell(Code); }, FName(TEXT("Language ") + L.Code), [Code = L.Code] { return Language().Code == Code; }), 9);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Link(Say(TEXT("Back")), [this] { Part = EPart::Whole; }, "Language back") ], 18);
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

	Lead(Say(TEXT("Your privacy")));
	Put(Box, Words(Say(TEXT("Your place is kept on this device only. The satellite pictures come from the internet, from a company called EOX. Its server can see which areas you look at.")), 15, false, Soft), 6);
	Put(Box, ImpactUi::Tick([Text = Say(TEXT("Load satellite pictures"))] { return Text; }, [this] { if (Scene.IsValid()) Scene->ShowSatellite(!Scene->bSatellite); }, [this] { return Scene.IsValid() && Scene->bSatellite; }, "Load satellite"), 6);

	Lead(Say(TEXT("Maps and data")));
	// The licences ask for these, in the words of their owners.
	static constexpr TPair<const TCHAR*, const TCHAR*> Credits[] = {
		{TEXT("Satellite pictures"), TEXT("EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016), CC BY 4.0")},
		{TEXT("World map"), TEXT("NASA Blue Marble Next Generation, and Black Marble 2016 for the lights at night (Joshua Stevens, Miguel Román), from NASA Global Imagery Browse Services")},
		{TEXT("Towns"), TEXT("GeoNames, https://www.geonames.org, CC BY 4.0, shortened")},
		{TEXT("Population"), TEXT("GHS-POP R2023A, European Commission, Joint Research Centre. © European Union, CC BY 4.0, rounded")},
		{TEXT("Land and sea floor"), TEXT("ETOPO 2022, NOAA National Centers for Environmental Information")},
		{TEXT("Borders and coasts"), TEXT("Natural Earth")},
		{TEXT("Humidity"), TEXT("NCEP-NCAR Reanalysis 1, NOAA PSL, Boulder, Colorado, USA")},
		{TEXT("Typeface"), TEXT("Libre Franklin and Noto Sans, SIL Open Font License 1.1")},
	};
	for (const auto& [What, Whom] : Credits)
	{
		Put(Box, Words(Say(What), 14, true), 12);
		Put(Box, Words(FString(Whom), 13, false, Soft), 2);
	}
	Put(Box, Words(FString(TEXT("Common Apocalypse Simulator uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere. Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.")), 13, false, Soft), 20);
	Put(Box, SNew(SHorizontalBox) + SHorizontalBox::Slot().AutoWidth()[ Link(Say(TEXT("Back")), [this] { Part = EPart::Whole; }, "About back") ], 20);
	Put(Box, SNew(SBox), 20);
	return Scrolling(Box);
}
