#include "ImpactControls.h"

#include "ImpactFluid.h"
#include "ImpactMode.h"
#include "ImpactScene.h"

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
	if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling())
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

// ---- The script --------------------------------------------------------------------------------------------

void FImpactControls::Plan()
{
	const TPair<const TCHAR*, void (FImpactControls::*)()> Parts[] = {
		{TEXT("playback"), &FImpactControls::PlanPresetsAndPlayback}, {TEXT("sliders"), &FImpactControls::PlanSliders}, {TEXT("typing"), &FImpactControls::PlanTyping},
		{TEXT("timeline"), &FImpactControls::PlanTimeline}, {TEXT("picking"), &FImpactControls::PlanPicking}, {TEXT("closeup"), &FImpactControls::PlanCloseUp},
		{TEXT("export"), &FImpactControls::PlanExport}, {TEXT("fluid"), &FImpactControls::PlanFluid},
	};
	FString Only;
	FParse::Value(FCommandLine::Get(), TEXT("-ControlsOnly="), Only);
	Render(30);
	Wait(1);
	for (const auto& Part : Parts)
		if (Only.IsEmpty() || Only.Contains(Part.Key))
		{
			// Only the presets and the fluid's own section run the simulation. The rest would each start it and wait.
			const bool bFluid = Part.Value == &FImpactControls::PlanFluid || Part.Value == &FImpactControls::PlanPresetsAndPlayback;
			Do([this, bFluid] { Scene().SetFluid(bFluid, 5); });
			(this->*Part.Value)();
		}
	const int32 Planned = Steps.Num();
	Check(TEXT("The run has something to do"), [Planned] { return True(TEXT("Known section"), Planned > 3); });
	Check(TEXT("The time never left the timeline"), [this] { return TimeProblem; });
	Check(TEXT("The camera never went underground"), [this] { return LowestEyeM > 0 ? FString() : FString::Printf(TEXT("%g m"), LowestEyeM); });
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
				Same(TEXT("Heading"), Scene().HeadingDeg, 90) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("Before impact"), Scene().GetTime() < 0) +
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
	Click(TEXT("60×"));
	Check(TEXT("60× button"), [this] { return Same(TEXT("Rate"), Scene().Rate, 60); });
	Click(TEXT("0.2×"));
	Check(TEXT("0.2× button"), [this] { return Same(TEXT("Rate"), Scene().Rate, 0.2); });
	Do([this] { Scene().SetTime(50); });
	Click(TEXT("Restart"));
	Check(TEXT("Restart button"), [this] { return True(TEXT("Near the start"), Scene().GetTime() < Scene().StartTime() + 1); });
	Do([this] { Scene().SetTime(50); });
	Press(EKeys::R);
	Check(TEXT("R restarts"), [this] { return True(TEXT("Near the start"), Scene().GetTime() < Scene().StartTime() + 1); });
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
	Do([this] { Changes = 0; });
	Place(TEXT("Latitude"), &AImpactScene::LatitudeDeg, -90, 90);
	Place(TEXT("Longitude"), &AImpactScene::LongitudeDeg, -180, 180);
	Place(TEXT("Heading"), &AImpactScene::HeadingDeg, 0, 360);
	Check(TEXT("Moving ground zero does not touch the physics"), [this] { return Same(TEXT("OnScenarioChanged count"), Changes, 0); });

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
		return True(TEXT("Paused"), !Scene().bPlaying) + Same(TEXT("Share of the event"), Scene().GetTime() / Scene().EndTime(), FMath::Pow(0.5, 2.5), 0.01);
	});
	Drag(TEXT("Timeline"), 0);
	Check(TEXT("The timeline starts at the start"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().StartTime(), 1e-3); });
	Drag(TEXT("Timeline"), 1);
	Check(TEXT("The timeline ends at the end"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Drag(TEXT("Observer"), 1);
	Check(TEXT("A far observer lengthens a finished event"), [this] { return Same(TEXT("Observer"), Scene().ObserverM, 100 * FMath::Pow(10, 4.7), 1000) + Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Drag(TEXT("Observer"), 0);
	Check(TEXT("A near observer shortens it"), [this] { return Same(TEXT("Observer"), Scene().ObserverM, 100, 0.01) + Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Drag(TEXT("Diameter"), 0.2);
	Check(TEXT("Shrinking the asteroid keeps a finished event finished"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3) + Same(TEXT("Rate"), Scene().Rate, 1); });
	Click(TEXT("Play"));
	Check(TEXT("Play starts a finished event over"), [this] { return True(TEXT("Playing from the start"), Scene().bPlaying && Scene().GetTime() < Scene().StartTime() + 2); });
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

void FImpactControls::PlanExport()
{
	Click(TEXT("Tunguska 1908"));
	Do([this] { Scene().HeadingDeg = 283; });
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
		Problem += True(TEXT("The summary is this scenario"), Summary.Contains(TEXT("airburst")) && Summary.Contains(TEXT("15000")) && Summary.Contains(TEXT("\"heading_deg\": 283")));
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

	Click(TEXT("500 km giant"));
	Click(TEXT("Draft"));
	Do([this] { FluidLead = -1e30; });
	Check(TEXT("Draft runs the giant with 5 particles across, from just before contact"), [this, Fluid] {
		return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Particle spacing"), Fluid().Settings().cellsAcross, 5) + True(TEXT("Playing"), Scene().bPlaying) +
			True(TEXT("Before contact"), Scene().FluidSeconds() < 0 && Scene().FluidSeconds() > -200);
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
	Check(TEXT("The timeline runs to three hours after"), [this, Fluid] { return Same(TEXT("Time"), Scene().GetTime(), 10800, 1) + True(TEXT("Drawn"), Fluid().IsPictureCurrent()); });
	Shot(TEXT("fluid_end"));

	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Export data"));
	Check(TEXT("Export data adds the simulation's own files"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		const FString Folder = ExportRoot() / New[0];
		FString Problem, Text;
		for (const TCHAR* Name : {TEXT("fluid.json"), TEXT("air_and_sky.csv"), TEXT("summary.json"), TEXT("effects_by_distance.csv"), TEXT("entry.csv")})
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
