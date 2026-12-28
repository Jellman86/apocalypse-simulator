// Beside the results: what to colour the map by and what else to show, and the timeline underneath.
#include "ImpactPanel.h"

#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactOverlay.h"
#include "ImpactScene.h"

#include "Rendering/DrawElements.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"

using namespace impact;
using namespace ImpactText;
using namespace ImpactUi;

namespace
{
// A triangle, or two bars while time is running.
class SPlayMark : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPlayMark) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, FTest InRunning)
	{
		Running = MoveTemp(InRunning);
		SetCanTick(false);
	}
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(16, 16); }
	virtual bool ComputeVolatility() const override { return true; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
	{
		const FLinearColor Black = Hex(0x111111);
		const auto Bar = [&](double X, double Y, double Width, double Height) {
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2D(Width, Height), FSlateLayoutTransform(FVector2D(X, Y))), &FLook::Get().White, ESlateDrawEffect::None, Black);
		};
		if (Running())
		{
			Bar(2, 1, 4, 14);
			Bar(10, 1, 4, 14);
			return Layer;
		}
		for (double X = 4; X < 13; X += 1) // the lines around it smooth the edges
			Bar(X, 8 - 6 * (13.5 - X) / 9.5, 1, 12 * (13.5 - X) / 9.5);
		FSlateDrawElement::MakeLines(Out, Layer, Geometry.ToPaintGeometry(), TArray<FVector2D>{{4, 1.5}, {14.5, 8}, {4, 14.5}, {4, 1.5}}, ESlateDrawEffect::None, Black, true, 1.5f);
		return Layer;
	}

private:
	FTest Running;
};

// As long as the scale goes from its first stop to its last, because the colours do not change beyond that.
double KeyLength(Layer Of) { return (scale(Of).stops.size() - 1.0) / scale(Of).stops.size(); }
} // namespace

TSharedRef<SWidget> SImpactPanel::Column()
{
	const auto OnMap = [this] { return Rig() && Rig()->IsMap(); };
	return SNew(SBox).WidthOverride(ColumnWidth).Visibility_Lambda([this] { return Screen == EScreen::Results ? EVisibility::SelfHitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SPane).BorderImage(&FLook::Get().Panel).Padding(FMargin(0, 14, 0, 10)).Visibility_Lambda([this] { return Rig() && Rig()->IsOrbits() ? EVisibility::Collapsed : EVisibility::Visible; })
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ When(OnMap, ColourList()) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(14, 2, 14, 0)[ When([this] { return Rig() && !Rig()->IsOrbits(); }, ShowList()) ] ] ];
}

TSharedRef<SWidget> SImpactPanel::ColourList()
{
	const TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	Box->AddSlot().AutoHeight().Padding(14, 0, 14, 8)[ Words(Say(TEXT("Colour the map by")), 15, true) ];
	const auto Over = [this] { return Scene.IsValid() ? Scene->GetOverlay() : nullptr; };
	// One to choose: a square of colours, its name, and more about it while it is chosen.
	const auto Add = [&](FWords Name, FName Tag, TSharedRef<SWidget> Square, FTest Shown, FTest Happens, FTest Chosen, FAct Pick, TSharedRef<SWidget> More) {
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
	};
	const auto Always = [] { return true; };
	const auto Plain = [this, Over](bool bRings) { return [this, Over, bRings] { return Over() && !Over()->Chosen && Scene->bShowRings == bRings; }; };
	const auto PickPlain = [this, Over](bool bRings) { return [this, Over, bRings] { if (Over()) Over()->Chosen.Reset(), Scene->bShowRings = bRings; }; };

	Add([] { return Say(TEXT("Damage rings")); }, "Colour rings", Swatch([](double X) {
		constexpr ZoneKind Kinds[] = {ZoneKind::Heat, ZoneKind::Blast, ZoneKind::Shaking};
		return RingColour(Kinds[FMath::Clamp(static_cast<int32>(X * 3), 0, 2)]);
	}), [this] { return !IsStar() && !IsSolar() && !IsEverywhere(); }, Always, Plain(true), PickPlain(true), SNew(SBox).Padding(FMargin(0, 0, 0, 10))[ Words(Say(TEXT("How far each kind of harm reaches. The Damage tab has the full list.")), 14, false, Soft) ]);

	for (const Layer L : {Layer::Pressure, Layer::Wind, Layer::Warming, Layer::SkyHeat, Layer::Flash, Layer::Shaking, Layer::Moved, Layer::Debris, Layer::Tsunami, Layer::Radiation, Layer::Fallout, Layer::Sunburn, Layer::Ozone, Layer::Ash, Layer::Cooling, Layer::Lights, Layer::Power, Layer::Radio, Layer::Celsius, Layer::Change, Layer::Height, Layer::Breath, Layer::Death, Layer::Arrival})
	{
		const auto Happens = [this, L] { return Scene.IsValid() && UImpactOverlay::Happens(*Scene, L); };
		const auto HasNow = [this, L] { return Scene.IsValid() && UImpactOverlay::HasNow(*Scene, L); };
		const auto Colour = [L](double X) { return UImpactOverlay::Colour(L, X * KeyLength(L)); };
		const TSharedRef<SVerticalBox> More = SNew(SVerticalBox);
		Put(More, SNew(SKey).Colour(Colour)
			.Numbers([this, L] {
				TArray<TPair<double, FString>> Out;
				const std::vector<double>& Stops = scale(L, Scene.IsValid() && Scene->IsFast()).stops;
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
			}), 2);
		Put(More, Words([this, L, Over, HasNow] { return Over() ? About(L, Over()->bNow && HasNow(), Scene->GetEvent()) : FString(); }, 14, false, Soft), 6);
		Put(More, When(HasNow, Switch({{L == Layer::Lights ? Say(TEXT("At its height")) : Say(TEXT("At its worst")), [Over] { if (Over()) Over()->bNow = false; }, [Over] { return Over() && !Over()->bNow; }}, {Say(TEXT("Now")), [Over] { if (Over()) Over()->bNow = true; }, [Over] { return Over() && Over()->bNow; }}}, false)), 8);
		Put(More, SNew(SBox).HeightOverride(12));
		Add([this, L] { return NameOf(L, Scene.IsValid() ? Scene->GetEvent() : EImpactEvent::Asteroid); }, FName(FString(TEXT("Colour ")) + scale(L).id), Swatch(Colour, Happens), [this, L] { return Scene.IsValid() && UImpactOverlay::All(*Scene).Contains(L); }, Happens,
			[Over, L] { return Over() && Over()->Chosen == L; }, [this, Over, L] {
				if (!Over())
					return;
				Over()->Chosen = L;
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
	Add(TEXT("Damaged ground"), "Show damage", &AImpactScene::bShowDamage, [NotMap, Blast] { return NotMap() && Blast(); });
	Add(TEXT("Blast wave"), "Show blast", &AImpactScene::bShowBlast, Blast);
	Add(TEXT("Tsunami"), "Show waves", &AImpactScene::bShowWaves, [this] { return !IsNuclear() && Scene->GetOcean()->IsRunning(); });
	Add(TEXT("Fireball"), "Show fireball", &AImpactScene::bShowFireball, [NotMap, Blast] { return NotMap() && Blast(); });
	Add(TEXT("Mushroom cloud"), "Show mushroom", &AImpactScene::bShowMushroom, [this, NotMap] { return NotMap() && Scene->HasCloud(); });
	Add(TEXT("Ash cloud"), "Show ash", &AImpactScene::bShowMushroom, [this, NotMap] { return NotMap() && IsVolcano(); });
	Add(TEXT("Flying debris"), "Show debris", &AImpactScene::bShowDebris, Rock);
	Add(TEXT("Glowing sky"), "Show sky", &AImpactScene::bShowSky, Rock);
	Add(TEXT("Northern lights"), "Show lights", &AImpactScene::bShowSky, [this, NotMap] { return NotMap() && IsSolar(); });
	Add(TEXT("Clouds"), "Show clouds", &AImpactScene::bShowClouds, NotMap);
	Add(TEXT("Houses and trees"), "Show houses", &AImpactScene::bShowHouses, [this] { return Rig() && Rig()->IsHome(); });
	Add(TEXT("Shake with the ground"), "Show shake", &AImpactScene::bShakeView, [this] { return IsQuake() && Rig() && Rig()->IsHome(); });
	Add(TEXT("The inside of the Earth"), "Show inside", &AImpactScene::bCutaway, [this, Rock] { return Rock() && Scene->IsFluid(); });
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()[ Link([this] { return bShowOpen ? Say(TEXT("Hide this list")) : Say(TEXT("What to show")); }, [this] { bShowOpen = !bShowOpen; }, "What to show", 14) ]
		+ SVerticalBox::Slot().AutoHeight()[ When([this] { return bShowOpen; }, Box) ];
}

// ---- Time ----------------------------------------------------------------------------------------------------

TSharedRef<SWidget> SImpactPanel::Bar()
{
	// The fall takes the first fifth of the line. After the impact, early moments get more room, above all in a whole day.
	const auto Fall = [this] { return IsRock() ? 0.2 : IsPass() ? 0.3 : IsStill() ? 0.0 : 0.04; };
	const auto Bend = [this] { return IsStill() && !IsRush() ? 1.0 : Scene->EndTime() > 5 * 3600 ? 4.0 : 2.5; };
	const auto PlaceOf = [this, Fall, Bend](double T) {
		return T < 0 ? Fall() * (1 - FMath::Pow(FMath::Min(1.0, T / Scene->StartTime()), 1 / 3.0)) : Fall() + (1 - Fall()) * FMath::Pow(FMath::Min(1.0, T / Scene->EndTime()), 1 / Bend());
	};
	const auto IsClosest = [this] { return IsPass() && FMath::Abs(Scene->GetTime()) < 12 * 3600; };
	const auto When = [this, IsClosest] {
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
			return Say(IsClosest() ? TEXT("closest to the Sun") : bBefore ? TEXT("until it is closest") : TEXT("after it was closest"));
		if (IsRush())
			return Say(bBefore ? TEXT("before the ground stops") : TEXT("after the ground stopped"));
		if (IsStill())
			return Say(TEXT("one day lasts {0}"), {DayLong(StillEarth::dayHours(Scene->Turning()))});
		if (IsSolar())
			return Say(bBefore ? TEXT("before the flare peaks") : TEXT("after the flare"));
		if (Scene->Sim().summary().outcome == Outcome::Airburst)
			return Say(bBefore ? TEXT("before the asteroid bursts") : TEXT("after the burst"));
		return Say(bBefore ? TEXT("before the impact") : TEXT("after the impact"));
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
			+ SHorizontalBox::Slot().AutoWidth()[ Link(Say(TEXT("Slower")), [Change] { Change(-1); }, "Slower", 14) ]
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).MinDesiredWidth(92).Padding(FMargin(8, 0)).HAlign(HAlign_Center)[ SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(Ink).Text_Lambda([this] { return !Scene.IsValid() ? FText() : FText::FromString(ImpactText::Speed(Scene->Rate)); }) ] ]
			+ SHorizontalBox::Slot().AutoWidth()[ Link(Say(TEXT("Faster")), [Change] { Change(1); }, "Faster", 14) ] ]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 7, 0, 0)
		[ SNew(SOverlay)
			+ SOverlay::Slot().HAlign(HAlign_Center)[ SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Soft).Text_Lambda([this] { return Scene.IsValid() && Scene->bAutoRate ? FText::FromString(Say(TEXT("slows down when a lot happens"))) : FText(); }) ]
			+ SOverlay::Slot().HAlign(HAlign_Center)[ Link([this] { return Scene.IsValid() && !Scene->bAutoRate ? Say(TEXT("Choose the speed for me")) : FString(); }, [this] { Scene->bAutoRate = true; }, "Auto speed", 13) ] ];

	const auto View = [this](AImpactPawn::EView Which) { return [this, Which] { return Rig() && Rig()->GetView() == Which; }; };
	const auto Go = [this](AImpactPawn::EView Which) { return [this, Which] { if (Rig()) Rig()->Show(Which); }; };
	using EView = AImpactPawn::EView;
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 2, 18, 0)
		[ SNew(SButton).ButtonStyle(&FLook::Get().Bare).IsFocusable(false).ContentPadding(0).Cursor(EMouseCursor::Hand).Tag("Play").OnClicked_Lambda([this] { if (Controller()) Controller()->TogglePlay(); return FReply::Handled(); })
			[ SNew(SBox).WidthOverride(36).HeightOverride(36)[ SNew(SBorder).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).BorderImage(&FLook::Get().Disc).BorderBackgroundColor(Ink)[ SNew(SPlayMark, [this] { return Scene.IsValid() && Scene->bPlaying; }) ] ] ] ]
		+ SHorizontalBox::Slot().AutoWidth()
		[ SNew(SBox).WidthOverride(164)
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Words([this, IsClosest] { return !Scene.IsValid() ? FString() : IsClosest() ? Say(TEXT("Day 0")) : Clock(FMath::Abs(Scene->GetTime())); }, 19, true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)[ Words([this, When] {
					if (!Scene.IsValid() || Screen != EScreen::Results)
						return FString();
					return Scene->IsWaiting() ? Say(TEXT("waiting for the simulation")) : When();
				}, 14, false, Soft) ] ] ]
		+ SHorizontalBox::Slot().Padding(4, 2, 22, 0)
		[ SNew(STrack).Tag("Timeline").Filled(true)
			.Place([this, PlaceOf] { return Scene.IsValid() ? PlaceOf(Scene->GetTime()) : 0.0; })
			.Move([this, Fall, Bend](double At) {
				if (!Scene.IsValid())
					return;
				Scene->bPlaying = false;
				Scene->SetTime(At < Fall() ? Scene->StartTime() * FMath::Cube(1 - At / Fall()) : Scene->EndTime() * FMath::Pow((At - Fall()) / (1 - Fall()), Bend()));
			})
			.Marks([this, PlaceOf] {
				TArray<STrack::FMark> Out;
				if (!Scene.IsValid() || Screen != EScreen::Results)
					return Out;
				const auto Mark = [&](double Seconds, const FString& Name) { Out.Add({PlaceOf(Seconds), Name, [this, Seconds] { Scene->SetTime(Seconds); }}); };
				Mark(0, IsNuclear() ? Say(TEXT("Explosion")) : IsQuake() ? Say(TEXT("Earthquake")) : IsStar() ? Say(TEXT("Rays")) : IsVolcano() ? Say(TEXT("Eruption")) : IsSolar() ? Say(TEXT("Flare")) : IsPass() ? Say(TEXT("Closest to the Sun")) : IsRush() ? Say(TEXT("Stop")) : IsStill() ? Say(TEXT("Slows down")) : Scene->Sim().summary().outcome == Outcome::Airburst ? Say(TEXT("Burst")) : Say(TEXT("Impact")));
				const double Clock0 = StoryStart();
				for (const FEvent& E : Story())
					if (E.Seconds + Clock0 <= Scene->EndTime())
						Mark(IsPass() ? E.Seconds : FMath::Max(0.0, E.Seconds + Clock0), Upper(E.Short));
				return Out;
			}) ]
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 2, 24, 0)[ SNew(SBox).MinDesiredWidth(196)[ Speed ] ]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Top).Padding(0, 3, 0, 0)
		[ Switch({{Say(TEXT("Solar system")), Go(EView::Orbits), View(EView::Orbits), [this] { return IsPass(); }}, {Say(TEXT("Map")), Go(EView::Map), View(EView::Map)}, {Say(TEXT("Planet")), Go(EView::Planet), View(EView::Planet), [this] { return Scene.IsValid() && IsRock() && Scene->GetScenario().diameterM >= 1000; }}, {Say(TEXT("Close up")), Go(EView::CloseUp), View(EView::CloseUp), [this] { return !IsStar() && !IsSolar() && !IsEverywhere(); }}, {Say(TEXT("From space")), Go(EView::CloseUp), View(EView::CloseUp), [this] { return IsStar(); }}, {Say(TEXT("From space")), Go(EView::Planet), View(EView::Planet), [this] { return IsSolar() || IsEverywhere(); }}, {Say(TEXT("From your place")), Go(EView::Home), View(EView::Home)}}, false) ];
}
