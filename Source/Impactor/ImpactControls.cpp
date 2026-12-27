#include "ImpactControls.h"

#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactMode.h"
#include "ImpactPanel.h"
#include "ImpactScene.h"
#include "ImpactText.h"

#include "AssetCompilingManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/ICursor.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Layout/Children.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "Widgets/SWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
// Empty when the two agree, otherwise a note of the difference.
FString Same(const TCHAR* What, double Is, double Wanted, double Tolerance = 1e-6)
{
	return FMath::Abs(Is - Wanted) <= Tolerance ? FString() : FString::Printf(TEXT("%s is %g, not %g. "), What, Is, Wanted);
}
FString True(const TCHAR* What, bool bIs) { return bIs ? FString() : FString::Printf(TEXT("%s: no. "), What); }

FString ExportRoot() { return FPaths::ProjectDir() / TEXT("Exports"); }
TArray<FString> ExportFolders()
{
	TArray<FString> Out;
	IFileManager::Get().FindFiles(Out, *(ExportRoot() / TEXT("*")), false, true);
	return Out;
}
} // namespace

FImpactControls::FImpactControls(AImpactMode& Owner) : Mode(Owner)
{
	FSlateApplication::Get().OnApplicationActivationChanged(true); // offscreen windows are never activated
}

AImpactScene& FImpactControls::Scene() const { return *Mode.Scene; }
AImpactController& FImpactControls::Player() const { return *Mode.GetWorld()->GetFirstPlayerController<AImpactController>(); }
AImpactPawn& FImpactControls::Rig() const { return *CastChecked<AImpactPawn>(Player().GetPawn()); }
const impact::Scenario& FImpactControls::Now() const { return Scene().GetScenario(); }

void FImpactControls::Tick()
{
	if (Steps.IsEmpty())
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("RenderOffScreen")))
		{
			UE_LOG(LogTemp, Error, TEXT("CONTROLS failed: run it with Tools/unreal.sh controls, which renders offscreen"));
			FPlatformMisc::RequestExit(false);
			Mode.SetActorTickEnabled(false);
			return;
		}
		Scene().OnScenarioChanged.AddSPLambda(this, [this] { ++Changes; });
		Scene().OnEditFinished.AddSPLambda(this, [this] { ++Finishes; });
		Plan();
	}
	const double Clock = Mode.GetWorld()->GetRealTimeSeconds();
	if ((GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) || FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
		ResumeAt = FMath::Max(ResumeAt, Clock + 1);

	const double Time = Scene().GetTime();
	if (TimeProblem.IsEmpty() && (Time > Scene().EndTime() || Time < Scene().StartTime()))
		TimeProblem = FString::Printf(TEXT("%g s is outside %g to %g s, at step %d. "), Time, Scene().StartTime(), Scene().EndTime(), Next);
	if (Scene().IsFluid() && Scene().bPlaying && Scene().FluidSeconds() > 0 && !Scene().GetFluid()->Progress().finished)
		FluidLead = FMath::Max(FluidLead, Scene().FluidSeconds() - Scene().GetFluid()->Progress().seconds);
	LowestEyeM = FMath::Min(LowestEyeM, (Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM)).Size() - impact::kEarthRadiusM);

	if (Clock < ResumeAt || WaitFrames-- > 0)
		return;
	if (Next < Steps.Num())
	{
		WaitFrames = 3;
		Steps[Next++]();
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("CONTROLS %d checks, %d failed"), Checks, Failed);
	FPlatformMisc::RequestExit(false);
	Mode.SetActorTickEnabled(false);
}

// ---- Building blocks -------------------------------------------------------------------------------------

void FImpactControls::Do(TFunction<void()> Action) { Steps.Add(MoveTemp(Action)); }

void FImpactControls::Wait(double Seconds)
{
	Do([this, Seconds] { ResumeAt = Mode.GetWorld()->GetRealTimeSeconds() + Seconds; });
}

void FImpactControls::Until(double Seconds, TFunction<bool()> Ready)
{
	Do([this, Seconds, Ready] {
		const double Clock = Mode.GetWorld()->GetRealTimeSeconds();
		if (Deadline == 0)
			Deadline = Clock + Seconds;
		if (Ready() || Clock > Deadline)
			Deadline = 0;
		else
			--Next; // look again in a few frames
	});
}

void FImpactControls::Check(const FString& Name, TFunction<FString()> Problem)
{
	Do([this, Name, Problem] {
		const FString Wrong = Problem();
		++Checks;
		Failed += Wrong.IsEmpty() ? 0 : 1;
		UE_LOG(LogTemp, Display, TEXT("CHECK %02d %s %s%s"), Checks, Wrong.IsEmpty() ? TEXT("ok    ") : TEXT("FAILED"), *Name, Wrong.IsEmpty() ? TEXT("") : *(TEXT(": ") + Wrong));
		WaitFrames = 0;
	});
}

void FImpactControls::Render(int32 Percent)
{
	Do([Percent] { IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->Set(Percent); });
}

void FImpactControls::Shot(const FString& Name)
{
	Render(100);
	Wait(0.8); // for anti-aliasing and the sky capture to settle
	Do([this, Name] {
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Controls") / FString::Printf(TEXT("%02d_%s.png"), ++Shots, *Name), true, false);
	});
	Render(30);
}

void FImpactControls::ClickAt(TFunction<FVector2D()> Where)
{
	Do([this, Where] { Move(Where()); });
	Do([this] { Button(true); });
	Do([this] { Button(false); });
}

void FImpactControls::Click(const FString& Label)
{
	ClickAt([this, Label] { return Centre(Text(Label)); });
}

void FImpactControls::Drag(const FString& Slider, double Place, bool bRelease)
{
	const auto At = [this, Slider](double Share) {
		const TSharedPtr<SWidget> Bar = Tagged(Slider);
		if (!Bar)
			return Centre(Bar);
		// Handles stop one handle width short of each end. Overshoot the ends, as a hand would.
		const FGeometry& Shape = Bar->GetTickSpaceGeometry();
		const double Width = Shape.GetLocalSize().X;
		const double X = Share <= 0 ? -30 : Share >= 1 ? Width + 30 : 12 + Share * (Width - 24);
		return FVector2D(Shape.LocalToAbsolute(FVector2D(X, Shape.GetLocalSize().Y / 2)));
	};
	Do([this, At] { Move(At(0.45)); });
	Do([this] { Button(true); });
	Do([this, At, Place] { Move(At(FMath::Lerp(0.45, Place, 0.5))); });
	Do([this, At, Place] { Move(At(Place)); });
	if (bRelease)
		Do([this] { Button(false); });
}

void FImpactControls::Enter(const FString& Label, const FString& Typed, FKey Finish)
{
	ClickAt([this, Label] { return Centre(Tagged(Label + TEXT(" value"))); });
	Type(Typed, Finish);
}

void FImpactControls::Type(const FString& Typed, FKey Finish)
{
	Do([this, Typed] {
		for (const TCHAR C : Typed)
			Key(C == TEXT(' ') ? EKeys::SpaceBar : FChar::IsAlpha(C) ? FKey(*FString::Chr(FChar::ToUpper(C))) : FKey(), C);
	});
	Do([this, Finish] { Key(Finish, Finish == EKeys::Enter ? TEXT('\r') : 0); });
}

void FImpactControls::Press(FKey Which)
{
	Do([this, Which] { Key(Which); });
}

void FImpactControls::Move(const FVector2D& To)
{
	FSlateApplication& Slate = FSlateApplication::Get();
	Slate.GetPlatformCursor()->SetPosition(FMath::RoundToInt32(To.X), FMath::RoundToInt32(To.Y));
	Slate.OnMouseMove();
}

void FImpactControls::Button(bool bDown)
{
	FSlateApplication& Slate = FSlateApplication::Get();
	const FVector2D At = Slate.GetPlatformCursor()->GetPosition();
	if (bDown)
		Slate.OnMouseDown(Mode.GetWorld()->GetGameViewport()->GetWindow()->GetNativeWindow(), EMouseButtons::Left, At);
	else
		Slate.OnMouseUp(EMouseButtons::Left, At);
}

void FImpactControls::Key(FKey Which, TCHAR Character)
{
	FSlateApplication& Slate = FSlateApplication::Get();
	const FKeyEvent Event(Which, FModifierKeysState(), 0, false, Character, 0);
	Slate.ProcessKeyDownEvent(Event);
	if (Character)
		Slate.ProcessKeyCharEvent(FCharacterEvent(Character, FModifierKeysState(), 0, false));
	Slate.ProcessKeyUpEvent(Event);
}

TSharedPtr<SWidget> FImpactControls::Find(TFunctionRef<bool(SWidget&)> Wanted) const
{
	TArray<TSharedRef<SWidget>> Queue = {Mode.Panel.ToSharedRef()};
	for (int32 i = 0; i < Queue.Num(); ++i)
	{
		const TSharedRef<SWidget> Widget = Queue[i];
		if (!Widget->GetVisibility().IsVisible())
			continue;
		if (Wanted(*Widget))
			return Widget;
		FChildren* Children = Widget->GetAllChildren();
		for (int32 Child = 0; Child < Children->Num(); ++Child)
			Queue.Add(Children->GetChildAt(Child));
	}
	return nullptr;
}

// Time runs fast while the asteroid is far away.
FString FImpactControls::AtStart() const { return True(TEXT("Near the start"), Scene().GetTime() < 0.7 * Scene().StartTime()); }

TSharedPtr<SWidget> FImpactControls::Tagged(const FString& Tag) const
{
	return Find([&Tag](SWidget& Widget) { return Widget.GetTag() == FName(Tag); });
}

TSharedPtr<SWidget> FImpactControls::Text(const FString& Shown) const
{
	return Find([&Shown](SWidget& Widget) { return Widget.GetType() == TEXT("STextBlock") && static_cast<STextBlock&>(Widget).GetText().ToString() == Shown; });
}

FString FImpactControls::ErrorShown(const FString& Label) const
{
	const TSharedPtr<SWidget> Error = Tagged(Label + TEXT(" error"));
	return Error ? static_cast<STextBlock&>(*Error).GetText().ToString() : FString();
}

FVector2D FImpactControls::Centre(const TSharedPtr<SWidget>& Widget) const
{
	if (Widget)
		return FVector2D(Widget->GetTickSpaceGeometry().GetAbsolutePositionAtCoordinates(FVector2D(0.5, 0.5)));
	++const_cast<FImpactControls*>(this)->Failed;
	UE_LOG(LogTemp, Display, TEXT("CHECK    FAILED step %d could not find its control"), Next);
	return FVector2D(-100, -100);
}

FVector2D FImpactControls::PlaceOnScreen(double Latitude, double Longitude) const
{
	const FVector Up = Scene().FromEarth(FRotator(Latitude, Longitude, 0).Vector());
	FVector2D Pixel(-100, -100);
	Player().ProjectWorldLocationToScreen((Up - FVector(0, 0, 1)) * impact::kEarthRadiusM * 100, Pixel);
	return Pixel;
}

// ---- The map -----------------------------------------------------------------------------------------------

// Reads a grid of pixels off the rendered frame, asks where on Earth each one is, and compares its colour with
// the source map there. Sharing no code with the material that drew the frame, this shows up any place that is
// shifted, turned or mirrored.
FString FImpactControls::CompareWithMap(int32 Width, int32 Height, const TArray<FColor>& Pixels) const
{
	static FImage Map;
	if (!Map.GetWidth())
	{
		if (!FImageUtils::LoadImage(*(FPaths::ProjectDir() / TEXT("Art/Source/Earth.jpg")), Map) || Map.Format != ERawImageFormat::BGRA8)
			return TEXT("Art/Source/Earth.jpg did not load");
	}
	const auto Redness = [](const FColor& C) { return (static_cast<double>(C.R) - C.B) / (C.R + C.G + C.B + 20.0); };
	const auto OnMap = [&](double Latitude, double Longitude) {
		const int32 X = FMath::FloorToInt32(FMath::Frac(Longitude / 360 + 0.5) * Map.GetWidth()) % Map.GetWidth();
		const int32 Y = FMath::Clamp(FMath::FloorToInt32((0.5 - Latitude / 180) * Map.GetHeight()), 0, Map.GetHeight() - 1);
		return Redness(Map.AsBGRA8()[static_cast<int64>(Y) * Map.GetWidth() + X]);
	};
	TArray<FVector2D> Places;
	TArray<double> Seen;
	for (int32 Y = 5; Y < Height; Y += 9)
		for (int32 X = 5; X < Width; X += 9)
		{
			FVector Eye, Ray;
			double Latitude, Longitude;
			const FColor Pixel = Pixels[Y * Width + X];
			if (!Player().DeprojectScreenPositionToWorld(X, Y, Eye, Ray))
				continue;
			const double Distance = Scene().FindPlace(Eye / 100, Ray, Latitude, Longitude);
			if (Distance < 0 || Pixel.R + Pixel.G + Pixel.B < 60)
				continue; // space or night
			const FVector Up = (Eye / 100 + Ray * Distance + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal();
			if (-FVector::DotProduct(Up, Ray) < 0.45)
				continue; // hazy edge of the planet
			Places.Add(FVector2D(Longitude, Latitude));
			Seen.Add(Redness(Pixel));
		}
	if (Places.Num() < 1000)
		return FString::Printf(TEXT("only %d usable pixels"), Places.Num());

	const auto Match = [&](TFunctionRef<FVector2D(const FVector2D&)> Shift) {
		double A = 0, B = 0, AA = 0, BB = 0, AB = 0;
		for (int32 i = 0; i < Places.Num(); ++i)
		{
			const FVector2D At = Shift(Places[i]);
			const double M = OnMap(At.Y, At.X), S = Seen[i];
			A += M, B += S, AA += M * M, BB += S * S, AB += M * S;
		}
		const double N = Places.Num();
		return (AB - A * B / N) / FMath::Sqrt(FMath::Max(1e-12, (AA - A * A / N) * (BB - B * B / N)));
	};
	const FVector2D Middle = Places[Places.Num() / 2];
	const double Here = Match([](const FVector2D& P) { return P; });
	double Shifted = -1;
	for (const FVector2D By : {FVector2D(0.5, 0), FVector2D(-0.5, 0), FVector2D(0, 0.5), FVector2D(0, -0.5)})
		Shifted = FMath::Max(Shifted, Match([By](const FVector2D& P) { return P + By; }));
	const double EastWest = Match([Middle](const FVector2D& P) { return FVector2D(2 * Middle.X - P.X, P.Y); });
	const double NorthSouth = Match([Middle](const FVector2D& P) { return FVector2D(P.X, 2 * Middle.Y - P.Y); });
	const FString Scores = FString::Printf(TEXT("%d pixels; match %.3f, half a degree off %.3f, mirrored east-west %.3f, mirrored north-south %.3f"),
		Places.Num(), Here, Shifted, EastWest, NorthSouth);
	UE_LOG(LogTemp, Display, TEXT("CHECK    map: %s"), *Scores);
	return Here > 0.8 && Here > Shifted && Here > FMath::Max(EastWest, NorthSouth) + 0.2 ? FString() : Scores;
}

void FImpactControls::CheckMap(const FString& Name)
{
	Render(100);
	Wait(0.8);
	Do([this] {
		MapProblem = TEXT("no frame was captured");
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, Handle](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
			MapProblem = CompareWithMap(Width, Height, Pixels);
			UGameViewportClient::OnScreenshotCaptured().Remove(*Handle);
		});
		FScreenshotRequest::RequestScreenshot(false);
	});
	Check(Name, [this] { return MapProblem; });
	Render(30);
}

// Looks at the finished picture for the ring's colour, at the place on Earth that is as far from ground zero as the
// ring says. The place comes from latitudes and longitudes, not from the code that draws the ring.
void FImpactControls::CheckRing(const FString& Name, const char* Ring, double TowardsDegrees, bool bThere)
{
	Render(100);
	Wait(0.8);
	Do([this, Ring, TowardsDegrees] {
		RingMatch = 1e9;
		MapProblem = TEXT("no frame was captured");
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, Handle, Ring, TowardsDegrees](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
			UGameViewportClient::OnScreenshotCaptured().Remove(*Handle);
			MapProblem = FString::Printf(TEXT("there is no ring called %hs"), Ring);
			for (const impact::Zone& Zone : Scene().Zones())
			{
				if (FCStringAnsi::Strcmp(Zone.name, Ring))
					continue;
				const double Lat = FMath::DegreesToRadians(Scene().LatitudeDeg), Turn = FMath::DegreesToRadians(TowardsDegrees), Far = Scene().EdgeOf(Zone, FMath::DegreesToRadians(TowardsDegrees - Scene().HeadingDeg)) / impact::kEarthRadiusM;
				const double Lat2 = FMath::Asin(FMath::Sin(Lat) * FMath::Cos(Far) + FMath::Cos(Lat) * FMath::Sin(Far) * FMath::Cos(Turn));
				const double East = FMath::Atan2(FMath::Sin(Turn) * FMath::Sin(Far) * FMath::Cos(Lat), FMath::Cos(Far) - FMath::Sin(Lat) * FMath::Sin(Lat2));
				const FVector2D At = PlaceOnScreen(FMath::RadiansToDegrees(Lat2), Scene().LongitudeDeg + FMath::RadiansToDegrees(East));
				const FColor Wanted = ImpactText::RingColour(Zone.kind).ToFColorSRGB();
				double Nearest = 1e9;
				for (int32 Y = FMath::RoundToInt32(At.Y) - 2; Y <= At.Y + 2; ++Y)
					for (int32 X = FMath::RoundToInt32(At.X) - 2; X <= At.X + 2; ++X)
						if (X >= 0 && Y >= 0 && X < Width && Y < Height)
						{
							const FColor& C = Pixels[Y * Width + X];
							Nearest = FMath::Min(Nearest, FMath::Sqrt(FMath::Square(double(C.R) - Wanted.R) + FMath::Square(double(C.G) - Wanted.G) + FMath::Square(double(C.B) - Wanted.B)));
						}
				RingMatch = Nearest;
				MapProblem = FString::Printf(TEXT("at %.0f, %.0f the nearest colour is %.0f off. "), At.X, At.Y, Nearest);
			}
		});
		FScreenshotRequest::RequestScreenshot(FString(), true, false);
	});
	Wait(0.3);
	Check(Name, [this, bThere] { return RingMatch < 1e9 && (RingMatch < 45) == bThere ? FString() : MapProblem; });
	Render(30);
}

// ---- The script --------------------------------------------------------------------------------------------

void FImpactControls::Plan()
{
	const TPair<const TCHAR*, void (FImpactControls::*)()> Parts[] = {
		{TEXT("start"), &FImpactControls::PlanStart}, {TEXT("playback"), &FImpactControls::PlanPresetsAndPlayback}, {TEXT("sliders"), &FImpactControls::PlanSliders}, {TEXT("typing"), &FImpactControls::PlanTyping},
		{TEXT("timeline"), &FImpactControls::PlanTimeline}, {TEXT("picking"), &FImpactControls::PlanPicking}, {TEXT("closeup"), &FImpactControls::PlanCloseUp}, {TEXT("places"), &FImpactControls::PlanPlaces}, {TEXT("map"), &FImpactControls::PlanMap},
		{TEXT("nuclear"), &FImpactControls::PlanNuclear}, {TEXT("war"), &FImpactControls::PlanWar}, {TEXT("sea"), &FImpactControls::PlanSea}, {TEXT("export"), &FImpactControls::PlanExport}, {TEXT("fluid"), &FImpactControls::PlanFluid},
	};
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("-ControlsOnly="), Only);
	Render(30);
	Wait(1);
	for (const auto& Part : Parts)
		if (Only.IsEmpty() || Only.Contains(Part.Key))
		{
			// Only the presets and the fluid's own section run the simulation. The rest would each start it and wait.
			const bool bFluid = Part.Value == &FImpactControls::PlanFluid || Part.Value == &FImpactControls::PlanStart || Part.Value == &FImpactControls::PlanPresetsAndPlayback;
			Do([this, bFluid] { Scene().SetFluid(bFluid, 5); });
			(this->*Part.Value)();
		}
	const int32 Planned = Steps.Num();
	Check(TEXT("The run has something to do"), [Planned] { return True(TEXT("Known section"), Planned > 3); });
	Check(TEXT("The time never left the timeline"), [this] { return TimeProblem; });
	Check(TEXT("The camera never went underground"), [this] { return LowestEyeM > 0 ? FString() : FString::Printf(TEXT("%g m"), LowestEyeM); });
}

// The questions asked before the first simulation, answered with the mouse from start to finish.
void FImpactControls::PlanStart()
{
	using ESetup = AImpactScene::ESetup;
	const auto At = [this](ESetup Stage) { return True(TEXT("Right view"), Scene().GetSetup() == Stage) + Same(TEXT("Nothing moves"), Scene().GetTime(), Scene().StartTime(), 1e-3) + True(TEXT("Nothing is simulated"), !Scene().IsFluid()); };
	Do([this] { Scene().SetFluid(true, 5); });
	Click(TEXT("New simulation"));
	Check(TEXT("New simulation asks what it is"), [this, At] { return At(ESetup::Asteroid) + True(TEXT("First step"), Text(TEXT("What happens?")).IsValid()) + True(TEXT("The results are out of the way"), !Text(TEXT("Your location")).IsValid()); });
	Wait(1);
	Shot(TEXT("start_1_what"));
	Click(TEXT("An asteroid or comet hits"));
	Click(TEXT("Ice"));
	Check(TEXT("Ice sets a comet's density and speed"), [this] { return Same(TEXT("Density"), Now().densityKgM3, 1000) + Same(TEXT("Speed"), Now().speedMps, 51000); });
	Shot(TEXT("start_2_ice"));
	Click(TEXT("Iron"));
	Check(TEXT("Iron sets its own"), [this] { return Same(TEXT("Density"), Now().densityKgM3, 8000) + Same(TEXT("Speed"), Now().speedMps, 17000); });
	Shot(TEXT("start_2_iron"));
	Click(TEXT("Stone"));
	Click(TEXT("Next"));
	Click(TEXT("Apophis, 340 m"));
	Check(TEXT("A size to choose from"), [this] { return Same(TEXT("Diameter"), Now().diameterM, 340); });
	Shot(TEXT("start_3_size"));
	Enter(TEXT("Mass"), TEXT("1 billion tonnes"));
	Check(TEXT("A typed mass sets the size"), [this] { return Same(TEXT("Mass"), Scene().Sim().summary().massKg, 1e12, 2e10); });
	Enter(TEXT("Mass"), TEXT("5 kg"));
	Check(TEXT("Too small a mass is refused"), [this] { return Same(TEXT("Mass"), Scene().Sim().summary().massKg, 1e12, 2e10) + True(TEXT("Explains why"), !ErrorShown(TEXT("Mass")).IsEmpty()); });
	Drag(TEXT("Mass"), 0.8);
	Check(TEXT("Dragging the mass grows the asteroid"), [this] { return True(TEXT("Larger"), Now().diameterM > 5000 && Now().diameterM < 200000); });
	Enter(TEXT("Diameter"), TEXT("40 km"));
	Click(TEXT("Next"));
	Check(TEXT("The way in is shown from space"), [this, At] {
		const TArray<FVector>& Way = Scene().WayIn();
		return At(ESetup::Path) + True(TEXT("Planet view"), Rig().IsPlanet()) + True(TEXT("From far away to the ground"), Way[0].Size() > 1e7 && Way.Last().Size() < 1);
	});
	Wait(1.5);
	Shot(TEXT("start_4_path"));
	Click(TEXT("Grazing, 10°"));
	Shot(TEXT("start_4_grazing"));
	Click(TEXT("Most likely, 45°"));
	Drag(TEXT("Heading"), 0);
	Check(TEXT("Angle and heading"), [this] { return Same(TEXT("Angle"), Now().angleDeg, 45) + Same(TEXT("Heading"), Scene().HeadingDeg, 0); });
	Shot(TEXT("start_4_from_the_south"));
	Drag(TEXT("Heading"), 0.25);
	Click(TEXT("Next"));
	Enter(TEXT("Impact place"), TEXT("lyon"));
	Enter(TEXT("Your place"), TEXT("geneva"));
	Check(TEXT("Places typed in"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 45.75, 0.1) + True(TEXT("Observer"), Scene().GetHome().Name.StartsWith(TEXT("Gen"))) + Same(TEXT("Lyon to Geneva"), Scene().ObserverM / 1000, 112, 5); });
	Click(TEXT("Point to it on the globe"));
	Do([this] { Rig().Snap(); });
	ClickAt([this] { return PlaceOnScreen(48.85, 2.35); });
	Check(TEXT("Or pointed at"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 48.85, 0.12) + True(TEXT("Still asking"), Scene().GetSetup() == ESetup::Path); });
	Wait(1.5);
	Shot(TEXT("start_5_where"));
	Click(TEXT("Next"));
	Shot(TEXT("start_6_ready"));
	Click(TEXT("Back"));
	Click(TEXT("Next"));
	Click(TEXT("Simulate"));
	Check(TEXT("Simulate sets it off from space"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().bPlaying && Scene().IsFluid()) + True(TEXT("Far away"), Scene().GetTime() < -200) + True(TEXT("The results are back"), Text(TEXT("Your location")).IsValid()); });
	Wait(4);
	Shot(TEXT("start_7_coming_in"));
	Until(60, [this] { return Scene().FluidSeconds() > 0; });
	Check(TEXT("It arrives within a minute, slowly at the end"), [this] { return True(TEXT("Arrived"), Scene().FluidSeconds() > 0) + True(TEXT("Slowly"), Scene().Rate <= 10); });
	Wait(1);
	Shot(TEXT("start_8_impact"));
}

void FImpactControls::PlanPresetsAndPlayback()
{
	for (const impact::Preset& Preset : impact::presets())
	{
		const FString Name = UTF8_TO_TCHAR(Preset.name);
		Do([this] { Finishes = 0; Scene().HeadingDeg = 10; });
		Click(Name);
		Check(FString::Printf(TEXT("Preset button \"%s\""), *Name), [this, &Preset] {
			return Same(TEXT("Diameter"), Now().diameterM, Preset.scenario.diameterM) + Same(TEXT("Speed"), Now().speedMps, Preset.scenario.speedMps) +
				Same(TEXT("Latitude"), Scene().LatitudeDeg, Preset.latitudeDeg) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Preset.longitudeDeg) +
				Same(TEXT("Heading"), Scene().HeadingDeg, Preset.headingDeg) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("Before impact"), Scene().GetTime() < 0) +
				Same(TEXT("OnEditFinished count"), Finishes, 1);
		});
	}
	Click(TEXT("Chicxulub"));
	Click(TEXT("Pause"));
	Do([this] { Saved = Scene().GetTime(); });
	Wait(0.2);
	Check(TEXT("Pause button stops the clock"), [this] { return True(TEXT("Paused"), !Scene().bPlaying) + Same(TEXT("Time"), Scene().GetTime(), Saved); });
	Click(TEXT("Play"));
	Check(TEXT("Play button starts it again"), [this] { return True(TEXT("Playing"), Scene().bPlaying && Scene().GetTime() > Saved); });
	Press(EKeys::SpaceBar);
	Check(TEXT("Space pauses"), [this] { return True(TEXT("Paused"), !Scene().bPlaying); });
	Press(EKeys::SpaceBar);
	Check(TEXT("Space plays"), [this] { return True(TEXT("Playing"), Scene().bPlaying); });
	Check(TEXT("The speed is automatic until one is chosen"), [this] { return True(TEXT("Automatic"), Scene().bAutoRate) + True(TEXT("Fast while the asteroid is far away"), Scene().Rate > 50); });
	Do([this] { Saved = Scene().Rate; });
	Click(TEXT("Slower"));
	Check(TEXT("Slower"), [this] { return True(TEXT("Slower"), Scene().Rate < Saved) + True(TEXT("No longer automatic"), !Scene().bAutoRate); });
	Do([this] { Scene().Rate = 1; });
	Click(TEXT("Slower"));
	Check(TEXT("Slower than real time"), [this] { return Same(TEXT("Rate"), Scene().Rate, 0.5); });
	Click(TEXT("Faster"));
	Click(TEXT("Faster"));
	Check(TEXT("Faster"), [this] { return Same(TEXT("Rate"), Scene().Rate, 2); });
	Click(TEXT("Auto speed"));
	Check(TEXT("Auto speed"), [this] { return True(TEXT("Automatic again"), Scene().bAutoRate); });
	Do([this] { Scene().SetTime(50); });
	Click(TEXT("Restart"));
	Check(TEXT("Restart button"), [this] { return AtStart(); });
	Do([this] { Scene().SetTime(50); });
	Press(EKeys::R);
	Check(TEXT("R restarts"), [this] { return AtStart(); });
	Click(TEXT("Clouds"));
	Check(TEXT("Clouds button"), [this] { return True(TEXT("Clouds off"), !Scene().bShowClouds); });
	Click(TEXT("Clouds"));
	Press(EKeys::P);
	Check(TEXT("P shows the planet"), [this] { return True(TEXT("Planet view"), Rig().IsPlanet()); });
	Click(TEXT("Close-up"));
	Check(TEXT("Close-up button"), [this] { return True(TEXT("Close-up"), !Rig().IsPlanet()); });
}

void FImpactControls::PlanSliders()
{
	struct FCase
	{
		const TCHAR* Label;
		double impact::Scenario::*Field;
		double Low, High; // validate() in Simulation.cpp
	};
	using impact::Scenario;
	static const FCase Cases[] = {
		{TEXT("Diameter"), &Scenario::diameterM, 1, 500000}, {TEXT("Density"), &Scenario::densityKgM3, 500, 10000},
		{TEXT("Speed"), &Scenario::speedMps, 5000, 72000}, {TEXT("Angle"), &Scenario::angleDeg, 5, 90},
		{TEXT("Strength"), &Scenario::strengthPa, 0, 1e9}, {TEXT("Rock density"), &Scenario::targetDensityKgM3, 1000, 4000},
		{TEXT("Water depth"), &Scenario::waterDepthM, 0, 11000},
	};
	Click(TEXT("Ries"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(5); });
	for (const FCase& Case : Cases)
	{
		Do([this] { Changes = Finishes = 0; Before = Now(); });
		Drag(Case.Label, 1, false);
		Check(FString::Printf(TEXT("%s slider updates while dragging, up to the core's maximum"), Case.Label), [this, &Case] {
			Scenario Over = Now();
			Over.*Case.Field = Case.High * 1.001;
			return Same(Case.Label, Now().*Case.Field, Case.High) + True(TEXT("Changed at least twice"), Changes >= 2) + Same(TEXT("OnEditFinished count"), Finishes, 0) +
				True(TEXT("IsEditing"), Scene().IsEditing()) + True(TEXT("Core rejects more"), !impact::validate(Over).empty());
		});
		Do([this] { Button(false); });
		Check(FString::Printf(TEXT("%s slider reports one finished edit when let go"), Case.Label), [this] {
			return Same(TEXT("OnEditFinished count"), Finishes, 1) + True(TEXT("Not editing"), !Scene().IsEditing()) + True(TEXT("Moment kept"), Scene().GetTime() == 5 && !Scene().bPlaying);
		});
		if (Case.Field == &Scenario::diameterM)
			Shot(TEXT("sliders_high"));
		Drag(Case.Label, 0);
		Check(FString::Printf(TEXT("%s slider reaches the core's minimum"), Case.Label), [this, &Case] {
			Scenario Under = Now();
			Under.*Case.Field = Case.Low - 0.001 * Case.High;
			return Same(Case.Label, Now().*Case.Field, Case.Low) + True(TEXT("Core rejects less"), !impact::validate(Under).empty());
		});
		Do([this] { Scene().SetScenario(Before, false); });
	}
	// Everything at its longest, to see whether the text still fits.
	for (const FCase& Case : Cases)
		Drag(Case.Label, 0.93);
	Shot(TEXT("sliders_right"));
	for (const FCase& Case : Cases)
		Drag(Case.Label, 0.07);
	Shot(TEXT("sliders_left"));

	const auto Place = [this](const TCHAR* Label, double AImpactScene::*Field, double Low, double High) {
		Drag(Label, 1);
		Check(FString::Printf(TEXT("%s slider reaches its maximum"), Label), [this, Label, Field, High] { return Same(Label, Scene().*Field, High); });
		Drag(Label, 0);
		Check(FString::Printf(TEXT("%s slider reaches its minimum"), Label), [this, Label, Field, Low] { return Same(Label, Scene().*Field, Low); });
	};
	Do([this] { Before = Now(); });
	Place(TEXT("Latitude"), &AImpactScene::LatitudeDeg, -90, 90);
	Place(TEXT("Longitude"), &AImpactScene::LongitudeDeg, -180, 180);
	Place(TEXT("Heading"), &AImpactScene::HeadingDeg, 0, 360);
	Check(TEXT("Moving ground zero changes nothing but the depth of the water"), [this] {
		return Same(TEXT("Diameter"), Now().diameterM, Before.diameterM) + Same(TEXT("Density"), Now().densityKgM3, Before.densityKgM3) + Same(TEXT("Speed"), Now().speedMps, Before.speedMps) + Same(TEXT("Angle"), Now().angleDeg, Before.angleDeg) + Same(TEXT("Rock"), Now().targetDensityKgM3, Before.targetDensityKgM3);
	});

	Do([this] {
		// How long one step of a drag takes to calculate.
		double Worst = 0;
		for (const impact::Preset& Preset : impact::presets())
		{
			const double Start = FPlatformTime::Seconds();
			Scene().SetScenario(Preset.scenario, false);
			Worst = FMath::Max(Worst, FPlatformTime::Seconds() - Start);
		}
		Saved = Worst * 1000;
		UE_LOG(LogTemp, Display, TEXT("CHECK    one slider step takes up to %.1f ms to calculate"), Saved);
	});
	Check(TEXT("A slider step is calculated within two frames"), [this] { return True(TEXT("Under 33 ms"), Saved < 33); });
}

void FImpactControls::PlanTyping()
{
	const auto Typed = [this](const TCHAR* Label, const TCHAR* Entry, double impact::Scenario::*Field, double Wanted) {
		Do([this] { Finishes = 0; });
		Enter(Label, Entry);
		Check(FString::Printf(TEXT("%s accepts \"%s\""), Label, Entry), [this, Label, Field, Wanted] {
			return Same(Label, Now().*Field, Wanted, 1e-9 * Wanted) + Same(TEXT("OnEditFinished count"), Finishes, 1) + ErrorShown(Label);
		});
	};
	const auto Rejected = [this](const TCHAR* Label, const TCHAR* Entry, double impact::Scenario::*Field) {
		Do([this, Field] { Changes = 0; Saved = Now().*Field; });
		Enter(Label, Entry);
		Check(FString::Printf(TEXT("%s rejects \"%s\""), Label, Entry), [this, Label, Field] {
			const FString Error = ErrorShown(Label);
			UE_LOG(LogTemp, Display, TEXT("CHECK    message: %s"), *Error);
			return Same(Label, Now().*Field, Saved) + Same(TEXT("OnScenarioChanged count"), Changes, 0) + True(TEXT("Explains why"), !Error.IsEmpty());
		});
	};
	using impact::Scenario;
	Click(TEXT("Chicxulub"));
	Do([this] { Scene().bPlaying = false; });
	Typed(TEXT("Diameter"), TEXT("12.345"), &Scenario::diameterM, 12345); // shown in kilometres
	Typed(TEXT("Diameter"), TEXT("1,250 m"), &Scenario::diameterM, 1250);
	Typed(TEXT("Diameter"), TEXT("75m"), &Scenario::diameterM, 75);
	Typed(TEXT("Diameter"), TEXT("80"), &Scenario::diameterM, 80); // now in metres
	Typed(TEXT("Diameter"), TEXT("500 KM"), &Scenario::diameterM, 500000);
	for (const TCHAR* Entry : {TEXT("abc"), TEXT("-5"), TEXT("500.1 km"), TEXT("0.5 m"), TEXT("1e3"), TEXT("12 kg"), TEXT("1.2.3"), TEXT("0,5"), TEXT(" ")})
		Rejected(TEXT("Diameter"), Entry, &Scenario::diameterM);
	Shot(TEXT("typing_rejected"));
	Typed(TEXT("Speed"), TEXT("19.16"), &Scenario::speedMps, 19160);
	Typed(TEXT("Speed"), TEXT("30500 m/s"), &Scenario::speedMps, 30500);
	Rejected(TEXT("Speed"), TEXT("4.9"), &Scenario::speedMps);
	Rejected(TEXT("Speed"), TEXT("73 km/s"), &Scenario::speedMps);
	Typed(TEXT("Angle"), TEXT("18.3°"), &Scenario::angleDeg, 18.3);
	Rejected(TEXT("Angle"), TEXT("91"), &Scenario::angleDeg);
	Typed(TEXT("Density"), TEXT("7850"), &Scenario::densityKgM3, 7850);
	Typed(TEXT("Density"), TEXT("3.3 g/cm³"), &Scenario::densityKgM3, 3300);
	Rejected(TEXT("Density"), TEXT("400"), &Scenario::densityKgM3);
	Typed(TEXT("Strength"), TEXT("2.5 MPa"), &Scenario::strengthPa, 2.5e6);
	Typed(TEXT("Strength"), TEXT("0"), &Scenario::strengthPa, 0);
	Typed(TEXT("Rock density"), TEXT("2650"), &Scenario::targetDensityKgM3, 2650);
	Typed(TEXT("Water depth"), TEXT("3.5 km"), &Scenario::waterDepthM, 3500);
	Typed(TEXT("Water depth"), TEXT("0"), &Scenario::waterDepthM, 0);

	const auto Placed = [this](const TCHAR* Label, const TCHAR* Entry, double AImpactScene::*Field, double Wanted, bool bError) {
		Enter(Label, Entry);
		Check(FString::Printf(TEXT("%s %s \"%s\""), Label, bError ? TEXT("rejects") : TEXT("accepts"), Entry), [this, Label, Field, Wanted, bError] {
			return Same(Label, Scene().*Field, Wanted) + True(TEXT("Message shown exactly when rejected"), ErrorShown(Label).IsEmpty() != bError);
		});
	};
	Placed(TEXT("Latitude"), TEXT("51.5074"), &AImpactScene::LatitudeDeg, 51.5074, false);
	Placed(TEXT("Latitude"), TEXT("33.9 S"), &AImpactScene::LatitudeDeg, -33.9, false);
	Placed(TEXT("Latitude"), TEXT("90.5"), &AImpactScene::LatitudeDeg, -33.9, true);
	Placed(TEXT("Latitude"), TEXT("-5 S"), &AImpactScene::LatitudeDeg, -33.9, true);
	Placed(TEXT("Longitude"), TEXT("70.7° W"), &AImpactScene::LongitudeDeg, -70.7, false);
	Placed(TEXT("Longitude"), TEXT("181"), &AImpactScene::LongitudeDeg, -70.7, true);
	Placed(TEXT("Heading"), TEXT("283"), &AImpactScene::HeadingDeg, 283, false);
	Placed(TEXT("Heading"), TEXT("361"), &AImpactScene::HeadingDeg, 283, true);

	// The message appears as the mouse goes down on the next box, and moves that box.
	Do([this] { Saved = Now().diameterM; });
	Enter(TEXT("Diameter"), TEXT("abc"), EKeys::Invalid);
	ClickAt([this] { return Centre(Tagged(TEXT("Speed value"))); });
	Check(TEXT("Clicking into another box rejects what was typed wrongly"), [this] { return Same(TEXT("Diameter"), Now().diameterM, Saved) + True(TEXT("Explains why"), !ErrorShown(TEXT("Diameter")).IsEmpty()); });
	Type(TEXT("21"), EKeys::Enter);
	Check(TEXT("The other box then takes its value and the message goes"), [this] { return Same(TEXT("Speed"), Now().speedMps, 21000) + ErrorShown(TEXT("Diameter")); });

	Do([this] { Changes = 0; Before = Now(); });
	Enter(TEXT("Diameter"), TEXT("99 m"), EKeys::Escape);
	Check(TEXT("Esc drops what was typed"), [this] { return Same(TEXT("Diameter"), Now().diameterM, Before.diameterM) + Same(TEXT("OnScenarioChanged count"), Changes, 0); });
	Press(EKeys::SpaceBar);
	Check(TEXT("Space plays again after typing"), [this] { return True(TEXT("Playing"), Scene().bPlaying); });
	Press(EKeys::SpaceBar);
	Do([this] { Scene().SetTime(20); });
	Enter(TEXT("Diameter"), TEXT("r p f g"));
	Check(TEXT("Shortcut letters do nothing while typing"), [this] { return Same(TEXT("Time"), Scene().GetTime(), 20) + True(TEXT("Close-up, not picking"), !Rig().IsPlanet() && !Scene().bPicking); });
	Enter(TEXT("Diameter"), TEXT("3 km"), EKeys::Invalid);
	ClickAt([this] { return FVector2D(800, 300); });
	Check(TEXT("Clicking elsewhere applies what was typed"), [this] { return Same(TEXT("Diameter"), Now().diameterM, 3000); });
	ClickAt([this] { return Centre(Tagged(TEXT("Diameter value"))); });
	Shot(TEXT("typing"));
	Press(EKeys::Escape);
}

void FImpactControls::PlanTimeline()
{
	Click(TEXT("Chicxulub"));
	Drag(TEXT("Timeline"), 0.6);
	Check(TEXT("Dragging the timeline pauses at that moment"), [this] {
		return True(TEXT("Paused"), !Scene().bPlaying) + Same(TEXT("Share of the event"), Scene().GetTime() / Scene().EndTime(), FMath::Pow(0.5, Scene().EndTime() > 5 * 3600 ? 4 : 2.5), 0.01);
	});
	Drag(TEXT("Timeline"), 0);
	Check(TEXT("The timeline starts at the start"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().StartTime(), 1e-3); });
	Drag(TEXT("Timeline"), 1);
	Check(TEXT("The timeline ends at the end"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Click(TEXT("Your location"));
	Drag(TEXT("Observer"), 1);
	Check(TEXT("A far observer lengthens a finished event"), [this] { return Same(TEXT("Observer"), Scene().ObserverM, 100 * FMath::Pow(10, SImpactPanel::FarthestLog), 1000) + Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Drag(TEXT("Observer"), 0);
	Check(TEXT("A near observer shortens it"), [this] { return Same(TEXT("Observer"), Scene().ObserverM, 100, 0.01) + Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Click(TEXT("Impact"));
	Drag(TEXT("Diameter"), 0.2);
	Check(TEXT("Shrinking the asteroid keeps a finished event finished"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Click(TEXT("Play"));
	Check(TEXT("Play starts a finished event over"), [this] { return AtStart() + True(TEXT("Playing"), Scene().bPlaying); });
	Do([this] { Scene().SetObserver(1e6); });
}

void FImpactControls::PlanPicking()
{
	struct FKnown
	{
		const TCHAR* Name;
		double Latitude, Longitude, Heading;
	};
	// Points that are easy to recognise on a map, so that the screenshots can be checked by eye too.
	static const FKnown Known[] = {
		{TEXT("southern tip of India"), 8.08, 77.55, 90}, {TEXT("Cape Horn"), -55.98, -67.27, 217}, {TEXT("Strait of Gibraltar"), 35.97, -5.5, 0},
	};
	const FVector2D Sky(1200, 60), Middle(800, 480);

	Click(TEXT("Meteor Crater"));
	Click(TEXT("Planet"));
	Do([this] { Scene().bPlaying = false; Rig().Snap(); });
	Do([this] { SavedLatitude = Scene().LatitudeDeg; SavedLongitude = Scene().LongitudeDeg; });
	const auto Unmoved = [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, SavedLatitude) + Same(TEXT("Longitude"), Scene().LongitudeDeg, SavedLongitude); };
	ClickAt([Middle] { return Middle; });
	Check(TEXT("A plain click on the planet does not move the impact"), Unmoved);

	Do([this] { Scene().bShowClouds = false; Rig().Orbit(-55, 14); });
	CheckMap(TEXT("Planet view, turned: every pixel is where the map says"));
	Do([this] { Scene().bShowClouds = true; });

	Click(TEXT("Close-up"));
	Click(TEXT("Pick on globe"));
	Check(TEXT("Pick on globe switches to the planet"), [this] { return True(TEXT("Picking"), Scene().bPicking) + True(TEXT("Planet view"), Rig().IsPlanet()); });
	Wait(1); // on the way there
	Do([this, Middle] { Rig().Snap(); });
	Do([this, Middle] { Move(Middle); });
	Shot(TEXT("picking"));
	Do([this] { double Unused; Player().PlaceUnderCursor(Saved, Unused); });
	Do([this] { Button(true); });
	Do([this, Middle] { Move(Middle + FVector2D(60, 40)); });
	Do([this, Middle] { Move(Middle + FVector2D(120, 80)); });
	Do([this] { Button(false); });
	Check(TEXT("A drag turns the globe under the cursor and picks nothing"), [this, Unmoved] {
		double Latitude = 1e9, Unused;
		Player().PlaceUnderCursor(Latitude, Unused);
		return Unmoved() + True(TEXT("Still picking"), Scene().bPicking) + Same(TEXT("Latitude under the cursor"), Latitude, Saved, 3);
	});
	ClickAt([Sky] { return Sky; });
	Check(TEXT("A click on empty space picks nothing"), [this, Unmoved] { return Unmoved() + True(TEXT("Still picking"), Scene().bPicking); });
	ClickAt([this] { return Centre(Text(TEXT("Asteroid"))); });
	Check(TEXT("A click on the panel picks nothing"), [this, Unmoved] { return Unmoved() + True(TEXT("Still picking"), Scene().bPicking); });
	Do([this, Middle] { Move(Middle); });
	Do([this] { Saved = Rig().GetActorLocation().Size(); FSlateApplication::Get().OnMouseWheel(1); });
	Check(TEXT("The wheel zooms the globe"), [this] { return True(TEXT("Closer"), Rig().GetActorLocation().Size() < Saved * 0.99); });
	Do([this] { Move(Centre(Text(TEXT("Asteroid")))); });
	Do([this] { Saved = Rig().GetActorLocation().Size(); FSlateApplication::Get().OnMouseWheel(3); });
	Check(TEXT("The wheel over the panel does not"), [this] { return Same(TEXT("Distance"), Rig().GetActorLocation().Size(), Saved, 1); });
	Press(EKeys::Escape);
	Check(TEXT("Esc cancels and goes back to the close-up"), [this, Unmoved] { return Unmoved() + True(TEXT("Not picking"), !Scene().bPicking) + True(TEXT("Close-up"), !Rig().IsPlanet()); });

	for (const FKnown& Place : Known)
	{
		Do([this, &Place] {
			// Start some way off, so that the place is in view but not in the middle.
			Scene().LatitudeDeg = Place.Latitude > 0 ? Place.Latitude - 12 : Place.Latitude + 25;
			Scene().LongitudeDeg = Place.Longitude - 20;
			Scene().HeadingDeg = Place.Heading;
			Scene().SetTime(10);
		});
		Click(TEXT("Pick on globe"));
		Do([this] { Rig().Snap(); });
		CheckMap(FString::Printf(TEXT("Picking view, heading %.0f°: every pixel is where the map says"), Place.Heading));
		Do([this, &Place] { Move(PlaceOnScreen(Place.Latitude, Place.Longitude)); });
		Shot(FString::Printf(TEXT("pick_%s"), *FString(Place.Name).Replace(TEXT(" "), TEXT("_"))));
		ClickAt([this, &Place] { return PlaceOnScreen(Place.Latitude, Place.Longitude); });
		Check(FString::Printf(TEXT("Picking the %s returns it, and the event starts over there"), Place.Name), [this, &Place] {
			return Same(TEXT("Latitude"), Scene().LatitudeDeg, Place.Latitude, 0.12) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Place.Longitude, 0.2) +
				True(TEXT("Picking is over"), !Scene().bPicking) + True(TEXT("Playing from the start"), Scene().bPlaying && Scene().GetTime() < 0);
		});
	}
	Click(TEXT("500 km giant"));
	Click(TEXT("Planet"));
	Do([this] { Scene().bPlaying = false; });
	Drag(TEXT("Heading"), 0.6);
	Wait(1);
	Shot(TEXT("heading"));
	Do([this] { Scene().bShowClouds = false; });
	CheckMap(TEXT("Planet view, heading 216°: every pixel is where the map says"));
	Do([this] { Scene().bShowClouds = true; });
}

void FImpactControls::PlanCloseUp()
{
	// The close-up looks across the asteroid's path from its right-hand side, so when it travels east, up the
	// screen is north and right is east. When it travels north, up is west and right is north.
	const auto Pick = [this](double Heading, const FVector2D& Pixel, const TCHAR* Name, double North, double East) {
		Click(TEXT("Chicxulub"));
		Drag(TEXT("Timeline"), 1);
		Do([this, Heading] { Scene().HeadingDeg = Heading; });
		Press(EKeys::P);
		Press(EKeys::G);
		Press(EKeys::F); // the choice of view made while picking must outlast it
		Do([this] { Rig().Snap(); });
		Do([this] { SavedLatitude = Scene().LatitudeDeg; SavedLongitude = Scene().LongitudeDeg; });
		Do([this, Pixel] { Move(Pixel); });
		if (Heading == 90 && North > 0)
			Shot(TEXT("picking_close_up"));
		ClickAt([Pixel] { return Pixel; });
		Check(FString::Printf(TEXT("Close-up, heading %.0f°: %s"), Heading, Name), [this, North, East] {
			const double Up = Scene().LatitudeDeg - SavedLatitude, Right = Scene().LongitudeDeg - SavedLongitude;
			UE_LOG(LogTemp, Display, TEXT("CHECK    moved %.3f° north, %.3f° east"), Up, Right);
			return True(TEXT("Moved the right way"), North ? Up * North > 0.2 && FMath::Abs(Right) < 0.1 : Right * East > 0.2 && FMath::Abs(Up) < 0.1) +
				True(TEXT("Picking is over"), !Scene().bPicking) + True(TEXT("Still close-up"), !Rig().IsPlanet());
		});
	};
	// Straight ahead is the middle of the screen, where ground zero is.
	Pick(90, FVector2D(800, 445), TEXT("up the screen is north"), 1, 0);
	Pick(90, FVector2D(1000, 500), TEXT("right is east"), 0, 1);
	Pick(0, FVector2D(800, 445), TEXT("up the screen is west"), 0, -1);
	Pick(0, FVector2D(1000, 500), TEXT("right is north"), 1, 0);

	Click(TEXT("Planet"));
	Do([this] { Rig().Snap(); });
	Do([this] { Move(FVector2D(800, 480)); });
	for (int32 i = 0; i < 70; ++i)
		Do([this] { FSlateApplication::Get().OnMouseWheel(1); WaitFrames = 0; });
	Check(TEXT("Zooming in from the planet stays above ground"), [this] { return LowestEyeM > 0 ? FString() : FString::Printf(TEXT("%g m"), LowestEyeM); });
}

void FImpactControls::PlanPlaces()
{
	const auto At = [this](double Latitude, double Longitude, double Give) { return Same(TEXT("Latitude"), Scene().LatitudeDeg, Latitude, Give) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Longitude, Give); };
	Click(TEXT("Ries"));
	Until(20, [] { return FImpactPlaces::Get() != nullptr; });
	Do([this] { Scene().SetTime(5); });
	Enter(TEXT("Impact place"), TEXT("paris, texas"));
	Check(TEXT("Typing a town moves the impact there and starts again"), [this, At] { return At(33.66, -95.56, 0.1) + True(TEXT("From the start"), Scene().GetTime() < 0); });
	Enter(TEXT("Impact place"), TEXT("51.5, -0.12"));
	Check(TEXT("So do coordinates"), [At] { return At(51.5, -0.12, 1e-9); });
	Enter(TEXT("Impact place"), TEXT("33.9 S 18.4 E"));
	Check(TEXT("And the other way of writing them"), [At] { return At(-33.9, 18.4, 1e-9); });
	Enter(TEXT("Impact place"), TEXT("zzqqzz"));
	Check(TEXT("An unknown town is explained and changes nothing"), [this, At] { return At(-33.9, 18.4, 1e-9) + True(TEXT("Explains why"), !ErrorShown(TEXT("Impact place")).IsEmpty()); });
	Enter(TEXT("Impact place"), TEXT("zurich"), EKeys::Invalid);
	Shot(TEXT("search"));
	const TCHAR* Zurich = TEXT("Zürich, Zurich, Switzerland");
	Check(TEXT("Matches are listed while typing, with or without accents"), [this, Zurich] { return True(Zurich, Text(Zurich).IsValid()); });
	Click(Zurich);
	Check(TEXT("Choosing one goes there, and the list closes"), [this, At, Zurich] { return At(47.37, 8.55, 0.05) + True(TEXT("List closed"), !Text(TEXT("Zürich (Kreis 11), Zurich, Switzerland")).IsValid()) + ErrorShown(TEXT("Impact place")); });

	Click(TEXT("Your location"));
	Enter(TEXT("Your place"), TEXT("milan, italy"));
	Check(TEXT("Your town gives the distance to the impact"), [this] { return Same(TEXT("Zurich to Milan"), Scene().ObserverM / 1000, 218, 3) + True(TEXT("Named"), Scene().GetHome().Name.StartsWith(TEXT("Milan"))); });
	Enter(TEXT("Impact place"), TEXT("munich"));
	Check(TEXT("The distance follows the impact"), [this] { return Same(TEXT("Munich to Milan"), Scene().ObserverM / 1000, 349, 5); });
	Do([this] { Scene().bPlaying = false; Scene().SetTime(200); });
	Click(TEXT("Look from here"));
	Wait(3);
	Check(TEXT("Look from here stands there"), [this] {
		const FVector Eye = Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM);
		return True(TEXT("View"), Rig().IsAtHome()) + Same(TEXT("Metres from the place"), FVector::Distance(Eye, Scene().ObserverOut() * Eye.Size()), 0, 5) + Same(TEXT("Height"), Eye.Size() - impact::kEarthRadiusM, 30, 5);
	});
	Shot(TEXT("from_your_location"));
	Do([this] { Saved = Rig().GetActorRotation().Yaw; });
	Do([this] { Move(FVector2D(800, 400)); });
	Do([this] { Button(true); });
	Do([this] { Move(FVector2D(900, 400)); });
	Do([this] { Move(FVector2D(1000, 400)); });
	Do([this] { Button(false); });
	Check(TEXT("Dragging looks around"), [this] { return True(TEXT("Turned"), FMath::Abs(FRotator::NormalizeAxis(Rig().GetActorRotation().Yaw - Saved)) > 3); });
	Press(EKeys::P);
	Press(EKeys::H);
	Check(TEXT("H goes back there"), [this] { return True(TEXT("View"), Rig().IsAtHome()); });
	Click(TEXT("Planet"));
	Do([this] { Rig().Snap(); });
	Shot(TEXT("planet_with_your_location"));

	Click(TEXT("Point to it on the globe"));
	Do([this] { Rig().Snap(); });
	Do([this] { SavedLatitude = Scene().LatitudeDeg; });
	ClickAt([this] { return PlaceOnScreen(41.9, 12.5); });
	Check(TEXT("Pointing at the globe moves you, not the impact"), [this] {
		return Same(TEXT("Latitude"), Scene().GetHome().LatitudeDeg, 41.9, 0.12) + Same(TEXT("Longitude"), Scene().GetHome().LongitudeDeg, 12.5, 0.12) + Same(TEXT("Impact"), Scene().LatitudeDeg, SavedLatitude) + True(TEXT("Picking is over"), !Scene().bPicking);
	});
	Drag(TEXT("Observer"), 0.5);
	Check(TEXT("The slider leaves the town for a plain distance"), [this] { return True(TEXT("No name"), Scene().GetHome().Name.IsEmpty()) + Same(TEXT("Distance"), Scene().ObserverM, 100 * FMath::Pow(10, SImpactPanel::FarthestLog / 2), 3000); });
	Click(TEXT("Whole world"));
	Shot(TEXT("whole_world"));
	Click(TEXT("Impact"));
	Click(TEXT("Places"));
	Click(TEXT("Satellite"));
	Check(TEXT("Places and Satellite buttons"), [this] { return True(TEXT("Hidden"), !Scene().bShowPlaces && !Scene().bSatellite); });
	Click(TEXT("Places"));
	Click(TEXT("Satellite"));
}

// The map from straight above with the rings on it, and the list that switches them.
void FImpactControls::PlanMap()
{
	const char *Windows = "Most windows shatter", *Clothes = "Clothing catches fire";
	const auto Ring = [this](const char* Name) -> const impact::Zone* {
		for (const impact::Zone& Zone : Scene().Zones())
			if (!FCStringAnsi::Strcmp(Zone.name, Name))
				return &Zone;
		return nullptr;
	};
	const auto On = [this, Ring](const char* Name) { return Ring(Name) && Scene().IsRingOn(*Ring(Name)); };
	const auto HeightM = [this] { return (Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM)).Size() - impact::kEarthRadiusM; };
	Click(TEXT("Ries"));
	Click(TEXT("Pause"));
	Do([this] { Scene().SetGroundZero(45.75, 4.85); Scene().SetTime(Scene().EndTime()); Scene().bPlaying = false; });
	Click(TEXT("Your location"));
	Enter(TEXT("Your place"), TEXT("geneva"));
	Click(TEXT("Impact"));
	Click(TEXT("Map"));
	Do([this] { Rig().Snap(); });
	Check(TEXT("Map looks straight down with north up"), [this] {
		const FVector North = Scene().FromEarth(FVector::UpVector), Down = -(Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal();
		return True(TEXT("Map view"), Rig().IsMap()) + Same(TEXT("Straight down"), FVector::DotProduct(Rig().GetActorForwardVector(), Down), 1, 1e-6) + True(TEXT("North up"), FVector::DotProduct(Rig().GetActorUpVector(), North) > 0.5);
	});
	Wait(1);
	Until(20, [this] { return !Scene().GetImagery()->IsLoading(); });
	Shot(TEXT("map_rings"));
	Check(TEXT("Everything it reaches is on the map"), [this] {
		FString Wrong;
		for (const impact::Zone& Zone : Scene().Zones())
			for (int32 Side = 0; Side < 2 && Scene().IsRingOn(Zone); ++Side)
			{
				const double Turn = FMath::RadiansToDegrees(Scene().EdgeOf(Zone, FMath::DegreesToRadians((Side ? 0.0 : 180.0) - Scene().HeadingDeg)) / impact::kEarthRadiusM) * (Side ? 1 : -1);
				int32 Width = 0, Height = 0;
				Player().GetViewportSize(Width, Height);
				const FVector2D At = PlaceOnScreen(Scene().LatitudeDeg + Turn, Scene().LongitudeDeg);
				Wrong += True(UTF8_TO_TCHAR(Zone.name), At.Y > 0 && At.Y < Height);
			}
		return Wrong;
	});
	Until(30, [this] { return Scene().KilledInAll().IsSet(); });
	Check(TEXT("Each ring says how many die inside it"), [this, Ring] {
		FString Wrong;
		const TOptional<FImpactShare> All = Scene().KilledInAll();
		Wrong += True(TEXT("Counted"), All.IsSet() && All->Killed > 1e6);
		for (int32 i = 0; All && i < static_cast<int32>(Scene().Zones().size()); ++i)
		{
			const TOptional<FImpactShare> In = Scene().KilledIn(i);
			const TOptional<double> People = Scene().PeopleIn(i);
			// The dead are people of that ring, and no more than all of them.
			Wrong += True(UTF8_TO_TCHAR(Scene().Zones()[i].name), In && People && In->Night >= 0 && In->Night <= 1 && FMath::Abs(In->Killed - In->Night * *People) < 0.03 * *People + 100 && In->Killed <= 1.0001 * All->Killed);
		}
		return Wrong;
	});
	CheckRing(TEXT("The ring for windows is where the numbers say, to the north-west"), Windows, 300, true);
	CheckRing(TEXT("And to the west"), Windows, 262, true);
	Check(TEXT("A ring for burning clothes is off to begin with"), [On, Clothes, Ring] { return True(TEXT("Known"), Ring(Clothes) != nullptr) + True(TEXT("Off"), !On(Clothes)); });
	CheckRing(TEXT("So it is not on the map"), Clothes, 300, false);
	Click(UTF8_TO_TCHAR(Clothes));
	Check(TEXT("A click in the list switches it on"), [On, Clothes] { return True(TEXT("On"), On(Clothes)); });
	Do([this] { Rig().Snap(); });
	CheckRing(TEXT("And puts it on the map"), Clothes, 300, true);
	Click(UTF8_TO_TCHAR(Windows));
	Do([this] { Rig().Snap(); });
	CheckRing(TEXT("Another takes a ring away"), Windows, 300, false);
	Click(UTF8_TO_TCHAR(Windows));
	Click(UTF8_TO_TCHAR(Clothes));
	Click(TEXT("Rings"));
	Check(TEXT("The Rings button hides them all"), [this] { return True(TEXT("Hidden"), !Scene().bShowRings); });
	Click(TEXT("Rings"));
	Do([this] { Rig().Snap(); });

	Do([this, HeightM] { Saved = HeightM(); });
	Do([this] { Move(FVector2D(900, 500)); });
	Do([this] { FSlateApplication::Get().OnMouseWheel(3); });
	Wait(1);
	Check(TEXT("The wheel zooms in on the map"), [this, HeightM] { return True(TEXT("Lower"), HeightM() < 0.9 * Saved && HeightM() > 0.8 * Saved); });
	Do([this] { Rig().Snap(); });
	Do([this] { SavedLatitude = 0; double Lat, Lon; if (Player().PlaceUnderCursor(Lat, Lon)) SavedLatitude = Lat, SavedLongitude = Lon; });
	Do([this] { Button(true); });
	Do([this] { Move(FVector2D(960, 560)); });
	Do([this] { Move(FVector2D(1000, 600)); });
	Do([this] { Button(false); });
	Check(TEXT("Dragging the map takes the place under the cursor along"), [this] {
		double Lat = 0, Lon = 0;
		const bool bThere = Player().PlaceUnderCursor(Lat, Lon);
		return True(TEXT("On Earth"), bThere) + Same(TEXT("Latitude"), Lat, SavedLatitude, 0.03) + Same(TEXT("Longitude"), Lon, SavedLongitude, 0.03);
	});
	Click(TEXT("Close-up"));
	Press(EKeys::M);
	Do([this] { Rig().Snap(); });
	Check(TEXT("The M key goes back to a map that fits"), [this, HeightM] { return True(TEXT("Map view"), Rig().IsMap()) + Same(TEXT("Height"), HeightM() / Saved, 1, 0.02); });

	Click(TEXT("Planet"));
	Do([this] { Rig().Snap(); });
	Shot(TEXT("map_planet"));
	Click(TEXT("Chicxulub"));
	Click(TEXT("Pause"));
	Do([this] { Scene().SetTime(1200); Scene().bPlaying = false; });
	Click(TEXT("Map"));
	Do([this] { Rig().Snap(); });
	Shot(TEXT("map_chicxulub"));
	Click(TEXT("Tunguska 1908"));
	Click(TEXT("Pause"));
	Do([this] { Scene().SetTime(Scene().EndTime()); Scene().bPlaying = false; });
	Click(TEXT("Map"));
	Do([this] { Rig().Snap(); });
	Wait(1);
	Until(20, [this] { return !Scene().GetImagery()->IsLoading(); });
	Shot(TEXT("map_tunguska"));
	Click(TEXT("Close-up"));
}

// One nuclear explosion, then several, from the questions to the results.
void FImpactControls::PlanNuclear()
{
	using ESetup = AImpactScene::ESetup;
	const auto Attack = [this]() -> const FImpactAttack& { return Scene().Attack(); };
	const auto Weapon = [this]() -> const impact::NuclearScenario& { return Scene().Attack().Plan().Weapon; };
	const auto Counted = [this] { return Scene().Attack().IsReachCurrent(); };
	Click(TEXT("New simulation"));
	Click(TEXT("Nuclear weapons explode"));
	Check(TEXT("A weapon starts at the last place chosen, on the map"), [this] {
		return True(TEXT("Nuclear"), Scene().IsNuclear()) + True(TEXT("Asking"), Scene().GetSetup() == ESetup::Weapon) + True(TEXT("Map"), Rig().IsMap()) + Same(TEXT("Latitude"), Scene().LatitudeDeg, Scene().ChosenPlace.X) + True(TEXT("No asteroid fluid"), !Scene().IsFluid());
	});
	Enter(TEXT("Impact place"), TEXT("lyon"));
	Enter(TEXT("Your place"), TEXT("vienne"));
	Check(TEXT("Over one town, seen from another"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 45.75, 0.1) + Same(TEXT("Burst"), Scene().Attack().Burst().latitudeDeg, Scene().LatitudeDeg) + True(TEXT("Observer near"), Scene().ObserverM < 60000); });
	Until(20, Counted);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("nuclear_1_where"));
	Click(TEXT("Next"));
	Click(TEXT("US: Trident, 90 kt"));
	Check(TEXT("A weapon to choose from"), [this, Weapon, Attack] { return Same(TEXT("Yield"), Weapon().yieldKt, 90) + True(TEXT("In the air"), Weapon().burstHeightM > 500 && !Attack().HasFallout()); });
	Enter(TEXT("Yield"), TEXT("0.3 Mt"));
	Check(TEXT("Or any yield"), [Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 300) + Same(TEXT("Best height"), Weapon().burstHeightM, std::round(impact::furthestReachBurstHeight(300)), 5); });
	Enter(TEXT("Yield"), TEXT("5000 Mt"));
	Check(TEXT("Beyond the model is refused"), [this, Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 300) + True(TEXT("Explains why"), !ErrorShown(TEXT("Yield")).IsEmpty()); });
	Until(20, Counted);
	Wait(1);
	Shot(TEXT("nuclear_2_weapon"));
	Click(TEXT("Next"));
	Click(TEXT("On the ground"));
	Check(TEXT("On the ground there is fallout"), [Weapon, Attack] { return Same(TEXT("Height"), Weapon().burstHeightM, 0) + True(TEXT("Fallout"), Attack().HasFallout()); });
	Enter(TEXT("Wind direction"), TEXT("170"));
	Check(TEXT("The wind can be turned"), [Weapon] { return Same(TEXT("Direction"), Weapon().windToDeg, 170); });
	Until(20, Counted);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("nuclear_3_ground"));
	Click(TEXT("Next"));
	Click(TEXT("10"));
	Check(TEXT("Ten of them"), [Attack] { return Same(TEXT("Bursts"), static_cast<double>(Attack().Strike().bursts().size()), 10) + True(TEXT("Apart"), Attack().SpacingM() > 1000); });
	Until(20, Counted);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("nuclear_4_ten"));
	Click(TEXT("Just one"));
	Click(TEXT("Next"));
	Until(20, Counted);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("nuclear_5_ready"));
	Click(TEXT("Simulate"));
	Check(TEXT("Simulate sets it off"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().bPlaying) + True(TEXT("About to explode"), Scene().GetTime() < 0) + True(TEXT("Results"), Text(TEXT("How far it reaches")).IsValid()) + True(TEXT("No asteroid settings"), !Text(TEXT("Diameter")).IsValid()); });
	Until(10, [this] { return Scene().GetTime() > 1; });
	Check(TEXT("It explodes by itself"), [this] { return True(TEXT("After"), Scene().GetTime() > 0); });
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Shot(Name);
	};
	At(0.02, TEXT("nuclear_6_flash"));
	At(1, TEXT("nuclear_6_one_second"));
	At(10, TEXT("nuclear_6_ten_seconds"));
	At(60, TEXT("nuclear_6_minute"));
	At(600, TEXT("nuclear_6_ten_minutes"));
	Click(TEXT("Map"));
	At(8 * 3600, TEXT("nuclear_7_map"));
	Click(TEXT("Your location"));
	Shot(TEXT("nuclear_8_you"));
	Click(TEXT("Look from here"));
	At(1, TEXT("nuclear_9_from_here"));
	Click(TEXT("Attack"));
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Export data"));
	Check(TEXT("Its numbers can be exported"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		const FString Folder = ExportRoot() / New[0];
		FString Problem, Summary;
		TArray<FString> Files;
		IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*")), true, false);
		for (const FString& Name : Files)
		{
			Problem += True(*Name, IFileManager::Get().FileSize(*(Folder / Name)) > 60);
			if (Name == TEXT("summary.json"))
				FFileHelper::LoadFileToString(Summary, *(Folder / Name));
			IFileManager::Get().Delete(*(Folder / Name));
		}
		Problem += True(TEXT("Three files"), Files.Num() == 3) + True(TEXT("The summary is this explosion"), Summary.Contains(TEXT("killed")) && Summary.Contains(TEXT("\"yield_mt\": 0.3")));
		IFileManager::Get().DeleteDirectory(*Folder, false, false); // only when empty
		return Problem;
	});
	Click(TEXT("New simulation"));
	Check(TEXT("The questions start with the asteroid again"), [this] { return True(TEXT("Asteroid"), !Scene().IsNuclear() && Scene().GetSetup() == ESetup::Asteroid); });
	Click(TEXT("Hiroshima 1945"));
	Check(TEXT("One that happened, at its place"), [this, Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 16) + Same(TEXT("Latitude"), Scene().LatitudeDeg, 34.3946) + Same(TEXT("Height"), Weapon().burstHeightM, 600); });
	Until(20, Counted);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Until(20, [this] { return !Scene().GetImagery()->IsLoading(); });
	Shot(TEXT("nuclear_10_hiroshima"));
	Click(TEXT("Simulate"));
	Check(TEXT("What really happened stands beside the numbers"), [this] { return True(TEXT("Hiroshima"), Text(TEXT("What really happened")).IsValid() && Text(TEXT("Wooden homes ruined")).IsValid()); });
	Shot(TEXT("nuclear_11_really_happened"));
	Do([this] { Scene().LoadPreset(impact::presets()[0]); }); // for the sections after this one
	Click(TEXT("Impact"));
	Check(TEXT("Also for an asteroid"), [this] { return True(TEXT("Chelyabinsk"), Text(TEXT("In the city, 40 km to the side")).IsValid() && !Text(TEXT("Wooden homes ruined")).IsValid()); });
	Until(20, [this] { return Scene().KilledInAll().IsSet(); });
	Wait(0.5);
	Shot(TEXT("chelyabinsk_really_happened"));
	Do([this] { Scene().LoadPreset(impact::presets()[1]); });
	Until(20, [this] { return Scene().KilledInAll().IsSet(); });
	Wait(0.5);
	Shot(TEXT("tunguska_really_happened"));
	Do([this] {
		impact::Scenario Other = Now();
		Other.diameterM = 61;
		Scene().SetScenario(Other, true);
	});
	Check(TEXT("But not for one that is a little different"), [this] { return True(TEXT("Gone"), !Text(TEXT("What really happened")).IsValid()); });
	Do([this] { Scene().LoadPreset(impact::presets()[0]); });
}

// A published war plan, whose places are fixed.
void FImpactControls::PlanWar()
{
	const auto War = [this] { return Scene().Attack().War(); };
	Click(TEXT("New simulation"));
	Click(TEXT("A nuclear war plan is carried out"));
	Click(TEXT("Britain, exercise Square Leg, 1980"));
	Check(TEXT("A plan to choose from"), [this, War] { return True(TEXT("Chosen"), War() && War()->id == "squareleg") + True(TEXT("Map"), Rig().IsMap()); });
	Until(60, [this] { return Scene().Attack().IsReachCurrent(); });
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_1_which"));
	Click(TEXT("Next"));
	Enter(TEXT("Your place"), TEXT("york"));
	Check(TEXT("Looks at the explosion nearest to you"), [this] {
		const FVector2D You = Scene().ObserverPlace();
		double Nearest = 1e12;
		for (const impact::Burst& B : Scene().Attack().Strike().bursts())
			Nearest = FMath::Min(Nearest, impact::bearingTo(B.latitudeDeg, B.longitudeDeg, You.X, You.Y).distanceM);
		return Same(TEXT("Distance"), Scene().ObserverM, Nearest, 1) + True(TEXT("Plan still there"), Scene().Attack().War() != nullptr);
	});
	Shot(TEXT("war_2_where"));
	Click(TEXT("Next"));
	Shot(TEXT("war_3_ready"));
	Click(TEXT("Simulate"));
	Click(TEXT("Map"));
	Wait(6);
	Shot(TEXT("war_4_running"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(Scene().Attack().Strike().lastSeconds() + 6 * 3600); Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_5_fallout"));
	Click(TEXT("Your location"));
	Shot(TEXT("war_6_you"));
	Do([this] {
		FImpactAttack::FPlan Plan = Scene().Attack().Plan();
		for (Plan.War = 0; FImpactAttack::Wars()[Plan.War].id != "sac1956";)
			++Plan.War;
		Saved = FPlatformTime::Seconds();
		Scene().SetPlan(Plan, true);
		Saved = FPlatformTime::Seconds() - Saved;
	});
	Check(TEXT("The largest plan does not hold up the picture"), [this] { return True(*FString::Printf(TEXT("%.2f s"), Saved), Saved < 0.5); });
	Until(240, [this] { return Scene().Attack().IsReachCurrent(); });
	Check(TEXT("And is worked out in the end"), [this] { return True(TEXT("Done"), Scene().Attack().IsReachCurrent()); });
	Click(TEXT("Attack"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(Scene().EndTime()); Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_7_largest"));
	Do([this] { Scene().LoadPreset(impact::presets()[0]); }); // for the sections after this one
}

// Impacts into water, and the waves they raise around the world.
void FImpactControls::PlanSea()
{
	const auto Ocean = [this] { return Scene().GetOcean(); };
	const auto Done = [Ocean] { return Ocean()->IsRunning() && Ocean()->Progress().finished && Ocean()->Home(); };
	const auto At = [this, Ocean](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Until(10, [Ocean] { return Ocean()->IsPictureCurrent(); });
		Wait(0.5);
		Shot(Name);
	};
	Do([this] { Scene().LoadPreset(impact::presets()[4]); Scene().SetGroundZero(45.75, 4.85); });
	Enter(TEXT("Diameter"), TEXT("1 km"));
	Click(TEXT("Your location"));
	Enter(TEXT("Your place"), TEXT("lisbon"));
	Check(TEXT("No water inland"), [this] { return Same(TEXT("Depth"), Now().waterDepthM, 0); });
	Do([this] { Scene().SetGroundZero(38, -30.5); });
	Check(TEXT("The sea has its real depth"), [this] { return True(*FString::Printf(TEXT("%.0f m in the mid-Atlantic"), Now().waterDepthM), Now().waterDepthM > 800 && Now().waterDepthM < 4500); });
	Check(TEXT("The timeline covers a day"), [this] { return Same(TEXT("Hours"), Scene().EndTime() / 3600, 24); });
	Until(90, Done);
	Check(TEXT("Waves are worked out"), [this, Ocean, Done] {
		if (!Done())
			return FString(TEXT("not finished"));
		const impact::SeaAt& Here = *Ocean()->Home();
		return True(*FString::Printf(TEXT("Lisbon after %.0f min"), Here.arrivalSeconds / 60), Here.arrivalSeconds > 3600 && Here.arrivalSeconds < 5 * 3600) + True(*FString::Printf(TEXT("%.1f m"), Here.peakM.best), Here.peakM.best > 0.3 && Here.peakM.best < 100) +
			True(TEXT("In the list"), Text(TEXT("Tsunami arrives")).IsValid());
	});
	Click(TEXT("Planet"));
	At(3600, TEXT("sea_1_hour"));
	At(3 * 3600, TEXT("sea_1_three_hours"));
	Click(TEXT("Whole world"));
	Check(TEXT("Ports are listed"), [this] { return True(TEXT("New York"), Text(TEXT("New York")).IsValid()); });
	At(7 * 3600, TEXT("sea_1_seven_hours"));
	Click(TEXT("Waves"));
	Check(TEXT("Waves can be hidden"), [this, Ocean] { return True(TEXT("Hidden"), !Ocean()->IsShown()); });
	Click(TEXT("Waves"));

	Do([this] { Scene().SetFluid(false, 5); });
	Do([this] { Scene().SetGroundZero(10, -150); });
	Enter(TEXT("Diameter"), TEXT("18 km"));
	Click(TEXT("Your location"));
	Enter(TEXT("Your place"), TEXT("los angeles"));
	Until(120, Done);
	At(1200, TEXT("sea_2_twenty_minutes"));
	At(3 * 3600, TEXT("sea_2_three_hours"));
	At(10 * 3600, TEXT("sea_2_ten_hours"));
	Click(TEXT("Whole world"));
	Click(TEXT("Map"));
	At(4 * 3600, TEXT("sea_2_map"));
	Do([this] { Scene().LoadPreset(impact::presets()[0]); }); // for the sections after this one
}

void FImpactControls::PlanExport()
{
	Click(TEXT("Tunguska 1908"));
	Do([this] { Scene().HeadingDeg = 77; });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Export data"));
	Shot(TEXT("export"));
	Check(TEXT("Export data writes three files"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		const FString Folder = ExportRoot() / New[0];
		FString Problem, Summary;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("effects_by_distance.csv"), TEXT("entry.csv")})
		{
			Problem += True(Name, IFileManager::Get().FileSize(*(Folder / Name)) > 100);
			if (FCString::Strcmp(Name, TEXT("summary.json")) == 0)
				FFileHelper::LoadFileToString(Summary, *(Folder / Name));
			IFileManager::Get().Delete(*(Folder / Name));
		}
		Problem += True(TEXT("The summary is this scenario"), Summary.Contains(TEXT("airburst")) && Summary.Contains(TEXT("20000")) && Summary.Contains(TEXT("\"heading_deg\": 77")));
		// Only removed when empty, so nothing else can go with it.
		IFileManager::Get().DeleteDirectory(*Folder, false, false);
		if (OldExports.IsEmpty())
			IFileManager::Get().DeleteDirectory(*ExportRoot(), false, false);
		return Problem;
	});
}

void FImpactControls::PlanFluid()
{
	const auto Fluid = [this]() -> const UImpactFluid& { return *Scene().GetFluid(); };
	const auto Shown = [this](const TCHAR* Label) { return Text(Label).IsValid(); };
	const auto Simulated = [Fluid] { return Fluid().Progress().seconds; };

	Click(TEXT("Impact")); // its numbers, whichever page was open before
	Click(TEXT("500 km giant"));
	Click(TEXT("Draft"));
	Do([this] { FluidLead = -1e30; });
	Check(TEXT("Draft runs the giant with 5 particles across, from just before contact"), [this, Fluid] {
		return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Particle spacing"), Fluid().Settings().cellsAcross, 5) + True(TEXT("Playing"), Scene().bPlaying) +
			True(TEXT("Still on its way in"), Scene().FluidSeconds() < 0);
	});
	Until(60, [Simulated] { return Simulated() > 0; }); // it has no results before that
	Check(TEXT("Its results take the place of the formulas"), [Shown] {
		return True(TEXT("Thrown out is shown"), Shown(TEXT("Thrown out"))) + True(TEXT("Depth is hidden"), !Shown(TEXT("Depth"))) + True(TEXT("Windows break is hidden"), !Shown(TEXT("Windows break"))) +
			True(TEXT("The pressure chart is hidden"), !Shown(TEXT("Blast pressure by distance")));
	});
	Until(60, [Simulated] { return Simulated() > 40; });
	Until(60, [this, Fluid] { return Scene().FluidSeconds() > 5 && Fluid().HasPicture(); });
	Check(TEXT("The impact is drawn while the rest is still being worked out"), [this, Fluid] {
		return True(TEXT("Picture"), Fluid().HasPicture()) + True(TEXT("After contact"), Scene().FluidSeconds() > 5) + True(TEXT("Not finished"), !Fluid().Progress().finished);
	});

	// Where it happens does not matter to the rock, so the run goes on.
	Do([this, Simulated] { Saved = Simulated(); });
	Drag(TEXT("Longitude"), 0.2);
	Click(TEXT("Restart"));
	Check(TEXT("Moving the impact or starting over keeps the simulation"), [this, Simulated] { return True(TEXT("Went on"), Simulated() >= Saved) + True(TEXT("Shown from the start"), Scene().FluidSeconds() < 0); });

	Drag(TEXT("Speed"), 0.7, false);
	Check(TEXT("The formulas take over while a slider is dragged, so that the view follows it"), [this, Shown] {
		return True(TEXT("Stopped"), !Scene().IsFluid()) + True(TEXT("Depth is shown"), Shown(TEXT("Depth"))) + True(TEXT("Faster now"), Now().speedMps > 25000);
	});
	Do([this] { Button(false); });
	Check(TEXT("Letting the slider go simulates the new speed"), [this, Simulated] { return True(TEXT("Running"), Scene().IsFluid()) + True(TEXT("From the start"), Simulated() < 100 && Scene().FluidSeconds() < 0); });
	Enter(TEXT("Diameter"), TEXT("200 km"));
	Until(20, [Fluid] { return Fluid().Progress().spacingM > 0; });
	Check(TEXT("A typed diameter does too"), [Fluid] { return Same(TEXT("Particle spacing"), Fluid().Progress().spacingM, 40000, 1); });
	Enter(TEXT("Diameter"), TEXT("29 km"));
	Check(TEXT("Below 30 km the formulas take over"), [this, Shown] { return True(TEXT("Stopped"), !Scene().IsFluid()) + True(TEXT("Depth is shown"), Shown(TEXT("Depth"))) + True(TEXT("Still wanted"), Scene().WantsFluid()); });
	Enter(TEXT("Diameter"), TEXT("150 km"));
	Enter(TEXT("Water depth"), TEXT("4 km"));
	Check(TEXT("Back above 30 km it runs again, in an ocean too"), [this] { return True(TEXT("Running"), Scene().IsFluid()); });
	Click(TEXT("Off"));
	Check(TEXT("Off"), [this, Shown] { return True(TEXT("Stopped"), !Scene().IsFluid() && !Scene().WantsFluid()) + True(TEXT("Depth is shown"), Shown(TEXT("Depth"))); });
	Click(TEXT("Fine"));
	Check(TEXT("Fine"), [this, Fluid] { return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Particles across"), Fluid().Settings().cellsAcross, 10); });
	Click(TEXT("Normal"));
	Check(TEXT("Normal"), [this, Fluid] { return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Particles across"), Fluid().Settings().cellsAcross, 7); });
	Click(TEXT("Draft"));

	Click(TEXT("Cutaway"));
	Click(TEXT("Glowing sky"));
	Check(TEXT("Cutaway and Glowing sky buttons"), [this] { return True(TEXT("Cut open"), Scene().bCutaway) + True(TEXT("Sky hidden"), !Scene().bShowSky); });
	Click(TEXT("Cutaway"));
	Click(TEXT("Glowing sky"));

	// Look ahead of the simulation while paused.
	Until(60, [Simulated] { return Simulated() > 0; });
	Do([this] { Scene().bPlaying = false; Scene().SetTime(150); });
	Until(20, [Fluid] { return Fluid().HasPicture() && Fluid().IsPictureEarlier(); });
	Check(TEXT("A moment not worked out yet shows the latest one meanwhile"), [Fluid] { return True(TEXT("Earlier moment"), Fluid().HasPicture() && Fluid().IsPictureEarlier()); });
	Until(200, [this, Simulated] { return Simulated() > Scene().FluidSeconds(); });
	Until(20, [Fluid] { return Fluid().IsPictureCurrent(); });
	Check(TEXT("It appears once the simulation gets there"), [this, Fluid, Simulated] {
		return True(TEXT("Worked out"), Simulated() > Scene().FluidSeconds()) + True(TEXT("Drawn"), Fluid().IsPictureCurrent() && !Fluid().IsPictureEarlier());
	});

	Until(240, [Fluid] { return Fluid().Progress().finished; });
	Check(TEXT("The simulation finishes and keeps its energy"), [Fluid] {
		const impact::FluidProgress P = Fluid().Progress();
		UE_LOG(LogTemp, Display, TEXT("CHECK    %d particles in %.0f s, crater %.0f km, energy off by %.3f%%"), static_cast<int32>(P.particles), P.workSeconds, P.widestCavityM / 1000, 100 * P.energyDrift);
		return True(TEXT("Finished"), P.finished) + True(TEXT("Energy within 2%"), FMath::Abs(P.energyDrift) < 0.02) + True(TEXT("Crater wider than the asteroid"), P.widestCavityM > 300000);
	});
	Check(TEXT("Playback never ran ahead of the simulation"), [this] { return FluidLead < 0.5 ? FString() : FString::Printf(TEXT("%g s ahead"), FluidLead); });
	Drag(TEXT("Timeline"), 1);
	Until(10, [Fluid] { return Fluid().IsPictureCurrent(); });
	Check(TEXT("The timeline runs to a day after"), [this, Fluid] { return Same(TEXT("Time"), Scene().GetTime(), 86400, 1) + True(TEXT("Drawn"), Fluid().IsPictureCurrent()); });
	Shot(TEXT("fluid_end"));

	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Export data"));
	Check(TEXT("Export data adds the simulation's own files"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		const FString Folder = ExportRoot() / New[0];
		FString Problem, Text;
		for (const TCHAR* Name : {TEXT("fluid.json"), TEXT("air_and_sky.csv"), TEXT("whole_world.csv"), TEXT("your_location.csv"), TEXT("summary.json"), TEXT("effects_by_distance.csv"), TEXT("entry.csv")})
		{
			FString Held;
			Problem += True(Name, FFileHelper::LoadFileToString(Held, *(Folder / Name)) && Held.Len() > 100);
			Text += Held;
			IFileManager::Get().Delete(*(Folder / Name));
		}
		Problem += True(TEXT("It is this scenario"), Text.Contains(TEXT("150000")));
		// Only removed when empty, so nothing else can go with it.
		IFileManager::Get().DeleteDirectory(*Folder, false, false);
		if (OldExports.IsEmpty())
			IFileManager::Get().DeleteDirectory(*ExportRoot(), false, false);
		return Problem;
	});
}
