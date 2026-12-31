// Beside the results: what to colour the map by and what else to show, and the timeline underneath.
#include "ImpactPanel.h"

#include "ImpactCloud.h"
#include "ImpactEars.h"
#include "ImpactMap.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactOverlay.h"
#include "ImpactScene.h"

#include "Rendering/DrawElements.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SOverlay.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
// As long as the scale goes from its first stop to its last, because the colours do not change beyond that.
double KeyLength(const LayerScale& Of) { return (Of.stops.size() - 1.0) / Of.stops.size(); }
double KeyLength(Layer Of) { return KeyLength(scale(Of)); }

// One to choose: a square of colours, its name, and more about it while it is chosen.
void Choice(const TSharedRef<SVerticalBox>& Box, FWords Name, FName Tag, TSharedRef<SWidget> Square, FTest Shown, FTest Happens, FTest Chosen, FAct Pick, TSharedRef<SWidget> More)
{
	Put(Box, When(MoveTemp(Shown), SNew(SBorder).Padding(0).BorderImage(&FLook::Get().White).BorderBackgroundColor_Lambda([Chosen] { return FSlateColor(Chosen() ? Well : Dark); })
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[ SNew(SButton).ButtonStyle(&FLook::Get().Row).IsFocusable(false).ContentPadding(FMargin(14, 6)).HAlign(HAlign_Fill).Cursor(EMouseCursor::Hand).Tag(Tag)
				.IsEnabled_Lambda([Happens] { return Happens(); })
				.OnClicked_Lambda([Pick] { Pick(); return FReply::Handled(); })
				[ SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[ Square ]
					+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ SNew(STextBlock).Text_Lambda([Name] { return FText::FromString(Name()); }).Font_Lambda([Chosen] { return Font(15, Chosen()); }).ColorAndOpacity_Lambda([Happens] { return FSlateColor(Happens() ? Ink : Hex(0x72726e)); }) ] ] ]
			+ SVerticalBox::Slot().AutoHeight().Padding(14, 0, 14, 0)[ When(Chosen, More) ] ]));
}
} // namespace

bool SImpactPanel::HasSky() const { return Rig() && Rig()->IsHome() && Scene.IsValid() && Scene->HasHours(); }

TSharedRef<SWidget> SImpactPanel::Column()
{
	const auto OnMap = [this] { return Rig() && Rig()->IsMap(); };
	return SNew(SBox).WidthOverride_Lambda([this, OnMap] { return HasSky() ? FOptionalSize(SkyWidth) : OnMap() || bShowOpen || (bInsideOpen && HasInside()) ? FOptionalSize(ColumnWidth) : FOptionalSize(); }).Visibility_Lambda([this] { return Screen == EScreen::Results ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SPane).BorderImage(&FLook::Get().Panel).Padding(FMargin(0, 14, 0, 10)).Visibility_Lambda([this] { return Rig() && Rig()->IsOrbits() ? EVisibility::Collapsed : EVisibility::Visible; })
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ When(OnMap, ColourList()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(14, 0, 14, 16)[ When([this] { return HasSky(); }, SkySettings(true)) ]
				+ SVerticalBox::Slot().AutoHeight()[ When([this] { return HasInside(); }, InsideList()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(14, 2, 14, 0)[ When([this] { return Rig() && !Rig()->IsOrbits(); }, ShowList()) ] ] ];
}

bool SImpactPanel::HasInside() const { return Rig() && Rig()->GetView() == AImpactPawn::EView::CloseUp && Scene.IsValid() && Scene->bShowMushroom && (Scene->HasCloud() || (IsVolcano() && Scene->GetCloud()->IsReady())); }

TSharedRef<SWidget> SImpactPanel::InsideList()
{
	const auto Of = [this] { return Scene.IsValid() ? Scene->GetCloud() : nullptr; };
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Choice(Box, [] { return Say(TEXT("As it looks")); }, "Inside nothing", SNew(SBox).WidthOverride(18).HeightOverride(18)[ SNew(SBorder).BorderImage(&FLook::Get().Edge) ], [] { return true; }, [] { return true; },
		[Of] { return Of() && !Of()->Chosen; }, [Of] { if (Of()) Of()->Chosen.Reset(); }, SNew(SBox));
	for (const Inside What : {Inside::Heat, Inside::Rise, Inside::Swirl, Inside::Dust, Inside::Drops, Inside::Brown})
	{
		const auto Colour = [What](double X) { return UImpactCloud::Colour(What, X * KeyLength(scale(What))); };
		const auto Has = [Of, What] { return Of() && Of()->Has(What); };
		const auto Chosen = [Of, What] { return Of() && Of()->Chosen == What; };
		const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
		Put(More, SNew(SKey).Colour(Colour)
			.Numbers([What] {
				TArray<TPair<double, FString>> Out;
				const std::vector<double>& Stops = scale(What).stops;
				for (size_t i = 0; i < Stops.size(); ++i)
					Out.Emplace(static_cast<double>(i) / (Stops.size() - 1), Stop(What, Stops[i]));
				return Out;
			})
			.Pointer([this, What, Chosen]() -> TOptional<double> {
				const TOptional<UImpactCloud::FReading> Found = Chosen() && Controller() ? Controller()->InsideUnderCursor() : TOptional<UImpactCloud::FReading>();
				return Found ? FMath::Clamp(scale(What).place(Found->Is.of(What)) / KeyLength(scale(What)), 0.0, 1.0) : TOptional<double>();
			}), 2);
		Put(More, Words([this, What, Of] { return About(What) + (What == Inside::Rise && Of() && Of()->GetFilm() && !isFlowing(*Of()->GetFilm(), Scene->SinceCloud()) ? TEXT(" ") + Say(TEXT("By now the cloud is as high as it gets. The app only follows how it spreads, so no wind is shown.")) : FString()); }, 14, false, Soft), 6);
		Put(More, SNew(SBox).HeightOverride(12));
		Choice(Box, [What] { return NameOf(What); }, FName(FString(TEXT("Inside ")) + scale(What).id), Swatch(Colour, Has), [Of, Has] { return !Of() || !Of()->IsReady() || Has(); }, Has, Chosen, [Of, What] { if (Of()) Of()->Chosen = What; }, More);
	}
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(14, 0, 14, 8)[ Small([this] { return bInsideOpen ? Say(TEXT("Hide this list")) : Say(TEXT("Look inside the cloud")); }, [this] { bInsideOpen = !bInsideOpen, bShowOpen = false; }, "Look inside", 14) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)[ When([this] { return bInsideOpen; }, Box) ];
}

// How many have been killed and hurt so far, in the colours that the map has for them, and where.
TSharedRef<SWidget> SImpactPanel::PeopleCount()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Folk = [this]() -> const FImpactFolk* { return Scene.IsValid() ? &Scene->GetOverlay()->GetFolk() : nullptr; };
	const auto Course = [this, Folk]() -> const impact::Course* { return Folk() ? Folk()->Course(*Scene) : nullptr; };
	const auto Clock = [this] { return FImpactFolk::Clock(*Scene, Scene->GetOverlay()->bNow && FImpactFolk::Knows(*Scene)); };
	// The count for the Damage page is the same by another way, and two pages that differ by one in a hundred would only be puzzling.
	const auto Exact = [this, Course] {
		const TOptional<double> All = Scene->KilledByAny();
		return All && *All > 0 && Course()->killed() > 0 ? *All / Course()->killed() : 1.0;
	};
	const auto Killed = [Course, Clock, Exact] { return Course() ? Course()->killedBy(Clock()) * Exact() : 0; };
	const auto Hurt = [this, Course, Clock] {
		const double All = IsNuclear() && Scene->KilledByAny() ? Scene->Attack().Reach()->Toll.injured : 0; // the same again
		return Course() ? Course()->hurtBy(Clock()) * (All > 0 && Course()->hurt() > 0 ? All / Course()->hurt() : 1) : 0;
	};
	const auto Written = [](double N) { return N < 0.5 ? FString(TEXT("0")) : Bare(TwoFigures(N)); };
	const auto Row = [&Box](FLinearColor Colour, const FString& Name, FName Tag, FWords Number, FTest Shown) {
		Put(Box, When(MoveTemp(Shown), SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[ SNew(SBox).WidthOverride(12).HeightOverride(12)[ SNew(SBorder).BorderImage(&FLook::Get().White).BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(static_cast<uint8>(255 * Colour.R), static_cast<uint8>(255 * Colour.G), static_cast<uint8>(255 * Colour.B)))) ] ]
			+ SHorizontalBox::Slot().VAlign(VAlign_Center)[ Words(Name, 15) ]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ SNew(STextBlock).Tag(Tag).Font(Font(16, true)).ColorAndOpacity(Ink).Text_Lambda([Number] { return FText::FromString(Number()); }) ]), 3);
	};
	const FTest Counted = [Course] { return Course() != nullptr; };
	Row(FImpactFolk::Killed(0.8), Say(TEXT("Killed")), "People killed", [Killed, Written, Counted] { return Counted() ? Written(Killed()) : FString(); }, Counted);
	Row(FImpactFolk::Hurt(0.8), Say(TEXT("Hurt")), "People hurt", [Hurt, Written, Counted] { return Counted() ? Written(Hurt()) : FString(); }, [Course] { return Course() && Course()->hurt() > 0; });
	Row(FImpactFolk::Alive(0.9), Say(TEXT("Alive")), "People alive", [Killed, Counted] {
		const std::shared_ptr<const impact::People> All = FImpactPlaces::People();
		return All && Counted() ? Bare(FMath::Max(0.0, All->total() - Killed())) : FString();
	}, Counted);
	Put(Box, When([Course] { return Course() && Course()->killed() >= 0.5; }, Words(Say(TEXT("Where 1 person in 10 is killed, 1 dot in 10 is red.")), 14, false, Soft)), 6);
	Put(Box, Words([this, Counted] { return !Scene.IsValid() || Counted() ? FString() : FImpactFolk::Knows(*Scene) ? Say(TEXT("counting…")) : Say(TEXT("The app does not work out where people die in this event.")); }, 14, false, Soft));

	// By country, once there is anybody to mourn there. They stay in the order of the end, so that the lines do not jump about.
	const auto Land = [this, Folk](int32 i) -> const FImpactFolk::FLand* {
		const TArray<FImpactFolk::FLand>* All = Folk() ? Folk()->Lands(*Scene) : nullptr;
		return All && All->IsValidIndex(i) && (*All)[i].Killed >= 0.5 ? &(*All)[i] : nullptr;
	};
	Put(Box, When([Land] { return Land(0) != nullptr; }, Words(Say(TEXT("Killed in the end, by country")), 14, false, Soft)), 10);
	for (int32 i = 0; i < 5; ++i)
		Put(Box, When([Land, i] { return Land(i) != nullptr; }, SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)[ Words([Land, i] { return Land(i) ? CountryOf(Land(i)->Name) : FString(); }, 14) ]
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(Ink).Text_Lambda([Land, i, Exact, Written] { return FText::FromString(Land(i) ? Written(Land(i)->Killed * Exact()) : FString()); }) ]), 2);
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ColourList()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(14, 0, 14, 8)[ Words(Say(TEXT("Colour the map by")), 15, true) ];
	const auto Over = [this] { return Scene.IsValid() ? Scene->GetOverlay() : nullptr; };
	const auto Add = [&](FWords Name, FName Tag, TSharedRef<SWidget> Square, FTest Shown, FTest Happens, FTest Chosen, FAct Pick, TSharedRef<SWidget> More) { Choice(Box, Name, Tag, Square, MoveTemp(Shown), Happens, Chosen, Pick, More); };
	const auto Always = [] { return true; };
	const auto Plain = [this, Over](bool bRings) { return [this, Over, bRings] { return Over() && !Over()->Chosen && Scene->bShowRings == bRings; }; };
	const auto PickPlain = [this, Over](bool bRings) { return [this, Over, bRings] { if (Over()) Over()->Chosen.Reset(), Scene->bShowRings = bRings; }; };

	Add([] { return Say(TEXT("Damage rings")); }, "Colour rings", Swatch([](double X) {
		constexpr ZoneKind Kinds[] = {ZoneKind::Heat, ZoneKind::Blast, ZoneKind::Shaking};
		return RingColour(Kinds[FMath::Clamp(static_cast<int32>(X * 3), 0, 2)]);
	}), [this] { return !IsStar() && !IsSolar() && !IsEverywhere(); }, Always, Plain(true), PickPlain(true), SNew(SBox).Padding(FMargin(0, 0, 0, 10))[ Words(Say(TEXT("How far each kind of harm reaches. The Damage page has the full list.")), 14, false, Soft) ]);

	for (const Layer L : {Layer::People, Layer::Pressure, Layer::Wind, Layer::Warming, Layer::SkyHeat, Layer::Flash, Layer::Shaking, Layer::Moved, Layer::Debris, Layer::Tsunami, Layer::Radiation, Layer::Fallout, Layer::Sunburn, Layer::Ozone, Layer::Ash, Layer::Cooling, Layer::Lights, Layer::Power, Layer::Radio, Layer::Celsius, Layer::Change, Layer::Level, Layer::Flood, Layer::Height, Layer::Breath, Layer::Death, Layer::Arrival})
	{
		const auto Happens = [this, L] { return Scene.IsValid() && UImpactOverlay::Happens(*Scene, L); };
		const auto HasNow = [this, L] { return Scene.IsValid() && UImpactOverlay::HasNow(*Scene, L); };
		const auto Colour = [L](double X) { return UImpactOverlay::Colour(L, X * KeyLength(L)); };
		const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
		Put(More, SNew(SKey).Colour(Colour)
			.Numbers([this, L] {
				TArray<TPair<double, FString>> Out;
				const std::vector<double>& Stops = (Scene.IsValid() ? Scene->ScaleOf(L) : scale(L)).stops;
				for (size_t i = 0; i < Stops.size(); ++i)
					Out.Emplace(static_cast<double>(i) / (Stops.size() - 1), Stop(L, Stops[i]));
				return Out;
			})
			.Pointer([this, L, Over]() -> TOptional<double> {
				double Latitude, Longitude;
				if (!Over() || Over()->Chosen != L || !Controller() || !Controller()->PlaceUnderCursor(Latitude, Longitude))
					return {};
				const double At = Over()->PlaceAt(*Scene, Latitude, Longitude);
				return At >= 0 ? At / KeyLength(L) : TOptional<double>();
			})
			.Bands([this, L] {
				TArray<SKey::FBand> Out;
				if (!Scene.IsValid() || UImpactOverlay::IsAshore(L))
					return Out;
				const LayerScale& Of = Scene->ScaleOf(L);
				for (const Danger& D : Scene->DangersOf(L))
					for (const bool bMost : {false, true})
						if (const double Limit = bMost ? D.most : D.some; FMath::IsFinite(Limit))
							Out.Add(D.below ? SKey::FBand{0, Of.place(Limit) / KeyLength(L), bMost} : SKey::FBand{Of.place(Limit) / KeyLength(L), 1, bMost});
				return Out;
			}), 2);
		Put(More, Words([this, L, Over, HasNow] {
			return !Over() ? FString() : IsComet() && L == Layer::Arrival ? Say(TEXT("Time until the blast of piece {0} arrives"), {Scene->Comet().Shown + 1}) : About(L, Over()->bNow && HasNow(), Scene->GetEvent());
		}, 14, false, Soft), 6);
		if (L == Layer::People)
			Put(More, PeopleCount(), 10);
		if (L == Layer::Death)
			Put(More, Words([Over] {
				const double Most = Over() ? Over()->Deadliest() : -1;
				return Most < 0 ? FString() : Most < 1e-3 ? Say(TEXT("Fewer than 1 in 1,000 people die anywhere on this map.")) : Say(TEXT("Where it is worst, the shaking kills about {0}."), {OneIn(Most)});
			}, 14), 6);
		for (const int32 End : {0, 1})
		{
			const auto Of = [this, L, End]() -> Danger { return Scene.IsValid() ? Scene->DangersOf(L)[End] : Danger(); };
			Put(More, When([Of] { return Of().known(); }, SNew(SBox).HeightOverride(8)));
			for (const Harm How : {Harm::Some, Harm::Most})
			{
				// Where the one is so close to the other that both read the same, the worse of the two says it all.
				const auto Text = [Of, L, How] {
					const Danger D = Of();
					return How == Harm::Some && FMath::IsNearlyEqual(TwoFigures(D.some), TwoFigures(D.most), 1e-9 * FMath::Abs(D.some)) ? FString() : Deadly(L, D, How);
				};
				Put(More, When([Text] { return !Text().IsEmpty(); }, SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 7, 8, 0)[ Deadline(How == Harm::Most) ]
					+ SHorizontalBox::Slot()[ Words(Text, 14) ]), 3);
			}
			Put(More, Words([Of] { return Of().known() && *Of().how ? Say(Of().how) : FString(); }, 13, false, Soft), 3);
		}
		Put(More, When(HasNow, Switch({{L == Layer::Lights ? Say(TEXT("At its height")) : L == Layer::People ? Say(TEXT("In the end")) : Say(TEXT("At its worst")), [Over] { if (Over()) Over()->bNow = false; }, [Over] { return Over() && !Over()->bNow; }}, {Say(TEXT("Now")), [Over] { if (Over()) Over()->bNow = true; }, [Over] { return Over() && Over()->bNow; }}}, false)), 8);
		Put(More, SNew(SBox).HeightOverride(12));
		Add([this, L] { return NameOf(L, Scene.IsValid() ? Scene->GetEvent() : EImpactEvent::Asteroid); }, FName(FString(TEXT("Colour ")) + scale(L).id), Swatch(Colour, Happens), [this, L] { return Scene.IsValid() && UImpactOverlay::All(*Scene).Contains(L); }, Happens,
			[Over, L] { return Over() && Over()->Chosen == L; }, [this, Over, L] {
				if (!Over())
					return;
				Over()->Chosen = L;
				if (L == Layer::People) // to see it happen
					Over()->bNow = true;
				if (L == Layer::Radio) // which is over long before the rest begins
					Over()->bNow = Scene->GetTime() > 0 && Scene->GetTime() < Scene->Solar().Storm().radioSeconds();
			}, More);
	}
	Add([] { return Say(TEXT("Nothing")); }, "Colour nothing", SNew(SBox).WidthOverride(18).HeightOverride(18)[ SNew(SBorder).BorderImage(&FLook::Get().Edge) ], Always, Always, Plain(false), PickPlain(false), SNew(SBox));

	// What the colours of the sea mean while its waves are drawn on the plain map: up to a hundred metres above or
	// below normal, on a scale that starts at 10 cm.
	const TSharedRef<SVerticalBox> Sea = SNew(SVerticalBox);
	Put(Sea, Words(Say(TEXT("Height of the sea now")), 14, false, Soft), 8);
	Put(Sea, SNew(SKey).Colour([](double X) { return SeaColour((X < 0.5 ? -1 : 1) * 0.1 * FMath::Pow(10, 3 * FMath::Abs(2 * X - 1))); })
		.Numbers([] { return TArray<TPair<double, FString>>{{0, TEXT("−100\u00A0m")}, {0.5, TEXT("0")}, {1, TEXT("+100\u00A0m")}, {1 / 6.0, TEXT("−10")}, {5 / 6.0, TEXT("+10")}}; }), 2);
	Box->AddSlot().AutoHeight().Padding(14, 0, 14, 8)[ When([this, Over] { return Over() && !Over()->Chosen && Scene->GetOcean()->IsShown(); }, Sea) ];
	return Box;
}

TSharedRef<SWidget> SImpactPanel::ShowList()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	const auto Add = [&](const TCHAR* Name, FName Tag, bool AImpactScene::*Field, FTest Fits = nullptr) {
		Put(Box, When([this, Fits] { return Scene.IsValid() && (!Fits || Fits()); }, ImpactUi::Tick([Text = Say(Name)] { return Text; }, [this, Field] {
			if (Field == &AImpactScene::bSatellite)
				Scene->ShowSatellite(!Scene->bSatellite);
			else
				Scene.Get()->*Field = !(Scene.Get()->*Field);
		}, [this, Field] { return Scene.IsValid() && Scene.Get()->*Field; }, Tag)));
	};
	const auto NotMap = [this] { return Rig() && !Rig()->IsMap() && !Rig()->IsOrbits(); };
	const auto Rock = [this, NotMap] { return NotMap() && IsRock(); };
	const auto Blast = [this] { return IsRock() || IsNuclear(); };
	Put(Box, SNew(SBox), 6);
	Add(TEXT("Place names"), "Show places", &AImpactScene::bShowPlaces);
	Add(TEXT("Satellite pictures"), "Show satellite", &AImpactScene::bSatellite);
	Add(TEXT("Hills and mountains"), "Show hills", &AImpactScene::bShowHills, NotMap);
	Put(Box, When([this, NotMap] { return NotMap() && Scene->HillsShown(); }, Words(Say(TEXT("The numbers assume level ground.")), 13, false, Soft)), 0);
	Add(TEXT("Damaged ground"), "Show damage", &AImpactScene::bShowDamage, [NotMap, Blast] { return NotMap() && Blast(); });
	Add(TEXT("Blast wave"), "Show blast", &AImpactScene::bShowBlast, Blast);
	Add(TEXT("Tsunami"), "Show waves", &AImpactScene::bShowWaves, [this] { return !IsNuclear() && Scene->GetOcean()->IsRunning(); });
	Add(TEXT("Fireball"), "Show fireball", &AImpactScene::bShowFireball, [NotMap, Blast] { return NotMap() && Blast(); });
	Add(TEXT("Mushroom cloud"), "Show mushroom", &AImpactScene::bShowMushroom, [this, NotMap] { return NotMap() && Scene->HasCloud(); });
	Add(TEXT("Ash cloud"), "Show ash", &AImpactScene::bShowMushroom, [this, NotMap] { return NotMap() && IsVolcano(); });
	Add(TEXT("Flying debris"), "Show debris", &AImpactScene::bShowDebris, Rock);
	Add(TEXT("Glowing sky"), "Show sky", &AImpactScene::bShowSky, Rock);
	Add(TEXT("Northern and southern lights"), "Show lights", &AImpactScene::bShowSky, [this, NotMap] { return NotMap() && IsSolar(); });
	Add(TEXT("Clouds"), "Show clouds", &AImpactScene::bShowClouds, NotMap);
	Add(TEXT("Houses and trees"), "Show houses", &AImpactScene::bShowHouses, [this] { return Rig() && (Rig()->IsHome() || Scene->GetCity()->IsShown() || (!Scene->bShowHouses && !Rig()->IsMap() && Scene->HasTownAtZero())); });
	Add(TEXT("Shake the view"), "Show shake", &AImpactScene::bShakeView, [this] { return (IsQuake() || IsRock() || IsNuclear()) && Rig() && Rig()->IsHome(); });
	Put(Box, When([this] { return Rig() && Rig()->IsHome(); }, ImpactUi::Tick([Text = Say(TEXT("Sound"))] { return Text; }, [] { UImpactEars::Want(!UImpactEars::IsWanted()); }, [] { return UImpactEars::IsWanted(); }, "Show sound")));
	Add(TEXT("The inside of the Earth"), "Show inside", &AImpactScene::bCutaway, [this, Rock] { return Rock() && Scene->IsFluid(); });
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Small([this] { return bShowOpen ? Say(TEXT("Hide this list")) : Say(TEXT("What to show")); }, [this] { bShowOpen = !bShowOpen, bInsideOpen = false; }, "What to show", 14) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([this] { return bShowOpen; }, Box) ];
}

// ---- On the map ----------------------------------------------------------------------------------------------

double SImpactPanel::Around() const
{
	return IsNuclear() ? 40e3 : IsRock() ? FMath::Clamp(15 * Scene->GetScenario().diameterM, 60e3, 4e6) : IsQuake() ? 300e3 : IsVolcano() ? 400e3 : 3e6;
}

void SImpactPanel::ShowYou(double ReachM)
{
	if (Rig() && Scene.IsValid() && !Scene->GetHome().Name.IsEmpty())
		Rig()->LookDownOn(Scene->GetHome().LatitudeDeg, Scene->GetHome().LongitudeDeg, FMath::Max(Around(), ReachM));
}

void SImpactPanel::ShowTarget()
{
	if (!Rig() || !Scene.IsValid())
		return;
	if (Scene->GetSetup() == AImpactScene::ESetup::Path)
		Rig()->LookDownOn(Scene->LatitudeDeg, Scene->LongitudeDeg, Around());
	else
		Rig()->ShowMap(); // with everything that belongs to it
}

TSharedRef<SWidget> SImpactPanel::MapButtons()
{
	const auto Known = [this] { return Scene.IsValid() && !Scene->GetHome().Name.IsEmpty(); };
	const auto Pictures = [this]() -> const FImpactProgress::FTask* { return Scene.IsValid() ? Scene->GetProgress().Tasks().FindByPredicate([](const FImpactProgress::FTask& T) { return T.Kind == "map"; }) : nullptr; };
	const auto One = [](const TSharedRef<SWidget>& Button, float After = 0) {
		return SNew(SBox).Padding(FMargin(0, 0, After, 0))[ SNew(SBorder).Padding(1).BorderImage(&FLook::Get().White).BorderBackgroundColor(Hex(0x111111))[ Button ] ];
	};
	return SNew(SHorizontalBox)
		.Visibility_Lambda([this] { return Rig() && !Rig()->IsOrbits() ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		+ SHorizontalBox::Slot().AutoWidth()[ When([this, Known] { return Rig() && Rig()->IsMap() && (Known() || Screen != EScreen::Start); }, One(Small(FWords([Known] { return Known() ? Say(TEXT("Go to your place")) : Say(TEXT("Choose your place")); }), [this, Known] {
			if (Known())
				ShowYou();
			else if (Controller())
				Controller()->PickHome(true);
		}, "Go home", 15), 8)) ]
		+ SHorizontalBox::Slot().AutoWidth()[ When([this] { return Rig() && Rig()->IsMap() && Screen != EScreen::Start && HasPlace(); }, One(Small(FWords([this] { return Scene.IsValid() ? Say(TEXT("Go to: {0}"), {Scene->PlaceWord()}) : FString(); }), [this] { ShowTarget(); }, "Go to target", 15), 8)) ]
		+ SHorizontalBox::Slot().AutoWidth()[ One(Small(TEXT("\u2212"), [this] { if (Rig()) Rig()->Zoom(-4); }, "Zoom out", 15)) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(1, 0, 0, 0)[ One(Small(TEXT("+"), [this] { if (Rig()) Rig()->Zoom(4); }, "Zoom in", 15)) ]
		// While somebody sets it up, the panel has no room to spare for this.
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)[ When([this, Pictures] { return Screen != EScreen::Results && Pictures() != nullptr; }, SNew(SBorder).Tag("Map loading").Padding(FMargin(10, 6)).BorderImage(&FLook::Get().Panel)
			[ Words([Pictures] { return Pictures() ? Pictures()->Name + TEXT("  ") + Percent(FMath::Min(99, FMath::FloorToInt32(100 * Pictures()->Share))) : FString(); }, 14, false, Soft) ]) ];
}

bool SImpactPanel::IsPlayedOut() const { return Screen == EScreen::Results && Scene.IsValid() && Scene->bPlayedOut && !Scene->bPickingHome && !Scene->Readying().IsOn(); }

void SImpactPanel::TickEnding()
{
	if (!Scene.IsValid() || !Rig())
		return;
	using EView = AImpactPawn::EView;
	const bool bRuns = Scene->bPlaying, bAgain = bRuns && Scene->GetTime() < LastSeconds;
	const EView Now = Rig()->GetView();
	if (bRanBefore && IsPlayedOut() && Now != EView::Map) // not when somebody has dragged the line of time to its end
		EndedAtS = FPlatformTime::Seconds(), WatchedFrom = int32(Now);
	else if (!IsPlayedOut() || (EndedAtS && int32(Now) != WatchedFrom.Get(int32(Now))))
		EndedAtS.Reset(); // closed, started again, or somebody has gone elsewhere
	// Long enough to see how it ends, and not out of somebody's hand.
	if (EndedAtS && FPlatformTime::Seconds() - *EndedAtS > 3 && !Posing && FSlateApplication::Get().GetPressedMouseButtons().IsEmpty())
	{
		EndedAtS.Reset();
		Rig()->Show(EView::Map);
	}
	else if (!EndedAtS && WatchedFrom && (Now != EView::Map || Screen != EScreen::Results))
		WatchedFrom.Reset();
	else if (WatchedFrom && bAgain && Now == EView::Map)
	{
		Rig()->Show(EView(*WatchedFrom));
		WatchedFrom.Reset();
	}
	bRanBefore = bRuns, LastSeconds = Scene->GetTime();
}

bool SImpactPanel::IsLow() const { return PictureArea && PictureArea->GetTickSpaceGeometry().GetLocalSize().Y < 780; }

TSharedRef<SWidget> SImpactPanel::Aftermath()
{
	const FTest Low = [this] { return IsLow(); }; // the buttons have to do
	const auto IsAt = [this](AImpactPawn::EView Which) { return Rig() && Rig()->GetView() == Which; };
	const TSharedRef<SWrapBox> Ways = SNew(SWrapBox).PreferredSize_Lambda([Low] { return Low() ? 470.f : 560.f; }).InnerSlotPadding(FVector2D(8, 8));
	// The first one that fits is what most people want next.
	const TSharedRef<TArray<FTest>> Before = MakeShared<TArray<FTest>>();
	const auto Way = [&Ways, Before](FTest Fits, const TCHAR* Name, FAct Act, FName Tag) {
		const int32 This = Before->Add(Fits);
		Ways->AddSlot()[ When(MoveTemp(Fits), SmallMain([Text = Say(Name)] { return Text; }, MoveTemp(Act), Tag, [Before, This] { return Before->IndexOfByPredicate([](const FTest& One) { return One(); }) == This; }, 15)) ];
	};
	using EView = AImpactPawn::EView;
	Way([IsAt] { return !IsAt(EView::Map); }, TEXT("See it on the map"), [this] {
		Page = EPage::Damage;
		if (Rig())
			Rig()->Show(EView::Map);
	}, "Aftermath map");
	Way([this, IsAt] { return !IsAt(EView::Home) && Scene.IsValid() && !Scene->GetHome().Name.IsEmpty(); }, TEXT("Stand at your place"), [this] {
		Page = EPage::Place;
		if (Rig())
			Rig()->Show(EView::Home);
	}, "Aftermath home");
	Way([] { return true; }, TEXT("Check another town"), [this] {
		Page = EPage::Place;
		if (Controller())
			Controller()->PickHome(true);
	}, "Aftermath elsewhere");
	Way([this] { return IsComet() && Scene->Comet().Shown + 1 < static_cast<int32>(Scene->Comet().Pieces().size()); }, TEXT("Next piece"), [this] { ShowPiece(Scene->Comet().Shown + 1); }, "Aftermath next");
	Way([] { return true; }, TEXT("Play again"), [this] { if (Scene.IsValid()) Scene->Restart(); }, "Aftermath again");
	Way(Low, TEXT("Close"), [this] { if (Scene.IsValid()) Scene->bPlayedOut = false; }, "Aftermath shut");
	return When([this] { return IsPlayedOut(); },
		SNew(SPane).Tag("Aftermath").BorderImage(&FLook::Get().Panel).Padding(FMargin(18, 13, 14, 16))
		[ SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[ When([Low] { return !Low(); }, SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[ Words(Say(TEXT("The aftermath")), 19, true) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Close")), [this] { if (Scene.IsValid()) Scene->bPlayedOut = false; }, "Aftermath close", 13) ]) ]
			+ SVerticalBox::Slot().AutoHeight()
			[ When([Low] { return !Low(); }, SNew(SBox).WidthOverride(560).Padding(FMargin(0, 5, 0, 12))[ Words([this] { return Rig() && Rig()->IsMap() ? Say(ForFingers() ? TEXT("It has played to the end. Use the list on the right to colour the map, and tap a place to see what happened there.") : TEXT("It has played to the end. Use the list on the right to colour the map, and point at a place to see what happened there.")) : Say(TEXT("It has played to the end. Look around, or drag the timeline back.")); }, 15, false, Soft) ] ) ]
			+ SVerticalBox::Slot().AutoHeight()[ Ways ] ]);
}

// ---- Time ----------------------------------------------------------------------------------------------------

bool SImpactPanel::IsClosest() const { return IsPass() && FMath::Abs(Scene->GetTime()) < 12 * 3600; }

// "10.8 s", and "after the explosion"
FString SImpactPanel::ClockSays() const { return !Scene.IsValid() ? FString() : IsClosest() ? Say(TEXT("Day 0")) : Clock(FMath::Abs(Scene->GetTime())); }
FString SImpactPanel::ClockSince() const
{
	const bool bBefore = Scene->GetTime() < 0;
	if (IsNuclear())
		return Scene->Attack().Strike().lastSeconds() > 0 ? Say(bBefore ? TEXT("before the first explosion") : TEXT("after the first explosion")) : Say(bBefore ? TEXT("before the explosion") : TEXT("after the explosion"));
	if (IsQuake())
		return Say(bBefore ? TEXT("before the earthquake") : TEXT("after it begins"));
	if (IsStar())
		return Say(bBefore ? TEXT("before its rays arrive") : TEXT("after its rays arrive"));
	if (IsVolcano())
		return Say(bBefore ? TEXT("before the eruption") : TEXT("after it begins"));
	if (IsPass())
		return Say(IsClosest() ? TEXT("closest to the Sun") : bBefore ? TEXT("before it is closest") : TEXT("after it was closest"));
	if (IsRush())
		return Say(bBefore ? TEXT("before the ground stops") : TEXT("after the ground stopped"));
	if (IsSunlight())
		return Scene->Sunlight().Change().share > 0 || Scene->Sunlight().Change().years > 0 ? Say(TEXT("after it begins")) : Say(bBefore ? TEXT("before the Sun goes dark") : TEXT("after the Sun went dark"));
	if (IsStill())
		return Say(TEXT("one day lasts {0}"), {DayLong(StillEarth::dayHours(Scene->Turning()))});
	if (IsMoon())
		return Say(TEXT("Moon {0} away"), {Metres(ThreeFigures(Scene->MoonAway()))});
	if (IsSolar())
		return Say(bBefore ? TEXT("before the flare peaks") : TEXT("after the flare"));
	if (Scene->Sim().summary().outcome == Outcome::Airburst)
		return Say(bBefore ? TEXT("before the asteroid bursts") : TEXT("after the burst"));
	return Say(bBefore ? TEXT("before the impact") : TEXT("after the impact"));
}

TSharedRef<SWidget> SImpactPanel::PlayButton(FName Tag, float Wide)
{
	return SNew(SButton).ButtonStyle(&FLook::Get().Bare).IsFocusable(false).ContentPadding(0).Cursor(EMouseCursor::Hand).Tag(Tag).OnClicked_Lambda([this] { if (Controller()) Controller()->TogglePlay(); return FReply::Handled(); })
		.AccessibleText_Lambda([this] { return FText::FromString(Scene.IsValid() && Scene->bPlaying ? Say(TEXT("Pause")) : Say(TEXT("Play"))); }) // for a screen reader
		[ SNew(SBox).WidthOverride(Wide).HeightOverride(Wide)[ SNew(SBorder).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).BorderImage(&FLook::Get().Circle).BorderBackgroundColor(Ink)[ PlayMark([this] { return Scene.IsValid() && Scene->bPlaying; }) ] ] ];
}

TSharedRef<SWidget> SImpactPanel::Bar()
{
	// The fall takes the first fifth of the line. After the impact, early moments get more room, above all in a whole day.
	const auto Fall = [this] { return IsRock() ? 0.2 : IsPass() ? 0.3 : IsStill() || IsSunlight() || IsMoon() ? 0.0 : 0.04; };
	const auto Bend = [this] { return (IsStill() && !IsRush()) || IsMoon() ? 1.0 : Scene->EndTime() > 5 * 3600 ? 4.0 : 2.5; };
	const auto PlaceOf = [this, Fall, Bend](double T) {
		return T < 0 ? Fall() * (1 - FMath::Pow(FMath::Min(1.0, T / Scene->StartTime()), 1 / 3.0)) : Fall() + (1 - Fall()) * FMath::Pow(FMath::Min(1.0, T / Scene->EndTime()), 1 / Bend());
	};
	// The speed of time: whatever suits the moment, or one chosen by hand.
	const auto Change = [this](int32 By) {
		if (!Scene.IsValid())
			return;
		static const double Rates[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 20000, 86400, 5 * 86400.0, 30 * 86400.0, 90 * 86400.0, 365 * 86400.0};
		int32 Nearest = 0, Last = UE_ARRAY_COUNT(Rates) - 1;
		while (Last > 14 && Rates[Last] > Scene->EndTime() / 10)
			--Last; // nobody could follow that
		while (Nearest < Last && Rates[Nearest + 1] <= Scene->Rate * 1.001)
			++Nearest;
		if (By < 0 && Rates[Nearest] < Scene->Rate * 0.999)
			++Nearest; // so that the first press goes to the next lower one
		Scene->bAutoRate = false;
		Scene->Rate = Rates[FMath::Clamp(Nearest + By, 0, Last)];
	};
	const TSharedRef<SWidget> Speed = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[ SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Slower")), [Change] { Change(-1); }, "Slower", 14) ]
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).MinDesiredWidth(92).Padding(FMargin(8, 0)).HAlign(HAlign_Center)[ SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(Ink).Text_Lambda([this] { return !Scene.IsValid() ? FText() : FText::FromString(ImpactText::Speed(Scene->Rate)); }) ] ]
			+ SHorizontalBox::Slot().AutoWidth()[ Small(Say(TEXT("Faster")), [Change] { Change(1); }, "Faster", 14) ] ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 7, 0, 0)
		[ SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center)[ SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).Text_Lambda([this] { return Scene.IsValid() && Scene->bAutoRate ? FText::FromString(Say(TEXT("slows down when a lot happens"))) : FText(); }) ]
			+ SOverlay::Slot().HAlign(HAlign_Center)[ Small([this] { return Scene.IsValid() && !Scene->bAutoRate ? Say(TEXT("Choose the speed for me")) : FString(); }, [this] { Scene->bAutoRate = true; }, "Auto speed", 13) ] ];

	const auto View = [this](AImpactPawn::EView Which) { return [this, Which] { return Rig() && Rig()->GetView() == Which; }; };
	const auto Go = [this](AImpactPawn::EView Which) { return [this, Which] { if (Rig()) Rig()->Show(Which); }; };
	using EView = AImpactPawn::EView;
	const auto Track = [&] {
		return SNew(STrack).Tag("Timeline").Filled(true).Name([] { return Say(TEXT("Timeline")); }).Value([this] { return ClockSays() + TEXT(" ") + ClockSince(); })
		.Place([this, PlaceOf] { return Scene.IsValid() ? PlaceOf(Scene->GetTime()) : 0.0; })
		.Move([this, Fall, Bend](double At) {
			if (!Scene.IsValid())
				return;
			Scene->bPlaying = false;
			Scene->SetTime(At < Fall() ? Scene->StartTime() * FMath::Cube(1 - At / Fall()) : Scene->EndTime() * FMath::Pow((At - Fall()) / (1 - Fall()), Bend()));
			Scene->bPlayedOut = At > 0.999;
		})
		.Marks([this, PlaceOf] {
			TArray<STrack::FMark> Out;
			if (!Scene.IsValid() || Screen != EScreen::Results)
				return Out;
			const auto Mark = [&](double Seconds, const FString& Name) { Out.Add({PlaceOf(Seconds), Name, [this, Seconds] { Scene->SetTime(Seconds); }}); };
			Mark(0, IsNuclear() ? Say(TEXT("Explosion")) : IsQuake() ? Say(TEXT("Earthquake")) : IsStar() ? Say(TEXT("Rays")) : IsVolcano() ? Say(TEXT("Eruption")) : IsSolar() ? Say(TEXT("Flare")) : IsPass() ? Say(TEXT("Closest to the Sun")) : IsRush() ? Say(TEXT("Stop")) : IsStill() ? Say(TEXT("Slows down")) : IsMoon() ? Upper(Say(TEXT("start"))) : IsSunlight() ? (Scene->Sunlight().Change().share > 0 || Scene->Sunlight().Change().years > 0 ? Upper(Say(TEXT("start"))) : Upper(Say(TEXT("dark")))) : Scene->Sim().summary().outcome == Outcome::Airburst ? Say(TEXT("Burst")) : Say(TEXT("Impact")));
			const double Clock0 = StoryStart();
			for (const FEvent& E : Story())
				if (E.Seconds + Clock0 <= Scene->EndTime())
					Mark(IsPass() ? E.Seconds : FMath::Max(0.0, E.Seconds + Clock0), Upper(E.Short));
			return Out;
		});
	};
	const TSharedRef<SWidget> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 2, 18, 0)
		[ PlayButton("Play", 36) ]
		+ SHorizontalBox::Slot().AutoWidth()
		[ SNew(SBox).WidthOverride(164)
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Words([this] { return ClockSays(); }, 19, true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[ Words([this] {
					if (!Scene.IsValid() || Screen != EScreen::Results)
						return FString();
					return Scene->IsWaiting() ? Say(TEXT("waiting for the simulation")) : ClockSince();
				}, 14, false, Soft) ] ] ]
		+ SHorizontalBox::Slot().Padding(4, 2, 22, 0)[ When([this] { return !bNarrow; }, Track()) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 2, 24, 0)[ SNew(SBox).MinDesiredWidth(196)[ Speed ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 3, 0, 0)
		[ SNew(SBox).Tag("Views")[ Switch({{Say(TEXT("Solar system")), Go(EView::Orbits), View(EView::Orbits), [this] { return IsPass(); }}, {Say(TEXT("Map")), Go(EView::Map), View(EView::Map)}, {Say(TEXT("Planet")), Go(EView::Planet), View(EView::Planet), [this] { return Scene.IsValid() && IsRock() && Scene->GetScenario().diameterM >= 1000; }}, {Say(TEXT("Close up")), Go(EView::CloseUp), View(EView::CloseUp), [this] { return !IsStar() && !IsSolar() && !IsEverywhere(); }}, {Say(TEXT("From space")), Go(EView::CloseUp), View(EView::CloseUp), [this] { return IsStar(); }}, {Say(TEXT("From space")), Go(EView::Planet), View(EView::Planet), [this] { return IsSolar() || IsEverywhere(); }}, {Say(TEXT("From your place")), Go(EView::Home), View(EView::Home)}}, false) ] ];
	// In a small window the line of time has a row to itself. What still does not fit beside each other, in a language with long words, gets a little smaller.
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ SNew(SScaleBox).Stretch(EStretch::ScaleToFitX).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Fill).VAlign(VAlign_Top)
			// A font of some 13 pixels comes in whole sizes only, so a smaller text can be 4% wider than its share: 25 of the 600 that text takes here.
			[ SNew(SBox).Padding_Lambda([this] { return FMargin(0, 0, bNarrow ? 36 : 0, 0); })[ Row ] ] ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ When([this] { return bNarrow; }, Track()) ];
}
