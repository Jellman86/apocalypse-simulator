#include "ImpactControls.h"

#include "Async/Async.h"
#include "ImpactBake.h"
#include "ImpactEars.h"
#include "ImpactCore/Bake.h"

#include "ImpactFluid.h"
#include "ImpactHills.h"
#include "ImpactLog.h"
#include "ImpactMap.h"
#include "ImpactBlast.h"
#include "ImpactCloud.h"
#include "ImpactMode.h"
#include "ImpactOcean.h"
#include "ImpactOverlay.h"
#include "ImpactPace.h"
#include "ImpactPanel.h"
#include "ImpactScene.h"
#include "ImpactText.h"
#include "ImpactViewport.h"
#include "ImpactWidgets.h"

#include "AssetCompilingManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "ProceduralMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "GenericPlatform/ICursor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Layout/Children.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "ShaderCompiler.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "Widgets/Accessibility/SlateAccessibleWidgetCache.h"
#include "Widgets/SWidget.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#include <algorithm>

namespace
{
// Empty when the two agree, otherwise a note of the difference.
FString Same(const TCHAR* What, double Is, double Wanted, double Tolerance = 1e-6)
{
	return FMath::Abs(Is - Wanted) <= Tolerance ? FString() : FString::Printf(TEXT("%s is %g, not %g. "), What, Is, Wanted);
}
using EScreen = SImpactPanel::EScreen;
using EPage = SImpactPanel::EPage;
FString True(const TCHAR* What, bool bIs) { return bIs ? FString() : FString::Printf(TEXT("%s: no. "), What); }

FString ExportRoot() { return AImpactScene::ExportRoot(); }
TArray<FString> ExportFolders()
{
	TArray<FString> Out;
	IFileManager::Get().FindFiles(Out, *(ExportRoot() / TEXT("*")), false, true);
	return Out;
}

// A listener that removes itself while it runs destroys what it has captured, and then reads it. So it goes a moment later.
void NoMore(const FDelegateHandle& Listener)
{
	AsyncTask(ENamedThreads::GameThread, [Listener] { UGameViewportClient::OnScreenshotCaptured().Remove(Listener); });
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
	FrameSeconds = FMath::Lerp(FrameSeconds, FApp::GetDeltaTime(), 0.05);
	const double Clock = Mode.GetWorld()->GetRealTimeSeconds();
	Smoothness();
	if ((GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) || FAssetCompilingManager::Get().GetNumRemainingAssets() > 0)
		ResumeAt = FMath::Max(ResumeAt, Clock + 1);

	const double Time = Scene().GetTime();
	if (TimeProblem.IsEmpty() && (Time > Scene().EndTime() || Time < Scene().StartTime()))
		TimeProblem = FString::Printf(TEXT("%g s is outside %g to %g s, at step %d. "), Time, Scene().StartTime(), Scene().EndTime(), Next);
	if (Scene().IsFluid() && Scene().bPlaying && Scene().FluidSeconds() > 0 && !Scene().GetFluid()->Progress().finished)
		FluidLead = FMath::Max(FluidLead, Scene().FluidSeconds() - Scene().GetFluid()->Progress().seconds);
	LowestEyeM = FMath::Min(LowestEyeM, Rig().AboveGroundM);

	if (Clock < ResumeAt || WaitFrames-- > 0)
		return;
	if (Next < Steps.Num())
	{
		WaitFrames = 3;
		const TFunction<void()> Step = Steps[Next++]; // a copy, because it may add more of them
		Step();
		return;
	}
	UE_LOG(LogTemp, Display, TEXT("CONTROLS %d checks, %d failed"), Checks, Failed);
	FPlatformMisc::RequestExit(false);
	Mode.SetActorTickEnabled(false);
}

// Behind -ImpactFrames: once a second, how many pictures there were, how long the worst took and on what.
void FImpactControls::Smoothness()
{
	static const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("ImpactFrames"));
	if (!bAsked)
		return;
	static double Began = FPlatformTime::Seconds(), Last = Began;
	static int32 Pictures = 0;
	static double Worst = 0, Game = 0, Drawing = 0, Sending = 0, Card = 0;
	const double Real = FPlatformTime::Seconds();
	++Pictures;
	if (Real - Last > Worst)
	{
		Worst = Real - Last;
		Game = FPlatformTime::ToMilliseconds(GGameThreadTime), Drawing = FPlatformTime::ToMilliseconds(GRenderThreadTime);
		Sending = FPlatformTime::ToMilliseconds(GRHIThreadTime), Card = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
	}
	Last = Real;
	if (Real - Began < 1)
		return;
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	UE_LOG(LogTemp, Display, TEXT("FRAMES step %d, time %.1f s: %.1f a second, worst %.0f ms (game %.0f, drawing %.0f, sending %.0f, card %.0f), %.0f MB"), Next, Scene().GetTime(), Pictures / (Real - Began), 1000 * Worst, Game, Drawing, Sending, Card, Memory.UsedPhysical / 1048576.0);
	Began = Real, Pictures = 0, Worst = 0;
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
	Until(1, [this] { return FPlatformTime::Seconds() >= Scene().PlacingFrom; }); // the map listens again only then
	Do([this, Where] { Move(Where()); });
	// Once more, because a list that has just been scrolled can take a few frames to settle.
	Do([this, Where] { Move(Where()); });
	Do([this] { Button(true); });
	Do([this] { Button(false); });
}

// Scrolls to it first if it is further down a page.
void FImpactControls::Reveal(TFunction<TSharedPtr<SWidget>()> Which)
{
	// Twice, because on a page that has just been opened the texts above may still be about to wrap.
	for (int32 Time = 0; Time < 2; ++Time)
		Do([Which] {
			const TSharedPtr<SWidget> Widget = Which();
			for (TSharedPtr<SWidget> Up = Widget; Up; Up = Up->GetParentWidget())
				if (Up->GetType() == TEXT("SScrollBox"))
					return static_cast<SScrollBox&>(*Up).ScrollDescendantIntoView(Widget, false, EDescendantScrollDestination::IntoView, 40);
		});
}

// By its tag, or else by the text on it.
void FImpactControls::Click(const FString& Label)
{
	const auto Which = [this, Label] {
		const TSharedPtr<SWidget> Found = Tagged(Label);
		return Found ? Found : Text(Label);
	};
	Reveal(Which);
	ClickAt([this, Which] { return Centre(Which()); });
}

// Where the knob is at a share of the way along the track, or the name under a mark there.
FVector2D FImpactControls::OnTrack(const FString& Slider, double Share, bool bName) const
{
	using ImpactUi::STrack;
	const TSharedPtr<SWidget> Bar = Tagged(Slider);
	if (!Bar)
		return Centre(Bar);
	const FGeometry& Shape = Bar->GetTickSpaceGeometry();
	const double Width = Shape.GetLocalSize().X;
	// Overshoot the ends, as a hand would.
	const double X = bName ? FMath::Clamp(FMath::Lerp(static_cast<double>(STrack::Inset), Width - STrack::Inset, Share), 8.0, Width - 8) : Share <= 0 ? -30 : Share >= 1 ? Width + 30 : FMath::Lerp(static_cast<double>(STrack::Inset), Width - STrack::Inset, Share);
	return FVector2D(Shape.LocalToAbsolute(FVector2D(X, bName ? 31 : 10)));
}

void FImpactControls::ClickMark(const FString& Slider, double Place)
{
	Reveal([this, Slider] { return Tagged(Slider); });
	ClickAt([this, Slider, Place] { return OnTrack(Slider, Place, true); });
}

void FImpactControls::Drag(const FString& Slider, double Place, bool bRelease)
{
	Reveal([this, Slider] { return Tagged(Slider); });
	Do([this, Slider] { Move(OnTrack(Slider, 0.45)); });
	Do([this] { Button(true); });
	Do([this, Slider, Place] { Move(OnTrack(Slider, FMath::Lerp(0.45, Place, 0.5))); });
	Do([this, Slider, Place] { Move(OnTrack(Slider, Place)); });
	if (bRelease)
		Do([this] { Button(false); });
}

void FImpactControls::Enter(const FString& Label, const FString& Typed, FKey Finish)
{
	Reveal([this, Label] { return Tagged(Label + TEXT(" value")); });
	ClickAt([this, Label] { return Centre(Tagged(Label + TEXT(" value"))); });
	Type(Typed, Finish);
}

void FImpactControls::Enter(const FString& Label, TFunction<FString()> Typed, FKey Finish)
{
	Reveal([this, Label] { return Tagged(Label + TEXT(" value")); });
	ClickAt([this, Label] { return Centre(Tagged(Label + TEXT(" value"))); });
	Type(MoveTemp(Typed), Finish);
}

void FImpactControls::Type(const FString& Typed, FKey Finish) { Type([Typed] { return Typed; }, Finish); }
void FImpactControls::Type(TFunction<FString()> Typed, FKey Finish)
{
	Do([this, Typed] {
		for (const TCHAR C : Typed())
			Key(C == TEXT(' ') ? EKeys::SpaceBar : C < 128 && FChar::IsAlpha(C) ? FKey(*FString::Chr(FChar::ToUpper(C))) : FKey(), C);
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

void FImpactControls::Finger(int32 Which, const FVector2D& At, ETouchType::Type What)
{
	FSlateApplication& Slate = FSlateApplication::Get();
	const FPlatformUserId User = FPlatformMisc::GetPlatformUserForUserIndex(0);
	const FInputDeviceId Device = IPlatformInputDeviceMapper::Get().GetPrimaryInputDeviceForUser(User);
	if (What == ETouchType::Began)
		Slate.OnTouchStarted(Mode.GetWorld()->GetGameViewport()->GetWindow()->GetNativeWindow(), At, 1, Which, User, Device);
	else if (What == ETouchType::Moved)
		Slate.OnTouchMoved(At, 1, Which, User, Device);
	else
		Slate.OnTouchEnded(At, Which, User, Device);
}

void FImpactControls::Tap(TFunction<FVector2D()> Where)
{
	Do([this, Where] { Finger(0, Where(), ETouchType::Began); });
	Do([this, Where] { Finger(0, Where(), ETouchType::Ended); });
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
	const FVector ToSun = -Scene().FindComponentByClass<UDirectionalLightComponent>()->GetForwardVector();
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
				continue; // space
			const FVector Up = (Eye / 100 + Ray * Distance + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal();
			if (-FVector::DotProduct(Up, Ray) < 0.45 || FVector::DotProduct(Up, ToSun) < 0.1)
				continue; // hazy edge of the planet, or lit by its towns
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
	// The planet view looks at the evening side, where red light and the lamps of towns take a little off the match. What
	// shows that every place is where it should be is that no shifted or mirrored map fits as well.
	return Here > 0.7 && Here > Shifted && Here > FMath::Max(EastWest, NorthSouth) + 0.2 ? FString() : Scores;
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
			NoMore(*Handle);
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
		RingSeen = -1;
		MapProblem = TEXT("no frame was captured");
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, Handle, Ring, TowardsDegrees](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
			NoMore(*Handle);
			MapProblem = FString::Printf(TEXT("there is no ring called %hs"), Ring);
			for (const impact::Zone& Zone : Scene().Zones())
			{
				if (FCStringAnsi::Strcmp(Zone.name, Ring))
					continue;
				// Along part of it, because names lie over some of it and other rings of the same colour cross it.
				const FColor Wanted = ImpactText::RingColour(Zone.kind).ToFColorSRGB();
				int32 Seen = 0;
				constexpr int32 Most = 60;
				for (int32 i = 0; i <= Most; ++i)
				{
					const double Towards = TowardsDegrees + i - Most / 2;
					const double Lat = FMath::DegreesToRadians(Scene().LatitudeDeg), Turn = FMath::DegreesToRadians(Towards), Far = Scene().EdgeOf(Zone, FMath::DegreesToRadians(Towards - Scene().HeadingDeg)) / impact::kEarthRadiusM;
					const double Lat2 = FMath::Asin(FMath::Sin(Lat) * FMath::Cos(Far) + FMath::Cos(Lat) * FMath::Sin(Far) * FMath::Cos(Turn));
					const double East = FMath::Atan2(FMath::Sin(Turn) * FMath::Sin(Far) * FMath::Cos(Lat), FMath::Cos(Far) - FMath::Sin(Lat) * FMath::Sin(Lat2));
					const FVector2D At = PlaceOnScreen(FMath::RadiansToDegrees(Lat2), Scene().LongitudeDeg + FMath::RadiansToDegrees(East));
					double Nearest = 1e9;
					for (int32 Y = FMath::RoundToInt32(At.Y) - 2; Y <= At.Y + 2; ++Y)
						for (int32 X = FMath::RoundToInt32(At.X) - 2; X <= At.X + 2; ++X)
							if (X >= 0 && Y >= 0 && X < Width && Y < Height)
							{
								const FColor& C = Pixels[Y * Width + X];
								Nearest = FMath::Min(Nearest, FMath::Sqrt(FMath::Square(double(C.R) - Wanted.R) + FMath::Square(double(C.G) - Wanted.G) + FMath::Square(double(C.B) - Wanted.B)));
							}
					Seen += Nearest < 45;
				}
				RingSeen = static_cast<double>(Seen) / (Most + 1);
				MapProblem = FString::Printf(TEXT("%.0f%% of it is there. "), 100 * RingSeen);
			}
		});
		FScreenshotRequest::RequestScreenshot(FString(), true, false);
	});
	Wait(0.3);
	Check(Name, [this, bThere] { return RingSeen >= 0 && (bThere ? RingSeen > 0.6 : RingSeen < 0.3) ? FString() : MapProblem; });
	Render(30);
}

// Reads pixels off the picture of a coloured map and compares them with the colours that the key gives to the values
// at those places. The ground shows through a little, so it is how the colours change across the map that has to agree.
FString FImpactControls::CompareWithKey(int32 Width, int32 Height, const TArray<FColor>& Pixels) const
{
	const UImpactOverlay& Over = *Scene().GetOverlay();
	if (!Over.Chosen)
		return TEXT("nothing chosen. ");
	TArray<FVector2D> Seen, Wanted; // red against green, and green against blue
	TArray<FVector2D> Greys; // how bright, on the map and in the key
	int32 Colourless = 0, Pale = 0, Wrong = 0, Glaring = 0;
	for (int32 Y = 7; Y < Height; Y += 11)
		for (int32 X = 7; X < Width; X += 11)
		{
			double Latitude, Longitude;
			const FColor Pixel = Pixels[Y * Width + X];
			if (Pixel.R + Pixel.G + Pixel.B < 12 || !Player().PlaceAt(FVector2D(X, Y), Latitude, Longitude))
				continue;
			const double At = Over.PlaceAt(Scene(), Latitude, Longitude);
			if (At < 0)
			{
				++Colourless;
				continue;
			}
			const FColor Key = UImpactOverlay::Colour(*Over.Chosen, At).ToFColorSRGB();
			const FVector2D Shows(double(Pixel.R) - Pixel.G, double(Pixel.G) - Pixel.B), Means(double(Key.R) - Key.G, double(Key.G) - Key.B);
			if (Means.Size() < 20) // white or grey in the key: no colour to compare, but the map must not have one either
			{
				++Pale, Wrong += Shows.Size() > 50;
				Greys.Add(FVector2D(Pixel.R + Pixel.G + Pixel.B, Key.R + Key.G + Key.B) / 3);
				continue;
			}
			// The line around where people start to die is red, with a dark edge, whatever the key says there.
			const FColor Line = ImpactText::Bad.ToFColorSRGB();
			const auto IsLine = [&](int32 Across, int32 Down) {
				const FColor There = Pixels[FMath::Clamp(Y + Down, 0, Height - 1) * Width + FMath::Clamp(X + Across, 0, Width - 1)];
				return FMath::Abs(There.R - Line.R) + FMath::Abs(There.G - Line.G) + FMath::Abs(There.B - Line.B) < 90;
			};
			if (FMath::Abs(Key.R - Line.R) + FMath::Abs(Key.G - Line.G) + FMath::Abs(Key.B - Line.B) > 200 && (IsLine(0, 0) || IsLine(-4, 0) || IsLine(4, 0) || IsLine(0, -4) || IsLine(0, 4)))
				continue;
			// A line or a letter is a few pixels wide and may be white. An area that is far brighter than the key may not.
			const auto Glares = [&](int32 Across, int32 Down) {
				const FColor There = Pixels[FMath::Clamp(Y + Down, 0, Height - 1) * Width + FMath::Clamp(X + Across, 0, Width - 1)];
				return There.R + There.G + There.B > Key.R + Key.G + Key.B + 180;
			};
			Glaring += Glares(0, 0) && Glares(-5, 0) && Glares(5, 0) && Glares(0, -5) && Glares(0, 5);
			Seen.Add(Shows);
			Wanted.Add(Means);
		}
	if (Wrong > 0.05 * Pale)
		return FString::Printf(TEXT("%d of %d places have a colour that should have none. "), Wrong, Pale);
	if (Seen.Num() < 60 && Pale >= 300) // a key that goes from dark to pale, as for ash: the map has to do so too
	{
		FVector2D Mean = FVector2D::ZeroVector;
		for (const FVector2D& One : Greys)
			Mean += One / Greys.Num();
		double XY = 0, XX = 0, YY = 0;
		for (const FVector2D& One : Greys)
			XY += (One.X - Mean.X) * (One.Y - Mean.Y), XX += FMath::Square(One.X - Mean.X), YY += FMath::Square(One.Y - Mean.Y);
		const double Match = XY / FMath::Sqrt(FMath::Max(1e-9, XX * YY)), Varied = FMath::Sqrt(YY / Greys.Num());
		const FString Scores = FString::Printf(TEXT("%d places in grey, whose brightness varies by %.0f in the key; match %.3f. "), Pale, Varied, Match);
		UE_LOG(LogTemp, Display, TEXT("CHECK    colours: %s"), *Scores);
		return Varied > 8 && Match > 0.7 ? FString() : Scores; // the ground shows through, and greys differ by little
	}
	if (Seen.Num() < 60)
		return FString::Printf(TEXT("only %d coloured places on the map, and %d pale ones. "), Seen.Num(), Pale);
	if (Glaring > 0.05 * Seen.Num())
		return FString::Printf(TEXT("%d of %d places are far brighter than the key. "), Glaring, Seen.Num());
	double AB = 0, AA = 0, BB = 0, Off = 0;
	for (int32 i = 0; i < Seen.Num(); ++i)
	{
		AB += Seen[i] | Wanted[i], AA += Seen[i] | Seen[i], BB += Wanted[i] | Wanted[i];
		Off += (Seen[i] - Wanted[i]).Size();
	}
	const double Match = AB / FMath::Sqrt(FMath::Max(1e-9, AA * BB));
	const FString Scores = FString::Printf(TEXT("%d coloured places, %d pale ones, %d without and %d too bright; match %.3f, off by %.0f on average. "), Seen.Num(), Pale, Colourless, Glaring, Match, Off / Seen.Num());
	UE_LOG(LogTemp, Display, TEXT("CHECK    colours: %s"), *Scores);
	return Match > 0.9 || Off < 5 * Seen.Num() ? FString() : Scores; // greys have no direction to agree on
}

void FImpactControls::CheckColours(const FString& Name)
{
	Render(100);
	Wait(0.8);
	Do([this] {
		MapProblem = TEXT("no frame was captured");
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, Handle](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
			MapProblem = CompareWithKey(Width, Height, Pixels);
			if (TArray64<uint8> File; !MapProblem.IsEmpty()) // to see what was wrong
			{
				FImageUtils::PNGCompressImageArray(Width, Height, Pixels, File);
				FFileHelper::SaveArrayToFile(File, *(FPaths::ProjectSavedDir() / TEXT("Controls") / FString::Printf(TEXT("wrong_colours_%d.png"), ++Miscoloured)));
			}
			NoMore(*Handle);
		});
		FScreenshotRequest::RequestScreenshot(false);
	});
	Check(Name, [this] { return MapProblem; });
	Render(30);
}

void FImpactControls::CheckLit(const FString& Name)
{
	Render(100);
	Wait(0.5);
	Do([this] {
		MapProblem = TEXT("no frame was captured");
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, Handle](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
			NoMore(*Handle);
			// Land is redder than the haze above it, which is all that is left of ground without light.
			int32 Land = 0, All = 0;
			for (int32 Y = Height / 5; Y < 3 * Height / 4; Y += 7)
				for (int32 X = Width / 3; X < 4 * Width / 5; X += 7, ++All)
					Land += Pixels[Y * Width + X].R > 70;
			MapProblem = True(*FString::Printf(TEXT("%d of %d places are land in daylight"), Land, All), Land > All / 12);
		});
		FScreenshotRequest::RequestScreenshot(false);
	});
	Check(Name, [this] { return MapProblem; });
	Render(30);
}

// Takes a picture with the mushroom cloud and one without. Where they differ there is a cloud, which has to be as high
// and as wide as the simulated one would look from here.
bool FImpactControls::FogAt(double Seconds)
{
	const impact::CloudFilm* Film = Scene().GetCloud()->GetFilm();
	return Film && Film->between(Film->frameAt(Seconds)).fogRadiusM > 0;
}

void FImpactControls::Trace(FName Kind, double Seconds, TFunction<bool()> Ready)
{
	Do([this] { Traced.Reset(), TracedFrom = TracedTo = FPlatformTime::Seconds(); });
	Until(Seconds, [this, Kind, Ready] {
		if (const FImpactProgress::FTask* Task = Scene().GetProgress().Tasks().FindByPredicate([Kind](const FImpactProgress::FTask& T) { return T.Kind == Kind; }))
			Traced.Add(FVector2D(FPlatformTime::Seconds(), Task->Share));
		TracedTo = FPlatformTime::Seconds();
		return Ready();
	});
}

void FImpactControls::CheckTrace(const FString& Name)
{
	Check(Name, [this] {
		// Nobody misses a bar for what is done in a moment, so it only comes after half a second.
		if (const double Missed = (Traced.IsEmpty() ? TracedTo : Traced[0].X) - TracedFrom; Missed > 1.2)
			return FString::Printf(TEXT("none for %.1f s. "), Missed);
		if (Traced.Num() < 10)
			return FString();
		const double Begin = Traced[0].X, Took = Traced.Last().X - Begin;
		double Worst = 0; // against a bar that moves evenly
		bool bBack = false;
		for (int32 i = 1; i < Traced.Num(); ++i)
		{
			bBack |= Traced[i].Y < Traced[i - 1].Y;
			Worst = FMath::Max(Worst, FMath::Abs(Traced[i].Y - FMath::Lerp(Traced[0].Y, 1.0, (Traced[i].X - Begin) / Took)));
		}
		UE_LOG(LogTemp, Display, TEXT("CHECK    the bar took %.1f s from %.2f and was %.2f off an even pace at most"), Took, Traced[0].Y, Worst);
		return True(TEXT("Never goes back"), !bBack) + True(*FString::Printf(TEXT("Reaches the end, not %.2f"), Traced.Last().Y), Traced.Last().Y > 0.85) + True(*FString::Printf(TEXT("Fairly even, not %.2f off"), Worst), Worst < 0.35);
	});
}

// The picture has to change when the cloud is taken away.
void FImpactControls::CheckCloudSeen(const FString& Name)
{
	const auto Capture = [this](TFunction<void(const TArray<FColor>&)> Use) {
		Wait(0.6);
		Do([this, Use] {
			const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
			*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [Handle, Use](int32, int32, const TArray<FColor>& Pixels) {
				Use(Pixels);
				NoMore(*Handle);
			});
			FScreenshotRequest::RequestScreenshot(false);
		});
	};
	Do([this] { Scene().bShowMushroom = Scene().GetCloud()->bShadow = false; });
	Capture([this](const TArray<FColor>& Pixels) { Without = Pixels; });
	Do([this] { Scene().bShowMushroom = true; });
	const TSharedRef<int32> Changed = MakeShared<int32>(-1);
	Capture([this, Changed](const TArray<FColor>& Pixels) {
		*Changed = 0;
		for (int32 i = 0; i < FMath::Min(Pixels.Num(), Without.Num()); ++i)
			*Changed += FMath::Abs(Pixels[i].R - Without[i].R) + FMath::Abs(Pixels[i].G - Without[i].G) + FMath::Abs(Pixels[i].B - Without[i].B) > 40;
	});
	Wait(0.2);
	Do([this] { Scene().GetCloud()->bShadow = true; });
	Check(Name, [this, Changed] { return *Changed > 0.004 * Without.Num() ? FString() : FString::Printf(TEXT("Only %d of %d pixels show it. "), *Changed, Without.Num()); });
}

void FImpactControls::CheckCloud(const FString& Name)
{
	Render(100);
	const auto Capture = [this](TFunction<void(int32, int32, const TArray<FColor>&)> Use) {
		Wait(0.8);
		Do([this, Use] {
			MapProblem = TEXT("no frame was captured");
			const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
			*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [Handle, Use](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
				Use(Width, Height, Pixels);
				NoMore(*Handle);
			});
			FScreenshotRequest::RequestScreenshot(false);
		});
	};
	Do([this] { Scene().bShowMushroom = Scene().GetCloud()->bShadow = false; }); // the shadow is no part of it
	Capture([this](int32, int32, const TArray<FColor>& Pixels) { Without = Pixels; });
	Do([this] { Scene().bShowMushroom = true; });
	Capture([this](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
		const impact::CloudFilm* Film = Scene().GetCloud()->GetFilm();
		if (!Film || Without.Num() != Pixels.Num())
		{
			MapProblem = TEXT("there is no cloud");
			return;
		}
		// Only the middle of the screen, which the panels leave free.
		FBox2D Seen(ForceInit), Wanted(ForceInit);
		for (int32 X = 410; X < 1355; ++X)
		{
			int32 Run = 0; // specks do not count
			for (int32 Y = 60; Y < 900; ++Y)
			{
				const FColor &A = Pixels[Y * Width + X], &B = Without[Y * Width + X];
				Run = FMath::Abs(A.R - B.R) + FMath::Abs(A.G - B.G) + FMath::Abs(A.B - B.B) > 24 ? Run + 1 : 0;
				if (Run >= 6)
					Seen += FVector2D(X, Y - 5);
			}
		}
		const impact::CloudFilm::Frame F = Film->between(Film->frameAt(Scene().SinceCloud()));
		for (int32 k = 0; k < 64; ++k)
		{
			const FVector Out = FRotator(0, k * 360.0 / 64, 0).Vector();
			FVector2D At;
			// The top is a dome, so its edge is lower than its middle.
			for (const FVector& P : {Out * 0.45 * F.cloudRadiusM + FVector(0, 0, F.cloudTopM), Out * F.cloudRadiusM + FVector(0, 0, 0.8 * F.cloudTopM)})
				if (Player().ProjectWorldLocationToScreen(P * 100, At))
					Wanted += At;
		}
		const double Off = 0.12 * FMath::Max(Wanted.GetSize().X, 60.0) + 8;
		MapProblem = !Seen.bIsValid ? FString(TEXT("nothing to see")) : Same(TEXT("Top"), Seen.Min.Y, FMath::Max(Wanted.Min.Y, 60.0), Off) + Same(TEXT("Left"), Seen.Min.X, FMath::Max(Wanted.Min.X, 410.0), Off) + Same(TEXT("Right"), Seen.Max.X, FMath::Min(Wanted.Max.X, 1354.0), Off);
	});
	Check(Name, [this] { return MapProblem; });
	Do([this] { Scene().GetCloud()->bShadow = true; });
	Render(30);
}

// Goes to the list of events and picks one, as a user would.
void FImpactControls::Watch(const TCHAR* Id)
{
	static const TSet<FString> Imagined = {TEXT("cascadia"), TEXT("shakeout"), TEXT("nankai"), TEXT("miss2012"), TEXT("2024yr4"), TEXT("wr104"), TEXT("yellowstone"), TEXT("betelgeuse"), TEXT("levy"),
		TEXT("swarm"), TEXT("dark"), TEXT("taken"), TEXT("oval"), TEXT("furnace"), TEXT("moon"), TEXT("planet"), TEXT("slow"), TEXT("still"), TEXT("sudden"), TEXT("quarter"), TEXT("hangs"), TEXT("near"),
		TEXT("brighter"), TEXT("dimmer"), TEXT("sunout"), TEXT("giant"), TEXT("gnomon"), TEXT("sundial")};
	Do([this] { Mode.Panel->GoTo(SImpactPanel::EScreen::Start); });
	Shelf(Imagined.Contains(Id) ? TEXT("What if") : TEXT("Real events"));
	Click(Id);
}

// One of the three lists on the first screen, by its name in English.
void FImpactControls::Shelf(const TCHAR* Name)
{
	ClickAt([this, Name] { return Centre(Text(ImpactText::Say(Name))); });
}

void FImpactControls::Take(const TCHAR* Kind)
{
	Do([this] { Mode.Panel->GoTo(SImpactPanel::EScreen::Start); });
	Shelf(TEXT("Make your own"));
	Click(FString(TEXT("Start ")) + Kind);
}

// Leaves the settings for the results and stops the clock there.
void FImpactControls::ToTheEnd()
{
	Do([this] { Scene().bPlaying = false; Scene().SetTime(Scene().EndTime()); });
}

// ---- The script --------------------------------------------------------------------------------------------

void FImpactControls::Plan()
{
	const TPair<const TCHAR*, void (FImpactControls::*)()> Parts[] = {
		{TEXT("start"), &FImpactControls::PlanStart}, {TEXT("events"), &FImpactControls::PlanEvents}, {TEXT("sliders"), &FImpactControls::PlanSliders}, {TEXT("typing"), &FImpactControls::PlanTyping},
		{TEXT("timeline"), &FImpactControls::PlanTimeline}, {TEXT("placing"), &FImpactControls::PlanPlacing}, {TEXT("closeup"), &FImpactControls::PlanCloseUp}, {TEXT("places"), &FImpactControls::PlanPlaces},
		{TEXT("slips"), &FImpactControls::PlanSlips}, {TEXT("rings"), &FImpactControls::PlanRings}, {TEXT("colours"), &FImpactControls::PlanColours}, {TEXT("people"), &FImpactControls::PlanPeople}, {TEXT("heat"), &FImpactControls::PlanHeat}, {TEXT("nuclear"), &FImpactControls::PlanNuclear}, {TEXT("giants"), &FImpactControls::PlanGiants}, {TEXT("quake"), &FImpactControls::PlanQuake}, {TEXT("star"), &FImpactControls::PlanStar}, {TEXT("volcano"), &FImpactControls::PlanVolcano}, {TEXT("homes"), &FImpactControls::PlanHomes}, {TEXT("sound"), &FImpactControls::PlanSound}, {TEXT("spoken"), &FImpactControls::PlanSpoken}, {TEXT("sky"), &FImpactControls::PlanSky}, {TEXT("views"), &FImpactControls::PlanViews}, {TEXT("real"), &FImpactControls::PlanReal}, {TEXT("solar"), &FImpactControls::PlanSolar}, {TEXT("sunlight"), &FImpactControls::PlanSunlight}, {TEXT("dark"), &FImpactControls::PlanDark}, {TEXT("pass"), &FImpactControls::PlanPass}, {TEXT("still"), &FImpactControls::PlanStill}, {TEXT("moon"), &FImpactControls::PlanMoon}, {TEXT("comet"), &FImpactControls::PlanComet}, {TEXT("cloud"), &FImpactControls::PlanCloud}, {TEXT("inside"), &FImpactControls::PlanInside}, {TEXT("hills"), &FImpactControls::PlanHills}, {TEXT("city"), &FImpactControls::PlanCity}, {TEXT("photos"), &FImpactControls::PlanPhotos}, {TEXT("plume"), &FImpactControls::PlanPlume}, {TEXT("war"), &FImpactControls::PlanWar},
		{TEXT("sea"), &FImpactControls::PlanSea}, {TEXT("save"), &FImpactControls::PlanSave}, {TEXT("fluid"), &FImpactControls::PlanFluid}, {TEXT("languages"), &FImpactControls::PlanLanguages}, {TEXT("touch"), &FImpactControls::PlanTouch}, {TEXT("waiting"), &FImpactControls::PlanWaiting}, {TEXT("baked"), &FImpactControls::PlanBaked}, {TEXT("map"), &FImpactControls::PlanMap}, {TEXT("look"), &FImpactControls::PlanLook}, {TEXT("ask"), &FImpactControls::PlanAsk}, {TEXT("spoiled"), &FImpactControls::PlanSpoiled}, {TEXT("chance"), &FImpactControls::PlanChance}, {TEXT("art"), &FImpactControls::PlanArt}, {TEXT("speed"), &FImpactControls::PlanSpeed}, {TEXT("lights"), &FImpactControls::PlanLights}, {TEXT("guide"), &FImpactControls::PlanGuide}, {TEXT("store"), &FImpactControls::PlanStore}, {TEXT("smooth"), &FImpactControls::PlanSmooth}, {TEXT("hand"), &FImpactControls::PlanHand},
	};
	const TArray<FString> OnlyWhenNamed = {TEXT("chance"), TEXT("photos"), TEXT("art"), TEXT("lights"), TEXT("speed"), TEXT("smooth"), TEXT("guide"), TEXT("store"), TEXT("hand")};
	FString Asked;
	FParse::Value(FCommandLine::Get(), TEXT("-ControlsOnly="), Asked);
	TArray<FString> Only;
	Asked.ParseIntoArray(Only, TEXT("+"));
	Render(30);
	Wait(1);
	Until(20, [] { return FImpactPlaces::Get() != nullptr; });
	for (const auto& Part : Parts)
		if (Only.IsEmpty() ? !OnlyWhenNamed.Contains(FString(Part.Key)) : Only.Contains(FString(Part.Key)))
		{
			// Only these run the simulation of the rock. The rest would each start it and wait.
			const bool bFluid = Part.Value == &FImpactControls::PlanFluid || Part.Value == &FImpactControls::PlanStart || Part.Value == &FImpactControls::PlanEvents || Part.Value == &FImpactControls::PlanWaiting;
			Do([this, bFluid] { Scene().SetFluid(bFluid, 5); });
			(this->*Part.Value)();
		}
	const int32 Planned = Steps.Num();
	Check(TEXT("The run has something to do"), [Planned] { return True(TEXT("Known section"), Planned > 5); });
	Check(TEXT("The time never left the timeline"), [this] { return TimeProblem; });
	Check(TEXT("The camera never went underground"), [this] { return LowestEyeM > 0 ? FString() : FString::Printf(TEXT("%g m"), LowestEyeM); });
}

// The checks were written for a window of 1600 by 1000. In a smaller one, distances on the picture shrink with it.
static FIntPoint WindowSize() { return GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint(1600, 1000); }
static double Shrunk() { return FMath::Min(1.0, FMath::Min(WindowSize().X / 1600.0, WindowSize().Y / 1000.0)); }
static FVector2D Corner() { return FVector2D(1390, 40) * FVector2D(WindowSize()) / FVector2D(1600, 1000); } // empty space, beside the globe

// The card about the aftermath covers nothing that one can press.
FString FImpactControls::CardClear() const
{
	const TSharedPtr<SWidget> Card = Tagged(TEXT("Aftermath"));
	FString Problem = True(TEXT("The card is there"), Card.IsValid());
	for (const TCHAR* Other : {TEXT("Dial"), TEXT("Reset view"), TEXT("Zoom in"), TEXT("What to show"), TEXT("Colour nothing")})
		if (const TSharedPtr<SWidget> One = Tagged(Other); One && Card && FSlateRect::DoRectanglesIntersect(One->GetTickSpaceGeometry().GetLayoutBoundingRect(), Card->GetTickSpaceGeometry().GetLayoutBoundingRect()))
			Problem += FString::Printf(TEXT("It covers %s. "), Other);
	return Problem;
}

// The bar at the bottom holds all that is in it, the names under the line of time included.
FString FImpactControls::BarFits() const
{
	const TSharedPtr<SWidget> Line = Tagged(TEXT("Timeline")), Views = Tagged(TEXT("Views"));
	const float Below = Line ? Line->GetTickSpaceGeometry().GetLayoutBoundingRect().Bottom - Mode.Panel->GetTickSpaceGeometry().GetLayoutBoundingRect().Bottom : 0;
	const float Beyond = Views ? Views->GetTickSpaceGeometry().GetLayoutBoundingRect().Right - (Mode.Panel->GetTickSpaceGeometry().GetLayoutBoundingRect().Right - 22 * Mode.Panel->GetTickSpaceGeometry().Scale) : 0;
	return True(TEXT("The line of time is there"), Line.IsValid()) + (Below > 1 ? FString::Printf(TEXT("The line of time ends %.0f below the window. "), Below) : FString())
		+ (Beyond > 1 ? FString::Printf(TEXT("The choice of view ends %.0f too far to the right. "), Beyond) : FString()) + CutOff();
}

FString FImpactControls::CutOff() const
{
	struct FSeen
	{
		FArrangedWidget Widget;
		FSlateRect Room;
		FSlateRect Window; // the part of a scrolled list that is on screen
	};
	FString Problem;
	const FGeometry& All = Mode.Panel->GetTickSpaceGeometry();
	const FSlateRect Whole = All.GetLayoutBoundingRect();
	TArray<FSeen> Queue = {{FArrangedWidget(Mode.Panel.ToSharedRef(), All), Whole, Whole}};
	for (int32 i = 0; i < Queue.Num(); ++i)
	{
		const FSeen Seen = Queue[i];
		SWidget& Widget = *Seen.Widget.Widget;
		const FGeometry& Shape = Seen.Widget.Geometry;
		const FSlateRect Box = Shape.GetLayoutBoundingRect();
		if (Widget.GetType() == TEXT("STextBlock") && FSlateRect::DoRectanglesIntersect(Box, Seen.Window))
		{
			const FString Shown = static_cast<STextBlock&>(Widget).GetText().ToString();
			// The space at which a line is broken counts in its width, though nobody sees it.
			const double Size = static_cast<STextBlock&>(Widget).GetFontRef().Size, Space = Widget.GetDesiredSize().Y > 2.2 * Size ? 0.3 * Size : 0;
			const double Needs = Widget.GetDesiredSize().X - Space, Has = Shape.GetLocalSize().X;
			if (!Shown.IsEmpty() && Has > 0 && (Needs > Has + 4 || Box.Right > Seen.Room.Right + 1.5))
				Problem += FString::Printf(TEXT("\"%s\" needs %.0f and has %.0f. "), *Shown, Needs, Has - FMath::Max(0.f, Box.Right - Seen.Room.Right));
		}
#if WITH_ACCESSIBILITY
		// A screen reader has to have something to say about all that can be used.
		static const TArray<FName> Used = {TEXT("SButton"), TEXT("SPress"), TEXT("STrack"), TEXT("SEditableText"), TEXT("SPlaceLine")};
		if (Used.Contains(Widget.GetType()) && (!Widget.IsAccessible() || Widget.GetAccessibleText().ToString().TrimStartAndEnd().IsEmpty()))
			Problem += FString::Printf(TEXT("%s \"%s\" has no name to read out. "), *Widget.GetType().ToString(), *Widget.GetTag().ToString());
#endif
		// Every coloured panel has to hold what is on it.
		const FSlateRect Room = Widget.GetType() == TEXT("SPane") ? Box : Seen.Room;
		const FSlateRect Window = Widget.GetType() == TEXT("SScrollBox") ? Seen.Window.IntersectionWith(Box) : Seen.Window;
		// Ask where the children go. What they remember themselves can be from an earlier screen when they are scrolled out of view.
		FArrangedChildren Children(EVisibility::Visible);
		Widget.ArrangeChildren(Shape, Children);
		for (int32 Child = 0; Child < Children.Num(); ++Child)
			Queue.Add({Children[Child], Room, Window});
	}
	return Problem;
}

// A walk through the screens in every language, to see that all of it is translated and fits.
void FImpactControls::PlanLanguages()
{
	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
	Shelf(TEXT("Make your own"));
	Click(TEXT("Language"));
	Wait(0.3);
	Shot(TEXT("languages"));
	Click(TEXT("Language back"));
	Check(TEXT("Every language is called what it calls itself"), [] {
		FString Names;
		for (const ImpactText::FLanguage& L : ImpactText::Languages())
			Names += L.Name + TEXT(" ");
		return True(*Names, Names == TEXT("English Deutsch Español Français Italiano 日本語 Polski Português 简体中文 "));
	});
	Check(TEXT("One can look at the languages and go back"), [this] { return True(TEXT("The start"), Tagged(TEXT("Start asteroid")).IsValid()); });
	Click(TEXT("About"));
	Wait(0.3);
	Shot(TEXT("about"));
	Check(TEXT("Everybody whose work is used is named"), [this] { return True(TEXT("Shown"), Tagged(TEXT("About evidence")).IsValid()) + CutOff(); });
	Click(TEXT("Load satellite"));
	Check(TEXT("Satellite pictures can be switched off before anything is loaded"), [this] { return True(TEXT("Off"), !Scene().bSatellite); });
	Click(TEXT("Load satellite"));
	Check(TEXT("And on again"), [this] { return True(TEXT("On"), Scene().bSatellite); });
	Click(TEXT("About back"));
	for (const ImpactText::FLanguage& L : ImpactText::Languages())
	{
		const FString Code = L.Code;
		const auto Look = [this, Code](const TCHAR* Name) {
			Wait(0.5);
			Shot(Code + TEXT("_") + Name);
			// A line that has only just changed has no width of its own yet, so nothing counts that is gone a moment later.
			Do([this] { CutBefore = CutOff(); });
			Wait(0.15);
			Check(FString::Printf(TEXT("%s, %s: everything fits"), *Code, Name), [this] { return (CutBefore.IsEmpty() ? CutBefore : CutOff()) + (Tagged(TEXT("Views")) ? BarFits() : FString()); });
		};
		const auto Pages = [this, Look](const TCHAR* Name, std::initializer_list<TPair<const TCHAR*, SImpactPanel::EPage>> All) {
			ToTheEnd();
			for (const auto& P : All)
			{
				Do([this, Page = P.Value] { Mode.Panel->ShowPage(Page); });
				Look(*(FString(Name) + TEXT("_") + P.Key));
			}
		};
		Do([this] { Mode.Panel->GoTo(EScreen::Start); });
		Click(TEXT("Language"));
		Click(TEXT("Language ") + Code);
		Wait(0.3);
		Check(FString::Printf(TEXT("%s: spoken after a click"), *Code), [Code] { return True(TEXT("Language"), ImpactText::Language().Code == Code); });
		Until(20, [] { return FImpactPlaces::Get() != nullptr; });
		Check(FString::Printf(TEXT("%s: towns have the names that it gives them"), *Code), [Code] {
			static const TMap<FString, TPair<const TCHAR*, const TCHAR*>> Munich = { // what one types, and what is shown then
				{TEXT("en"), {TEXT("munich"), TEXT("Munich, Bavaria, Germany")}}, {TEXT("de"), {TEXT("munchen"), TEXT("München, Bayern, Deutschland")}},
				{TEXT("es"), {TEXT("múnich"), TEXT("Múnich, Baviera, Alemania")}}, {TEXT("fr"), {TEXT("Munich, bav"), TEXT("Munich, Bavière, Allemagne")}},
				{TEXT("it"), {TEXT("monaco di b"), TEXT("Monaco di Baviera, Baviera, Germania")}}, {TEXT("ja"), {TEXT("ミュンヘン"), TEXT("ミュンヘン, バイエルン, ドイツ")}},
				{TEXT("pl"), {TEXT("monachium"), TEXT("Monachium, Bawaria, Niemcy")}}, {TEXT("pt"), {TEXT("munique"), TEXT("Munique, Baviera, Alemanha")}},
				{TEXT("zh"), {TEXT("慕尼黑"), TEXT("慕尼黑, 巴伐利亚州, 德国")}}};
			const FImpactPlaces& Places = *FImpactPlaces::Get();
			const TArray<const FImpactPlaces::FPlace*> Found = Places.Find(Munich[Code].Key, 1);
			if (Found.IsEmpty())
				return FString(TEXT("not found. "));
			const FString English = Places.FullName(*Found[0]), Shown = ImpactText::SayPlace(English), Near = ImpactText::SayPlace(TEXT("Near ") + English);
			const TArray<const FImpactPlaces::FPlace*> Koeln = Places.Find(TEXT("Cologne, Ger"), 1);
			return True(*(TEXT("Remembered as ") + English), English == TEXT("Munich, Bavaria, Germany")) + True(*(TEXT("Shown as ") + Shown), Shown == Munich[Code].Value) + True(*Near, Near.Contains(Shown))
				+ (Code == TEXT("en") ? True(TEXT("Cologne"), !Koeln.IsEmpty() && Places.Shown(*Koeln[0]) == TEXT("Cologne")) : FString());
		});
		for (const TCHAR* Name : {TEXT("Real events"), TEXT("What if"), TEXT("Make your own")}) // the chosen one is bold, and wider for it
		{
			Shelf(Name);
			Look(*(FString(TEXT("start_")) + FString(Name).Left(4)));
		}
		Click(TEXT("Picture"));
		Look(TEXT("picture"));
		Click(TEXT("Picture back"));
		Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); });
		Take(TEXT("asteroid"));
		Click(TEXT("More"));
		// What the app writes itself, it has to understand.
		const TSharedRef<FString> Entry = MakeShared<FString>();
		for (const double Kg : {4.5e6, 2.5e9, 3e12, 7e15})
		{
			Do([Entry, Kg] { *Entry = ImpactText::Tonnes(Kg); });
			Enter(TEXT("Mass"), [Entry] { return *Entry; });
			Check(FString::Printf(TEXT("%s: understands how it writes %.3g kg"), *Code, Kg), [this, Entry, Kg] { return Same(**Entry, Scene().Sim().summary().massKg, Kg, 0.02 * Kg) + ErrorShown(TEXT("Mass")); });
		}
		Do([this] { Scene().LongitudeDeg = 0; });
		for (const double East : {13.4, -70.7})
		{
			Enter(TEXT("Longitude"), [East] { return ImpactText::Longitude(East); });
			Check(FString::Printf(TEXT("%s: understands how it writes a longitude of %g"), *Code, East), [this, East] { return Same(*ImpactText::Longitude(East), Scene().LongitudeDeg, East, 1e-6) + ErrorShown(TEXT("Longitude")); });
		}
		Look(TEXT("setup_asteroid"));
		Take(TEXT("weapon"));
		Click(TEXT("More"));
		Look(TEXT("setup_weapon"));
		Take(TEXT("war"));
		Look(TEXT("setup_war"));
		Watch(TEXT("chicxulub"));
		Until(30, [this] { return Scene().GetProgress().Tasks().IsEmpty(); });
		Pages(TEXT("chicxulub"), {{TEXT("place"), EPage::Place}, {TEXT("damage"), EPage::Damage}, {TEXT("world"), EPage::World}, {TEXT("real"), EPage::Real}});
		Watch(TEXT("hiroshima"));
		Pages(TEXT("hiroshima"), {{TEXT("place"), EPage::Place}, {TEXT("damage"), EPage::Damage}, {TEXT("real"), EPage::Real}});
		Watch(TEXT("tunguska"));
		Pages(TEXT("tunguska"), {{TEXT("place"), EPage::Place}, {TEXT("damage"), EPage::Damage}, {TEXT("real"), EPage::Real}});
		Do([this] { Rig().Show(AImpactPawn::EView::Home); });
		Look(TEXT("tunguska_home")); // with the hour and the clouds beside it
	}
	Do([this] {
		Mode.Panel->GoTo(EScreen::Start);
		Mode.Panel->Tell(TEXT("en"));
	});
	Wait(0.3);
}

// Pictures without the panels, for the app's icon and the documentation. Not a test, so it only runs when asked for.
void FImpactControls::PlanArt()
{
	const auto Bare = [this] {
		Do([this] {
			Scene().bPlaying = false, Scene().bShowPlaces = false, Scene().bSatellite = false;
			Mode.Panel->SetVisibility(EVisibility::Collapsed);
			CastChecked<UImpactViewport>(Mode.GetWorld()->GetGameViewport())->Covered = FMargin(0);
		});
	};
	const auto Dressed = [this] { Do([this] { Mode.Panel->SetVisibility(EVisibility::SelfHitTestInvisible); }); };
	const auto At = [this](const FString& Name, double Seconds, AImpactPawn::EView View, double Yaw = 0, double Pitch = 0, double Zoom = 0) {
		Do([this, Seconds, View, Yaw, Pitch, Zoom] {
			Scene().SetTime(Seconds);
			Rig().Show(View);
			Rig().Orbit(Yaw, Pitch);
			Rig().Zoom(Zoom);
			Rig().Snap();
		});
		Wait(0.7);
		Shot(FString::Printf(TEXT("%s_%d"), *Name, FMath::RoundToInt32(Seconds)));
	};
	using EView = AImpactPawn::EView;
	const auto Clouded = [this] {
		Until(5, [this] { return Scene().GetCloud()->IsWorking(); });
		Until(240, [this] { return Scene().GetCloud()->IsReady(); });
	};
	Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); });
	Watch(TEXT("barringer"));
	Do([this] {
		impact::Preset Faster = impact::presets()[2];
		Faster.scenario.diameterM = 70, Faster.scenario.speedMps = 24000;
		Scene().LoadPreset(Faster);
	});
	Bare();
	Clouded();
	for (const int32 Seconds : {2, 30, 90, 180, 300})
		At(TEXT("asteroid"), Seconds, EView::CloseUp);
	At(TEXT("asteroid_low"), 180, EView::CloseUp, 0, -10);
	Dressed();
	Watch(TEXT("hiroshima"));
	Do([this] {
		impact::NuclearScenario Bomb;
		Bomb.yieldKt = 1000, Bomb.burstHeightM = 0;
		Scene().LoadExplosion({"", "", Bomb, 37.1, -116.1}); // the test site in Nevada
	});
	Bare();
	Clouded();
	for (const int32 Seconds : {15, 60, 150, 300})
		At(TEXT("bomb"), Seconds, EView::CloseUp);
	Dressed();
	Watch(TEXT("chicxulub"));
	Bare();
	Until(60, [this] { return Scene().GetProgress().Tasks().IsEmpty(); });
	for (const int32 Seconds : {-3, 20, 90, 400, 1500})
		At(TEXT("chicxulub"), Seconds, EView::Planet);
	Dressed();
	Do([this] { Scene().SetFluid(true, 8); });
	Watch(TEXT("giant"));
	Bare();
	Until(1500, [this] { return Scene().GetFluidProgress() > 0.35; });
	for (const int32 Seconds : {-20, 40, 110, 240, 500})
		At(TEXT("giant"), Seconds, EView::Planet);
	At(TEXT("giant_side"), 110, EView::Planet, 50, -14);
	At(TEXT("giant_side"), 240, EView::Planet, 50, -14);
	Dressed();
	Do([this] { Scene().bShowPlaces = true, Scene().bSatellite = true; });
}

// The pictures of the app in Docs/GUIDE.md, each reached as its reader would. Art/guide.py puts them there.
void FImpactControls::PlanGuide()
{
	Do([this] { Mode.Panel->Learn(); }); // no hint in the pictures
	constexpr double Hour = 3600, Day = 86400;
	const auto Take1 = [this](const TCHAR* Name) {
		Wait(1);
		Until(120, [this] { return Scene().GetProgress().Tasks().IsEmpty() && (!Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady()); });
		Wait(4); // for the satellite pictures
		Shot(FString(TEXT("guide_")) + Name);
	};
	const auto At = [this, Take1](TFunction<double()> Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(FMath::Clamp(Seconds(), Scene().StartTime(), Scene().EndTime())); Rig().Snap(); });
		Take1(Name);
	};
	const auto Is = [](double Seconds) { return [Seconds] { return Seconds; }; };
	Do([this] { Scene().SetHome({}); Mode.Panel->GoTo(SImpactPanel::EScreen::Start); });
	Move(FVector2D(900, 20));
	Take1(TEXT("start"));

	// The asteroid of the first simulation.
	Take(TEXT("asteroid"));
	Enter(TEXT("Diameter"), TEXT("1 km"));
	Enter(TEXT("Impact"), TEXT("38, -30.5"));
	Enter(TEXT("Home"), TEXT("lisbon"));
	Do([] { FImpactReady::Want(true); });
	Take1(TEXT("settings-asteroid"));
	Click(TEXT("Simulate"));
	Until(30, [this] { return Scene().Readying().Share() > 0.5; });
	Shot(TEXT("guide_loading"));
	Until(120, [this] { return Scene().Readying().GetState() == FImpactReady::EState::Done; });
	Click(TEXT("Play it"));
	Do([] { FImpactReady::Want(false); });
	Click(TEXT("Map"));
	At(Is(Hour), TEXT("results-place"));
	Click(TEXT("Colour tsunami"));
	Click(TEXT("At its worst"));
	Do([this] { Scene().SetTime(3 * Hour); });
	Do([this] { Move(PlaceOnScreen(34, -22)); });
	Take1(TEXT("map-colours"));
	Click(TEXT("Colour rings"));

	// A bomb on Lyon, seen from Vienne and from Lyon itself.
	Take(TEXT("weapon"));
	Click(TEXT("On the ground"));
	Enter(TEXT("Yield"), TEXT("800 kt"));
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("vienne"));
	Do([] { FImpactReady::Want(true); });
	Take1(TEXT("settings-weapon"));
	Do([] { FImpactReady::Want(false); });
	Enter(TEXT("Yield"), TEXT("300 kt"));
	Click(TEXT("Simulate"));
	Click(TEXT("Map"));
	Click(TEXT("Damage"));
	At(Is(8 * Hour), TEXT("results-damage"));
	Click(TEXT("Your place"));
	Click(TEXT("Close up"));
	At(Is(600), TEXT("close-up"));
	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Take1(TEXT("your-place"));
	Click(TEXT("Look inside"));
	Click(TEXT("Inside rise"));
	At(Is(40), TEXT("inside-cloud"));
	Click(TEXT("Inside nothing"));
	Click(TEXT("Look inside")); // closes the list again
	Click(TEXT("From your place"));
	At(Is(0.3), TEXT("town-flash"));
	At([this] { return Scene().GetTime() - Scene().HousesAtHome().Seconds + 6; }, TEXT("town-blast"));

	Take(TEXT("war"));
	Do([this] { Scene().SetHome({}); });
	Click(TEXT("squareleg"));
	Do([] { FImpactReady::Want(true); });
	Take1(TEXT("settings-war"));
	Do([] { FImpactReady::Want(false); });
	Click(TEXT("Simulate"));
	Click(TEXT("Map"));
	Until(120, [this] { return Scene().Attack().IsReachCurrent(); });
	Do([this] { Rig().ShowMap(); });
	Click(TEXT("Colour people"));
	Move(FVector2D(900, 20));
	At([this] { return Scene().Attack().Strike().lastSeconds() + 3600; }, TEXT("people"));
	Click(TEXT("Colour rings"));

	Watch(TEXT("hiroshima"));
	Click(TEXT("In reality"));
	Click(TEXT("Map"));
	At(Is(5), TEXT("in-reality"));
	Click(TEXT("Close up"));
	Until(120, [this] { return !Scene().GetHills()->IsLoading() && !Scene().GetCity()->IsWorking() && !Scene().GetCity()->IsGrowing(); });
	Do([this] { Scene().SetTime(6); Rig().Snap(); Rig().Orbit(0, -14); Rig().Zoom(9); });
	Take1(TEXT("town-below"));

	Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); });
	Watch(TEXT("tunguska"));
	Click(TEXT("Map"));
	Click(TEXT("Colour wind"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(Scene().EndTime()); });
	Until(120, [this] { return !Scene().GetBlast()->IsWorking(); });
	Do([this] { Move(PlaceOnScreen(60.7, 102.6)); });
	Take1(TEXT("tunguska"));
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Take1(TEXT("saved"));
	Do([this] {
		for (const FString& Folder : ExportFolders())
			if (!OldExports.Contains(Folder))
				IFileManager::Get().DeleteDirectory(*(ExportRoot() / Folder), false, true);
	});

	Watch(TEXT("tohoku2011"));
	Click(TEXT("Map"));
	At(Is(180), TEXT("earthquake"));
	Watch(TEXT("pinatubo"));
	Click(TEXT("Close up"));
	Until(300, [this] { return Scene().GetCloud()->IsReady(); });
	At(Is(0.6 * Hour), TEXT("volcano"));
	Watch(TEXT("wr104"));
	Click(TEXT("Map"));
	At(Is(90 * Day), TEXT("exploding-star"));
	Do([this] { Scene().SetHome({TEXT("Quebec, Canada"), 46.8123, -71.2145}); });
	Watch(TEXT("carrington"));
	Click(TEXT("From your place"));
	At([this] { return Scene().SolarAtHome().seenBest; }, TEXT("solar-storm"));
	Do([this] { Scene().SetHome({TEXT("Lisbon, Portugal"), 38.72, -9.13}); });
	Watch(TEXT("taken"));
	Until(120, [this] { return Scene().Passing().IsCurrent(); });
	Click(TEXT("Damage"));
	Click(TEXT("Solar system"));
	At(Is(365.25 * Day), TEXT("passing-star"));
	Do([this] { Scene().SetHome({TEXT("Cape Town, South Africa"), -33.93, 18.42}); }); // further north they are never close together and low
	Click(TEXT("From your place"));
	At([this] {
		// When both stand low in the sky, not far from each other.
		double Best = 0, Least = UE_BIG_NUMBER;
		for (double Seconds = -100 * Day; Seconds < 300 * Day; Seconds += Hour)
		{
			Scene().SetTime(Seconds);
			const FVector One = Scene().ToLamp(impact::Orb::Sun), Two = Scene().ToLamp(impact::Orb::Visitor), Up = Scene().ObserverOut();
			const double Apart = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(One | Two, -1.0, 1.0))), Low = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(One | Up, Two | Up))), High = FMath::RadiansToDegrees(FMath::Asin(FMath::Max(One | Up, Two | Up)));
			const double Off = FMath::Abs(Apart - 16) + 4 * FMath::Max(0.0, 11 - Low) + 4 * FMath::Max(0.0, High - 22); // above the hills around the town
			if (Off < Least)
				Least = Off, Best = Seconds;
		}
		return Best;
	}, TEXT("two-suns"));

	Watch(TEXT("sunout"));
	Until(60, [this] { return Scene().Sunlight().IsCurrent(); });
	Click(TEXT("From your place"));
	At(Is(60 * Day), TEXT("sun-out"));

	Watch(TEXT("near"));
	Until(200, [this] { return Scene().Nearing().Sea() && Scene().Nearing().Sea()->progress().finished && Scene().Nearing().Toll(); });
	Click(TEXT("From space"));
	At(Is(78 * Hour), TEXT("moon-tides"));
	Click(TEXT("From your place"));
	At([this] { return MoonLow(); }, TEXT("moon-rises"));

	Do([this] { Scene().SetHome({TEXT("Naples, Campania, Italy"), 40.8518, 14.2681}); });
	Watch(TEXT("levy"));
	Until(120, [this] { return Scene().Comet().IsCurrent(); });
	Click(TEXT("Map"));
	Click(TEXT("Colour pressure"));
	At(Is(400), TEXT("comet"));
	Click(TEXT("Colour rings"));

	Take(TEXT("asteroid"));
	Enter(TEXT("Diameter"), TEXT("500 m"));
	Enter(TEXT("Speed"), TEXT("20 km/s"));
	Enter(TEXT("Impact"), TEXT("41.88, -87.63"));
	Enter(TEXT("Home"), TEXT("milwaukee"));
	Click(TEXT("Simulate"));
	Click(TEXT("Close up"));
	Until(120, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); });
	At(Is(200), TEXT("plume"));
	Click(TEXT("From your place"));
	At(Is(60), TEXT("plume-from-town"));

	Do([this] { Scene().SetHome({TEXT("Ulaanbaatar, Mongolia"), 47.92, 106.92}); }); // with a view of Indonesia, where the sea gives way to land
	Watch(TEXT("still"));
	Until(120, [this] { return Scene().Slowed().Known() && Scene().Slowed().Lives(0); });
	Click(TEXT("Damage"));
	At([this] { return Scene().EndTime(); }, TEXT("earth-stops"));
	Do([this] { Scene().SetHome({}); });
	Watch(TEXT("sudden"));
	Until(200, [this] { return Scene().Slowed().Rush() && Scene().Slowed().Rush()->progress().finished && Scene().Slowed().Toll(); });
	At(Is(3 * Hour), TEXT("sudden-stop"));
}

// When the near Moon stands low over the land around the observer, by day.
double FImpactControls::MoonLow() const
{
	constexpr double Hour = 3600;
	double Best = 0, Least = UE_BIG_NUMBER;
	for (double Seconds = 72 * Hour; Seconds < 200 * Hour; Seconds += 600)
	{
		Scene().SetTime(Seconds);
		const FVector Up = Scene().ObserverOut(), Moon = (Scene().ToMoon() * Scene().MoonAway() - Up * impact::kEarthRadiusM).GetSafeNormal(), Sun = Scene().FromEarth(FRotator(Scene().Nearing().Moon().sunAt(Seconds).latitudeDeg, Scene().Nearing().Moon().sunAt(Seconds).longitudeDeg, 0).Vector());
		const double High = FMath::RadiansToDegrees(FMath::Asin(Moon | Up)), SunHigh = FMath::RadiansToDegrees(FMath::Asin(Sun | Up)), Apart = FMath::RadiansToDegrees(FMath::Acos(Moon | Sun));
		// Mostly lit, and not in the full light of the day.
		if (const double Off = FMath::Abs(High - 15) + FMath::Abs(SunHigh - 6) + FMath::Max(0.0, 100 - Apart); Off < Least)
			Least = Off, Best = Seconds;
	}
	return Best;
}

// The pictures for the App Store, each in every language. SIZE=2560x1600 makes them as large as the store wants them.
void FImpactControls::PlanStore()
{
	Do([this] { Mode.Panel->Learn(); }); // no hint in the pictures
	constexpr double Hour = 3600;
	const auto Film = [this](TFunction<double()> Seconds, EPage Page, const TCHAR* Name) {
		Do([this, Seconds, Page] {
			Scene().bPlaying = false;
			Scene().SetTime(FMath::Clamp(Seconds(), Scene().StartTime(), Scene().EndTime()));
			Rig().Snap();
			Mode.Panel->ShowPage(Page);
		});
		Wait(1);
		Until(180, [this] { return Scene().GetProgress().Tasks().IsEmpty() && (!Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady()); });
		Wait(6); // for the satellite pictures and the streets
		for (const ImpactText::FLanguage& L : ImpactText::Languages())
		{
			Do([this, Code = L.Code] { Mode.Panel->Tell(Code); });
			Wait(0.5);
			Until(20, [] { return FImpactPlaces::Get() != nullptr; });
			Shot(TEXT("store_") + L.Code + TEXT("_") + Name);
		}
		Do([this] { Mode.Panel->Tell(TEXT("en")); });
		Wait(0.5);
	};
	const auto Is = [](double Seconds) { return [Seconds] { return Seconds; }; };
	const auto From = [this](const TCHAR* Name, double Latitude, double Longitude) { Do([this, Name, Latitude, Longitude] { Scene().SetHome({Name, Latitude, Longitude}); }); };
	const auto Clouds = [this] { Until(300, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); }); };

	FString Which; // -ImpactStore=14 takes the first and the fourth only
	FParse::Value(FCommandLine::Get(), TEXT("-ImpactStore="), Which);
	const auto Wants = [&Which](const TCHAR* One) { return Which.IsEmpty() || Which.Contains(One); };

	// An asteroid in the desert, from above and from a town.
	if (Wants(TEXT("1")) || Wants(TEXT("2")))
	{
		Take(TEXT("asteroid"));
		Enter(TEXT("Diameter"), TEXT("500 m"));
		Enter(TEXT("Speed"), TEXT("20 km/s"));
		Enter(TEXT("Impact"), TEXT("39.5, -117"));
		From(TEXT("Reno, Nevada, United States"), 39.5296, -119.8138);
		Click(TEXT("Simulate"));
		Click(TEXT("Close up"));
		Clouds();
		Film(Is(200), EPage::Place, TEXT("1_plume"));
		Click(TEXT("From your place"));
		Film(Is(60), EPage::Place, TEXT("2_your_place"));
	}
	if (Wants(TEXT("3")))
	{
		From(TEXT("Portland, Oregon, United States"), 45.5234, -122.6762);
		Watch(TEXT("cascadia"));
		Click(TEXT("Map"));
		Click(TEXT("Colour shaking"));
		Move(FVector2D(900, 20));
		Film([this] { return Scene().EndTime(); }, EPage::Place, TEXT("3_map"));
	}
	if (Wants(TEXT("4")))
	{
		Watch(TEXT("pinatubo"));
		Click(TEXT("Close up"));
		Clouds();
		Film(Is(400), EPage::Real, TEXT("4_volcano"));
	}
	if (Wants(TEXT("5")))
	{
		From(TEXT("Quebec, Canada"), 46.8123, -71.2145);
		Watch(TEXT("carrington"));
		Click(TEXT("From your place"));
		Film([this] { return Scene().SolarAtHome().seenBest; }, EPage::Place, TEXT("5_aurora"));
	}
	if (Wants(TEXT("6")))
	{
		From(TEXT("La Paz, Bolivia"), -16.5, -68.15); // too high for the sea to come
		Watch(TEXT("near"));
		Until(200, [this] { return Scene().Nearing().Sea() && Scene().Nearing().Sea()->progress().finished && Scene().Nearing().Toll(); });
		Click(TEXT("From space"));
		Film(Is(78 * Hour), EPage::Place, TEXT("6_moon"));
	}
	if (Wants(TEXT("7")))
	{
		Watch(TEXT("castle_bravo"));
		Click(TEXT("Close up"));
		Clouds();
		Film(Is(240), EPage::Real, TEXT("7_test"));
	}
	if (Wants(TEXT("8")))
	{
		From(TEXT("Denver, Colorado, United States"), 39.7392, -104.9903);
		Watch(TEXT("chicxulub"));
		Click(TEXT("Close up"));
		Film(Is(90), EPage::Real, TEXT("8_fireball"));
	}
	if (Wants(TEXT("9")))
	{
		Do([this] { Scene().SetHome({}); Mode.Panel->GoTo(EScreen::Start); });
		Move(FVector2D(900, 20));
		Film(Is(0), EPage::Place, TEXT("9_start"));
	}
}

// From opening the app to watching an asteroid of one's own, with the mouse.
// What a stranger did that went wrong.
void FImpactControls::PlanSlips()
{
	using ESetup = AImpactScene::ESetup;
	Do([this] {
		Scene().SetHome({}); // as for somebody who has not chosen one yet
		Mode.Panel->GoTo(EScreen::Start);
	});
	Check(TEXT("The town can be typed in before anything else"), [this] { return True(TEXT("A field for it"), Tagged(TEXT("Home value")).IsValid()); });
	Click(TEXT("Me bomb"));
	Wait(0.5);
	Shot(TEXT("slips_0_where"));
	Check(TEXT("Somebody who asks what it would do to them is asked where they are"), [this] { return True(TEXT("Asked"), Scene().bPickingHome && Mode.Panel->GetScreen() == EScreen::Start) + CutOff(); });
	Press(EKeys::Escape);
	Enter(TEXT("Home"), TEXT("lisbon"));
	Check(TEXT("And that is where one is"), [this] { return True(TEXT("Lisbon"), Scene().GetHome().Name.StartsWith(TEXT("Lisbon"))) + True(TEXT("Nothing has begun"), Mode.Panel->GetScreen() == EScreen::Start); });
	Wait(3);
	Shot(TEXT("slips_1_town"));

	// The second click on a button is not meant for what shows up in its place.
	Watch(TEXT("tohoku2011"));
	Click(TEXT("Change settings"));
	Click(TEXT("Simulate"));
	Do([this] { Button(true); });
	Do([this] { Button(false); });
	Check(TEXT("A second click on Simulate changes nothing"), [this] { return True(TEXT("The results"), Mode.Panel->GetScreen() == EScreen::Results) + Same(TEXT("Magnitude"), Scene().Tremor().Scenario().magnitude, 9.1) + Same(TEXT("Latitude"), Scene().LatitudeDeg, 38.297, 0.1); });
	Watch(TEXT("tohoku2011"));
	Click(TEXT("Change settings"));
	Wait(0.6);
	Shot(TEXT("slips_2_real"));
	Drag(TEXT("Magnitude"), 0.3);
	Check(TEXT("One hears that it is no longer the real one"), [this] { return True(TEXT("Another one"), Scene().Tremor().Scenario().magnitude < 9) + True(TEXT("A way back"), Tagged(TEXT("Real again")).IsValid()); });
	Shot(TEXT("slips_3_not_real"));
	Click(TEXT("Real again"));
	Check(TEXT("And can go back to it"), [this] { return Same(TEXT("Magnitude"), Scene().Tremor().Scenario().magnitude, 9.1); });

	// Along the coast to the south of Istanbul the plates go past each other from east to west.
	Take(TEXT("quake"));
	Enter(TEXT("Impact"), TEXT("istanbul"));
	Wait(0.6);
	Check(TEXT("A fault runs as the plates do"), [this] {
		const double Along = FMath::Fmod(Scene().Tremor().Scenario().strikeDeg + 360, 180);
		return True(*FString::Printf(TEXT("%.0f degrees"), Along), FMath::Abs(Along - 90) < 25);
	});
	Shot(TEXT("slips_4_istanbul"));

	// Many keys at once, and then the button.
	Do([this] { Scene().SetObserver(1e5); });
	Watch(TEXT("tsar_bomba"));
	Until(90, [this] { return !Scene().Readying().IsWorking(); });
	for (int32 Time = 0; Time < 3; ++Time)
	{
		for (const FKey& Which : {EKeys::Escape, EKeys::R, EKeys::M, EKeys::H, EKeys::F, EKeys::SpaceBar, EKeys::F, EKeys::SpaceBar})
			Press(Which);
		Wait(0.3 + 0.9 * Time);
		Click(TEXT("Close up"));
		Do([this] { Scene().bPlaying = false; Scene().SetTime(3.8); });
		Wait(3);
		Check(TEXT("After many keys the explosion is in the middle"), [this] {
			const FVector Middle = Scene().SuggestedTarget(), Eye = Rig().GetActorLocation() / 100, Ahead = Rig().GetActorRotation().Vector();
			const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct((Middle - Eye).GetSafeNormal(), Ahead), -1.0, 1.0)));
			return True(TEXT("Close-up"), Rig().GetView() == AImpactPawn::EView::CloseUp) + True(*FString::Printf(TEXT("%.1f degrees off, %.1f km away instead of %.1f"), Off, (Middle - Eye).Size() / 1000, Scene().SuggestedDistance() / 1000), Off < 5 && (Middle - Eye).Size() < 1.5 * Scene().SuggestedDistance());
		});
		Shot(FString::Printf(TEXT("slips_5_keys_%d"), Time));
	}

	// A run is not thrown away by one click.
	Click(TEXT("Start again"));
	Check(TEXT("It asks first"), [this] { return True(TEXT("Still there"), Mode.Panel->GetScreen() == EScreen::Results); });
	Shot(TEXT("slips_6_sure"));
	Click(TEXT("Start again"));
	Check(TEXT("Then it starts again"), [this] { return True(TEXT("Start"), Mode.Panel->GetScreen() == EScreen::Start); });
}

void FImpactControls::PlanStart()
{
	using ESetup = AImpactScene::ESetup;
	const auto Quiet = [this] { return Same(TEXT("Nothing moves"), Scene().GetTime(), Scene().StartTime(), 1e-3) + True(TEXT("Nothing is simulated"), !Scene().IsFluid()); };
	Check(TEXT("It opens with what there is to choose"), [this, Quiet] { return Quiet() + True(TEXT("Start"), Mode.Panel->GetScreen() == EScreen::Start) + True(TEXT("Three ways to begin"), Tagged(TEXT("Start asteroid")) && Tagged(TEXT("Start weapon")) && Tagged(TEXT("Start war"))) + True(TEXT("No timeline yet"), !Tagged(TEXT("Timeline"))); });
	Wait(1);
	Shot(TEXT("start_1"));
	Click(TEXT("Picture"));
	Shot(TEXT("start_2_picture"));
	Click(TEXT("Picture fine"));
	Check(TEXT("The finest pictures"), [] { return True(TEXT("Chosen"), FImpactPace::Wish() == FImpactPace::EWish::Fine) + True(TEXT("Shorter steps"), FImpactPace::Strides() < 0.7); });
	Check(TEXT("The settings name the keys, if there is a keyboard"), [this] { return True(TEXT("Shown"), Tagged(TEXT("Keyboard")).IsValid() == !ImpactUi::ForFingers()) + CutOff(); });
	Click(TEXT("Picture automatic"));
	Check(TEXT("And back"), [] { return Same(TEXT("As usual"), FImpactPace::Effort(), 1); });
	Click(TEXT("Work first"));
	Check(TEXT("Whether to work everything out first is a setting"), [] { return True(TEXT("On"), FImpactReady::IsWanted()); });
	Click(TEXT("Work first"));
	Check(TEXT("That can be switched off again"), [] { return True(TEXT("Off"), !FImpactReady::IsWanted()); });
	Click(TEXT("Picture back"));
	for (const TCHAR* Name : {TEXT("Real events"), TEXT("What if"), TEXT("Make your own")})
	{
		Shelf(Name);
		Shot(FString::Printf(TEXT("start_3_%s"), *FString(Name).Replace(TEXT(" "), TEXT("_"))));
		Check(FString::Printf(TEXT("The list \"%s\" fits"), Name), [this] { return CutOff(); });
	}
	Click(TEXT("Start asteroid"));
	Do([this] { Rig().Snap(); });
	Check(TEXT("The settings, beside the whole Earth"), [this, Quiet] { return Quiet() + True(TEXT("Settings"), Mode.Panel->GetScreen() == EScreen::Setup && Scene().GetSetup() == ESetup::Path) + True(TEXT("Map"), Rig().IsMap()) + True(TEXT("Ready to be clicked"), Scene().bPlacing); });
	Wait(1);
	Shot(TEXT("setup_1_asteroid"));
	Click(TEXT("Ice"));
	Check(TEXT("Ice sets a comet's density and speed"), [this] { return Same(TEXT("Density"), Now().densityKgM3, 1000) + Same(TEXT("Speed"), Now().speedMps, 51000); });
	Click(TEXT("Iron"));
	Check(TEXT("Iron sets its own"), [this] { return Same(TEXT("Density"), Now().densityKgM3, 8000) + Same(TEXT("Speed"), Now().speedMps, 17000); });
	Click(TEXT("Stone"));
	ClickMark(TEXT("Diameter"), FMath::Loge(60.0) / FMath::Loge(500000.0));
	Check(TEXT("A click on the name of a size picks it"), [this] { return Same(TEXT("Diameter"), Now().diameterM, 60); });
	Click(TEXT("More"));
	Enter(TEXT("Mass"), TEXT("1 billion tonnes"));
	Check(TEXT("A typed mass sets the size"), [this] { return Same(TEXT("Mass"), Scene().Sim().summary().massKg, 1e12, 2e10); });
	Enter(TEXT("Mass"), TEXT("5 kg"));
	Check(TEXT("Too small a mass is refused"), [this] { return Same(TEXT("Mass"), Scene().Sim().summary().massKg, 1e12, 2e10) + True(TEXT("Explains why"), !ErrorShown(TEXT("Mass")).IsEmpty()); });
	Drag(TEXT("Mass"), 0.8);
	Check(TEXT("Dragging the mass grows the asteroid"), [this] { return True(TEXT("Larger"), Now().diameterM > 5000 && Now().diameterM < 200000); });
	Shot(TEXT("setup_2_more"));
	Click(TEXT("More"));
	Enter(TEXT("Diameter"), TEXT("40 km"));
	ClickMark(TEXT("Angle"), 5.0 / 85);
	Check(TEXT("Grazing"), [this] { return Same(TEXT("Angle"), Now().angleDeg, 10) + True(TEXT("From far away to the ground"), Scene().WayIn()[0].Size() > 1e7 && Scene().WayIn().Last().Size() < 1); });
	Wait(1);
	Shot(TEXT("setup_3_grazing"));
	ClickMark(TEXT("Angle"), 40.0 / 85);
	Drag(TEXT("Heading"), 0.5);
	Check(TEXT("Angle and direction"), [this] { return Same(TEXT("Angle"), Now().angleDeg, 45) + Same(TEXT("Heading, from the south"), Scene().HeadingDeg, 0); });
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("geneva"));
	Check(TEXT("Places typed in"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 45.75, 0.1) + True(TEXT("Observer"), Scene().GetHome().Name.StartsWith(TEXT("Gen"))) + Same(TEXT("Lyon to Geneva"), Scene().ObserverM / 1000, 112, 5); });
	Do([this] { Rig().Snap(); });
	ClickAt([this] { return PlaceOnScreen(48.85, 2.35); });
	Check(TEXT("Or clicked on the map"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 48.85, 0.12) + Same(TEXT("Longitude"), Scene().LongitudeDeg, 2.35, 0.2) + True(TEXT("Still choosing"), Scene().GetSetup() == ESetup::Path) + True(TEXT("Not at home"), Scene().GetHome().Name.StartsWith(TEXT("Gen"))); });
	Click(TEXT("Point to home"));
	Shot(TEXT("setup_4_point_to_home"));
	ClickAt([this] { return PlaceOnScreen(51.5, 0); });
	Check(TEXT("And so can home"), [this] { return Same(TEXT("Home"), Scene().GetHome().LatitudeDeg, 51.5, 0.12) + Same(TEXT("Impact"), Scene().LatitudeDeg, 48.85, 0.12) + True(TEXT("Only once"), !Scene().bPickingHome); });
	Wait(1);
	Shot(TEXT("setup_5_ready"));
	Click(TEXT("Simulate"));
	Check(TEXT("Simulate sets it off from space"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().bPlaying && Scene().IsFluid()) + True(TEXT("Far away"), Scene().GetTime() < -200) + True(TEXT("Results"), Mode.Panel->GetScreen() == EScreen::Results && Tagged(TEXT("Timeline")) && Tagged(TEXT("Your place"))) + True(TEXT("Close up"), Rig().GetView() == AImpactPawn::EView::CloseUp); });
	Wait(4);
	Shot(TEXT("results_1_coming_in"));
	Until(60, [this] { return Scene().FluidSeconds() > 0; });
	Check(TEXT("It arrives within a minute, slowly at the end"), [this] { return True(TEXT("Arrived"), Scene().FluidSeconds() > 0) + True(TEXT("Slowly"), Scene().Rate <= 10); });
	Wait(1);
	Shot(TEXT("results_2_impact"));
	Click(TEXT("Change it"));
	Check(TEXT("Change it goes back to the same settings"), [this] { return Same(TEXT("Diameter"), Now().diameterM, 40000) + Same(TEXT("Latitude"), Scene().LatitudeDeg, 48.85, 0.12) + True(TEXT("Settings"), Mode.Panel->GetScreen() == EScreen::Setup); });
	Click(TEXT("Back"));
	Check(TEXT("And back to the start"), [this] { return True(TEXT("Start"), Mode.Panel->GetScreen() == EScreen::Start); });
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

// The list of events, and the controls of time.
void FImpactControls::PlanEvents()
{
	for (const impact::Preset& Preset : impact::presets())
	{
		Do([this] { Finishes = 0; Scene().HeadingDeg = 10; });
		Watch(UTF8_TO_TCHAR(Preset.id));
		Check(FString::Printf(TEXT("\"%s\" in the list"), UTF8_TO_TCHAR(Preset.name)), [this, &Preset] {
			return Same(TEXT("Diameter"), Now().diameterM, Preset.scenario.diameterM) + Same(TEXT("Speed"), Now().speedMps, Preset.scenario.speedMps) +
				Same(TEXT("Latitude"), Scene().LatitudeDeg, Preset.latitudeDeg) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Preset.longitudeDeg) +
				Same(TEXT("Heading"), Scene().HeadingDeg, Preset.headingDeg) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("Before impact"), Scene().GetTime() < 0) +
				Same(TEXT("OnEditFinished count"), Finishes, 1) + True(TEXT("Results"), Mode.Panel->GetScreen() == EScreen::Results);
		});
	}
	Watch(TEXT("chicxulub"));
	Click(TEXT("Play"));
	Do([this] { Saved = Scene().GetTime(); });
	Wait(0.2);
	Check(TEXT("The round button stops the clock"), [this] { return True(TEXT("Paused"), !Scene().bPlaying) + Same(TEXT("Time"), Scene().GetTime(), Saved); });
	Click(TEXT("Play"));
	Check(TEXT("And starts it again"), [this] { return True(TEXT("Playing"), Scene().bPlaying && Scene().GetTime() > Saved); });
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
	Check(TEXT("Back to automatic"), [this] { return True(TEXT("Automatic again"), Scene().bAutoRate); });
	Do([this] { Scene().SetTime(50); });
	Press(EKeys::R);
	Check(TEXT("R starts over"), [this] { return AtStart(); });
	Click(TEXT("What to show"));
	Click(TEXT("Show clouds"));
	Check(TEXT("Clouds can be hidden"), [this] { return True(TEXT("Clouds off"), !Scene().bShowClouds); });
	Click(TEXT("Show clouds"));
	Click(TEXT("What to show"));
	Press(EKeys::P);
	Check(TEXT("P shows the planet"), [this] { return True(TEXT("Planet view"), Rig().IsPlanet()); });
	Click(TEXT("Map"));
	Check(TEXT("Map"), [this] { return True(TEXT("Map"), Rig().IsMap()); });
	Click(TEXT("Planet"));
	Check(TEXT("So does its button"), [this] { return True(TEXT("Planet view"), Rig().IsPlanet()); });
	Click(TEXT("Map"));
	Click(TEXT("From your place"));
	Check(TEXT("From your place"), [this] { return True(TEXT("There"), Rig().IsAtHome()); });
	Click(TEXT("Close up"));
	Check(TEXT("Close up"), [this] { return True(TEXT("Close-up"), Rig().GetView() == AImpactPawn::EView::CloseUp); });
	Click(TEXT("Start again"));
	Click(TEXT("Start again")); // it asks first
	Check(TEXT("Start again"), [this] { return True(TEXT("Start"), Mode.Panel->GetScreen() == EScreen::Start); });
}

void FImpactControls::PlanSliders()
{
	struct FCase
	{
		const TCHAR* Label;
		double impact::Scenario::*Field;
		double Low, High; // validate() in Simulation.cpp
		bool bFree = false; // the core takes less than the slider offers
	};
	using impact::Scenario;
	static const FCase Cases[] = {
		{TEXT("Diameter"), &Scenario::diameterM, 1, 500000}, {TEXT("Density"), &Scenario::densityKgM3, 500, 10000},
		{TEXT("Speed"), &Scenario::speedMps, 11000, 72000, true}, {TEXT("Angle"), &Scenario::angleDeg, 5, 90},
		{TEXT("Strength"), &Scenario::strengthPa, 0, 1e9}, {TEXT("Rock density"), &Scenario::targetDensityKgM3, 1000, 4000},
		{TEXT("Water depth"), &Scenario::waterDepthM, 0, 11000},
	};
	Do([this] { Scene().LoadPreset(impact::presets()[3]); });
	Take(TEXT("asteroid"));
	Click(TEXT("More"));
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
		Check(FString::Printf(TEXT("%s slider reports one finished edit when let go"), Case.Label), [this] { return Same(TEXT("OnEditFinished count"), Finishes, 1) + True(TEXT("Not editing"), !Scene().IsEditing()); });
		Drag(Case.Label, 0);
		Check(FString::Printf(TEXT("%s slider reaches its minimum"), Case.Label), [this, &Case] {
			Scenario Under = Now();
			Under.*Case.Field = Case.Low - 0.001 * Case.High;
			return Same(Case.Label, Now().*Case.Field, Case.Low) + True(TEXT("Core rejects less"), Case.bFree || !impact::validate(Under).empty());
		});
		Do([this] { Scene().SetScenario(Before, false); });
	}
	// Everything at its longest, to see whether the text still fits.
	for (const FCase& Case : Cases)
		Drag(Case.Label, 0.93);
	Shot(TEXT("sliders_right"));
	for (const FCase& Case : Cases)
		Drag(Case.Label, 0.07);
	Reveal([this] { return Tagged(TEXT("Diameter")); });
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
	Drag(TEXT("Heading"), 0.25);
	Check(TEXT("From the east means travelling west"), [this] { return Same(TEXT("Heading"), Scene().HeadingDeg, 270); });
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
	Click(TEXT("More"));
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
	Do([this] { Scene().LoadPreset(impact::presets()[4]); });
	Take(TEXT("asteroid"));
	Click(TEXT("More"));
	Typed(TEXT("Diameter"), TEXT("12.345"), &Scenario::diameterM, 12345); // shown in kilometres
	Typed(TEXT("Diameter"), TEXT("1,250 m"), &Scenario::diameterM, 1250);
	Typed(TEXT("Diameter"), TEXT("75m"), &Scenario::diameterM, 75);
	Typed(TEXT("Diameter"), TEXT("80"), &Scenario::diameterM, 80); // now in metres
	Typed(TEXT("Diameter"), TEXT("500 KM"), &Scenario::diameterM, 500000);
	for (const TCHAR* Entry : {TEXT("abc"), TEXT("-5"), TEXT("500.1 km"), TEXT("0.5 m"), TEXT("1e3"), TEXT("12 kg"), TEXT("1.2.3"), TEXT(" ")})
		Rejected(TEXT("Diameter"), Entry, &Scenario::diameterM);
	Shot(TEXT("typing_rejected"));
	Typed(TEXT("Diameter"), TEXT("0,5 km"), &Scenario::diameterM, 500); // a decimal comma, which cannot be anything else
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
	Placed(TEXT("Heading"), TEXT("103"), &AImpactScene::HeadingDeg, 283, false);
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
	Enter(TEXT("Diameter"), TEXT("r p f h"));
	Check(TEXT("Shortcut letters do nothing while typing"), [this] { return True(TEXT("Still the map"), Rig().IsMap()); });
	Enter(TEXT("Diameter"), TEXT("3 km"), EKeys::Invalid);
	ClickAt([] { return Corner(); }); // space, beside the globe
	Check(TEXT("Clicking elsewhere applies what was typed"), [this] { return Same(TEXT("Diameter"), Now().diameterM, 3000); });
	ClickAt([this] { return Centre(Tagged(TEXT("Diameter value"))); });
	Shot(TEXT("typing"));
	Press(EKeys::Escape);
	Reveal([this] { return Tagged(TEXT("More")); });
	Click(TEXT("More"));
}

void FImpactControls::PlanTimeline()
{
	constexpr double Fall = 0.2; // of the line: see SImpactPanel::Bar
	Do([this] { Scene().SetObserver(1e6); });
	Watch(TEXT("chicxulub"));
	Drag(TEXT("Timeline"), 0.6);
	Check(TEXT("Dragging the timeline pauses at that moment"), [this] {
		return True(TEXT("Paused"), !Scene().bPlaying) + Same(TEXT("Share of the event"), Scene().GetTime() / Scene().EndTime(), FMath::Pow((0.6 - Fall) / (1 - Fall), Scene().EndTime() > 5 * 3600 ? 4 : 2.5), 0.01);
	});
	Drag(TEXT("Timeline"), 0);
	Check(TEXT("The timeline starts at the start"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().StartTime(), 1e-3); });
	ClickMark(TEXT("Timeline"), Fall);
	Check(TEXT("A click on the name of a moment goes there"), [this] { return Same(TEXT("Time of the impact"), Scene().GetTime(), 0, 1e-6); });
	Drag(TEXT("Timeline"), 1);
	Check(TEXT("The timeline ends at the end"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Shot(TEXT("timeline_end"));
	Click(TEXT("Event 2"));
	Check(TEXT("So does a click on something that happens to you"), [this] { return True(TEXT("After the impact"), Scene().GetTime() > 1 && Scene().GetTime() < Scene().EndTime()); });
	Watch(TEXT("ries"));
	Drag(TEXT("Timeline"), 1);
	Drag(TEXT("Distance"), 1);
	Check(TEXT("Going far away lengthens a finished event"), [this] { return Same(TEXT("Observer"), Scene().ObserverM, 2e7, 1000) + Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Drag(TEXT("Distance"), 0);
	Check(TEXT("Coming near shortens it"), [this] { return Same(TEXT("Observer"), Scene().ObserverM, 100, 0.01) + Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 1e-3); });
	Click(TEXT("Play"));
	Check(TEXT("Play starts a finished event over"), [this] { return AtStart() + True(TEXT("Playing"), Scene().bPlaying); });
	Do([this] { Scene().SetObserver(1e6); });
}

// Putting ground zero on the map with the mouse, and turning it.
// The same with fingers, as on an iPad.
void FImpactControls::PlanTouch()
{
	const FVector2D Middle = Corner() + FVector2D(-410, 390) * Shrunk(), Aside = Middle + FVector2D(150, 90) * Shrunk(), Left = Middle - FVector2D(100, 0), Right = Middle + FVector2D(100, 0);
	Take(TEXT("asteroid"));
	Wait(1);
	Do([this] { Rig().Snap(); });
	Wait(0.2);
	Do([this] { SavedLatitude = Scene().LatitudeDeg; SavedLongitude = Scene().LongitudeDeg; });
	Do([this, Middle] { double Unused; Player().PlaceAt(Middle, Saved, Unused); Finger(0, Middle, ETouchType::Began); });
	for (const double Share : {0.3, 0.6, 1.0})
		Do([this, Middle, Aside, Share] { Finger(0, FMath::Lerp(Middle, Aside, Share), ETouchType::Moved); });
	Do([this, Aside] { Finger(0, Aside, ETouchType::Ended); });
	Check(TEXT("A finger turns the globe and moves nothing"), [this, Aside] {
		double Latitude = 1e9, Unused;
		Player().PlaceAt(Aside, Latitude, Unused);
		return Same(TEXT("Latitude under the finger"), Latitude, Saved, 1) + Same(TEXT("Latitude"), Scene().LatitudeDeg, SavedLatitude) + Same(TEXT("Longitude"), Scene().LongitudeDeg, SavedLongitude);
	});
	Do([this, Left, Right] {
		Saved = Rig().GetActorLocation().Size();
		double Longitude, Other, Unused;
		Player().PlaceAt(Left, Unused, Longitude);
		Player().PlaceAt(Right, Unused, Other);
		SavedLongitude = FMath::UnwindDegrees(Other - Longitude);
		Finger(0, Left, ETouchType::Began);
		Finger(1, Right, ETouchType::Began);
	});
	for (const double Apart : {130.0, 160.0, 200.0})
		Do([this, Middle, Apart] {
			Finger(0, Middle - FVector2D(Apart, 0), ETouchType::Moved);
			Finger(1, Middle + FVector2D(Apart, 0), ETouchType::Moved);
		});
	Do([this, Middle] {
		Finger(1, Middle + FVector2D(200, 0), ETouchType::Ended);
		Finger(0, Middle - FVector2D(200, 0), ETouchType::Ended);
	});
	Wait(0.2);
	Check(TEXT("Two fingers moved twice as far apart make everything twice as large"), [this, Left, Right] {
		double Longitude, Other, Unused;
		Player().PlaceAt(Left, Unused, Longitude);
		Player().PlaceAt(Right, Unused, Other);
		return Same(TEXT("Degrees across the same pixels"), FMath::UnwindDegrees(Other - Longitude), SavedLongitude / 2, 0.15 * SavedLongitude);
	});
	Do([this, Middle] { Player().PlaceAt(Middle, SavedLatitude, SavedLongitude); });
	Tap([Middle] { return Middle; });
	Check(TEXT("A tap puts the impact there"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, SavedLatitude, 0.5) + Same(TEXT("Longitude"), Scene().LongitudeDeg, SavedLongitude, 0.5); });
	Shot(TEXT("touch_place"));
	Reveal([this] { return Tagged(TEXT("Simulate")); });
	Tap([this] { return Centre(Tagged(TEXT("Simulate"))); });
	Wait(0.5);
	Check(TEXT("A tap presses a button"), [this] { return True(TEXT("Simulating"), Scene().GetSetup() == AImpactScene::ESetup::None); });
	Press(EKeys::M);
	Wait(0.5);
	Tap([this] { return Centre(Tagged(TEXT("Colour wind"))); });
	Wait(0.5);
	Do([this] { Rig().Snap(); });
	Wait(0.2);
	Tap([Middle] { return Middle + FVector2D(30, 30); });
	Shot(TEXT("touch_value"));
	ClickAt([] { return Corner(); }); // back to the mouse
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

void FImpactControls::PlanPlacing()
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
	const FVector2D Space = Corner(), Middle(980, 430);
	const auto Unmoved = [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, SavedLatitude) + Same(TEXT("Longitude"), Scene().LongitudeDeg, SavedLongitude); };
	const auto Remember = [this] { SavedLatitude = Scene().LatitudeDeg; SavedLongitude = Scene().LongitudeDeg; };

	Watch(TEXT("barringer"));
	Click(TEXT("Play"));
	Press(EKeys::P);
	Do([this] { Rig().Snap(); });
	Do(Remember);
	ClickAt([Middle] { return Middle; });
	Press(EKeys::M);
	Do([this] { Rig().Snap(); });
	ClickAt([Middle] { return Middle + FVector2D(50, 90); });
	Check(TEXT("A click on the results does not move the impact"), Unmoved);
	Press(EKeys::P);
	Do([this] { Rig().Snap(); });
	Do([this] { Scene().bShowClouds = false; Rig().Orbit(-55, 14); });
	CheckMap(TEXT("Planet view, turned: every pixel is where the map says"));
	Do([this] { Scene().bShowClouds = true; });

	Click(TEXT("Change it"));
	Wait(1); // on the way there
	Do([this] { Rig().Snap(); });
	Do([this, Middle] { Move(Middle); });
	Do([this] { double Unused; Player().PlaceUnderCursor(Saved, Unused); });
	Do([this] { Button(true); });
	Do([this, Middle] { Move(Middle + FVector2D(60, 40)); });
	Do([this, Middle] { Move(Middle + FVector2D(120, 80)); });
	Do([this] { Button(false); });
	Check(TEXT("A drag turns the globe under the cursor and moves nothing"), [this, Unmoved] {
		double Latitude = 1e9, Unused;
		Player().PlaceUnderCursor(Latitude, Unused);
		return Unmoved() + Same(TEXT("Latitude under the cursor"), Latitude, Saved, 3);
	});
	ClickAt([Space] { return Space; });
	Check(TEXT("Nor does a click on empty space"), Unmoved);
	ClickAt([] { return FVector2D(200, 12); });
	Check(TEXT("Nor one on the panel"), Unmoved);
	Do([this, Middle] { Move(Middle); });
	Do([this] { Saved = Rig().GetActorLocation().Size(); FSlateApplication::Get().OnMouseWheel(1); });
	Check(TEXT("The wheel zooms the globe"), [this] { return True(TEXT("Closer"), Rig().GetActorLocation().Size() < Saved * 0.995); });
	Do([this] { Move(FVector2D(200, 12)); });
	Do([this] { Saved = Rig().GetActorLocation().Size(); FSlateApplication::Get().OnMouseWheel(3); });
	Check(TEXT("The wheel over the panel does not"), [this] { return Same(TEXT("Distance"), Rig().GetActorLocation().Size(), Saved, 1); });
	Click(TEXT("Point to home"));
	Press(EKeys::Escape);
	Check(TEXT("Esc gives up pointing to home"), [this, Unmoved] { return Unmoved() + True(TEXT("Not picking"), !Scene().bPickingHome); });

	for (const FKnown& Place : Known)
	{
		Do([this, &Place] {
			// Start some way off, so that the place is in view but not in the middle.
			Scene().SetGroundZero(Place.Latitude > 0 ? Place.Latitude - 12 : Place.Latitude + 25, Place.Longitude - 20);
			Scene().HeadingDeg = Place.Heading;
			Rig().ShowMap();
			Rig().Snap();
		});
		CheckMap(FString::Printf(TEXT("The globe to click on, heading %.0f°: every pixel is where the map says"), Place.Heading));
		Do([this, &Place] { Move(PlaceOnScreen(Place.Latitude, Place.Longitude)); });
		Shot(FString::Printf(TEXT("placing_%s"), *FString(Place.Name).Replace(TEXT(" "), TEXT("_"))));
		ClickAt([this, &Place] { return PlaceOnScreen(Place.Latitude, Place.Longitude); });
		Check(FString::Printf(TEXT("A click on the %s puts it there"), Place.Name), [this, &Place] {
			return Same(TEXT("Latitude"), Scene().LatitudeDeg, Place.Latitude, 0.12) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Place.Longitude, 0.2) + True(TEXT("Still choosing"), Scene().bPlacing);
		});
	}
	Do([this] { Scene().HeadingDeg = 216; Rig().ShowPlanet(); Rig().Snap(); Scene().bShowClouds = false; });
	Click(TEXT("Simulate"));
	Press(EKeys::P);
	Do([this] { Rig().Snap(); Scene().bPlaying = false; });
	CheckMap(TEXT("Planet view, heading 216°: every pixel is where the map says"));
	Do([this] { Scene().bShowClouds = true; });
}

void FImpactControls::PlanCloseUp()
{
	// The close-up looks across the asteroid's path from its right-hand side, so when it travels east, up the
	// screen is north and right is east. When it travels north, up is west and right is north.
	const auto Look = [this](double Heading, const FVector2D& From, const FVector2D& To, const TCHAR* Name, double North, double East) {
		Watch(TEXT("chicxulub"));
		ToTheEnd();
		Do([this, Heading] { Scene().HeadingDeg = Heading; });
		Press(EKeys::P);
		Press(EKeys::F);
		Do([this] { Rig().Snap(); });
		Check(FString::Printf(TEXT("Close-up, heading %.0f°: %s"), Heading, Name), [this, North, East, From, To] {
			double Latitude = 0, Longitude = 0, Latitude2 = 0, Longitude2 = 0;
			const bool bThere = Player().PlaceAt(From, Latitude, Longitude) && Player().PlaceAt(To, Latitude2, Longitude2);
			const double Up = Latitude2 - Latitude, Right = Longitude2 - Longitude;
			UE_LOG(LogTemp, Display, TEXT("CHECK    %.3f° north, %.3f° east"), Up, Right);
			return True(TEXT("On the ground"), bThere) + True(TEXT("The right way"), North ? Up * North > 0.1 && FMath::Abs(Right) < 0.3 * FMath::Abs(Up) : Right * East > 0.1 && FMath::Abs(Up) < 0.3 * FMath::Abs(Right));
		});
	};
	const FVector2D Low(1002, 640), High(1002, 560), Right(1200, 640);
	Look(90, Low, High, TEXT("up the screen is north"), 1, 0);
	Look(90, Low, Right, TEXT("right is east"), 0, 1);
	Look(0, Low, High, TEXT("up the screen is west"), 0, -1);
	Look(0, Low, Right, TEXT("right is north"), 1, 0);

	Press(EKeys::P);
	Do([this] { Rig().Snap(); });
	Do([this] { Move(FVector2D(1000, 480)); });
	for (int32 i = 0; i < 70; ++i)
		Do([this] { FSlateApplication::Get().OnMouseWheel(1); WaitFrames = 0; });
	Check(TEXT("Zooming in from the planet stays above ground"), [this] { return LowestEyeM > 0 ? FString() : FString::Printf(TEXT("%g m"), LowestEyeM); });
}

void FImpactControls::PlanPlaces()
{
	const auto At = [this](double Latitude, double Longitude, double Give) { return Same(TEXT("Latitude"), Scene().LatitudeDeg, Latitude, Give) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Longitude, Give); };
	Do([this] { Scene().LoadPreset(impact::presets()[3]); Scene().SetObserver(1e5); });
	Take(TEXT("asteroid"));
	Enter(TEXT("Impact"), TEXT("paris, texas"));
	Check(TEXT("Typing a town moves the impact there"), [At] { return At(33.66, -95.56, 0.1); });
	Enter(TEXT("Impact"), TEXT("51.5, -0.12"));
	Check(TEXT("So do coordinates"), [At] { return At(51.5, -0.12, 1e-9); });
	Enter(TEXT("Impact"), TEXT("33.9 S 18.4 E"));
	Check(TEXT("And the other way of writing them"), [At] { return At(-33.9, 18.4, 1e-9); });
	Enter(TEXT("Impact"), TEXT("30 N 40 W"));
	Check(TEXT("At sea it is called by the name of that sea"), [At] {
		const TCHAR* Name = TEXT("30.00° N, 40.00° W, Atlantic Ocean");
		return At(30, -40, 1e-9) + True(*AImpactScene::NameOf(30, -40), AImpactScene::NameOf(30, -40) == Name);
	});
	Shot(TEXT("place_at_sea"));
	Enter(TEXT("Impact"), TEXT("12.50° S, 60.00° E, Indian Ocean"));
	Check(TEXT("Which can be typed as well"), [At] { return At(-12.5, 60, 1e-9); });
	Do([this] {
		const auto Sea = [](double Latitude, double Longitude) { return FImpactPlaces::Sea(Latitude, Longitude); };
		UE_LOG(LogTemp, Display, TEXT("SEAS %s, %s, %s, %s, land: '%s', '%s'"), *Sea(56, 3), *Sea(35, 18), *Sea(0, -150), *Sea(-65, 100), *Sea(24, 10), *Sea(-80, 90));
	});
	Enter(TEXT("Impact"), TEXT("33.9 S 18.4 E"));
	Enter(TEXT("Impact"), TEXT("zzqqzz"));
	Check(TEXT("An unknown town is explained and changes nothing"), [this, At] { return At(-33.9, 18.4, 1e-9) + True(TEXT("Explains why"), !ErrorShown(TEXT("Impact")).IsEmpty()); });
	Enter(TEXT("Impact"), TEXT("zurich"), EKeys::Invalid);
	Shot(TEXT("search"));
	const TCHAR* Zurich = TEXT("Zürich, Zurich, Switzerland");
	Check(TEXT("Matches are listed while typing, with or without accents"), [this, Zurich] { return True(Zurich, Text(Zurich).IsValid()); });
	Click(Zurich);
	Check(TEXT("Choosing one goes there, and the list closes"), [this, At] { return At(47.37, 8.55, 0.05) + True(TEXT("List closed"), !Tagged(TEXT("Impact 1"))) + ErrorShown(TEXT("Impact")); });
	Click(TEXT("Simulate"));

	Do([this] { Scene().bPlaying = false; Scene().SetTime(200); });
	Shot(TEXT("place_none_chosen"));
	Drag(TEXT("Distance"), 0.5);
	Check(TEXT("Without a town, a plain distance will do"), [this] { return Same(TEXT("Distance"), Scene().ObserverM, 100 * FMath::Pow(2e5, 0.5), 500); });
	Enter(TEXT("Home"), TEXT("milan, italy"));
	Check(TEXT("Your town gives the distance to the impact"), [this] { return Same(TEXT("Zurich to Milan"), Scene().ObserverM / 1000, 218, 3) + True(TEXT("Named"), Scene().GetHome().Name.StartsWith(TEXT("Milan"))) + True(TEXT("The slider goes"), !Tagged(TEXT("Distance"))); });
	Do([this] { Scene().SetTime(200); });
	Until(60, [this] { return !Scene().GetBlast()->IsWorking() && Scene().KilledHere().IsSet(); });
	Shot(TEXT("place_milan"));
	Click(TEXT("Move"));
	Enter(TEXT("Home"), TEXT("munich"));
	Check(TEXT("Moving house"), [this] { return Same(TEXT("Zurich to Munich"), Scene().ObserverM / 1000, 242, 5) + True(TEXT("The box goes"), !Tagged(TEXT("Home value"))); });
	Click(TEXT("Move"));
	Click(TEXT("Point to you"));
	Do([this] { Rig().Snap(); });
	Do([this] { SavedLatitude = Scene().LatitudeDeg; });
	ClickAt([this] { return PlaceOnScreen(48.2, 9.5); });
	Check(TEXT("Pointing at the map moves you, not the impact"), [this] {
		return Same(TEXT("Latitude"), Scene().GetHome().LatitudeDeg, 48.2, 0.12) + Same(TEXT("Longitude"), Scene().GetHome().LongitudeDeg, 9.5, 0.12) + Same(TEXT("Impact"), Scene().LatitudeDeg, SavedLatitude) + True(TEXT("Only once"), !Scene().bPickingHome);
	});
	Do([this] { Scene().SetTime(200); });
	Click(TEXT("From your place"));
	Wait(3);
	Check(TEXT("The view from your place stands there"), [this] {
		const FVector Eye = Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM);
		return True(TEXT("View"), Rig().IsAtHome()) + Same(TEXT("Metres from the place"), FVector::Distance(Eye, Scene().ObserverOut() * Eye.Size()), 0, 320) + Same(TEXT("Height"), Eye.Size() - impact::kEarthRadiusM, Scene().GetHouses()->Lookout().Z, 5);
	});
	Shot(TEXT("place_from_there"));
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
	Press(EKeys::P);
	Click(TEXT("What to show"));
	Shot(TEXT("what_to_show"));
	Click(TEXT("Show places"));
	Click(TEXT("Show satellite"));
	Check(TEXT("Names and satellite pictures can be hidden"), [this] { return True(TEXT("Hidden"), !Scene().bShowPlaces && !Scene().bSatellite); });
	Click(TEXT("Show places"));
	Click(TEXT("Show satellite"));
	Click(TEXT("What to show"));
}

// The map from straight above with the rings on it, and the list that switches them.
void FImpactControls::PlanRings()
{
	const char *Windows = "Most windows shatter", *Clothes = "Clothing catches fire";
	const auto Ring = [this](const char* Name) -> const impact::Zone* {
		for (const impact::Zone& Zone : Scene().Zones())
			if (!FCStringAnsi::Strcmp(Zone.name, Name))
				return &Zone;
		return nullptr;
	};
	const auto On = [this, Ring](const char* Name) { return Ring(Name) && Scene().bShowRings && Scene().IsRingOn(*Ring(Name)); };
	const auto HeightM = [this] { return (Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM)).Size() - impact::kEarthRadiusM; };
	Do([this] { Scene().LoadPreset(impact::presets()[3]); Scene().SetGroundZero(45.75, 4.85); });
	Take(TEXT("asteroid"));
	Enter(TEXT("Home"), TEXT("geneva"));
	Click(TEXT("Simulate"));
	ToTheEnd();
	Click(TEXT("Map"));
	Do([this] { Rig().Snap(); });
	Check(TEXT("Map looks straight down with north up"), [this] {
		const FVector North = Scene().FromEarth(FVector::UpVector), Down = -(Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal();
		return True(TEXT("Map view"), Rig().IsMap()) + Same(TEXT("Straight down"), FVector::DotProduct(Rig().GetActorForwardVector(), Down), 1, 1e-6) + True(TEXT("North up"), FVector::DotProduct(Rig().GetActorUpVector(), North) > 0.5);
	});
	Wait(1);
	Until(60, [this] { return !Scene().GetImagery()->IsLoading() && !Scene().GetBlast()->IsWorking(); });
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	Shot(TEXT("rings"));
	Do([this] {
		for (int32 i = 0; i < 60; ++i)
			Rig().Zoom(-1);
		Rig().Snap();
	});
	Wait(1);
	Check(TEXT("From far away, rings may be smaller than a pixel"), [this] {
		double Least = UE_BIG_NUMBER;
		for (const impact::Zone& Zone : Scene().Zones())
			if (Scene().IsRingOn(Zone))
				Least = FMath::Min(Least, FVector2D::Distance(PlaceOnScreen(Scene().LatitudeDeg, Scene().LongitudeDeg), PlaceOnScreen(Scene().LatitudeDeg + FMath::RadiansToDegrees(Zone.radiusM / impact::kEarthRadiusM), Scene().LongitudeDeg)));
		return True(TEXT("A ring too small to see"), Least < 1);
	});
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	Check(TEXT("Everything it reaches is on the map"), [this] {
		FString Wrong;
		for (const impact::Zone& Zone : Scene().Zones())
			for (int32 Side = 0; Side < 2 && Scene().IsRingOn(Zone); ++Side)
			{
				const double Turn = FMath::RadiansToDegrees(Scene().EdgeOf(Zone, FMath::DegreesToRadians((Side ? 0.0 : 180.0) - Scene().HeadingDeg)) / impact::kEarthRadiusM) * (Side ? 1 : -1);
				int32 Width = 0, Height = 0;
				Player().GetViewportSize(Width, Height);
				const FVector2D At = PlaceOnScreen(Scene().LatitudeDeg + Turn, Scene().LongitudeDeg);
				Wrong += True(UTF8_TO_TCHAR(Zone.name), At.Y > 0 && At.Y < Height - SImpactPanel::BarHeight);
			}
		return Wrong;
	});
	Until(180, [this] { return Scene().KilledInAll().IsSet(); });
	Check(TEXT("Each ring says how many die inside it"), [this] {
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
	CheckRing(TEXT("So it is not on the map"), Clothes, 225, false);
	Click(TEXT("Damage"));
	Shot(TEXT("rings_damage_page"));
	Click(UTF8_TO_TCHAR(Clothes));
	Check(TEXT("Ticking it in the list switches it on"), [On, Clothes] { return True(TEXT("On"), On(Clothes)); });
	Do([this] { Rig().Snap(); });
	CheckRing(TEXT("And puts it on the map"), Clothes, 225, true); // where the names of the other rings leave it free
	Click(UTF8_TO_TCHAR(Windows));
	Do([this] { Rig().Snap(); });
	CheckRing(TEXT("Another takes a ring away"), Windows, 300, false);
	Click(UTF8_TO_TCHAR(Windows));
	Click(UTF8_TO_TCHAR(Clothes));
	Shot(TEXT("rings_list"));
	Click(TEXT("Colour nothing"));
	Check(TEXT("A plain map without rings"), [this, On, Windows] { return True(TEXT("Hidden"), !On(Windows)); });
	Click(UTF8_TO_TCHAR(Windows));
	Check(TEXT("Ticking one brings the rings back"), [this, On, Windows] { return True(TEXT("On"), On(Windows)); });
	Click(TEXT("Your place"));
	Do([this] { Rig().ShowMap(); Rig().Snap(); });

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
	Click(TEXT("Close up"));
	Press(EKeys::M);
	Do([this] { Rig().Snap(); });
	Check(TEXT("The M key goes back to a map that fits"), [this, HeightM] { return True(TEXT("Map view"), Rig().IsMap()) + Same(TEXT("Height"), HeightM() / Saved, 1, 0.02); });

	Press(EKeys::P);
	Do([this] { Rig().Snap(); });
	Shot(TEXT("rings_planet"));
	Watch(TEXT("tunguska"));
	ToTheEnd();
	Click(TEXT("Map"));
	Until(300, [this] { return !Scene().GetBlast()->IsWorking(); });
	Wait(1);
	Do([this] { Rig().Snap(); });
	Until(20, [this] { return !Scene().GetImagery()->IsLoading(); });
	Click(TEXT("In reality"));
	Shot(TEXT("rings_tunguska"));
	Do([this] {
		impact::Scenario Other = Now();
		Other.diameterM = 61;
		Scene().SetScenario(Other, true);
	});
	Check(TEXT("In reality goes when the settings are a little different"), [this] { return True(TEXT("Gone"), !Tagged(TEXT("In reality"))); });
}

// Every quantity that the map can be coloured by, for whatever is being shown.
void FImpactControls::ColourBy(const TCHAR* What, std::initializer_list<impact::Layer> Layers)
{
	const bool bSmall = !FCString::Strcmp(What, TEXT("A comet in pieces")); // each of which marks a small part of the globe
	for (const impact::Layer Layer : Layers)
	{
		const FString Name = ImpactText::NameOf(Layer, Scene().GetEvent()), Id = UTF8_TO_TCHAR(impact::scale(Layer).id);
		Click(TEXT("Colour ") + Id);
		Until(90, [this] { return Scene().GetOverlay()->IsReady(); });
		Check(FString::Printf(TEXT("%s: the map coloured by %s"), What, *ImpactText::Lower(Name)), [this, Layer] {
			return True(TEXT("Chosen"), Scene().GetOverlay()->Chosen == Layer) + True(TEXT("Worked out"), Scene().GetOverlay()->IsReady());
		});
		// With the pointer beside ground zero, to see what is written there.
		Do([this] { Move(PlaceOnScreen(Scene().LatitudeDeg, Scene().LongitudeDeg) + FVector2D(110, 60)); });
		Shot(FString::Printf(TEXT("colours_%s_%s"), *FString(What).Replace(TEXT(" "), TEXT("_")), *Id));
		// Without what is written on it, which covers much of a small map.
		Do([this] { Move(FVector2D(200, 20)); bSaved = Scene().bShowPlaces; Scene().bShowPlaces = false; });
		// Radiation does not reach far, and the ash kills few people anywhere but near the volcano, so go closer.
		const bool bNear = Layer == impact::Layer::Radiation || (Layer == impact::Layer::Death && !FCString::Strcmp(What, TEXT("A volcano"))) || bSmall;
		if (bNear)
			Do([this, bSmall, Layer] { Rig().Zoom(bSmall && (Layer == impact::Layer::Death || Layer == impact::Layer::Wind) ? 20 : 9); Rig().Snap(); });
		CheckColours(FString::Printf(TEXT("%s: the colours of %s are those of the key"), What, *ImpactText::Lower(Name)));
		if (bNear)
			Do([this] { Rig().ShowMap(); Rig().Snap(); });
		Do([this] { Scene().bShowPlaces = bSaved; });
	}
}

// The map of who lives where and who of them has been killed so far.
void FImpactControls::PlanPeople()
{
	const auto Folk = [this]() -> const FImpactFolk& { return Scene().GetOverlay()->GetFolk(); };
	const auto Settle = [this] {
		Render(3);
		Until(120, [this] { return Scene().GetOverlay()->IsReady() && !Scene().GetOverlay()->IsWorking(); });
		Wait(0.5);
	};
	const auto At = [this, Settle](double Seconds) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); });
		Settle();
	};
	// The count beside the map against the one on the Damage page, which is made in another way.
	const auto Whole = [this, Folk](const FString& What) {
		Until(180, [this] { return Scene().KilledByAny().IsSet(); });
		Check(What + TEXT(": the dead on the map are those of the Damage page"), [this, Folk] {
			const impact::Course* Known = Folk().Course(Scene());
			const TOptional<double> All = Scene().KilledByAny();
			if (!Known || !All)
				return FString(TEXT("not counted"));
			const TSharedPtr<SWidget> Shown = Tagged(TEXT("People killed"));
			double Lands = 0;
			TSet<FString> Names;
			for (const FImpactFolk::FLand& Land : *Folk().Lands(Scene()))
				Lands += Land.Killed, Names.Add(Land.Name);
			return Same(TEXT("Killed"), Known->killed(), *All, FMath::Max(3.0, 0.05 * *All)) + Same(TEXT("By country"), Lands, Known->killed(), 1) + True(TEXT("Every country once"), Names.Num() == Folk().Lands(Scene())->Num()) + True(TEXT("Written"), Shown.IsValid()) + CutOff();
		});
	};
	Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); });
	Take(TEXT("weapon"));
	Click(TEXT("Weapons"));
	Click(TEXT("ru800"));
	Click(TEXT("Weapons"));
	Enter(TEXT("Impact"), TEXT("lyon"));
	Click(TEXT("Simulate"));
	Click(TEXT("Map"));
	Until(60, [this] { return Scene().Attack().IsReachCurrent(); });
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	Click(TEXT("Colour people"));
	At(-1);
	Check(TEXT("Before the bomb everybody is alive"), [this, Folk] {
		const impact::Course* Known = Folk().Course(Scene());
		return True(TEXT("Counted"), Known != nullptr) + (Known ? Same(TEXT("Killed"), Known->killedBy(FImpactFolk::Clock(Scene(), true)), 0, 1e-9) : FString()) + True(TEXT("Follows the clock"), Scene().GetOverlay()->bNow);
	});
	Shot(TEXT("people_bomb_1_before"));
	const TSharedRef<double> Early = MakeShared<double>(0);
	At(6);
	Check(TEXT("The blast is on its way"), [this, Folk, Early] {
		const impact::Course* Known = Folk().Course(Scene());
		*Early = Known ? Known->killedBy(FImpactFolk::Clock(Scene(), true)) : 0;
		return True(TEXT("Some have been killed, and not yet all"), Known && *Early > 0.02 * Known->killed() && *Early < 0.98 * Known->killed());
	});
	Shot(TEXT("people_bomb_2_blast"));
	At(3600);
	Whole(TEXT("A bomb"));
	Do([this] { Move(PlaceOnScreen(Scene().LatitudeDeg, Scene().LongitudeDeg) + FVector2D(110, 60)); });
	Shot(TEXT("people_bomb_3_after"));
	Check(TEXT("Some of the hurt are on it as well"), [this, Folk] { const impact::Course* Known = Folk().Course(Scene()); return True(TEXT("Hurt"), Known && Known->hurt() > Known->killed() / 10 && Tagged(TEXT("People hurt")).IsValid()); });
	At(6);
	Click(TEXT("In the end"));
	Settle();
	Check(TEXT("The end can be seen at any time"), [this] { return True(TEXT("Not the clock"), !Scene().GetOverlay()->bNow) + True(TEXT("Everybody who is killed"), FImpactFolk::Clock(Scene(), false) > 1e9); });
	Do([this] { Rig().Zoom(-22); Rig().Snap(); });
	Settle();
	Shot(TEXT("people_bomb_4_france"));

	Take(TEXT("war"));
	Click(TEXT("squareleg"));
	Enter(TEXT("Home"), TEXT("york"));
	Click(TEXT("Simulate"));
	Click(TEXT("Map"));
	Until(120, [this] { return Scene().Attack().IsReachCurrent(); });
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	Click(TEXT("Colour people"));
	At(1800);
	Shot(TEXT("people_war_1_half_an_hour"));
	Do([this] { Scene().SetTime(Scene().Attack().Strike().lastSeconds() + 3600); });
	Settle();
	Whole(TEXT("A war"));
	Shot(TEXT("people_war_2_after"));

	Watch(TEXT("turkey2023"));
	Until(60, [this] { return Scene().Tremor().IsReachCurrent(); });
	Click(TEXT("Colour people"));
	At(40);
	Shot(TEXT("people_quake_1_40s"));
	ToTheEnd();
	Settle();
	Whole(TEXT("An earthquake"));
	Check(TEXT("The countries go by their names"), [this, Folk] {
		const TArray<FImpactFolk::FLand>* All = Folk().Lands(Scene());
		return All && All->Num() > 1 && (*All)[0].Name == TEXT("Turkey") && (*All)[1].Name == TEXT("Syria") ? FString() : FString::Printf(TEXT("%s, %s"), All && All->Num() ? *(*All)[0].Name : TEXT("none"), All && All->Num() > 1 ? *(*All)[1].Name : TEXT("none"));
	});
	Shot(TEXT("people_quake_2_after"));

	Do([this] { Scene().LoadPreset(impact::presets()[3]); Scene().SetGroundZero(45.75, 4.85); });
	Take(TEXT("asteroid"));
	Click(TEXT("Simulate"));
	ToTheEnd();
	Click(TEXT("Map"));
	Until(300, [this] { return !Scene().GetBlast()->IsWorking() && Scene().KilledInAll().IsSet(); });
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	Click(TEXT("Colour people"));
	Settle();
	Whole(TEXT("An asteroid"));
	Shot(TEXT("people_rock"));
	Do([this] { Rig().Zoom(-60); Rig().Snap(); });
	Settle();
	Shot(TEXT("people_world"));
	Click(TEXT("Colour nothing"));
	Check(TEXT("The people can be switched off"), [this] { return True(TEXT("Nothing chosen"), !Scene().GetOverlay()->Chosen); });
}

void FImpactControls::PlanColours()
{
	using impact::Layer;
	const auto Ready = [this] { return !Scene().GetBlast()->IsWorking() && Scene().KilledInAll().IsSet(); };
	const auto Map = [this, Ready] {
		ToTheEnd();
		Click(TEXT("Map"));
		Until(300, Ready);
		Do([this] { Rig().ShowMap(); Rig().Snap(); });
		Until(20, [this] { return !Scene().GetImagery()->IsLoading(); });
	};
	Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); Scene().LoadPreset(impact::presets()[3]); Scene().SetGroundZero(45.75, 4.85); });
	Take(TEXT("asteroid"));
	Click(TEXT("Simulate"));
	Map();
	ColourBy(TEXT("stone"), {Layer::Pressure, Layer::Wind, Layer::Flash, Layer::Shaking, Layer::Debris, Layer::Death, Layer::Arrival});
	Click(TEXT("Colour pressure"));
	Click(TEXT("Damage"));
	Click(TEXT("Most windows shatter"));
	Check(TEXT("Ticking a ring shows the rings again"), [this] { return True(TEXT("No colours"), !Scene().GetOverlay()->Chosen) + True(TEXT("Rings"), Scene().bShowRings); });
	Click(TEXT("Most windows shatter"));

	Watch(TEXT("tunguska"));
	Map();
	ColourBy(TEXT("tunguska"), {Layer::Wind, Layer::Pressure, Layer::Death});

	Take(TEXT("weapon"));
	Click(TEXT("Weapons"));
	Click(TEXT("ru800"));
	Click(TEXT("On the ground"));
	Click(TEXT("Weapons"));
	Enter(TEXT("Impact"), TEXT("lyon"));
	Click(TEXT("Simulate"));
	ToTheEnd();
	Click(TEXT("Map"));
	Until(60, [this] { return Scene().Attack().IsReachCurrent(); });
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	ColourBy(TEXT("bomb"), {Layer::Pressure, Layer::Wind, Layer::Flash, Layer::Radiation, Layer::Fallout, Layer::Death, Layer::Arrival});
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

// What the debris of a large impact does to the air, everywhere and at one place, without simulating the rock.
void FImpactControls::PlanHeat()
{
	using impact::Layer;
	Watch(TEXT("chicxulub"));
	Do([this] { Scene().SetHome({TEXT("London, England"), 51.5, -0.12}); Scene().bPlaying = false; });
	Click(TEXT("Map"));
	Until(120, [this] { return Scene().GetAir() != nullptr && Scene().KilledHere().IsSet(); });
	Do([this] { Scene().SetTime(6 * 3600); });
	Check(TEXT("The air warms where you are"), [this] {
		const std::shared_ptr<const impact::Air> Air = Scene().GetAir();
		const double Warmer = Air ? Air->outlookAt(Scene().ObserverM, Scene().ObserverBearing()).airK.value - impact::kCalmAirK : 0;
		return True(*FString::Printf(TEXT("%.1f K in London"), Warmer), Warmer > 5 && Warmer < 40) + True(TEXT("There is a chart"), Tagged(TEXT("Day here")).IsValid());
	});
	Reveal([this] { return Tagged(TEXT("Day here")); });
	Shot(TEXT("heat_here"));
	Click(TEXT("Heat"));
	Shot(TEXT("heat_here_flux"));
	ClickAt([this] { return Centre(Tagged(TEXT("Day here"))) + FVector2D(20, 0); });
	Check(TEXT("A click on the chart goes to that moment"), [this] { return True(*ImpactText::Seconds(Scene().GetTime()), Scene().GetTime() > 10 * 3600 && Scene().GetTime() < 17 * 3600); });
	Click(TEXT("Whole world"));
	Shot(TEXT("heat_world"));
	Do([this] { Rig().ShowMap(); Rig().Snap(); });
	ColourBy(TEXT("chicxulub"), {Layer::Warming, Layer::SkyHeat});
	Click(TEXT("Colour warming"));
	Click(TEXT("Now"));
	Do([this] { Scene().SetTime(3600); });
	Until(30, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
	Check(TEXT("At this moment instead of the worst"), [this] { return True(TEXT("Now"), Scene().GetOverlay()->bNow); });
	Shot(TEXT("heat_map_after_an_hour"));
	Click(TEXT("At its worst"));
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

// The mushroom cloud, from its simulation to the picture.
void FImpactControls::PlanCloud()
{
	const auto Rise = [this] {
		Do([this] { Saved = FPlatformTime::Seconds(); });
		Wait(0.1); // until it knows that there is another bomb
		Trace("cloud", 600, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); });
		Do([this] { UE_LOG(LogTemp, Display, TEXT("CLOUD finished after %.0f s"), FPlatformTime::Seconds() - Saved); });
	};
	const auto Set = [this, Rise](double Kt, double HeightM, double WindMps, double Latitude, double Longitude) {
		Do([this, Kt, HeightM, WindMps, Latitude, Longitude] {
			Scene().LatitudeDeg = Latitude, Scene().LongitudeDeg = Longitude;
			Scene().SetEvent(AImpactScene::EEvent::Weapon);
			FImpactAttack::FPlan Plan;
			Plan.Weapon.yieldKt = Kt;
			Plan.Weapon.burstHeightM = HeightM;
			Plan.Weapon.windMps = WindMps;
			Plan.bBestHeight = false;
			Scene().SetPlan(Plan, true);
			Scene().bPlaying = false;
			Scene().bShowPlaces = false;
			Scene().SetObserver(20000);
			Rig().Follow();
		});
		Rise();
	};
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Shot(Name);
	};
	Take(TEXT("weapon"));
	Click(TEXT("Simulate"));
	Set(1000, 0, 0, 25, 20);
	Check(TEXT("A cloud is simulated"), [this] { return True(TEXT("There"), Scene().GetCloud()->IsReady()); });
	CheckTrace(TEXT("Its progress bar moves evenly to the end"));
	// The town below may still be on its way.
	Check(TEXT("And is gone afterwards"), [this] { return True(TEXT("Gone"), !Scene().GetProgress().Tasks().ContainsByPredicate([](const FImpactProgress::FTask& Task) { return Task.Kind == "cloud"; })); });
	for (const int32 Seconds : {4, 10, 20, 45, 100, 240, 600})
		At(Seconds, *FString::Printf(TEXT("cloud_1mt_%d"), Seconds));
	Do([this] { Scene().SetTime(100); Rig().Snap(); });
	CheckCloud(TEXT("After 100 s it stands where the simulation has it"));
	Do([this] { Scene().SetTime(400); Rig().Snap(); });
	CheckCloud(TEXT("And after 400 s"));
	Click(TEXT("From your place"));
	At(60, TEXT("cloud_1mt_from_home"));
	// North of Lyon, where it hides the Sun after some minutes.
	Set(1000, 0, 0, 45.75, 4.85);
	Do([this] {
		Scene().SetHour(14);
		Scene().SetTime(420);
		const AImpactScene::FDaytime Now = Scene().DaytimeAtHome();
		const FVector Away = FVector(-Now.ToSun.X, -Now.ToSun.Y, 0).GetSafeNormal() * Scene().CloudNow().smokeMiddleM / FMath::Tan(FMath::DegreesToRadians(Now.SunHighDeg));
		const FVector2D Place = AImpactScene::PlaceOf(Scene().ToEarth((Away + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal()));
		UE_LOG(LogTemp, Display, TEXT("SHADE %.1f km away, the Sun is %.0f degrees high"), Away.Size() / 1000, Now.SunHighDeg);
		Scene().SetHome({TEXT("In the shade"), Place.X, Place.Y});
	});
	Click(TEXT("From your place"));
	Wait(4);
	for (const int32 Seconds : {5, 60, 180, 420, 600})
		At(Seconds, *FString::Printf(TEXT("cloud_shade_%d"), Seconds));
	Do([this] { Scene().SetTime(420); });
	Wait(0.2);
	Check(TEXT("The cloud of a bomb hides the Sun, but not the sky"), [this] {
		return True(*FString::Printf(TEXT("%.2f of the light is left"), Scene().LightHere()), Scene().LightHere() > 0.02 && Scene().LightHere() < 0.5);
	});
	Do([this] { Rig().Follow(); });
	Set(16, 600, 5, 25, 20);
	Check(TEXT("Dry air: no fog"), [this] { return True(TEXT("None"), !FogAt(2.5)); });
	for (const int32 Seconds : {2, 10, 30, 120, 400})
		At(Seconds, *FString::Printf(TEXT("cloud_16kt_%d"), Seconds));
	// An asteroid that digs a crater throws up the same kind of cloud. The one of Arizona is too slow to turn rock into hot gas, but heats the
	// air on its way down.
	Watch(TEXT("barringer"));
	Check(TEXT("A cloud from the heat of its way down"), [this] { return True(TEXT("There"), Scene().HasCloud()); });
	Do([this] {
		impact::Preset Faster = impact::presets()[2];
		Faster.scenario.diameterM = 70, Faster.scenario.speedMps = 24000;
		Scene().LoadPreset(Faster);
		Scene().bPlaying = false, Scene().bShowPlaces = false;
		Rig().Follow();
	});
	Rise();
	Check(TEXT("The cloud of an asteroid"), [this] { return True(TEXT("There"), Scene().GetCloud()->IsReady()) + Same(TEXT("Seconds"), Scene().EndTime(), 600, 3000); });
	for (const int32 Seconds : {1, 3, 8, 20, 60, 180, 600})
		At(Seconds, *FString::Printf(TEXT("cloud_asteroid_%d"), Seconds));
	Do([this] { Scene().SetTime(120); Rig().Snap(); });
	CheckCloud(TEXT("It stands where the simulation has it"));
	// Bikini 1946.
	Set(23, 158, 5, 11.6, 165.4);
	Check(TEXT("Damp air: fog for some seconds"), [this] { return True(TEXT("At first"), FogAt(2.5)) + True(TEXT("Not for long"), !FogAt(10)); });
	for (const int32 Seconds : {2, 4, 10, 60})
		At(Seconds, *FString::Printf(TEXT("cloud_able_%d"), Seconds));
	Set(100, 1300, 5, 45.75, 4.85);
	for (const int32 Seconds : {300, 900})
	{
		At(Seconds, *FString::Printf(TEXT("cloud_blown_%d"), Seconds));
		CheckCloudSeen(FString::Printf(TEXT("It is still to be seen after %d s"), Seconds));
	}
	Check(TEXT("The wind does not carry it out of the picture"), [this] {
		const impact::NuclearScenario& Bomb = Scene().Attack().Burst().weapon;
		const impact::NuclearFrame Cloud = Scene().Attack().Bomb().frameAt(900);
		const double To = FMath::DegreesToRadians(Bomb.windToDeg - Scene().HeadingDeg), Along = 1.6 * Bomb.windMps * 900;
		const FVector Seen = Rig().GetActorTransform().InverseTransformPosition(100 * FVector(Along * FMath::Cos(To), Along * FMath::Sin(To), 0.8 * Cloud.cloudTopM)) / 100;
		return True(TEXT("All of it to the left of the edge"), Seen.Y + Cloud.cloudRadiusM < 0.577 * Seen.X) + True(TEXT("And to the right of the other"), Seen.Y - Cloud.cloudRadiusM > -0.577 * Seen.X);
	});
	Do([this] { Scene().bShowPlaces = true; Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

// The colours of a cloud that is cut open have to be those of the key, where the simulation has these values.
void FImpactControls::CheckInside(const FString& Name, impact::Inside What)
{
	const TSharedRef<FString> Problem = MakeShared<FString>(TEXT("no frame was captured"));
	Wait(0.8);
	Do([this, What, Problem] {
		const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
		*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, What, Problem, Handle](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
			NoMore(*Handle);
			const impact::LayerScale& Scale = impact::scale(What);
			struct FSeen
			{
				double Veil, Off, Wrong;
			};
			TArray<FSeen> Seen;
			for (int32 Y = Height / 40; Y < Height; Y += Height / 125)
				for (int32 X = Width / 40; X < Width; X += Width / 200)
				{
					FVector Eye, Ray;
					if (!Player().DeprojectScreenPositionToWorld(X, Y, Eye, Ray))
						continue;
					const TOptional<UImpactCloud::FReading> There = Scene().GetCloud()->At(Eye / 100, Ray);
					// Inside of its surface, where nothing shines through. The surface has lumps that a reading knows nothing of.
					if (!There || There->Veil < 0.5)
						continue;
					const FColor Pixel = Pixels[Y * Width + X];
					const double Place = FMath::Clamp(Scale.place(There->Is.of(What)), 0.0, 1 - 1.0 / Scale.stops.size());
					double Best = 1e9, At = 0;
					for (int32 i = 0; i <= 200; ++i)
						for (const double Lit : {0.75, 0.9, 1.0, 1.1, 1.25}) // for the streaks
						{
							const double P = i / 200.0 * (1 - 1.0 / Scale.stops.size());
							const FColor C = (UImpactCloud::Colour(What, P) * static_cast<float>(Lit)).ToFColorSRGB();
							const double Far = FMath::Sqrt(FMath::Square(static_cast<double>(C.R) - Pixel.R) + FMath::Square(static_cast<double>(C.G) - Pixel.G) + FMath::Square(static_cast<double>(C.B) - Pixel.B));
							if (Far + 40 * FMath::Abs(P - Place) < Best)
								Best = Far + 40 * FMath::Abs(P - Place), At = P;
						}
					Seen.Add({There->Veil, Best - 40 * FMath::Abs(At - Place), FMath::Abs(At - Place)});
					if (Seen.Num() % 60 == 1)
						UE_LOG(LogTemp, Display, TEXT("INSIDE %hs at %d %d: %s where the key has %s at %.2f, veil %.1f"), Scale.id, X, Y, *Pixel.ToString(), *UImpactCloud::Colour(What, Place).ToFColorSRGB().ToString(), Place, There->Veil);
				}
			// Those well inside, and in the thin cloud of a bomb that burst high up the thickest there are.
			Seen.Sort([](const FSeen& A, const FSeen& B) { return A.Veil > B.Veil; });
			int32 Thick = 0;
			while (Thick < Seen.Num() && Seen[Thick].Veil >= 1.5)
				++Thick;
			Seen.SetNum(FMath::Min(Seen.Num(), FMath::Max(Thick, 40)));
			TArray<double> Off, Wrong;
			for (const FSeen& One : Seen)
				Off.Add(One.Off), Wrong.Add(One.Wrong);
			Off.Sort(), Wrong.Sort();
			const int32 Count = Off.Num();
			if (Count < 40)
				*Problem = FString::Printf(TEXT("only %d places are inside the cloud"), Count);
			else
			{
				UE_LOG(LogTemp, Display, TEXT("INSIDE %hs: %d places, half within %.1f of a colour of the key and %.3f of its length"), Scale.id, Count, Off[Count / 2], Wrong[Count / 2]);
				*Problem = Same(TEXT("How far from the colours of the key"), Off[Count / 2], 0, 30) + Same(TEXT("How far along the key"), Wrong[Count / 2], 0, 0.08);
			}
		});
		FScreenshotRequest::RequestScreenshot(false);
	});
	Wait(0.3);
	Check(Name, [Problem] { return *Problem; });
}

// The land as it lies, with towns on it.
void FImpactControls::PlanHills()
{
	const auto Ready = [this] {
		Wait(1);
		Until(60, [this] { return !Scene().GetHills()->IsLoading() && !Scene().GetImagery()->IsLoading() && Scene().GetProgress().Tasks().IsEmpty() && !Scene().GetHouses()->IsWorking(); });
		Wait(1);
	};
	const auto At = [this](double Seconds, const FString& Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.9);
		Shot(Name);
	};
	const auto Up = [this](double Latitude, double Longitude) { return Scene().HillM(Scene().FromEarth(FRotator(Latitude, Longitude, 0).Vector())); };
	// Looking north over a plain between hills, the Sun is as high on one side in the morning as on the other in the afternoon.
	Take(TEXT("weapon"));
	Do([this] { Scene().SetHome({TEXT("Frenchman Flat"), 36.72, -115.95}); });
	Enter(TEXT("Impact"), TEXT("36.81, -115.95"));
	Enter(TEXT("Yield"), TEXT("15 kt"));
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	Ready();
	const TSharedRef<TArray<double>> Bright = MakeShared<TArray<double>>();
	for (const double Hour : {9.0, 15.0})
	{
		Do([this, Hour] { Scene().SetHour(Hour); });
		At(-1, FString::Printf(TEXT("hills_flat_%.0f"), Hour));
		Wait(1.5);
		Do([this, Bright] {
			const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
			*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [Bright, Handle](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
				NoMore(*Handle);
				double Sum = 0;
				int32 Many = 0;
				for (int32 Y = 0.80 * Height; Y < 0.86 * Height; Y += 3)
					for (int32 X = 0.5 * Width; X < 0.62 * Width; X += 3, ++Many)
						Sum += FLinearColor(Pixels[Y * Width + X]).GetLuminance();
				Bright->Add(Sum / Many);
			});
			FScreenshotRequest::RequestScreenshot(false);
		});
	}
	Wait(1);
	Check(TEXT("A plain gets as much light in the morning as in the afternoon"), [Bright] {
		return Bright->Num() < 2 ? FString(TEXT("no frames were captured")) : True(*FString::Printf(TEXT("%.3f and %.3f"), (*Bright)[0], (*Bright)[1]), FMath::Abs(FMath::Loge((*Bright)[0] / (*Bright)[1])) < 0.4);
	});
	Do([this] { Scene().SetHour(14); });
	struct FPlace { const TCHAR* Id; const TCHAR* Name; double Latitude, Longitude; const TCHAR* Bomb; const TCHAR* Yield; };
	static constexpr FPlace Places[] = {
		{TEXT("innsbruck"), TEXT("Innsbruck"), 47.2682, 11.3923, TEXT("47.262, 11.46"), TEXT("15 kt")},
		{TEXT("nagasaki"), TEXT("Nagasaki"), 32.7448, 129.8737, TEXT("32.7737, 129.8633"), TEXT("21 kt")},
		{TEXT("rio"), TEXT("Rio de Janeiro"), -22.9519, -43.2105, TEXT("-22.905, -43.18"), TEXT("100 kt")},
		{TEXT("edinburgh"), TEXT("Edinburgh"), 55.9533, -3.1883, TEXT("55.9440, -3.1618"), TEXT("15 kt")},
	};
	for (const FPlace& Place : Places)
	{
		Take(TEXT("weapon"));
		const FString Id = FString(TEXT("hills_")) + Place.Id;
		Do([this, &Place] { Scene().SetHome({Place.Name, Place.Latitude, Place.Longitude}); });
		Enter(TEXT("Impact"), Place.Bomb);
		Enter(TEXT("Yield"), Place.Yield);
		Click(TEXT("Simulate"));
		Click(TEXT("From your place"));
		Ready();
		Check(FString::Printf(TEXT("%s: the heights are there"), Place.Name), [this] { return True(TEXT("Terrain"), Scene().GetHills()->Get() != nullptr); });
		Check(FString::Printf(TEXT("%s: the observer stands above the ground"), Place.Name), [this] {
			const FVector Eye = Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM);
			const double Above = Eye.Size() - impact::kEarthRadiusM - Scene().HillM(Eye.GetSafeNormal());
			return True(*FString::Printf(TEXT("%.0f m above it"), Above), Above > 3 && Above < 260);
		});
		At(-1, Id + TEXT("_home_1"));
		At(20, Id + TEXT("_home_2"));
		for (const double Turn : {90.0, 180.0, 270.0})
		{
			Do([this] { Rig().Lean(90, 0); });
			Wait(0.5);
			Shot(FString::Printf(TEXT("%s_home_turn_%.0f"), *Id, Turn));
		}
		Do([this] { Rig().Lean(90, 0); });
		if (Place.Id == FString(TEXT("innsbruck")))
			Check(TEXT("Innsbruck: the mountain in the north is 1,750 m higher than the town"), [Up] { return Same(TEXT("Metres"), Up(47.3125, 11.3830) - Up(47.2682, 11.3923), 1750, 120); });
		Click(TEXT("Close up"));
		Ready();
		Check(FString::Printf(TEXT("%s: ground zero is where the scene has its zero"), Place.Name), [this] { return Same(TEXT("Metres"), Scene().HillM(FVector::UpVector), 0, 1); });
		At(-1, Id + TEXT("_close_1"));
		At(30, Id + TEXT("_close_2"));
		Do([this] { Rig().Orbit(0, -60); });
		Wait(0.5);
		Shot(Id + TEXT("_close_low"));
		Check(FString::Printf(TEXT("%s: the camera stays above the hills"), Place.Name), [this] {
			const FVector Eye = Rig().GetActorLocation() / 100 + FVector(0, 0, impact::kEarthRadiusM);
			return True(TEXT("Above"), Eye.Size() - impact::kEarthRadiusM > Scene().HillM(Eye.GetSafeNormal()) + 2);
		});
	}
	for (int32 i = 0; i < 8; ++i)
		Do([this] { Rig().Lean(-140, 0); });
	Wait(1.5);
	Ready();
	Check(TEXT("The sharp pictures come along to where one goes"), [this] {
		const double Away = FMath::Acos(FMath::Clamp(Scene().CloseTo.Z, -1.0, 1.0)) * impact::kEarthRadiusM, Apart = FVector::Distance(Scene().GetImagery()->GetPlace(), Scene().ToEarth(Scene().CloseTo)) * impact::kEarthRadiusM;
		return True(*FString::Printf(TEXT("%.1f km away, %.1f km apart"), Away / 1000, Apart / 1000), Away > 12000 && Apart < 11000);
	});
	Shot(TEXT("hills_strolled"));
	Click(TEXT("What to show"));
	Click(TEXT("Show hills"));
	Wait(0.5);
	Check(TEXT("They can be switched off"), [this, Up] { return Same(TEXT("Metres"), Up(55.9440, -3.1618 + 0.1), 0, 0); });
	Shot(TEXT("hills_off"));
	Click(TEXT("Show hills"));
	Click(TEXT("What to show"));
	Click(TEXT("Map"));
	Wait(0.5);
	Check(TEXT("The map is level"), [this, Up] { return Same(TEXT("Metres"), Up(55.9440, -3.1618 + 0.1), 0, 0); });
}

// The town that a bomb or an asteroid hits, seen from close by.
void FImpactControls::PlanCity()
{
	using FRing = UImpactHouses::FRing;
	const auto Ready = [this] {
		Wait(1);
		Until(120, [this] { return !Scene().GetHills()->IsLoading() && !Scene().GetImagery()->IsLoading() && Scene().GetProgress().Tasks().IsEmpty() && !Scene().GetCity()->IsWorking() && !Scene().GetCity()->IsGrowing(); });
		Wait(1);
	};
	const auto At = [this](double Seconds, const FString& Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.9);
		Shot(Name);
	};
	const auto Real = [this] { return True(TEXT("Shown"), Scene().GetCity()->IsShown()) + True(*FString::Printf(TEXT("%d houses"), Scene().GetCity()->Houses()), Scene().GetCity()->Houses() > 1000) + True(TEXT("From the street map"), Scene().GetCity()->IsReal()); };
	Watch(TEXT("hiroshima"));
	Click(TEXT("Close up"));
	Ready();
	Check(TEXT("The real town is below the bomb"), Real);
	Check(TEXT("It goes on beyond the middle"), [this] { return FImpactTown::FarM(Scene().LatitudeDeg) <= FImpactTown::ReachM ? FString() : True(*FString::Printf(TEXT("%d houses further out"), Scene().GetCity()->FarHouses()), Scene().GetCity()->FarHouses() > 1000); });
	At(-1, TEXT("city_hiroshima_before"));
	Do([this] { Rig().Orbit(0, -14); Rig().Zoom(9); });
	Wait(2);
	Shot(TEXT("city_hiroshima_near"));
	At(0.15, TEXT("city_hiroshima_flash"));
	Check(TEXT("The fireball lights the land around it"), [this] { return True(TEXT("Light"), Scene().IsAblaze()); });
	for (const auto& [Seconds, Name] : {std::pair(1.0, TEXT("1s")), std::pair(3.0, TEXT("3s")), std::pair(6.0, TEXT("6s")), std::pair(20.0, TEXT("20s")), std::pair(90.0, TEXT("90s")), std::pair(1200.0, TEXT("20min"))})
		At(Seconds, FString(TEXT("city_hiroshima_")) + Name);
	Check(TEXT("The light has gone out"), [this] { return True(TEXT("Dark"), !Scene().IsAblaze()); });
	Check(TEXT("What happens to it goes by the distance"), [this] {
		const TArray<FRing>& All = Scene().GetRings();
		const FRing &Near = All[2], &Far = All.Last();
		return True(TEXT("The blast comes later further out"), Far.Arrives > Near.Arrives + 2) + True(TEXT("More falls close by"), Near.Down > 0.9 && Far.Down < Near.Down) + True(TEXT("No hole below a bomb that high"), Near.Swept < 1.5);
	});
	Do([this] { Scene().SetTime(5); Rig().Snap(); Rig().Orbit(30, -28); Rig().Zoom(6); });
	Wait(1);
	Shot(TEXT("city_hiroshima_low"));
	Click(TEXT("What to show"));
	Click(TEXT("Show houses"));
	Wait(0.5);
	Check(TEXT("It can be switched off"), [this] { return True(TEXT("Gone"), !Scene().GetCity()->IsShown()); });
	Click(TEXT("Show houses"));
	Click(TEXT("What to show"));
	// Both towns ask for their streets at the same time.
	Do([this] { Scene().SetHome({TEXT("San Francisco"), 37.7793, -122.4193}); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("37.7990, -122.4120"));
	Enter(TEXT("Yield"), TEXT("20 kt"));
	Click(TEXT("On the ground"));
	Click(TEXT("Simulate"));
	Click(TEXT("Close up"));
	Until(60, [this] { return Scene().GetCity()->IsWorking() || Scene().GetCity()->IsReal(); });
	Click(TEXT("From your place"));
	Until(60, [this] { return Scene().GetHouses()->IsWorking() || Scene().GetHouses()->IsReal(); });
	Click(TEXT("Close up"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(-1); Rig().Snap(); });
	Ready();
	Check(TEXT("Going back and forth while it loads leaves the real town"), Real);
	Check(TEXT("And what lies around it"), [this] { return FImpactTown::FarM(Scene().LatitudeDeg) <= FImpactTown::ReachM ? FString() : True(*FString::Printf(TEXT("%d houses further out"), Scene().GetCity()->FarHouses()), Scene().GetCity()->FarHouses() > 1000); });
	Check(TEXT("Its houses stand on the ground, also where the scene has made that level"), [this] {
		double Worst = 0, Steepest = 0;
		const FVector North = Scene().FromEarth(FRotator(Scene().LatitudeDeg + 90, Scene().LongitudeDeg, 0).Vector()), East = FVector::CrossProduct(FVector::UpVector, North);
		for (const FImpactTown::FBlock& B : Scene().GetCity()->Standing())
		{
			const double Lies = Scene().HillM((FVector(0, 0, impact::kEarthRadiusM) + North * B.Middle.X + East * B.Middle.Y).GetSafeNormal());
			Worst = FMath::Max(Worst, FMath::Abs(B.Foot - Lies)), Steepest = FMath::Max(Steepest, FMath::Abs(Lies));
		}
		return True(*FString::Printf(TEXT("%.1f m off at most, on hills of up to %.0f m"), Worst, Steepest), Worst < 3 && Steepest > 40);
	});
	Check(TEXT("No tree stands in the bay"), [this] {
		return Same(TEXT("Trees"), Scene().GetCity()->Planted(FBox2D(FVector2D(1700, -500), FVector2D(2700, 2000))), 0, 0) + True(TEXT("But some on the land"), Scene().GetCity()->Planted(FBox2D(FVector2D(-2000, -2000), FVector2D(0, 0))) > 100);
	});
	At(-1, TEXT("city_slope_before"));
	Do([this] { Rig().Orbit(30, -20); Rig().Zoom(5); });
	Wait(1);
	Shot(TEXT("city_slope_near"));
	At(20, TEXT("city_slope_20s"));
	Do([this] { Scene().SetTime(6); });
	Wait(1);
	Check(TEXT("The picture is stopped down for the fireball"), [this] { return True(*FString::Printf(TEXT("%.2f stops"), Scene().GetStoppedDown()), Scene().GetStoppedDown() > 0.02); });
	Watch(TEXT("pinatubo"));
	Wait(1);
	Check(TEXT("But not for the volcano that comes next"), [this] { return Same(TEXT("Stops"), Scene().GetStoppedDown(), 0, 0); });

	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("53.4808, -2.2426"));
	Enter(TEXT("Yield"), TEXT("100 kt"));
	Click(TEXT("On the ground"));
	Click(TEXT("Simulate"));
	Click(TEXT("Close up"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(-1); Rig().Snap(); }); // later on the view is too far away for houses
	Ready();
	Check(TEXT("The town below a bomb on the ground"), Real);
	Check(TEXT("There is a hole in the middle"), [this] { return True(TEXT("All gone"), Scene().GetRings()[0].Swept > 1.5) + True(TEXT("Not everywhere"), Scene().GetRings().Last().Swept < 1.5); });
	At(-1, TEXT("city_ground_before"));
	At(2, TEXT("city_ground_2s"));
	At(30, TEXT("city_ground_30s"));
	At(1200, TEXT("city_ground_20min"));

	Take(TEXT("asteroid"));
	Enter(TEXT("Impact"), TEXT("53.4808, -2.2426"));
	Enter(TEXT("Diameter"), TEXT("60 m"));
	Enter(TEXT("Speed"), TEXT("20 km/s"));
	Click(TEXT("Iron"));
	Do([this] { impact::Scenario Steep = Scene().GetScenario(); Steep.angleDeg = 45; Scene().SetScenario(Steep, true); });
	Click(TEXT("Simulate"));
	Click(TEXT("Close up"));
	Ready();
	At(-1, TEXT("city_rock_before")); // from too far off for houses
	Do([this] { Rig().Zoom(16); });
	Ready();
	Check(TEXT("The town that an asteroid hits"), Real);
	Check(TEXT("The crater takes the middle of it"), [this] { return True(TEXT("All gone"), Scene().GetRings()[0].Swept > 1.5); });
	Shot(TEXT("city_rock_near"));
	Click(TEXT("What to show"));
	Click(TEXT("Show houses"));
	Wait(0.5);
	Check(TEXT("That can be switched off too"), [this] { return True(TEXT("Gone"), !Scene().GetCity()->IsShown()); });
	Click(TEXT("Show houses"));
	Click(TEXT("What to show"));
	Wait(0.5);
	Check(TEXT("And on again"), Real);
	At(1.5, TEXT("city_rock_1s"));
	At(12, TEXT("city_rock_12s"));
	At(120, TEXT("city_rock_2min"));
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("47.2682, 11.3923"));
	Wait(2.5);
	Check(TEXT("Nobody is asked for hills while a place is being chosen"), [this] {
		return True(TEXT("Not loading"), !Scene().GetHills()->IsLoading()) + True(TEXT("Nor loaded"), !Scene().GetHills()->Place().Equals(Scene().ToEarth(FVector::UpVector), 1e-6));
	});
}

// Pictures to hold against photographs of real tests, from where those were taken.
void FImpactControls::PlanPhotos()
{
	struct FPhoto { const TCHAR* Name; double Latitude, Longitude, Kt, HeightM, AwayM, BearingDeg, Hour; };
	// Grable: 15 kt at 160 m over Frenchman Flat, from the gun that had fired it 10 km away. Bravo: 15 Mt at 2 m, here from an island 50 km away.
	static constexpr FPhoto Photos[] = {
		{TEXT("grable"), 36.796, -115.915, 15, 160, 10000, 200, 8.5},
		{TEXT("bravo"), 11.697, 165.274, 15000, 2, 50000, 120, 6.75},
	};
	for (const FPhoto& P : Photos)
	{
		Take(TEXT("weapon"));
		Do([this, P] {
			FImpactAttack::FPlan Plan = Scene().Attack().Plan();
			Plan.Weapon.yieldKt = P.Kt, Plan.Weapon.burstHeightM = P.HeightM, Plan.bBestHeight = false;
			Scene().SetHour(P.Hour);
			const double Up = P.AwayM / 111195, To = FMath::DegreesToRadians(P.BearingDeg);
			Scene().LatitudeDeg = P.Latitude, Scene().LongitudeDeg = P.Longitude;
			Scene().SetPlan(Plan, true);
			Scene().SetHome({TEXT("Camera"), P.Latitude + Up * FMath::Cos(To), P.Longitude + Up * FMath::Sin(To) / FMath::Cos(FMath::DegreesToRadians(P.Latitude))});
		});
		Click(TEXT("Simulate"));
		Click(TEXT("From your place"));
		Wait(1);
		Until(120, [this] { return !Scene().GetHills()->IsLoading() && !Scene().GetImagery()->IsLoading() && Scene().GetProgress().Tasks().IsEmpty() && !Scene().GetHouses()->IsWorking() && Scene().GetCloud()->IsReady(); });
		Wait(1);
		for (const double Hour : {7.0, P.Hour, 10.0, 12.0, 16.0})
		{
			Do([this, Hour] { Scene().bPlaying = false; Scene().SetTime(-1); Scene().SetHour(Hour); Rig().Snap(); });
			Wait(0.8);
			Shot(FString::Printf(TEXT("hour_%s_%.0f"), P.Name, 10 * Hour));
		}
		Do([this, P] { Scene().SetHour(P.Hour); });
		for (const double Seconds : {1.0, 3.0, 6.0, 10.0, 15.0, 25.0, 45.0, 90.0, 180.0})
		{
			Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
			Wait(0.8);
			Shot(FString::Printf(TEXT("photo_%s_%.0fs"), P.Name, Seconds));
		}
		Click(TEXT("Close up"));
		Wait(1);
		Until(60, [this] { return Scene().GetProgress().Tasks().IsEmpty() && !Scene().GetCity()->IsWorking(); });
		for (const double Seconds : {2.0, 5.0, 8.0, 15.0, 40.0, 180.0})
		{
			Do([this, Seconds] { Scene().SetTime(Seconds); Rig().Snap(); });
			Wait(0.8);
			Shot(FString::Printf(TEXT("photo_%s_near_%.0fs"), P.Name, Seconds));
		}
	}
}

// The cloud cut open and coloured by what is inside of it.
void FImpactControls::PlanInside()
{
	using impact::Inside;
	const auto Cloud = [this]() -> UImpactCloud& { return *Scene().GetCloud(); };
	const auto Ready = [this, Cloud] { Wait(0.3); Until(300, [Cloud] { return Cloud().IsReady() && !Cloud().IsWorking(); }); };
	const auto At = [this](double Seconds) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.7);
	};
	const auto Row = [](Inside What) { return FString(TEXT("Inside ")) + impact::scale(What).id; };
	Watch(TEXT("hiroshima"));
	Click(TEXT("Map"));
	Wait(0.3);
	Check(TEXT("On the map there is no cloud to look into"), [this] { return True(TEXT("No button"), Rig().IsMap() && !Tagged(TEXT("Look inside"))); });
	Click(TEXT("Close up"));
	Ready();
	At(20);
	Check(TEXT("At first the list is closed, and the cloud looks as it does"), [this, Cloud] { return True(TEXT("A button"), Tagged(TEXT("Look inside")).IsValid()) + True(TEXT("No list"), !Tagged(TEXT("Inside nothing"))) + True(TEXT("Whole"), !Cloud().IsOpen()); });
	Click(TEXT("What to show"));
	Click(TEXT("Look inside"));
	Check(TEXT("It opens, and closes the other one"), [this, Row] {
		FString Out = True(TEXT("The other is closed"), !Tagged(TEXT("Show places")));
		for (int32 i = 0; i < impact::kInsides; ++i)
			Out += True(*Row(static_cast<Inside>(i)), Tagged(Row(static_cast<Inside>(i))).IsValid());
		return Out + CutOff();
	});
	for (const auto& [What, Seconds] : {std::pair(Inside::Heat, 8), std::pair(Inside::Rise, 30), std::pair(Inside::Dust, 60), std::pair(Inside::Swirl, 75), std::pair(Inside::Brown, 120), std::pair(Inside::Drops, 300)})
	{
		At(Seconds);
		Click(Row(What));
		Check(FString::Printf(TEXT("%hs: cut open"), impact::scale(What).id), [this, Cloud, Wanted = What] { return True(TEXT("Chosen"), Cloud().Chosen == Wanted && Cloud().IsOpen()) + CutOff(); });
		CheckInside(FString::Printf(TEXT("%hs: its colours are those of the key"), impact::scale(What).id), What);
		Shot(*FString::Printf(TEXT("inside_%hs"), impact::scale(What).id));
	}
	Click(Row(Inside::Rise));
	At(25);
	// The hot air shoots up through the middle, where one can read it off.
	Do([this, Cloud] {
		const double High = Scene().CloudNow().smokeMiddleM;
		FVector2D Pixel, Best;
		if (!Player().ProjectWorldLocationToScreen(FVector(0, 0, High) * 100, Pixel))
			return;
		// The wind bends the cloud, so look to both sides for its middle.
		double Nearest = 1e30;
		for (int32 i = -400; i <= 400; ++i)
		{
			FVector Eye, Ray;
			const FVector2D Here = Pixel + FVector2D(i, 0);
			if (!Player().DeprojectScreenPositionToWorld(Here.X, Here.Y, Eye, Ray))
				continue;
			if (const TOptional<UImpactCloud::FReading> There = Cloud().At(Eye / 100, Ray); There && There->SideM < Nearest)
				Nearest = There->SideM, Best = Here;
		}
		if (Nearest < 1e30)
			Move(Best);
	});
	Wait(0.3);
	Check(TEXT("The pointer reads the value there"), [this, Cloud] {
		const TOptional<UImpactCloud::FReading> Found = Player().InsideUnderCursor();
		const impact::CloudFilm::Frame F = Scene().CloudNow();
		const std::optional<impact::CloudSample> Want = impact::sampleCloud(*Cloud().GetFilm(), Scene().SinceCloud(), 0, F.smokeMiddleM);
		if (!Found || !Want)
			return FString(TEXT("Nothing"));
		return Same(TEXT("Height"), Found->HeightM, F.smokeMiddleM, 0.02 * F.smokeMiddleM) + Same(TEXT("Beside the axis"), Found->SideM, 0, 0.02 * F.smokeMiddleM) + Same(TEXT("Upwards"), Found->Is.upMps, Want->upMps, 0.15 * Want->upMps) + True(TEXT("Fast"), Found->Is.upMps > 20);
	});
	Shot(TEXT("inside_pointer"));
	Do([this] { Rig().Orbit(70, 25); Rig().Snap(); });
	CheckInside(TEXT("From another side the cut faces the viewer again"), Inside::Rise);
	Shot(TEXT("inside_turned"));
	Click(TEXT("From your place"));
	Wait(0.5);
	Check(TEXT("From your place the cloud looks as it would"), [this, Cloud] { return True(TEXT("Whole"), !Cloud().IsOpen()) + True(TEXT("No button"), !Tagged(TEXT("Look inside"))); });
	Click(TEXT("Close up"));
	Wait(0.5);
	Check(TEXT("The close-up still has it open"), [Cloud] { return True(TEXT("Open"), Cloud().IsOpen()); });
	Click(TEXT("Inside nothing"));
	Check(TEXT("And closes it again"), [Cloud] { return True(TEXT("Whole"), !Cloud().IsOpen() && !Cloud().Chosen); });
	Click(Row(Inside::Heat));
	Watch(TEXT("pinatubo"));
	Click(TEXT("Close up"));
	Ready();
	At(3000);
	Check(TEXT("The next event starts with a whole cloud"), [Cloud] { return True(TEXT("Whole"), !Cloud().IsOpen()); });
	Check(TEXT("The one of a volcano has no brown gas"), [this, Row, Cloud] { return True(TEXT("No such row"), !Tagged(Row(Inside::Brown))) + True(TEXT("But heat"), Tagged(Row(Inside::Heat)).IsValid()); });
	Click(Row(Inside::Heat));
	CheckInside(TEXT("The column of a volcano"), Inside::Heat);
	Shot(TEXT("inside_volcano"));
	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
}

// Large asteroids throw their cloud out of the atmosphere. It is higher than satellites fly, falls back, and spreads out over a whole country.
void FImpactControls::PlanPlume()
{
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Shot(Name);
	};
	const auto Throw = [this](const TCHAR* Name, double DiameterM, double Density, double SpeedMps) {
		Do([this, DiameterM, Density, SpeedMps] {
			impact::Preset Large = impact::presets()[2];
			Large.scenario.diameterM = DiameterM, Large.scenario.densityKgM3 = Density, Large.scenario.speedMps = SpeedMps, Large.scenario.angleDeg = 45;
			Scene().LoadPreset(Large);
			Scene().LatitudeDeg = 41.88, Scene().LongitudeDeg = -87.63;
			Scene().SetHome({TEXT("Milwaukee"), 43.0389, -87.9065});
			Scene().bPlaying = false;
			Rig().Follow();
			Saved = FPlatformTime::Seconds();
		});
		Until(120, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); });
		Check(FString(Name) + TEXT(": its cloud is worked out"), [this] {
			UE_LOG(LogTemp, Display, TEXT("PLUME finished after %.0f s"), FPlatformTime::Seconds() - Saved);
			return True(TEXT("There"), Scene().GetCloud()->IsReady()) + True(TEXT("Shown to its end"), Scene().EndTime() >= 1200);
		});
	};
	Take(TEXT("asteroid"));
	Click(TEXT("Simulate"));
	Throw(TEXT("half a kilometre"), 500, 2700, 20000);
	for (const int32 Seconds : {1, 3, 6, 12, 25, 50, 100, 200, 400, 700, 1200})
		At(Seconds, *FString::Printf(TEXT("plume_500m_%04d"), Seconds));
	Do([this] { Scene().SetTime(200); });
	Check(TEXT("Out of the atmosphere after three minutes"), [this] { return True(TEXT("Higher than 300 km"), Scene().CloudNow().cloudTopM > 300e3); });
	Do([this] { Scene().SetTime(1200); });
	Check(TEXT("Back again after twenty"), [this] { return True(TEXT("The middle of the dust is lower than 150 km"), Scene().CloudNow().smokeMiddleM < 150e3) + True(TEXT("Wider than 800 km"), Scene().CloudNow().cloudRadiusM > 400e3); });
	Do([this] { Rig().ShowPlanet(); });
	for (const int32 Seconds : {10, 60, 200, 500, 1200})
		At(Seconds, *FString::Printf(TEXT("plume_500m_planet_%04d"), Seconds));
	Click(TEXT("From your place"));
	Wait(4); // for the houses
	for (const int32 Seconds : {5, 20, 60, 150, 300, 600, 1200})
		At(Seconds, *FString::Printf(TEXT("plume_500m_home_%04d"), Seconds));
	Do([this] { Rig().Follow(); });
	Throw(TEXT("piece of a comet"), 500, 500, 11100);
	for (const int32 Seconds : {2, 8, 25, 60, 200, 600})
		At(Seconds, *FString::Printf(TEXT("plume_comet_%04d"), Seconds));
	Throw(TEXT("two kilometres"), 2000, 2700, 20000);
	for (const int32 Seconds : {2, 6, 15, 40})
		At(Seconds, *FString::Printf(TEXT("plume_2km_%04d"), Seconds));
	Do([this] { Rig().ShowPlanet(); });
	for (const int32 Seconds : {40, 120, 400, 1200})
		At(Seconds, *FString::Printf(TEXT("plume_2km_planet_%04d"), Seconds));

	// One that bursts in the air leaves its heat along its way, and its cloud leans back that way.
	Watch(TEXT("tunguska"));
	Do([this] { Scene().bPlaying = false; Scene().SetHome({TEXT("Vanavara, Krasnoyarsk, Russia"), 60.34, 102.28}); });
	Click(TEXT("Close up"));
	Until(120, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); });
	for (const int32 Seconds : {0, 1, 3, 8, 20, 45, 100, 200, 400, 600})
		At(Seconds, *FString::Printf(TEXT("plume_tunguska_%04d"), Seconds));
	Do([this] { Scene().SetTime(200); });
	Check(TEXT("Tunguska: the middle of its cloud is high above the weather, back along the path"), [this] {
		const impact::CloudFilm::Frame Now = Scene().CloudNow();
		const FVector Low = Scene().CloudAxis(0, Now), High = Scene().CloudAxis(Now.smokeMiddleM, Now);
		UE_LOG(LogTemp, Display, TEXT("BURST middle %.0f km up, top %.0f km, %.0f km wide, foot at %.0f km, middle at %.0f km"), Now.smokeMiddleM / 1000, Now.cloudTopM / 1000, 2 * Now.cloudRadiusM / 1000, Low.X / 1000, High.X / 1000);
		return True(TEXT("Higher than 30 km"), Now.smokeMiddleM > 30e3) + True(TEXT("Leans back"), Scene().AsteroidAt(-1).X < Scene().AsteroidAt(0).X && High.X < Low.X);
	});
	Click(TEXT("From your place"));
	Wait(4);
	for (const int32 Seconds : {1, 10, 60, 200, 500})
		At(Seconds, *FString::Printf(TEXT("plume_tunguska_home_%04d"), Seconds));
	Watch(TEXT("chelyabinsk"));
	Check(TEXT("Chelyabinsk: no such cloud"), [this] { return True(TEXT("None"), !Scene().GetCloud()->IsReady() && Scene().CloudNow().cloudTopM <= 0); });
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

// Houses and trees around the observer, while different things happen to them.
// What somebody sees who stands in a town, among high houses and by the water.
void FImpactControls::PlanViews()
{
	using FFate = UImpactHouses::FFate;
	const auto Built = [this] {
		Do([this] { Rig().Snap(); });
		Wait(0.5);
		Until(60, [this] { return !Scene().GetHills()->IsLoading(); }); // the town stands on them
		Wait(0.5);
		Until(25, [this] { return !Scene().GetHouses()->IsWorking() && Scene().GetHouses()->IsShown(); });
	};
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.9);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	Do([this] { Scene().SetHome({TEXT("Paris"), 48.8534, 2.3488}); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("48.87, 2.39"));
	Enter(TEXT("Yield"), TEXT("100 kt"));
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	Built();
	At(-1, TEXT("views_paris_1"));
	Check(TEXT("From above the roofs"), [this] { const FVector Eye = Scene().GetHouses()->Lookout(); return True(*FString::Printf(TEXT("%.0f m away and %.0f m up"), FVector2D(Eye).Size(), Eye.Z), Eye.Z >= 30 && Eye.Z < 260 && FVector2D(Eye).Size() < 320); });
	At(1, TEXT("views_paris_2"));
	Check(TEXT("The blast breaks windows"), [this] { const FFate F = Scene().HousesAtHome(); return True(*FString::Printf(TEXT("%.2f"), F.Broken), F.Broken > 0.5); });
	for (const double T : {15.0, 40.0, 300.0, 1800.0, 7200.0})
		At(T, *FString::Printf(TEXT("views_paris_%05.0f"), T));
	Check(TEXT("Houses burn, and their smoke is there"), [this] { const FFate F = Scene().HousesAtHome(); return True(*FString::Printf(TEXT("%.2f burn"), F.Ablaze), F.Ablaze > 0.02 || F.Burnt < 0.02); });
	Do([this] { Scene().SetHome({TEXT("Belleville"), 48.877, 2.37}); });
	Built();
	for (const double T : {-1.0, 8.0, 60.0, 600.0, 7200.0})
		At(T, *FString::Printf(TEXT("views_near_%05.0f"), T));
	Check(TEXT("Nearer by they do burn"), [this] { return True(TEXT("Fire"), Scene().HousesAtHome().Ablaze > 0.3); });

	// High houses all around.
	Do([this] { Scene().SetHome({TEXT("Milwaukee"), 43.0389, -87.9065}); });
	Take(TEXT("asteroid"));
	Enter(TEXT("Impact"), TEXT("chicago"));
	Enter(TEXT("Diameter"), TEXT("500 m"));
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	Built();
	for (const double T : {-1.0, 3.0, 60.0, 400.0})
		At(T, *FString::Printf(TEXT("views_milwaukee_%05.0f"), T));
	Do([this] {
		const impact::CloudFilm* Film = Scene().GetCloud()->GetFilm();
		const impact::CloudFilm::Frame Now = Film ? Film->between(Film->frameAt(Scene().SinceCloud())) : impact::CloudFilm::Frame();
		UE_LOG(LogTemp, Display, TEXT("After %.0f s, seen from %.0f km: fog out to %.0f km, cloud out to %.0f km and up to %.0f km"), Scene().GetTime(), Scene().ObserverM / 1000, Now.fogRadiusM / 1000, Now.cloudRadiusM / 1000, Now.cloudTopM / 1000);
	});
	Click(TEXT("Close up"));
	for (const double T : {2.0, 6.0, 12.0, 40.0, 90.0})
		At(T, *FString::Printf(TEXT("views_curtain_%05.0f"), T));

	// By the water no tree stands in it.
	Do([this] { Scene().SetHome({TEXT("Bayonne"), 40.6687, -74.1143}); });
	Built();
	At(-1, TEXT("views_bayonne"));

	// The most filmed one of all.
	Watch(TEXT("chelyabinsk"));
	Do([this] { Scene().SetHome({TEXT("Chelyabinsk"), 55.154, 61.4291}); });
	Wait(1);
	Click(TEXT("Close up"));
	for (const double T : {-3.0, -1.0, 0.0, 1.0, 4.0, 15.0, 60.0, 240.0})
		At(T, *FString::Printf(TEXT("views_meteor_%+04.0f"), T));
	Click(TEXT("From your place"));
	Built();
	for (const double T : {-3.0, -1.0, 0.0, 1.0, 4.0, 15.0, 60.0, 240.0})
		At(T, *FString::Printf(TEXT("views_meteor_below_%+04.0f"), T));
	Check(TEXT("It lights up the town like several suns"), [this] { Scene().SetTime(0); const double Suns = Scene().HousesAtHome().Suns; return True(*FString::Printf(TEXT("%.1f suns"), Suns), Suns > 3 && Suns < 60); });
	Watch(TEXT("tunguska"));
	Click(TEXT("Close up"));
	for (const double T : {0.0, 2.0, 30.0})
	{
		At(T, *FString::Printf(TEXT("views_tunguska_%+04.0f"), T));
		Check(TEXT("The burst is in the picture"), [this] {
			const FVector Eye = Rig().GetActorLocation() / 100, Burst(Scene().AsteroidAt(0).X, 0, Scene().Sim().summary().burstAltitudeM), Seen = Rig().GetActorTransform().InverseTransformVectorNoScale(Burst - Eye);
			return True(*FString::Printf(TEXT("%.1f km ahead, %.1f to the right, %.1f up, eye at %.1f %.1f %.1f km, %.1f km asked for"), Seen.X / 1000, Seen.Y / 1000, Seen.Z / 1000, Eye.X / 1000, Eye.Y / 1000, Eye.Z / 1000, Scene().SuggestedDistance() / 1000), Seen.X > 0 && FMath::Abs(Seen.Y / Seen.X) < 0.3 && FMath::Abs(Seen.Z / Seen.X) < 0.3);
		});
	}
}

// Events in which people died.
void FImpactControls::PlanReal()
{
	Do([this] { Scene().SetHome({TEXT("Paris"), 48.8534, 2.3488}); });
	for (const TCHAR* Which : {TEXT("hiroshima"), TEXT("tohoku2011"), TEXT("nepal2015")})
	{
		Watch(Which);
		Check(FString::Printf(TEXT("\"%s\" begins with what really happened"), Which), [this] { return True(TEXT("In reality"), Mode.Panel->GetScreen() == EScreen::Results && Mode.Panel->GetPage() == EPage::Real); });
		Shot(FString::Printf(TEXT("real_%s"), Which));
	}
	Watch(TEXT("hiroshima"));
	Do([this] { Scene().StopWorking(); });
	Wait(0.5);
	Watch(TEXT("tohoku2011"));
	Until(60, [this] { return Scene().GetProgress().Tasks().IsEmpty(); });
	Check(TEXT("Stopping one early says nothing about the next"), [this] { return True(TEXT("Whole"), !Scene().WasCut()); });
	Do([this] { Scene().SetHome({TEXT("Ishinomaki"), 38.4344, 141.303}); });
	Click(TEXT("Your place"));
	Wait(0.5);
	Shot(TEXT("real_ishinomaki"));
	Check(TEXT("The tsunami comes first there"), [this] { return CutOff(); });
	Click(TEXT("Damage"));
	Shot(TEXT("real_ishinomaki_damage"));
	Watch(TEXT("hiroshima"));
	Take(TEXT("asteroid"));
	Check(TEXT("An asteroid does not go to where a real bomb fell"), [this] { return True(TEXT("Elsewhere"), FMath::Abs(Scene().LatitudeDeg - 34.3946) + FMath::Abs(Scene().LongitudeDeg - 132.4548) > 1); });
	Watch(TEXT("hiroshima"));
	Take(TEXT("weapon"));
	Check(TEXT("One's own bomb is not the real one either"), [this] {
		const FImpactAttack::FPlan& Plan = Scene().Attack().Plan();
		return True(TEXT("At the best height"), Plan.bBestHeight) + Same(TEXT("Yield"), Plan.Weapon.yieldKt, FImpactAttack::FPlan().Weapon.yieldKt);
	});
	Watch(TEXT("sundial"));
	Watch(TEXT("carrington"));
	Take(TEXT("weapon"));
	Check(TEXT("Nor after something else was watched"), [this] {
		const FImpactAttack::FPlan& Plan = Scene().Attack().Plan();
		return True(TEXT("At the best height"), Plan.bBestHeight) + Same(TEXT("Yield"), Plan.Weapon.yieldKt, FImpactAttack::FPlan().Weapon.yieldKt);
	});
	Check(TEXT("Nor does a bomb of one's own"), [this] { return True(TEXT("Elsewhere"), FMath::Abs(Scene().LatitudeDeg - 34.3946) + FMath::Abs(Scene().LongitudeDeg - 132.4548) > 1); });
}

void FImpactControls::PlanHomes()
{
	using FFate = UImpactHouses::FFate;
	const auto Built = [this] {
		Do([this] { Rig().Snap(); });
		Wait(0.5);
		Until(60, [this] { return !Scene().GetHills()->IsLoading(); }); // the town stands on them
		Wait(0.5);
		Until(20, [this] { return !Scene().GetHouses()->IsWorking(); });
	};
	const auto At = [this](TFunction<double()> Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds()); Rig().Snap(); });
		Wait(0.7);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	const auto Blast = [this] { return Scene().GetTime() - Scene().HousesAtHome().Seconds; }; // when it gets there
	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("45.76, 4.85"));
	Enter(TEXT("Yield"), TEXT("0.3 Mt"));
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	Built();
	At([] { return -1.0; }, TEXT("homes_1_before"));
	Check(TEXT("The real town around the observer"), [this] { return True(*FString::Printf(TEXT("%d houses"), Scene().GetHouses()->Houses()), Scene().GetHouses()->Houses() > 1500 && Scene().GetHouses()->IsShown()) + True(TEXT("From the street map"), Scene().GetHouses()->IsReal()); });
	Until(120, [this] { return Scene().GetCloud()->IsReady(); });
	At([] { return 0.3; }, TEXT("homes_2_flash"));
	Check(TEXT("The fireball lights them"), [this] { const FFate F = Scene().HousesAtHome(); return True(TEXT("Light"), F.Suns > 2) + True(TEXT("Still standing"), F.Seconds < 0); });
	At([Blast] { return Blast() + 1; }, TEXT("homes_3_blast"));
	At([Blast] { return Blast() + 6; }, TEXT("homes_4_down"));
	Check(TEXT("Many fall"), [this] { const FFate F = Scene().HousesAtHome(); return True(*FString::Printf(TEXT("%.2f of the houses, %.2f of the trees"), F.Down, F.Felled), F.Down > 0.5 && F.Down < 1 && F.Felled > 0.5); });
	At([] { return 180.0; }, TEXT("homes_5_after"));
	Click(TEXT("What to show"));
	Click(TEXT("Show houses"));
	Check(TEXT("They can be switched off"), [this] { return True(TEXT("Gone"), !Scene().GetHouses()->IsShown()); });
	Click(TEXT("Show houses"));
	Click(TEXT("What to show"));

	// Without the internet, a town like it is invented.
	Do([this] { Scene().ShowSatellite(false); });
	Wait(0.3);
	Built();
	At([] { return -1.0; }, TEXT("homes_5_invented"));
	Check(TEXT("An invented town without the map"), [this] { return True(*FString::Printf(TEXT("%d houses"), Scene().GetHouses()->Houses()), Scene().GetHouses()->Houses() > 1500 && Scene().GetHouses()->IsShown()) + True(TEXT("Not real"), !Scene().GetHouses()->IsReal()); });
	At([] { return 60.0; }, TEXT("homes_5_invented_down"));
	Do([this] { Scene().ShowSatellite(true); });

	// The same town in an earthquake.
	Take(TEXT("quake"));
	Enter(TEXT("Impact"), TEXT("45.76, 4.85"));
	Enter(TEXT("Magnitude"), TEXT("7"));
	Until(30, [this] { return Scene().Tremor().Reach() && Scene().GetProgress().Tasks().IsEmpty(); });
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	Built();
	At([this] { return Scene().QuakeAtHome().strongSeconds - 1; }, TEXT("homes_6_quake"));
	At([this] { return Scene().QuakeAtHome().endSeconds + 5; }, TEXT("homes_7_quake_over"));
	Check(TEXT("Shaking brings some down"), [this] { const FFate F = Scene().HousesAtHome(); return True(*FString::Printf(TEXT("%.3f of the houses, %.3f of the trees"), F.Down, F.Felled), F.Down > 0.001 && F.Down < 0.9 && F.Felled <= 0); });

	// Trees in the taiga, under the blast of 1908.
	Do([this] { Scene().SetHome({TEXT("Taiga"), 60.79, 101.9}); });
	Watch(TEXT("tunguska"));
	Click(TEXT("From your place"));
	Built();
	Until(25, [this] { return Scene().GetHouses()->IsShown(); });
	At([] { return -0.5; }, TEXT("homes_8_taiga"));
	Check(TEXT("Nobody lives there, but there are trees"), [this] { return True(TEXT("No houses"), Scene().GetHouses()->Houses() < 20) + True(TEXT("Shown"), Scene().GetHouses()->IsShown()); });
	At([Blast] { return Blast() + 8; }, TEXT("homes_9_felled"));
	Check(TEXT("The trees fall away from it"), [this] { const FFate F = Scene().HousesAtHome(); return True(*FString::Printf(TEXT("%.2f of the trees"), F.Felled), F.Felled > 0.1) + True(TEXT("Away"), FVector::DotProduct(F.Way, FVector::VectorPlaneProject(FVector::UpVector, Scene().ObserverOut())) < 0); });

	// A city at night, before and while a storm from the Sun is at its height.
	Do([this] { Scene().SetHome({TEXT("Quebec, Canada"), 46.8123, -71.2145}); });
	Watch(TEXT("quebec1989"));
	Click(TEXT("From your place"));
	Built();
	At([this] { return Scene().SolarAtHome().seenBest - 86400; }, TEXT("homes_a_night")); // the night before
	Check(TEXT("Lights in the windows at night"), [this] { return True(TEXT("Real"), Scene().GetHouses()->IsReal()) + True(TEXT("Lit"), Scene().HousesAtHome().Lit > 0.3); });
	At([this] { return Scene().SolarAtHome().seenBest; }, TEXT("homes_b_blackout"));
	Check(TEXT("They go out in Quebec"), [this] { return Same(TEXT("Lit"), Scene().HousesAtHome().Lit, 0); });
	Do([this] { Scene().SetHome({TEXT("Vienne, France"), 45.525, 4.874}); });
}

// What the observer's place hears, and when. The checks run without loudspeakers, so this looks at what they are asked to play.
// What a screen reader such as VoiceOver gets, and what it can do.
void FImpactControls::PlanSpoken()
{
#if WITH_ACCESSIBILITY
	using ImpactText::Say;
	const auto Heard = [this](const FString& Tag) { return FSlateAccessibleWidgetCache::GetAccessibleWidget(Tagged(Tag).ToSharedRef()); };
	const auto Named = [Heard](const FString& Tag, const FString& Name) { return True(*FString::Printf(TEXT("%s is called %s"), *Tag, *Heard(Tag)->GetWidgetName()), Heard(Tag)->GetWidgetName().StartsWith(Name)); };
	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
	Wait(0.5);
	Check(TEXT("Each way to begin says what it is"), [this, Named] { return Named(TEXT("Start asteroid"), Say(TEXT("An asteroid or comet"))) + CutOff(); });
	Do([Heard] { Heard(TEXT("Start asteroid"))->AsActivatable()->Activate(); });
	Wait(0.5);
	Check(TEXT("A screen reader can press a button"), [this] { return True(TEXT("Settings"), Mode.Panel->GetScreen() == EScreen::Setup); });
	Check(TEXT("A slider has its name and reads out its value"), [this, Named, Heard] {
		const FVariant Reads = Heard(TEXT("Diameter"))->AsProperty()->GetValueAsVariant();
		return Named(TEXT("Diameter"), Say(TEXT("Size"))) + True(TEXT("With its unit"), Reads.GetType() == EVariantTypes::String && Reads.GetValue<FString>().EndsWith(TEXT("m"))) + CutOff();
	});
	const TSharedRef<double> Was = MakeShared<double>(0);
	Do([this, Heard, Was] {
		*Was = Now().diameterM;
		IAccessibleProperty& Slider = *Heard(TEXT("Diameter"))->AsProperty();
		Slider.SetValue(FString::SanitizeFloat(FCString::Atof(*Slider.GetValue()) + Slider.GetStepSize()));
	});
	Wait(0.5);
	Check(TEXT("One step further makes it larger"), [this, Was] { return True(TEXT("Larger, by less than twice"), Now().diameterM > 1.2 * *Was && Now().diameterM < 2.5 * *Was); });
	Check(TEXT("It hears which material is chosen"), [Heard] {
		const auto On = [Heard](const TCHAR* Tag) { return Heard(Tag)->AsActivatable()->IsCheckable() && Heard(Tag)->AsActivatable()->GetCheckedState(); };
		return True(TEXT("Stone"), On(TEXT("Stone"))) + True(TEXT("Not iron"), !On(TEXT("Iron")));
	});
	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
	Watch(TEXT("tunguska"));
	Until(60, [this] { return Tagged(TEXT("Play")).IsValid(); });
	Check(TEXT("The round button and the timeline have names"), [Named, Heard] {
		return Named(TEXT("Play"), Heard(TEXT("Play"))->GetWidgetName() == Say(TEXT("Pause")) ? Say(TEXT("Pause")) : Say(TEXT("Play"))) + Named(TEXT("Timeline"), Say(TEXT("Timeline")))
			+ True(TEXT("The time is read out"), !Heard(TEXT("Timeline"))->AsProperty()->GetValueAsVariant().GetValue<FString>().IsEmpty());
	});
	Check(TEXT("Everything on the results can be read out"), [this] { return CutOff(); });
#endif
}

void FImpactControls::PlanSound()
{
	const auto Ears = [this]() -> const UImpactEars& { return *Scene().GetEars(); };
	const TSharedRef<int32> Counted = MakeShared<int32>(0);
	const auto PlayFrom = [this, Ears, Counted](TFunction<double()> Seconds, double Rate) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds()); });
		Wait(0.3);
		Do([this, Ears, Counted, Rate] { *Counted = Ears().Banged; Scene().bAutoRate = false; Scene().Rate = Rate; Scene().bPlaying = true; });
	};
	const auto Blast = [this] { return Scene().GetTime() - Scene().HousesAtHome().Seconds; };
	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
	Click(TEXT("Picture"));
	Check(TEXT("Sound is on from the start"), [] { return True(TEXT("On"), UImpactEars::IsWanted()); });
	Reveal([this] { return Tagged(TEXT("Play sound")); });
	Shot(TEXT("sound_1_settings"));
	Click(TEXT("Picture back"));

	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("45.76, 4.85"));
	Enter(TEXT("Yield"), TEXT("0.3 Mt"));
	Click(TEXT("Simulate"));
	Check(TEXT("Nothing to hear from above"), [this, Ears] { return True(TEXT("Silent"), !Ears().IsListening()); });
	Click(TEXT("From your place"));
	PlayFrom([Blast] { return Blast() - 1.5; }, 1);
	Wait(0.7);
	Check(TEXT("Only the wind before the blast gets there"), [this, Ears, Counted] { return True(TEXT("Listening"), Ears().IsListening()) + Same(TEXT("Bangs"), Ears().Banged - *Counted, 0) + Same(TEXT("Wind"), Ears().Now.windMps, 4); });
	Wait(1.5);
	Check(TEXT("One bang when it does, as strong as the page says"), [this, Ears, Counted] {
		return Same(TEXT("Bangs"), Ears().Banged - *Counted, 1) + Same(TEXT("Pressure"), Ears().LoudestPa, Scene().Attack().Strike().at(45.757, 4.79).blast.overpressurePa, 0.01);
	});
	Check(TEXT("The view sways"), [this] { return True(*FString::Printf(TEXT("%.2f degrees"), FMath::RadiansToDegrees(Scene().JoltAtHome().GetAngle())), !Scene().JoltAtHome().IsIdentity(1e-5)); });
	Do([this, Counted, Ears] { *Counted = Ears().Banged; Scene().SetTime(0.5); });
	Wait(0.3);
	Do([this, Blast] { Scene().SetTime(Blast() + 30); });
	Wait(0.3);
	Check(TEXT("Whoever skips it does not hear it"), [Ears, Counted] { return Same(TEXT("Bangs"), Ears().Banged - *Counted, 0); });
	Do([this] { Scene().bPlaying = false; });
	Wait(0.3);
	Check(TEXT("Silence while time stands still"), [Ears] { return True(TEXT("Silent"), !Ears().IsListening()); });
	PlayFrom([Blast] { return Blast() - 5; }, 1);
	Wait(0.3);
	Click(TEXT("What to show"));
	Click(TEXT("Show sound"));
	Wait(0.3);
	Check(TEXT("It can be switched off"), [Ears] { return True(TEXT("Silent"), !Ears().IsListening()); });
	Shot(TEXT("sound_2_switch"));
	Click(TEXT("Show sound"));
	Wait(0.3);
	Check(TEXT("And on again"), [Ears] { return True(TEXT("Listening"), Ears().IsListening()); });
	Click(TEXT("What to show"));

	// The path of a meteor thunders for the better part of a minute.
	Do([this] { Scene().SetHome({TEXT("Chelyabinsk"), 55.16, 61.4}); });
	Watch(TEXT("chelyabinsk"));
	Until(240, [this] { return Scene().GetProgress().Tasks().IsEmpty(); }); // the blast in 3D, which changes when each piece is heard
	Click(TEXT("From your place"));
	PlayFrom([this] { return 60.0; }, 30);
	Until(60, [this] { return Scene().GetTime() > 230 || Scene().GetTime() >= Scene().EndTime(); });
	Check(TEXT("A meteor thunders, once for each piece of its path"), [this, Ears, Counted] {
		int32 Due = 0;
		for (const impact::Arrival& One : Scene().HeardAtHome())
			Due += One.seconds > 60 && One.seconds <= Scene().GetTime();
		return Same(TEXT("Bangs"), Ears().Banged - *Counted, Due) + True(*FString::Printf(TEXT("%d pieces"), Due), Due >= 10);
	});

	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Take(TEXT("quake"));
	Enter(TEXT("Impact"), TEXT("45.76, 4.85"));
	Enter(TEXT("Magnitude"), TEXT("7"));
	Until(30, [this] { return Scene().Tremor().Reach() && Scene().GetProgress().Tasks().IsEmpty(); });
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	PlayFrom([this] { return Scene().QuakeAtHome().strongSeconds + 2; }, 1);
	Wait(0.6);
	Check(TEXT("An earthquake rumbles and rattles"), [Ears] { return True(TEXT("Rumbles"), Ears().Now.groundMps > 0.05) + True(TEXT("Rattles"), Ears().Now.rattle > 0.3); });
	PlayFrom([this] { return Scene().QuakeAtHome().endSeconds + 60; }, 1);
	Wait(0.6);
	Check(TEXT("And then it is quiet again"), [Ears] { return True(TEXT("Still"), Ears().Now.groundMps < 1e-3); });
	Do([this] { Scene().bPlaying = false; Scene().SetHome({TEXT("Vienne, France"), 45.525, 4.874}); });
}

// The time of day and the clouds over the observer's place.
void FImpactControls::PlanSky()
{
	using ECover = FImpactSky::ECover;
	const auto Built = [this] {
		Do([this] { Rig().Snap(); });
		Wait(0.5);
		Until(60, [this] { return !Scene().GetHills()->IsLoading(); }); // the town stands on them
		Wait(0.5);
		Until(25, [this] { return !Scene().GetHouses()->IsWorking() && Scene().GetHouses()->IsShown(); });
	};
	const auto At = [this](double Seconds, double Hour, ECover Cover, const TCHAR* Name) {
		Do([this, Seconds, Hour, Cover] {
			Scene().bPlaying = false;
			Scene().SetTime(Seconds);
			if (Hour >= 0)
				Scene().SetHour(Hour);
			Scene().SetCover(Cover);
			Rig().Snap();
		});
		Wait(1.2);
		Shot(Name);
	};
	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("45.76, 4.95"));
	Enter(TEXT("Yield"), TEXT("0.3 Mt"));
	Until(5, [this] { return Tagged(TEXT("Sky there")).IsValid(); });
	Wait(2); // the number of dead comes in below the settings and takes some of their room
	Reveal([this] { return Tagged(TEXT("Sky there")); });
	Click(TEXT("Sky there"));
	Wait(0.3);
	Reveal([this] { return Tagged(TEXT("Hour value")); });
	Enter(TEXT("Hour"), TEXT("9:30 pm"));
	Check(TEXT("The time of day can be typed"), [this] { return Same(TEXT("Hour"), Scene().GetHour(), 21.5, 1e-6); });
	Enter(TEXT("Hour"), TEXT("25:10"));
	Check(TEXT("But not a wrong one"), [this] { return Same(TEXT("Hour"), Scene().GetHour(), 21.5, 1e-6) + True(TEXT("Says so"), !ErrorShown(TEXT("Hour")).IsEmpty()); });
	Enter(TEXT("Hour"), TEXT("14"));
	Click(TEXT("Some"));
	Check(TEXT("And the clouds chosen"), [this] { return True(TEXT("Some"), Scene().GetCover() == ECover::Some) + Same(TEXT("Hour"), Scene().GetHour(), 14, 1e-6); });
	Wait(0.3);
	Shot(TEXT("sky_settings"));
	Click(TEXT("Simulate"));
	Click(TEXT("From your place"));
	Built();
	Until(120, [this] { return Scene().GetCloud()->IsReady(); });
	At(-1, 14, ECover::Clear, TEXT("sky_day_clear"));
	CheckLit(TEXT("By day it is light"));
	At(-1, 14, ECover::Some, TEXT("sky_day_some"));
	At(-1, 14, ECover::Overcast, TEXT("sky_day_grey"));
	CheckLit(TEXT("Under grey clouds too"));
	At(-1, 18.1, ECover::Some, TEXT("sky_dusk_some"));
	At(-1, 18.6, ECover::Clear, TEXT("sky_dusk_clear"));
	At(-1, 0, ECover::Clear, TEXT("sky_night_clear"));
	Check(TEXT("At night the windows are lit"), [this] { return True(TEXT("Night"), Scene().DaytimeAtHome().Night > 0.99) + True(TEXT("Lit"), Scene().HousesAtHome().Lit > 0.4); });
	At(-1, 0, ECover::Some, TEXT("sky_night_some"));
	At(-1, 0, ECover::Overcast, TEXT("sky_night_grey"));
	for (const double T : {0.5, 6.0, 90.0})
	{
		At(T, 0, ECover::Clear, *FString::Printf(TEXT("sky_bomb_night_%04.1f"), T));
		At(T, 14, ECover::Some, *FString::Printf(TEXT("sky_bomb_some_%04.1f"), T));
		At(T, 14, ECover::Overcast, *FString::Printf(TEXT("sky_bomb_grey_%04.1f"), T));
	}
	Enter(TEXT("Hour there"), TEXT("6:30"));
	Check(TEXT("Beside the view as well"), [this] { return Same(TEXT("Hour"), Scene().GetHour(), 6.5, 1e-6); });

	// What really happened has its own time of day.
	Do([this] { Scene().SetHome({TEXT("Chelyabinsk"), 55.154, 61.4291}); });
	Watch(TEXT("chelyabinsk"));
	Click(TEXT("From your place"));
	Built();
	Check(TEXT("The Sun had just risen over Chelyabinsk"), [this] { Scene().SetTime(0); const double High = Scene().DaytimeAtHome().SunHighDeg; return True(*FString::Printf(TEXT("%.1f degrees at %s"), High, *FImpactSky::WriteHour(Scene().GetHour())), High > -1 && High < 4); });
	for (const double T : {-2.0, 0.0, 60.0})
		At(T, -1, ECover::Clear, *FString::Printf(TEXT("sky_chelyabinsk_%+03.0f"), T));
	Enter(TEXT("Hour there"), TEXT("23:00"));
	At(0, -1, ECover::Clear, TEXT("sky_chelyabinsk_night"));
	Click(TEXT("Real hour there"));
	Check(TEXT("Back to how it was"), [this] { return Same(TEXT("Hour"), Scene().GetHour(), *Scene().RealHour(), 1e-6); });

	// An asteroid far away, of which one sees the sky glow.
	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Watch(TEXT("chicxulub"));
	Click(TEXT("From your place"));
	Built();
	At(-1, 14, ECover::Clear, TEXT("sky_far_before"));
	CheckLit(TEXT("Light at home, whatever the time at the impact"));
	Until(150, [this] { return Scene().GetFluid()->Progress().finished; });
	for (const double T : {1800.0, 2100.0, 2500.0, 5400.0})
	{
		At(T, 14, ECover::Clear, *FString::Printf(TEXT("sky_far_day_%05.0f"), T));
		At(T, 0, ECover::Clear, *FString::Printf(TEXT("sky_far_night_%05.0f"), T));
	}

	// After a giant asteroid the ground is laid out in very wide pieces. The next event has to lay it anew, or the town hangs in the air.
	Watch(TEXT("giant"));
	Click(TEXT("From your place"));
	Wait(1);
	Watch(TEXT("carrington"));
	Click(TEXT("From your place"));
	Built();
	Check(TEXT("The town stands on the ground"), [this] { return Same(TEXT("Metres above it"), Scene().HomeSunkM(), 0, 0.01); });
	At(40000, -1, ECover::Clear, TEXT("sky_carrington_a"));
	At(70000, -1, ECover::Clear, TEXT("sky_carrington_b"));
	At(100000, -1, ECover::Clear, TEXT("sky_carrington_c"));
	Do([this] { Scene().SetHour(14); Scene().SetHome({TEXT("Vienne, France"), 45.525, 4.874}); });
}

// One nuclear explosion, then several, from the settings to the results.
// The bombs of more than 100 megatons that nobody ever built.
void FImpactControls::PlanGiants()
{
	const auto Attack = [this]() -> const FImpactAttack& { return Scene().Attack(); };
	const auto Weapon = [this]() -> const impact::NuclearScenario& { return Scene().Attack().Plan().Weapon; };
	const auto Settled = [this] {
		Until(60, [this] { return Scene().Attack().IsReachCurrent(); });
		Do([this] { Rig().Snap(); });
		Wait(1);
	};
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Shot(Name);
	};
	const auto Says = [this](const TCHAR* Words) {
		return Find([Words](SWidget& Widget) { return Widget.GetType() == TEXT("STextBlock") && static_cast<STextBlock&>(Widget).GetText().ToString().Contains(Words); }).IsValid();
	};
	Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("paris"));
	Enter(TEXT("Yield"), TEXT("100 Mt"));
	Check(TEXT("100 megatons were possible"), [this, Says] { return True(TEXT("No warning"), !Says(TEXT("Nothing this large was ever built"))) + True(TEXT("No choice between blast and heat"), !Text(TEXT("For its heat")).IsValid()); });
	Enter(TEXT("Yield"), TEXT("2000 Mt"));
	Check(TEXT("2,000 megatons were not"), [Says, Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 2e6) + True(TEXT("It says so"), Says(TEXT("Nothing this large was ever built"))); });
	Settled();
	Shot(TEXT("giant_1_blast"));
	Click(TEXT("For its heat"));
	Check(TEXT("Its heat reaches furthest from high up"), [Weapon] { return Same(TEXT("Height"), Weapon().burstHeightM, std::round(impact::furthestBurnsBurstHeight(2e6)), 5) + True(TEXT("Far above any weather"), Weapon().burstHeightM > 25000); });
	Settled();
	Shot(TEXT("giant_2_heat"));
	Enter(TEXT("Yield"), TEXT("50 Mt"));
	Check(TEXT("A smaller one goes back down"), [Weapon] { return True(TEXT("Below 12 km"), Weapon().burstHeightM <= impact::kNuclearMaxBurstM); });
	Enter(TEXT("Yield"), TEXT("10000 Mt"));
	Click(TEXT("On the ground"));
	Check(TEXT("On the ground, but without a map of the fallout"), [Weapon, Attack] { return Same(TEXT("Height"), Weapon().burstHeightM, 0) + True(TEXT("No map"), !Attack().HasFallout()) + True(TEXT("Dust everywhere"), Attack().Bomb().summary().spreadsFallout); });
	Settled();
	Shot(TEXT("giant_3_ground"));
	Click(TEXT("More"));
	Enter(TEXT("Height of a giant"), TEXT("30 km"));
	Check(TEXT("Any height up to 45 km"), [Weapon] { return Same(TEXT("Height"), Weapon().burstHeightM, 30000); });
	Reveal([this] { return Tagged(TEXT("Height of a giant")); });
	Shot(TEXT("giant_4_more"));
	Click(TEXT("More"));

	Do([this] { Scene().SetHome({TEXT("Las Vegas, Nevada, United States"), 36.175, -115.137}); });
	Watch(TEXT("gnomon"));
	Until(200, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); });
	Check(TEXT("Gnomon: its cloud leaves the atmosphere"), [this] { return True(TEXT("Ready"), Scene().GetCloud()->IsReady()) + True(TEXT("The chart says so"), Scene().Attack().Bomb().summary().cloudLeaves); });
	for (const int32 Seconds : {1, 6, 20, 50, 100, 200, 600, 1100})
		At(Seconds, *FString::Printf(TEXT("gnomon_%04d"), Seconds));
	Check(TEXT("After 200 s it is higher than 150 km"), [this] { Scene().SetTime(200); return True(TEXT("High"), Scene().CloudNow().cloudTopM > 150e3); });
	Click(TEXT("From your place"));
	for (const int32 Seconds : {1, 8, 60, 200})
		At(Seconds, *FString::Printf(TEXT("gnomon_from_vegas_%04d"), Seconds));
	Click(TEXT("Map"));
	Settled();
	Shot(TEXT("gnomon_map"));
	Click(TEXT("Damage"));
	Check(TEXT("The page says how high the cloud gets"), [this, Says] { return True(TEXT("Out of the atmosphere"), Says(TEXT("out of the atmosphere"))) + CutOff(); });
	Shot(TEXT("gnomon_damage"));
	Click(TEXT("In reality"));
	Check(TEXT("And where the plan comes from"), [this, Says] { return True(TEXT("The plan"), Says(TEXT("Edward Teller"))) + CutOff(); });
	Shot(TEXT("gnomon_real"));

	Do([this] { Scene().SetHome({TEXT("Los Angeles, California, United States"), 34.052, -118.244}); });
	Watch(TEXT("sundial"));
	Until(200, [this] { return Scene().GetCloud()->IsReady() && !Scene().GetCloud()->IsWorking(); });
	for (const int32 Seconds : {0, 1, 2, 4, 7, 12, 20, 40, 120, 600})
		At(FMath::Max(0.1, static_cast<double>(Seconds)), *FString::Printf(TEXT("sundial_%04d"), Seconds));
	Check(TEXT("Sundial: the air glows out to 100 km"), [this] { Scene().SetTime(6); const impact::CloudFilm::Frame Now = Scene().CloudNow(); return True(TEXT("Glows"), Now.thinK > 1500) + True(TEXT("Far"), Now.smokeRadiusM > 100e3); });
	Click(TEXT("From your place"));
	for (const int32 Seconds : {1, 3, 8, 15, 40, 300})
		At(Seconds, *FString::Printf(TEXT("sundial_from_la_%04d"), Seconds));
	Click(TEXT("Map"));
	Settled();
	Shot(TEXT("sundial_map"));
	Click(TEXT("Your place"));
	Check(TEXT("Los Angeles burns"), [this] { return True(TEXT("Heat"), Scene().Attack().Bomb().effectsAt(Scene().ObserverM).heat.exposureJm2 > 4e5) + CutOff(); });
	Shot(TEXT("sundial_you"));
	Click(TEXT("In reality"));
	Shot(TEXT("sundial_real"));
	Do([this] { Scene().SetHome({}); });
}

void FImpactControls::PlanNuclear()
{
	using ESetup = AImpactScene::ESetup;
	const auto Attack = [this]() -> const FImpactAttack& { return Scene().Attack(); };
	const auto Weapon = [this]() -> const impact::NuclearScenario& { return Scene().Attack().Plan().Weapon; };
	const auto Counted = [this] { return Scene().Attack().IsReachCurrent(); };
	const auto Settled = [this, Counted] {
		Until(30, Counted);
		Do([this] { Rig().Snap(); });
		Wait(1);
	};
	Take(TEXT("weapon"));
	Check(TEXT("A weapon, on the map"), [this] {
		return True(TEXT("Nuclear"), Scene().IsNuclear()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("Map"), Rig().IsMap()) + True(TEXT("Ready to be clicked"), Scene().bPlacing) + True(TEXT("No asteroid fluid"), !Scene().IsFluid());
	});
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("vienne"));
	Check(TEXT("Over one town, seen from another"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 45.75, 0.1) + Same(TEXT("Burst"), Scene().Attack().Burst().latitudeDeg, Scene().LatitudeDeg) + True(TEXT("Observer near"), Scene().ObserverM < 60000); });
	Settled();
	Shot(TEXT("weapon_1"));
	Click(TEXT("Weapons"));
	Click(TEXT("us90"));
	Check(TEXT("A weapon to choose from"), [this, Weapon, Attack] { return Same(TEXT("Yield"), Weapon().yieldKt, 90) + True(TEXT("In the air"), Weapon().burstHeightM > 500 && !Attack().HasFallout()); });
	Shot(TEXT("weapon_2_in_service"));
	Click(TEXT("Weapons"));
	Enter(TEXT("Yield"), TEXT("0.3 Mt"));
	Check(TEXT("Or any yield"), [Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 300) + Same(TEXT("Best height"), Weapon().burstHeightM, std::round(impact::furthestReachBurstHeight(300)), 5); });
	Enter(TEXT("Yield"), TEXT("50000 Mt"));
	Check(TEXT("Beyond the model is refused"), [this, Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 300) + True(TEXT("Explains why"), !ErrorShown(TEXT("Yield")).IsEmpty()); });
	Click(TEXT("On the ground"));
	Check(TEXT("On the ground there is fallout"), [Weapon, Attack] { return Same(TEXT("Height"), Weapon().burstHeightM, 0) + True(TEXT("Fallout"), Attack().HasFallout()); });
	Enter(TEXT("Wind direction"), TEXT("170"));
	Check(TEXT("The wind can be turned"), [Weapon] { return Same(TEXT("Direction"), Weapon().windToDeg, 170); });
	Settled();
	Shot(TEXT("weapon_3_ground"));
	Enter(TEXT("Count"), TEXT("10"));
	Check(TEXT("Ten of them"), [Attack] { return Same(TEXT("Bursts"), static_cast<double>(Attack().Strike().bursts().size()), 10) + True(TEXT("Apart"), Attack().SpacingM() > 1000); });
	Settled();
	Shot(TEXT("weapon_4_ten"));
	ClickMark(TEXT("Count"), 0);
	Check(TEXT("Back to one"), [Attack] { return Same(TEXT("Count"), Attack().Plan().Count, 1); });
	Settled();
	Shot(TEXT("weapon_5_ready"));
	Click(TEXT("Simulate"));
	Check(TEXT("Simulate sets it off"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().bPlaying) + True(TEXT("About to explode"), Scene().GetTime() < 0) + True(TEXT("Results"), Tagged(TEXT("Damage")).IsValid()) + True(TEXT("Nothing about the whole world"), !Tagged(TEXT("Whole world"))); });
	Until(10, [this] { return Scene().GetTime() > 1; });
	Check(TEXT("It explodes by itself"), [this] { return True(TEXT("After"), Scene().GetTime() > 0); });
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Shot(Name);
	};
	Until(120, [this] { return Scene().GetCloud()->IsReady(); });
	Check(TEXT("Its cloud is simulated"), [this] { return True(TEXT("Ready"), Scene().GetCloud()->IsReady()); });
	At(0.02, TEXT("bomb_1_flash"));
	At(1, TEXT("bomb_2_second"));
	At(10, TEXT("bomb_3_ten_seconds"));
	At(60, TEXT("bomb_4_minute"));
	At(600, TEXT("bomb_5_ten_minutes"));
	Click(TEXT("Damage"));
	Click(TEXT("Map"));
	At(8 * 3600, TEXT("bomb_6_map"));
	Click(TEXT("Your place"));
	Shot(TEXT("bomb_7_you"));
	Reveal([this] { return Text(TEXT("First year")); });
	Shot(TEXT("bomb_8_fallout"));
	Click(TEXT("From your place"));
	At(1, TEXT("bomb_9_from_there"));
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("Its numbers can be saved"), [this] {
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
	Watch(TEXT("hiroshima"));
	Check(TEXT("One that happened, at its place"), [this, Weapon] { return Same(TEXT("Yield"), Weapon().yieldKt, 16) + Same(TEXT("Latitude"), Scene().LatitudeDeg, 34.3946) + Same(TEXT("Height"), Weapon().burstHeightM, 600); });
	Until(30, Counted);
	Click(TEXT("Map"));
	Do([this] { Rig().Snap(); });
	Wait(1);
	Until(20, [this] { return !Scene().GetImagery()->IsLoading(); });
	Click(TEXT("In reality"));
	Check(TEXT("What really happened stands beside the numbers"), [this] { return True(TEXT("Hiroshima"), Text(TEXT("Wooden homes ruined")).IsValid()); });
	Shot(TEXT("bomb_10_hiroshima"));
	Watch(TEXT("chelyabinsk"));
	Wait(0.5); // it has one tab more, so they move
	Click(TEXT("In reality"));
	Shot(TEXT("chelyabinsk_in_reality"));
	Check(TEXT("Also for an asteroid"), [this] { return True(TEXT("Chelyabinsk"), Text(TEXT("Blast in the city, 40 km off the path")).IsValid() && !Text(TEXT("Wooden homes ruined")).IsValid()); });
}

// Earthquakes: the real ones, then one of the user's own.
void FImpactControls::PlanQuake()
{
	using ESetup = AImpactScene::ESetup;
	using impact::FaultKind;
	const auto Tremor = [this]() -> const FImpactQuake& { return Scene().Tremor(); };
	const auto Chosen = [this]() -> const impact::QuakeScenario& { return Scene().Tremor().Scenario(); };
	const auto Settled = [this, Tremor] {
		Until(60, [Tremor] { return Tremor().IsReachCurrent(); });
		Do([this] { Rig().Snap(); });
		Wait(1);
	};
	Do([this] { Scene().SetObserver(1e5); }); // no home of the user's own, so that each has its city
	for (const char* Id : {"turkey2023", "nepal2015", "haiti2010", "sumatra2004", "alaska1964", "valdivia1960", "sanfrancisco1906", "cascadia", "shakeout", "nankai", "tohoku2011"})
	{
		Watch(UTF8_TO_TCHAR(Id));
		Check(FString::Printf(TEXT("\"%s\" in the list"), UTF8_TO_TCHAR(Id)), [this, Id, Chosen] {
			const std::vector<impact::FamousQuake>& All = impact::famousQuakes();
			const auto Of = std::find_if(All.begin(), All.end(), [Id](const impact::FamousQuake& Q) { return !FCStringAnsi::Strcmp(Q.id, Id); });
			if (Of == All.end())
				return FString(TEXT("Not known"));
			return Same(TEXT("Magnitude"), Chosen().magnitude, Of->scenario.magnitude) + Same(TEXT("Latitude"), Scene().LatitudeDeg, Of->latitudeDeg) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Of->longitudeDeg) +
				True(TEXT("An earthquake"), Scene().IsQuake() && !Scene().IsFluid()) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("What is known about it"), Tagged(Of->year ? TEXT("In reality") : TEXT("Forecast")).IsValid()) +
				True(TEXT("Seen from a city within 400 km"), Scene().GetStand() && Scene().ObserverM > 1000 && Scene().ObserverM < 400000);
		});
	}
	// The last of them is at sea.
	Settled();
	Check(TEXT("It is told by the map, coloured by the shaking so far"), [this] { return True(TEXT("Map"), Rig().IsMap()) + True(TEXT("Shaking"), Scene().GetOverlay()->Chosen == impact::Layer::Shaking && Scene().GetOverlay()->bNow); });
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	At(20, TEXT("tohoku_1_20s"));
	At(60, TEXT("tohoku_2_minute"));
	At(180, TEXT("tohoku_3_three"));
	Click(TEXT("Damage"));
	Shot(TEXT("tohoku_4_damage"));
	Click(TEXT("In reality"));
	Shot(TEXT("tohoku_5_real"));
	Check(TEXT("Its fault moves the sea floor"), [this, Tremor] { return True(TEXT("Moves"), Tremor().MovesSea()) + True(TEXT("Metres"), Tremor().Reach()->SeaFloorM > 2 && Tremor().Reach()->SeaFloorM < 20) + True(TEXT("The whole world notices"), Tagged(TEXT("Whole world")).IsValid()); });
	Until(20, [this] { return Scene().GetOcean()->IsRunning(); });
	Until(400, [this] { return Scene().GetOcean()->Progress().finished; });
	Check(TEXT("The tsunami is simulated"), [this] { return True(TEXT("Finished"), Scene().GetOcean()->Progress().finished); });
	Click(TEXT("Colour nothing"));
	At(3600, TEXT("tohoku_6_wave_hour"));
	Click(TEXT("Colour tsunami"));
	Click(TEXT("At its worst"));
	Do([this] { Rig().TurnMap(-18, 48); Rig().Zoom(-30); });
	At(8 * 3600, TEXT("tohoku_7_wave_ocean"));
	Click(TEXT("Whole world"));
	At(20 * 3600, TEXT("tohoku_8_ports"));
	Check(TEXT("Honolulu sees it after six to nine hours"), [this] {
		for (const UImpactOcean::FPlace& P : Scene().GetOcean()->Places())
			if (P.Name == TEXT("Honolulu"))
				return True(TEXT("On time"), P.Sea.arrivalSeconds > 6 * 3600 && P.Sea.arrivalSeconds < 9 * 3600) + True(TEXT("High enough to see"), P.Sea.peakM.best > 0.1 && P.Sea.peakM.best < 5);
		return FString(TEXT("No Honolulu"));
	});
	Click(TEXT("Map"));
	// Coasts are red where the sea comes high enough to kill, whether at its worst or as it stands at the moment.
	const auto Red = [this](const TCHAR* Name, double Latitude, double Longitude, double AtLeastM, double AtMostM) {
		Check(Name, [this, Latitude, Longitude, AtLeastM, AtMostM] {
			const UImpactOverlay& Map = *Scene().GetOverlay();
			const double Shore = Map.ShoreAt(Latitude, Longitude);
			return True(*FString::Printf(TEXT("%.2f m on shore"), Shore), Shore >= AtLeastM && Shore <= AtMostM) +
				True(TEXT("Red where it is deadly"), Map.HarmAt(Scene(), Latitude, Longitude) == impact::dangers(impact::Layer::Tsunami)[0].of(Shore));
		});
	};
	Until(20, [this] { return Scene().GetOverlay()->IsReady(); });
	Red(TEXT("At its worst the coast near Sendai is red"), 38.2, 141.0, 3, 40);
	Red(TEXT("The middle of the ocean has no shore"), 35, 165, -1, -1);
	Click(TEXT("Now"));
	At(1800, TEXT("tohoku_9_half_hour"));
	Red(TEXT("After half an hour the sea is not yet high there"), 38.2, 141.0, -1, 3);
	At(4700, TEXT("tohoku_10_now"));
	Red(TEXT("When the wave is there the coast is red"), 38.2, 141.0, 1, 40);
	Do([this] { Rig().LookDownOn(38.2, 142, 500e3); });
	Wait(3);
	Do([this] { Move(PlaceOnScreen(38.2, 141.0)); });
	Wait(0.5);
	Shot(TEXT("tohoku_11_pointer"));
	Click(TEXT("At its worst"));
	ColourBy(TEXT("An earthquake"), {impact::Layer::Shaking, impact::Layer::Moved, impact::Layer::Tsunami, impact::Layer::Arrival});
	Click(TEXT("Colour death"));
	Until(20, [this] { return Scene().GetOverlay()->IsReady(); });
	Wait(1);
	Shot(TEXT("tohoku_9_deaths"));
	Check(TEXT("Nobody dies of the shaking at sea, and the key says how few do on land"), [this] {
		const double Most = Scene().GetOverlay()->Deadliest();
		return True(TEXT("No colour"), Scene().GetOverlay()->PlaceAt(Scene(), 38.3, 143) < 0) + True(*FString::Printf(TEXT("A share of %.5f"), Most), Most > 3e-4 && Most < 5e-3) + CutOff();
	});
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of an earthquake can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("fault.csv"), TEXT("shaking_by_distance.csv"), TEXT("tsunamis.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// Many died of the shaking itself in this one.
	Watch(TEXT("turkey2023"));
	Click(TEXT("Map"));
	ToTheEnd();
	ColourBy(TEXT("Turkey"), {impact::Layer::Death});

	// One of the user's own.
	Take(TEXT("quake"));
	Check(TEXT("An earthquake, on the map"), [this] {
		return True(TEXT("Earthquake"), Scene().IsQuake()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("Map"), Rig().IsMap()) + True(TEXT("Ready to be clicked"), Scene().bPlacing);
	});
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("vienne"));
	Check(TEXT("Far from any plate that slides under another"), [this, Chosen] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 45.75, 0.1) + True(TEXT("Sideways"), Chosen().kind == FaultKind::StrikeSlip) + True(TEXT("No plate to choose"), !Tagged(TEXT("Plates"))); });
	Enter(TEXT("Magnitude"), TEXT("6.5"));
	Settled();
	Check(TEXT("A magnitude can be typed"), [Chosen, Tremor] { return Same(TEXT("Magnitude"), Chosen().magnitude, 6.5) + True(TEXT("People die"), Tremor().Reach()->Deaths.killed.best > 10) + True(TEXT("No tsunami"), !Tremor().MovesSea()); });
	Shot(TEXT("quake_1_settings"));
	Enter(TEXT("Magnitude"), TEXT("9.5"));
	Check(TEXT("More than such a fault can do is refused"), [this, Chosen] { return Same(TEXT("Magnitude"), Chosen().magnitude, 6.5) + True(TEXT("Explains why"), !ErrorShown(TEXT("Magnitude")).IsEmpty()); });
	Click(TEXT("Up"));
	Check(TEXT("Another kind of fault"), [Chosen] { return True(TEXT("Up"), Chosen().kind == FaultKind::Reverse) + Same(TEXT("Slope"), Chosen().dipDeg, 30) + Same(TEXT("As strong"), Chosen().magnitude, 6.5); });
	Click(TEXT("More"));
	Enter(TEXT("Dip"), TEXT("45"));
	Enter(TEXT("Strike"), TEXT("120"));
	Enter(TEXT("Fault length"), TEXT("40 km"));
	Check(TEXT("The shape of the fault"), [this, Chosen, Tremor] { return Same(TEXT("Slope"), Chosen().dipDeg, 45) + Same(TEXT("Direction"), Chosen().strikeDeg, 120) + Same(TEXT("Length"), Tremor().Quake().lengthM(), 40000, 1); });
	Settled();
	Shot(TEXT("quake_2_more"));
	Click(TEXT("Simulate"));
	Until(10, [this] { return Scene().GetTime() > 5; });
	Check(TEXT("It starts by itself, and has no page for the whole world"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().GetTime() > 0) + True(TEXT("Nothing about the whole world"), !Tagged(TEXT("Whole world"))); });
	Shot(TEXT("quake_3_you"));
	Click(TEXT("Colour rings"));
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("quake_4_rings"));
	Click(TEXT("Close up"));
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("quake_5_close"));
	Click(TEXT("From your place"));
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("quake_6_from_there"));
	Do([this] { Scene().SetTime(Scene().QuakeAtHome().strongSeconds + 1); Scene().bPlaying = true; Saved = 0; });
	Until(5, [this] { Saved = FMath::Max(Saved, FMath::Abs(Rig().GetActorRotation().Roll)); return Saved > 0.02; });
	Check(TEXT("The view shakes with the ground, by a few degrees at most"), [this] { return True(*FString::Printf(TEXT("%.2f degrees"), Saved), Saved > 0.02 && Saved < 8); });
	Click(TEXT("Change it"));
	Enter(TEXT("Impact"), TEXT("38.3, 142.4"));
	Check(TEXT("Over a plate that slides under another, that is what slips"), [Chosen, Tremor] { return True(TEXT("Plate"), Chosen().kind == FaultKind::Subduction && Tremor().Quake().onKnownPlate()); });
	Wait(1.5);
	Do([this] { Rig().Snap(); });
	Shot(TEXT("quake_7_plate"));
	Take(TEXT("asteroid"));
	Check(TEXT("The asteroid is where it was"), [this] { return True(TEXT("Asteroid"), Scene().IsRock()) + True(TEXT("Not at the fault"), FMath::Abs(Scene().LongitudeDeg - 142.4) > 1); });
}

// Exploding stars: the real ones, the ones that people wonder about, then one of the user's own.
void FImpactControls::PlanStar()
{
	using ESetup = AImpactScene::ESetup;
	using impact::StarKind;
	const auto Chosen = [this]() -> const impact::StarScenario& { return Scene().Shine().Scenario(); };
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.5);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	for (const char* Id : {"flare2004", "burst2022", "betelgeuse", "wr104"})
	{
		Watch(UTF8_TO_TCHAR(Id));
		Check(FString::Printf(TEXT("\"%s\" in the list"), UTF8_TO_TCHAR(Id)), [this, Id, Chosen] {
			const std::vector<impact::FamousStar>& All = impact::famousStars();
			const auto Of = std::find_if(All.begin(), All.end(), [Id](const impact::FamousStar& S) { return !FCStringAnsi::Strcmp(S.id, Id); });
			if (Of == All.end())
				return FString(TEXT("Not known"));
			return Same(TEXT("Distance"), Chosen().distanceLy, Of->scenario.distanceLy) + Same(TEXT("Latitude"), Scene().LatitudeDeg, Of->latitudeDeg) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Of->longitudeDeg) +
				True(TEXT("A star"), Scene().IsStar() && !Scene().IsFluid()) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("What is known about it"), Tagged(Of->year ? TEXT("In reality") : TEXT("Forecast")).IsValid()) +
				True(TEXT("Only the last does harm"), Scene().Shine().Harms() == !FCStringAnsi::Strcmp(Id, "wr104"));
		});
		Click(FCStringAnsi::Strcmp(Id, "wr104") && FCStringAnsi::Strcmp(Id, "betelgeuse") ? TEXT("In reality") : TEXT("Forecast"));
		Shot(FString::Printf(TEXT("star_%s"), UTF8_TO_TCHAR(Id)));
	}
	// WR 104, from the first second to years later.
	Click(TEXT("Your place"));
	Click(TEXT("From space"));
	At(1, TEXT("star_1_space"));
	Click(TEXT("From your place"));
	At(1, TEXT("star_2_there"));
	Click(TEXT("Map"));
	Click(TEXT("At its worst")); // in the first second no ozone is lost yet
	ColourBy(TEXT("An exploding star"), {impact::Layer::Ozone, impact::Layer::Sunburn});
	Click(TEXT("Now"));
	At(90 * 86400.0, TEXT("star_3_months"));
	Check(TEXT("After some months the ozone is thin, and it comes back"), [this] {
		const impact::Star& S = Scene().Shine().Star();
		return True(TEXT("A quarter of it or more is gone"), S.worstOfWorld() > 0.25) + True(TEXT("Back after five to fifteen years"), S.recoveredSeconds() > 5 * impact::kYearS && S.recoveredSeconds() < 15 * impact::kYearS) +
			True(TEXT("The time line reaches that far"), Scene().EndTime() >= S.recoveredSeconds());
	});
	Click(TEXT("Damage"));
	Shot(TEXT("star_4_damage"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(-1); Scene().bPlaying = true; Saved = 0; });
	Until(60, [this] { return !Scene().bPlaying || Scene().GetTime() > 3 * impact::kYearS; });
	Check(TEXT("The years go by in under a minute"), [this] { return True(TEXT("Three years"), Scene().GetTime() > 3 * impact::kYearS); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of an exploding star can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("months.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("star"));
	Check(TEXT("An exploding star, on the map"), [this] { return True(TEXT("Star"), Scene().IsStar()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("Map"), Rig().IsMap()); });
	Enter(TEXT("Impact"), TEXT("lyon"));
	Click(TEXT("Supernova"));
	Check(TEXT("A supernova"), [Chosen] { return True(TEXT("Kind"), Chosen().kind == StarKind::Supernova); });
	Enter(TEXT("Light years 1"), TEXT("26"));
	Check(TEXT("Its distance can be typed"), [this, Chosen] { return Same(TEXT("Light years"), Chosen().distanceLy, 26) + True(TEXT("It does harm"), Scene().Shine().Harms()); });
	Shot(TEXT("star_5_settings"));
	Enter(TEXT("Light years 1"), TEXT("0"));
	Check(TEXT("At no distance at all is refused"), [this, Chosen] { return Same(TEXT("Light years"), Chosen().distanceLy, 26) + True(TEXT("Explains why"), !ErrorShown(TEXT("Light years 1")).IsEmpty()); });
	Click(TEXT("Bright supernova"));
	Check(TEXT("One that runs into gas"), [Chosen] { return True(TEXT("Kind"), Chosen().kind == StarKind::BrightSupernova); });
	Click(TEXT("Gamma-ray burst"));
	Click(TEXT("More star"));
	Click(TEXT("June"));
	Enter(TEXT("Star strength"), TEXT("3"));
	Check(TEXT("The time of the year and the strength"), [Chosen] { return Same(TEXT("Day"), Chosen().day, 172) + Same(TEXT("Three times as strong"), Chosen().raysJ / impact::typicalStar(StarKind::Burst).raysJ, 3, 0.001); });
	Shot(TEXT("star_6_more"));
	Click(TEXT("Simulate"));
	Until(10, [this] { return Scene().GetTime() > 0.5; });
	Check(TEXT("It starts by itself"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().GetTime() > 0); });
	Shot(TEXT("star_7_you"));
	Take(TEXT("quake"));
	Check(TEXT("An earthquake has a place of its own"), [this] { return True(TEXT("Quake"), Scene().IsQuake()) + True(TEXT("Not in Lyon"), FMath::Abs(Scene().LatitudeDeg - 45.75) > 0.5); });
}

// Numbers that are none get into the materials and the camera, as a mistake in a simulation might do. No more than what they belong to may go
// wrong, and nothing may stay of it.
void FImpactControls::PlanSpoiled()
{
	const TSharedRef<TArray<double>> Light = MakeShared<TArray<double>>(); // how bright the picture is
	const TSharedRef<FDelegateHandle> Spoiling = MakeShared<FDelegateHandle>();
	const auto Look = [this, Light](const TCHAR* Name) {
		Wait(0.8);
		Do([this, Light] {
			const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
			*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [Handle, Light](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
				NoMore(*Handle);
				double Sum = 0;
				int32 Of = 0;
				for (int32 Y = Height / 20; Y < 17 * Height / 20; Y += 5)
					for (int32 X = 3 * Width / 10; X < 4 * Width / 5; X += 5, ++Of)
						Sum += Pixels[Y * Width + X].G;
				Light->Add(Sum / FMath::Max(Of, 1));
			});
			FScreenshotRequest::RequestScreenshot(false);
		});
		Wait(0.2);
		Shot(Name);
	};
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("lyon"));
	Click(TEXT("Simulate"));
	Until(60, [this] { return Scene().GetCloud()->IsReady(); });
	Do([this] { Scene().bPlaying = false; Scene().SetTime(3); Rig().Follow(); Rig().Snap(); });
	Look(TEXT("spoiled_before"));
	for (const TCHAR* Name : {TEXT("Color"), TEXT("Grow"), TEXT("Fronts")}) // of the fireball, the cloud and the ground
	{
		Do([Spoiling, Name] {
			*Spoiling = FWorldDelegates::OnWorldPostActorTick.AddLambda([Name](UWorld*, ELevelTick, float) {
				constexpr float None = std::numeric_limits<float>::quiet_NaN();
				for (TObjectIterator<UMaterialInstanceDynamic> It; It; ++It)
					It->SetVectorParameterValue(Name, FLinearColor(None, None, None, None));
			});
		});
		Look(*FString::Printf(TEXT("spoiled_%s"), Name));
		Do([Spoiling] { FWorldDelegates::OnWorldPostActorTick.Remove(*Spoiling); });
		Check(FString::Printf(TEXT("There is a picture whatever happens to %s"), Name), [Light, Name] {
			UE_LOG(LogTemp, Display, TEXT("SPOILED %s: %.1f of %.1f"), Name, Light->Last(), (*Light)[0]);
			return True(TEXT("Most of it is still there"), Light->Last() > 0.3 * (*Light)[0]);
		});
	}
	Do([this] { Rig().Orbit(std::numeric_limits<double>::quiet_NaN(), 0); });
	Wait(0.5);
	Look(TEXT("spoiled_after"));
	Check(TEXT("The camera finds its way back, and nothing stays of all that"), [Light] { return Same(TEXT("Brightness"), Light->Last(), (*Light)[0], 0.3 * (*Light)[0]); });
}

// One bomb as somebody would try it, in real time, with the picture set by itself. Run it with EXTRA=-ImpactFrames.
// Hundreds of things done at random, with a look after each whether there is still a picture. -ImpactSeed= for others, -ImpactTurns= for more.
void FImpactControls::PlanChance()
{
	int32 Seed = 1, Turns = 300;
	FParse::Value(FCommandLine::Get(), TEXT("-ImpactSeed="), Seed);
	FParse::Value(FCommandLine::Get(), TEXT("-ImpactTurns="), Turns);
	struct FState
	{
		FRandomStream Dice;
		TArray<FString> Did;
		int32 Dark = 0, Most = 0, Looks = 0;
		FString Problem;
	};
	const TSharedRef<FState> S = MakeShared<FState>();
	S->Dice.Initialize(Seed);
	for (int32 i = 0; i < Turns; ++i)
	{
		Do([this, S] {
			S->Did.Add(AtRandom(S->Dice));
			UE_LOG(LogTemp, Display, TEXT("CHANCE %d %s"), S->Did.Num(), *S->Did.Last());
		});
		Do([this] { Button(false); });
		Wait(0.25 + 0.01 * (i * 37 % 60));
		Do([this, S] {
			const TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
			*Handle = UGameViewportClient::OnScreenshotCaptured().AddSPLambda(this, [this, Handle, S](int32 Width, int32 Height, const TArray<FColor>& Pixels) {
				NoMore(*Handle);
				++S->Looks;
				int32 Brightest = 0;
				for (int32 Y = Height / 20; Y < 17 * Height / 20; Y += 3)
					for (int32 X = 3 * Width / 10; X < 4 * Width / 5; X += 3)
						Brightest = FMath::Max(Brightest, FMath::Max3<int32>(Pixels[Y * Width + X].R, Pixels[Y * Width + X].G, Pixels[Y * Width + X].B));
				S->Dark = Brightest < 6 ? S->Dark + 1 : 0;
				S->Most = FMath::Max(S->Most, S->Dark);
				if (S->Dark == 2)
				{
					FString Lately;
					for (int32 k = FMath::Max(0, S->Did.Num() - 12); k < S->Did.Num(); ++k)
						Lately += S->Did[k] + TEXT("; ");
					S->Problem += FString::Printf(TEXT("Black after turn %d: %s. "), S->Did.Num(), *Lately);
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Controls") / FString::Printf(TEXT("%02d_chance_black.png"), ++Shots), true, false);
				}
			});
			FScreenshotRequest::RequestScreenshot(false);
		});
	}
	Check(TEXT("There was always a picture"), [S, Turns] { return S->Problem + True(TEXT("Looked each time"), S->Looks > 0.9 * Turns); });
}

// Someone else at the mouse: does what the lines of Saved/Controls/do.txt say, writes did.txt when it has, and waits for the next
// do.txt. Everything is as it is for somebody who has just installed the app. Places are pixels of the pictures.
void FImpactControls::PlanHand()
{
	const FString Folder = FPaths::ProjectSavedDir() / TEXT("Controls");
	const auto Speed = [](int32 Pictures) { IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))->Set(Pictures); };
	Do([this, Folder] {
		FImpactReady::Want(true);
		Scene().SetFluid(true, 7);
		Scene().LoadPreset(impact::presets()[4]);
		Mode.Panel->GoTo(SImpactPanel::EScreen::Start);
		IFileManager::Get().Delete(*(Folder / TEXT("do.txt")));
		FFileHelper::SaveStringToFile(TEXT("ready"), *(Folder / TEXT("did.txt")));
	});
	Do([this, Folder, Speed] {
		TArray<FString> Lines;
		if (!IFileManager::Get().FileExists(*(Folder / TEXT("do.txt"))) || !FFileHelper::LoadFileToStringArray(Lines, *(Folder / TEXT("do.txt"))))
		{
			--Next; // look again in a few frames
			return;
		}
		IFileManager::Get().Delete(*(Folder / TEXT("do.txt")));
		Steps.RemoveAt(0, Next - 1), Next = 1; // what has been done
		Steps.SetNum(1);
		const TFunction<void()> Again = Steps[0];
		const TSharedRef<FString> Wrong = MakeShared<FString>();
		bool bGoOn = true;
		Do([Speed] { Speed(60); });
		for (const FString& Line : Lines)
		{
			TArray<FString> Words;
			Line.ParseIntoArrayWS(Words);
			if (Words.IsEmpty())
				continue;
			const auto Number = [&Words](int32 i) { return Words.IsValidIndex(i) ? FCString::Atod(*Words[i]) : 0.0; };
			const FVector2D From(Number(1), Number(2)), To(Number(3), Number(4));
			const FString& What = Words[0];
			if (What == TEXT("click"))
				ClickAt([From] { return From; });
			else if (What == TEXT("move"))
				Do([this, From] { Move(From); });
			else if (What == TEXT("drag") || What == TEXT("turn")) // with the left button, or with the right one
			{
				const EMouseButtons::Type Which = What == TEXT("drag") ? EMouseButtons::Left : EMouseButtons::Right;
				Do([this, From] { Move(From); });
				Do([this, Which, From] { FSlateApplication::Get().OnMouseDown(Mode.GetWorld()->GetGameViewport()->GetWindow()->GetNativeWindow(), Which, From); });
				for (int32 i = 1; i <= 10; ++i)
					Do([this, From, To, i] { Move(FMath::Lerp(From, To, i / 10.0)); });
				Do([Which, To] { FSlateApplication::Get().OnMouseUp(Which, To); });
			}
			else if (What == TEXT("wheel"))
			{
				Do([this, From] { Move(From); });
				for (int32 i = 0; i < FMath::Min(FMath::Abs(Number(3)), 40.0); ++i)
					Do([By = FMath::Sign(static_cast<float>(Number(3)))] { FSlateApplication::Get().OnMouseWheel(By); });
			}
			else if (What == TEXT("key") && Words.Num() == 2 && FKey(*Words[1]).IsValid())
				Press(FKey(*Words[1]));
			else if (What == TEXT("type"))
				Do([this, Typed = Line.TrimStartAndEnd().Mid(5)] {
					for (const TCHAR C : Typed)
						Key(C == TEXT(' ') ? EKeys::SpaceBar : C < 128 && FChar::IsAlpha(C) ? FKey(*FString::Chr(FChar::ToUpper(C))) : FKey(), C);
				});
			else if (What == TEXT("wait"))
				Wait(FMath::Min(Number(1), 60.0));
			else if (What == TEXT("shot") && Words.Num() == 2)
			{
				Render(100);
				Wait(0.6);
				Do([Folder, Name = Words[1]] { FScreenshotRequest::RequestScreenshot(Folder / Name + TEXT(".png"), true, false); });
				Wait(0.3);
			}
			else if (What == TEXT("quit"))
				bGoOn = false;
			else
				*Wrong += TEXT("Not understood: ") + Line + LINE_TERMINATOR;
		}
		Do([Folder, Wrong, Speed] {
			Speed(15);
			FFileHelper::SaveStringToFile(*Wrong + TEXT("done"), *(Folder / TEXT("did.txt")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		});
		if (bGoOn)
			Do(Again);
	});
}

FString FImpactControls::AtRandom(FRandomStream& Dice)
{
	int32 Wide = 0, High = 0;
	Player().GetViewportSize(Wide, High);
	const auto Somewhere = [&] { return FVector2D(Dice.FRandRange(0.28f, 0.82f) * Wide, Dice.FRandRange(0.05f, 0.85f) * High); };
	FSlateApplication& Slate = FSlateApplication::Get();
	const int32 What = Dice.RandRange(0, 19);
	if (What < 5)
	{
		// Any button that there is, but for those that leave the app.
		TArray<TSharedPtr<SWidget>> All;
		Find([&All](SWidget& Widget) {
			const FString Tag = Widget.GetTag().ToString();
			if (Widget.GetType() == TEXT("SButton") && Tag != TEXT("None") && !Tag.Contains(TEXT("http")) && !Tag.Contains(TEXT("older")) && !Tag.Contains(TEXT("Save")) && !Tag.Contains(TEXT("anguage")) && !Tag.Contains(TEXT("bout")))
				All.Add(Widget.AsShared());
			return false;
		});
		if (All.IsEmpty())
			return TEXT("nothing");
		const TSharedPtr<SWidget> One = All[Dice.RandRange(0, All.Num() - 1)];
		Move(Centre(One));
		Button(true);
		return One->GetTag().ToString();
	}
	if (What < 8)
	{
		const FKey Keys[] = {EKeys::M, EKeys::F, EKeys::P, EKeys::H, EKeys::SpaceBar, EKeys::R, EKeys::Escape};
		const FKey One = Keys[Dice.RandRange(0, UE_ARRAY_COUNT(Keys) - 1)];
		Key(One);
		return One.ToString();
	}
	if (What < 11)
	{
		const float By = static_cast<float>(Dice.RandRange(-9, 9));
		Move(Somewhere());
		Slate.OnMouseWheel(By);
		return FString::Printf(TEXT("wheel %g"), By);
	}
	if (What < 14)
		if (const TSharedPtr<SWidget> Line = Tagged(TEXT("Timeline")))
		{
			const double Share = Dice.FRand();
			Move(OnTrack(TEXT("Timeline"), Share));
			Button(true);
			return FString::Printf(TEXT("timeline %.2f"), Share);
		}
	if (What < 16)
	{
		// An event that need not be simulated for minutes.
		const TCHAR* const Events[] = {TEXT("tunguska"), TEXT("chelyabinsk"), TEXT("hiroshima"), TEXT("carrington"), TEXT("tohoku2011"), TEXT("pinatubo"), TEXT("wr104"), TEXT("toba")};
		const TCHAR* const Kinds[] = {TEXT("weapon"), TEXT("asteroid"), TEXT("quake"), TEXT("volcano"), TEXT("star"), TEXT("solar"), TEXT("pass"), TEXT("still"), TEXT("sunlight"), TEXT("moon"), TEXT("war")};
		Mode.Panel->GoTo(SImpactPanel::EScreen::Start);
		if (Dice.FRand() < 0.5f)
		{
			const FString Kind = Kinds[Dice.RandRange(0, UE_ARRAY_COUNT(Kinds) - 1)];
			if (const TSharedPtr<SWidget> One = Tagged(TEXT("Start ") + Kind))
				Move(Centre(One)), Button(true);
			return TEXT("start ") + Kind;
		}
		const TCHAR* Id = Events[Dice.RandRange(0, UE_ARRAY_COUNT(Events) - 1)];
		if (const TSharedPtr<SWidget> One = Tagged(Id))
			Move(Centre(One)), Button(true);
		else // it is in the other list, which some later click may open
			Move(Centre(Text(ImpactText::Say(TEXT("Real events"))))), Button(true);
		return Id;
	}
	const FVector2D From = Somewhere(), To = Somewhere();
	const EMouseButtons::Type Which = Dice.FRand() < 0.7f ? EMouseButtons::Left : EMouseButtons::Right;
	Move(From);
	Slate.OnMouseDown(Mode.GetWorld()->GetGameViewport()->GetWindow()->GetNativeWindow(), Which, From);
	for (int32 i = 1; i <= 4; ++i)
		Move(FMath::Lerp(From, To, i / 4.0));
	Slate.OnMouseUp(Which, To);
	return FString::Printf(TEXT("drag %d %d to %d %d"), FMath::RoundToInt32(From.X), FMath::RoundToInt32(From.Y), FMath::RoundToInt32(To.X), FMath::RoundToInt32(To.Y));
}

void FImpactControls::Hold(FKey Which, double Seconds)
{
	const auto Send = [Which](bool bDown) {
		const uint32* Code = nullptr;
		const uint32* Letter = nullptr;
		FInputKeyManager::Get().GetCodesFromKey(Which, Code, Letter);
		const FKeyEvent Event(Which, FModifierKeysState(), 0, false, Letter ? *Letter : 0, Code ? *Code : 0);
		bDown ? FSlateApplication::Get().ProcessKeyDownEvent(Event) : FSlateApplication::Get().ProcessKeyUpEvent(Event);
	};
	Do([Send] { Send(true); });
	Wait(Seconds);
	Do([Send] { Send(false); });
}

void FImpactControls::Pull(FKey Which, const FVector2D& From, const FVector2D& To, bool bShift)
{
	Do([this, Which, From, To, bShift] {
		FSlateApplication& Slate = FSlateApplication::Get();
		const FModifierKeysState Keys(bShift, false, false, false, false, false, false, false, false);
		const auto Event = [&](FVector2D At, FVector2D Before, bool bDown) { return FPointerEvent(0, At, Before, bDown ? TSet<FKey>{Which} : TSet<FKey>(), Which, 0, Keys); };
		Move(From);
		Slate.ProcessMouseButtonDownEvent(nullptr, Event(From, From, true));
		Move(To);
		Slate.ProcessMouseButtonUpEvent(Event(To, From, false));
	});
	Wait(0.6);
}

// Folding the panels away, and turning the view in every way there is.
void FImpactControls::PlanLook()
{
	const auto Shown = [this](const TCHAR* Tag) { return Tagged(Tag).IsValid(); };
	constexpr double Low = 1; // the whole bar, however tall it is just now
	const auto Seen = [this](double Left, double Below) {
		const FMargin& Room = Cast<UImpactViewport>(Mode.GetWorld()->GetGameViewport())->Covered;
		return Same(TEXT("Covered at the left"), Room.Left, Left) + Same(TEXT("Covered below"), Room.Bottom, Below * Mode.Panel->BarTall());
	};
	const auto Faces = [this](double Degrees, double Within) { return Same(TEXT("Degrees from north"), FMath::Abs(FMath::FindDeltaAngleDegrees(Degrees, Rig().FacesDeg())), 0, Within); };
	const float Side = SImpactPanel::SideWidth;
	Watch(TEXT("tunguska"));
	ToTheEnd();
	Press(EKeys::M);
	Wait(2);
	Check(TEXT("All panels are open to begin with"), [=, this] { return Seen(Side, Low) + True(TEXT("Handles"), Shown(TEXT("Fold side")) && Shown(TEXT("Fold column")) && Shown(TEXT("Fold bar"))) + True(TEXT("The bar"), Shown(TEXT("Play")) && !Shown(TEXT("Play small"))); });
	Shot(TEXT("look_open"));
	Click(TEXT("Fold side"));
	Check(TEXT("The left panel folds away, and the picture takes its place"), [=, this] { return Seen(0, Low); });
	Click(TEXT("Fold bar"));
	Check(TEXT("So does the bar, and leaves a small one"), [=, this] { return Seen(0, 0) + True(TEXT("The small one"), !Shown(TEXT("Play")) && Shown(TEXT("Play small"))); });
	Click(TEXT("Fold column"));
	Wait(1);
	Check(TEXT("And the right one"), [=, this] { return True(TEXT("Its handle stays"), Shown(TEXT("Fold column"))) + True(TEXT("Folded"), !Mode.Panel->bColumn) + CutOff(); });
	Shot(TEXT("look_folded"));
	Do([this] { Scene().SetTime(0); });
	Click(TEXT("Play small"));
	Check(TEXT("The small bar plays it"), [this] { return True(TEXT("Playing"), Scene().bPlaying); });
	Click(TEXT("Play small"));
	Check(TEXT("And stops it"), [this] { return True(TEXT("Stopped"), !Scene().bPlaying); });
	Press(EKeys::Tab);
	Check(TEXT("Tab brings them all back"), [=, this] { return Seen(Side, Low); });
	Press(EKeys::Tab);
	Check(TEXT("And hides them all"), [=, this] { return Seen(0, 0) + True(TEXT("The right one too"), !Mode.Panel->bColumn); });
	Click(TEXT("Fold side"));
	Check(TEXT("Each comes back by its handle"), [=, this] { return Seen(Side, 0); });
	Press(EKeys::Tab), Press(EKeys::Tab);
	Check(TEXT("Twice, and all are there"), [=, this] { return Seen(Side, Low); });
	Do([this] { Mode.Panel->FoldAll(); Mode.Panel->GoTo(EScreen::Start); });
	Check(TEXT("The first screen is never hidden"), [=, this] { return Seen(Side, 0); });
	Press(EKeys::Tab);
	Check(TEXT("Not even by Tab"), [=, this] { return Seen(Side, 0) + True(TEXT("No handle"), !Shown(TEXT("Fold side"))); });
	Do([this] { Mode.Panel->bColumn = Mode.Panel->bBar = true; });
	Take(TEXT("asteroid"));
	Press(EKeys::Tab);
	Check(TEXT("Among the settings Tab hides only them"), [=, this] { return Seen(0, 0) + True(TEXT("The others stay open"), Mode.Panel->bColumn && Mode.Panel->bBar); });
	Press(EKeys::Tab);
	Click(TEXT("Impact value"));
	Press(EKeys::Tab);
	Check(TEXT("Nor does Tab hide anything while somebody types"), [=, this] { return Seen(Side, 0); });
	Press(EKeys::Escape);
	Do([] { FSlateApplication::Get().SetAllUserFocusToGameViewport(); });

	// The map.
	Watch(TEXT("tunguska"));
	ToTheEnd();
	Press(EKeys::M);
	Do([this] { Rig().Snap(); });
	Wait(1);
	// Between the panels, whatever the size of the window.
	const FIntPoint Whole = Mode.GetWorld()->GetGameViewport()->Viewport->GetSizeXY();
	const auto On = [Whole](double X, double Y) { return FVector2D(X * Whole.X / 1600, Y * Whole.Y / 1000); }; // as if it were 1600 by 1000
	const FVector2D Middle = On(880, 440);
	const auto Dial = [this](double Right, double Up) { return [=, this] {
		const TSharedPtr<SWidget> It = Tagged(TEXT("Dial"));
		return Centre(It) + FVector2D(Right, -Up) * 0.4 * It->GetTickSpaceGeometry().GetAbsoluteSize().X;
	}; };
	Check(TEXT("The map starts with north up"), [=, this] { return Faces(0, 0.1) + True(TEXT("Nothing to reset"), !Rig().IsTurned() && !Shown(TEXT("Reset view"))); });
	ClickAt(Dial(1, 0));
	Wait(0.5);
	Check(TEXT("A click on the dial turns the map"), [=, this] { return True(TEXT("Turned"), FMath::Abs(Rig().FacesDeg()) > 2 && FMath::Abs(Rig().FacesDeg()) < 40) + True(TEXT("With a way back"), Shown(TEXT("Reset view"))); });
	Click(TEXT("Reset view"));
	Wait(1.5);
	Check(TEXT("The button turns it back"), [=, this] { return Faces(0, 0.1) + True(TEXT("The button has gone"), !Shown(TEXT("Reset view"))); });
	Pull(EKeys::RightMouseButton, Middle, Middle + FVector2D(150, -220));
	Check(TEXT("The right button turns and tilts the map"), [this] { return True(TEXT("Turned"), FMath::Abs(Rig().FacesDeg()) > 15) + True(TEXT("Tilted"), Rig().TiltedDeg() > 25); });
	Shot(TEXT("look_map_tilted"));
	const TSharedRef<FVector2D> Held = MakeShared<FVector2D>(FVector2D::ZeroVector);
	const FVector2D Beside = Middle + FVector2D(120, 60);
	Do([this, Middle, Held] { Player().PlaceAt(Middle, Held->X, Held->Y); });
	Pull(EKeys::LeftMouseButton, Middle, Beside);
	Check(TEXT("A tilted map still follows the pointer"), [this, Beside, Held] {
		double Latitude = 1e9, Longitude = 1e9, PixelM = 0;
		Player().PlaceAt(Beside, Latitude, Longitude, &PixelM);
		const double Degree = PixelM / 111000;
		return Same(TEXT("Latitude"), Latitude, Held->X, 12 * Degree) + Same(TEXT("Longitude"), Longitude, Held->Y, 12 * Degree / FMath::Cos(FMath::DegreesToRadians(Held->X)));
	});
	Click(TEXT("Reset view"));
	Wait(1);
	Pull(EKeys::LeftMouseButton, Middle, Middle + FVector2D(0, -200), true);
	Check(TEXT("Shift and drag tilts it as well"), [=, this] { return Faces(0, 0.5) + True(TEXT("Tilted"), Rig().TiltedDeg() > 25); });
	Pull(EKeys::RightMouseButton, Middle, Middle + FVector2D(0, -400));
	Pull(EKeys::RightMouseButton, Middle, Middle + FVector2D(0, -400));
	Check(TEXT("But no further than to the horizon"), [this] { return Same(TEXT("Tilt"), Rig().TiltedDeg(), 72); });
	Wait(1);
	Shot(TEXT("look_map_low"));
	Click(TEXT("Zoom out"));
	Click(TEXT("Zoom in"));
	// In sight of the pole, where east and west change places on the far side. Right beside it nothing could follow, since north stays up.
	for (const bool bBeyond : {false, true})
	{
		Do([this] { Rig().LookDownOn(82, 40, 1.2e6), Rig().Lean(-25, -30), Rig().Snap(); });
		Wait(2.5);
		const FVector2D Off = Middle + On(60, bBeyond ? -270 : 90), Goal = Off + On(-60, 15);
		Do([this, Off, Held] { Player().PlaceAt(Off, Held->X, Held->Y); });
		Do([this, Off] { Move(Off), Button(true); });
		for (int32 i = 1; i <= 6; ++i)
			Do([this, Off, Goal, i] { Move(FMath::Lerp(Off, Goal, i / 6.0)); });
		Wait(0.3);
		Check(bBeyond ? TEXT("Beyond the pole a tilted map follows the pointer too") : TEXT("Near the pole a tilted map follows the pointer"), [this, Goal, Held] {
			double Latitude = 1e9, Longitude = 1e9, PixelM = 1;
			Player().PlaceAt(Goal, Latitude, Longitude, &PixelM);
			return Same(TEXT("Pixels off"), FMath::Acos(FMath::Min(1.0, FRotator(Held->X, Held->Y, 0).Vector() | FRotator(Latitude, Longitude, 0).Vector())) * impact::kEarthRadiusM / PixelM, 0, 6);
		});
		Do([this] { Button(false); });
	}
	Shot(TEXT("look_map_pole"));
	Press(EKeys::M);
	Wait(3);
	Check(TEXT("Asking for the map again puts it straight"), [=, this] { return Faces(0, 0.1) + Same(TEXT("Tilt"), Rig().TiltedDeg(), 0); });
	Do([this] { SavedLatitude = Scene().ViewMiddle.X, SavedLongitude = Scene().ViewMiddle.Y; });
	Hold(EKeys::Up, 0.4);
	Check(TEXT("The arrow keys move the map"), [this] { return True(TEXT("Moved"), Scene().ViewMiddle.X != SavedLatitude) + Same(TEXT("Longitude"), Scene().ViewMiddle.Y, SavedLongitude, 0.01); });

	const auto Clear = [this] { return CardClear() + BarFits(); };

	Hold(EKeys::Down, 0.2);
	Pull(EKeys::RightMouseButton, Middle, Middle + FVector2D(100, 0));
	Do([this] { Scene().bPlayedOut = true; });
	Wait(0.5);
	Check(TEXT("The aftermath leaves the dial free"), Clear);
	Shot(TEXT("look_aftermath"));
	Do([this] { Mode.Panel->bSide = false; });
	Click(TEXT("Aftermath elsewhere"));
	Check(TEXT("Asking about another town opens the panel with the answer"), [this] { return True(TEXT("Open"), Mode.Panel->bSide); });
	Press(EKeys::Escape);
	Do([this] { Scene().bPlayedOut = false; });

	// The close-up.
	Press(EKeys::F);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("look_closeup"));
	const TSharedRef<double> Was = MakeShared<double>(0);
	Do([this, Was] { *Was = Rig().FacesDeg(); });
	Hold(EKeys::Right, 0.5);
	Check(TEXT("The arrow keys turn the close-up"), [this, Was] { return True(TEXT("Turned"), FMath::Abs(FMath::FindDeltaAngleDegrees(*Was, Rig().FacesDeg())) > 5) + True(TEXT("With a way back"), Rig().IsTurned()); });
	Click(TEXT("Reset view"));
	Wait(1.5);
	Check(TEXT("And the button puts it back"), [this, Was] { return Same(TEXT("Degrees off"), FMath::Abs(FMath::FindDeltaAngleDegrees(*Was, Rig().FacesDeg())), 0, 0.5); });
	Do([this, Held, On] { Player().PlaceAt(On(1000, 640), Held->X, Held->Y); });
	Pull(EKeys::RightMouseButton, On(1000, 640), On(700, 640));
	Check(TEXT("The right button moves sideways over the ground"), [this, Was, Held, On] {
		double Latitude = 1e9, Longitude = 1e9, PixelM = 0;
		const bool bGround = Player().PlaceAt(On(1000, 640), Latitude, Longitude, &PixelM);
		const double Moved = FMath::Acos(FMath::Min(1.0, FRotator(Held->X, Held->Y, 0).Vector() | FRotator(Latitude, Longitude, 0).Vector())) * impact::kEarthRadiusM / PixelM;
		return True(TEXT("On the ground"), bGround) + Same(TEXT("Degrees turned"), FMath::Abs(FMath::FindDeltaAngleDegrees(*Was, Rig().FacesDeg())), 0, 2) + Same(TEXT("Pixels"), Moved, On(300, 0).X, On(120, 0).X);
	});
	Shot(TEXT("look_closeup_aside"));
	for (int32 i = 0; i < 12; ++i)
		Pull(EKeys::RightMouseButton, On(1400, 700), On(600, 200));
	Shot(TEXT("look_closeup_far"));

	// From space, and from one's own place.
	Press(EKeys::P);
	Do([this] { Rig().Snap(); });
	Pull(EKeys::RightMouseButton, Middle, Middle + FVector2D(150, 60));
	Check(TEXT("From space the right button turns the head"), [this] { return True(TEXT("Turned"), Rig().IsTurned()); });
	Shot(TEXT("look_planet"));
	Press(EKeys::H);
	Do([this] { Rig().Snap(); });
	Wait(1);
	Do([this, Was] { *Was = Rig().FacesDeg(); });
	Do([this, Dial] { Move(Dial(1, 0)()), Button(true); });
	Wait(1);
	Do([this] { Button(false); });
	Wait(0.3);
	Check(TEXT("Holding the dial goes on turning"), [this, Was] { return True(*FString::Printf(TEXT("Turned to the right by %.0f"), FMath::FindDeltaAngleDegrees(*Was, Rig().FacesDeg())), FMath::FindDeltaAngleDegrees(*Was, Rig().FacesDeg()) > 15) + CutOff(); });
	Shot(TEXT("look_home"));
	Do([this, Was] { *Was = Rig().FacesDeg(); });
	Hold(EKeys::Up, 1.4);
	Check(TEXT("Looking up into the sky, north stays where it is"), [=, this] { return Faces(*Was, 1); });
	Hold(EKeys::Down, 0.8);
	Do([this, Was] { *Was = Rig().FacesDeg(); });
	Wait(0.5);
	Check(TEXT("And stops when it is let go"), [=, this] { return Faces(*Was, 0.5); });
}

// Turning the map, and finding one's way on it.
void FImpactControls::PlanMap()
{
	const FVector2D From(1000, 420), To(1160, 500);
	const auto Over = [this](double Latitude, double Longitude, double Within) {
		const FVector2D At = Scene().ViewMiddle;
		return Same(TEXT("Latitude in the middle"), At.X, Latitude, Within) + Same(TEXT("Longitude in the middle"), At.Y, Longitude, Within);
	};
	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
	Do([this] { Scene().ChosenPlace.Reset(); Scene().SetHome({TEXT("Nairobi, Kenya"), -1.28, 36.82}); });
	Wait(2.5);
	Check(TEXT("The globe opens over the place of the user"), [this, Over] { return Over(-1.28, 36.82, 0.1); });
	Shot(TEXT("map_start_home"));
	Take(TEXT("weapon"));
	Check(TEXT("A first bomb goes off 10 km from them"), [this] { return Same(TEXT("Distance"), Scene().ObserverM, 10000, 50) + Same(TEXT("Longitude"), Scene().LongitudeDeg, 36.91, 0.01); });
	Wait(2.5);
	Shot(TEXT("map_first_bomb"));
	Check(TEXT("The panel gives up no room to the pictures of the map"), [this] { return True(TEXT("No bar in it"), !Tagged(TEXT("Progress 1"))); });
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("villeurbanne"));
	const TSharedRef<FVector2D> Held = MakeShared<FVector2D>(FVector2D::ZeroVector);
	// All of it between two frames, as when the computer is busy. The first time while the map is still flying there.
	for (const FKey& Which : {EKeys::LeftMouseButton, EKeys::LeftMouseButton})
	{
		Wait(0.7);
		Do([this] { SavedLatitude = Scene().LatitudeDeg, SavedLongitude = Scene().LongitudeDeg; });
		Do([this, From, To, Which, Held] {
			FSlateApplication& Slate = FSlateApplication::Get();
			const FKey Mouse = Which;
			Player().PlaceAt(From, Held->X, Held->Y);
			Move(From);
			const auto Event = [&](FVector2D At, FVector2D Before, bool bDown) { return FPointerEvent(0, At, Before, bDown ? TSet<FKey>{Mouse} : TSet<FKey>(), Mouse, 0, FModifierKeysState()); };
			Slate.ProcessMouseButtonDownEvent(nullptr, Event(From, From, true));
			Move(To);
			Slate.ProcessMouseButtonUpEvent(Event(To, From, false));
		});
		Wait(0.3);
		Check(TEXT("The map follows the pointer, however quick"), [this, To, Held] {
			double Latitude = 1e9, Longitude = 1e9;
			Player().PlaceAt(To, Latitude, Longitude);
			return Same(TEXT("Latitude under the pointer"), Latitude, Held->X, 0.02) + Same(TEXT("Longitude under the pointer"), Longitude, Held->Y, 0.02) + Same(TEXT("The bomb stayed: latitude"), Scene().LatitudeDeg, SavedLatitude) + Same(TEXT("longitude"), Scene().LongitudeDeg, SavedLongitude);
		});
	}
	Enter(TEXT("Home"), TEXT("tokyo"));
	Wait(1.5);
	Check(TEXT("The map turns to a new place of one's own"), [this, Over] { return Over(Scene().GetHome().LatitudeDeg, Scene().GetHome().LongitudeDeg, 0.1); });
	const auto Sharp = [this](const TCHAR* Name) {
		Wait(1);
		Until(30, [this] { return !Scene().GetImagery()->IsLoading(); });
		Wait(1);
		Check(Name, [this] {
			const FVector Looks = FRotator(Scene().ViewMiddle.X, Scene().ViewMiddle.Y, 0).Vector();
			return True(TEXT("Shown"), Scene().GetImagery()->IsShown()) + Same(TEXT("Degrees off"), FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1.0, Looks | Scene().GetImagery()->GetPlace()))), 0, 0.6);
		});
	};
	Sharp(TEXT("With satellite pictures of it, though the bomb is far away"));
	Shot(TEXT("map_home"));
	Click(TEXT("Go to target"));
	Wait(1.5);
	Check(TEXT("And back to the bomb"), [this, Over] { return Over(Scene().LatitudeDeg, Scene().LongitudeDeg, 0.5); });
	Sharp(TEXT("And with those of the bomb"));
	Click(TEXT("Go home"));
	Wait(1.5);
	Check(TEXT("And to one's own place"), [this, Over] { return Over(Scene().GetHome().LatitudeDeg, Scene().GetHome().LongitudeDeg, 0.1); });
	Do([this] { Saved = Scene().ViewReachM; });
	Click(TEXT("Zoom in"));
	Wait(0.3);
	Check(TEXT("Closer"), [this] { return True(TEXT("Less to be seen"), Scene().ViewReachM < 0.8 * Saved); });
	Click(TEXT("Zoom out"));
	Wait(0.3);
	Check(TEXT("And back again"), [this] { return Same(TEXT("As much as before"), Scene().ViewReachM / Saved, 1, 0.01); });
	Click(TEXT("From you"));
	Enter(TEXT("Away"), TEXT("10 km"));
	Check(TEXT("A bomb 10 km from home"), [this] { return Same(TEXT("Metres away"), Scene().ObserverM, 10000, 1); });
	Enter(TEXT("Away direction"), TEXT("0"));
	Wait(1.5);
	Check(TEXT("To the north of it"), [this] { return Same(TEXT("Metres away"), Scene().ObserverM, 10000, 1) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Scene().GetHome().LongitudeDeg, 1e-6) + True(TEXT("North"), Scene().LatitudeDeg > Scene().GetHome().LatitudeDeg); });
	Shot(TEXT("map_from_you"));
	Drag(TEXT("Away"), 0);
	Check(TEXT("Right on top of it"), [this] { return Same(TEXT("Metres away"), Scene().ObserverM, 0, 1); });
	Drag(TEXT("Away direction"), 0.25);
	Drag(TEXT("Away"), 0.5);
	Check(TEXT("And away again, to where it was told to"), [this] { return Same(TEXT("Direction"), FMath::Abs(Scene().LatitudeDeg - Scene().GetHome().LatitudeDeg) < 0.5 && Scene().LongitudeDeg > Scene().GetHome().LongitudeDeg, 1); });
	Click(TEXT("From you"));
	// The other kinds, each with its buttons.
	for (const TCHAR* Kind : {TEXT("asteroid"), TEXT("quake"), TEXT("volcano"), TEXT("star"), TEXT("solar"), TEXT("war")})
	{
		Take(Kind);
		Wait(1.5);
		Shot(FString::Printf(TEXT("map_%s"), Kind));
	}
}

// Everything worked out first, and played afterwards.
void FImpactControls::PlanWaiting()
{
	using EState = FImpactReady::EState;
	const auto Is = [this](EState What) { return Scene().Readying().GetState() == What; };
	const auto View = [this] { return Mode.GetWorld()->GetGameViewport(); };
	Do([] { ImpactBake::Override(TEXT(""), TEXT(""), TEXT(""), 0); });
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("villeurbanne"));
	Wait(2.5);
	Shot(TEXT("waiting_settings"));
	Do([] { FImpactReady::Want(true); });
	Click(TEXT("Simulate"));
	Wait(0.5);
	Check(TEXT("The loading screen covers a clock that stands still"), [this, Is, View] {
		Saved = Scene().GetTime();
		return True(TEXT("Working"), Is(EState::Working)) + True(TEXT("The world is not drawn"), View()->bDisableWorldRendering) + True(TEXT("Cancel"), Tagged(TEXT("Cancel waiting")).IsValid()) + True(TEXT("No Play yet"), !Tagged(TEXT("Play it")));
	});
	Wait(1.5);
	Shot(TEXT("waiting_bomb"));
	Until(90, [Is] { return Is(EState::Done); });
	Check(TEXT("Then it waits for Play"), [this, Is, View] {
		return True(TEXT("Done"), Is(EState::Done)) + True(TEXT("Play"), Tagged(TEXT("Play it")).IsValid()) + Same(TEXT("Time"), Scene().GetTime(), Saved) + True(TEXT("The world is drawn again"), !View()->bDisableWorldRendering) + Same(TEXT("Share"), Scene().Readying().Share(), 1) + True(TEXT("Nothing left to do"), Scene().GetProgress().Tasks().IsEmpty());
	});
	Wait(1);
	Shot(TEXT("waiting_done"));
	Press(EKeys::SpaceBar);
	Wait(0.6);
	Check(TEXT("Space plays it"), [this, Is] { return True(TEXT("Off"), Is(EState::Off)) + True(TEXT("Playing"), Scene().bPlaying && Scene().GetTime() > Saved) + True(TEXT("The timeline is back"), Tagged(TEXT("Timeline")).IsValid()) + True(TEXT("No loading screen"), !Tagged(TEXT("Cancel waiting"))); });
	Shot(TEXT("waiting_played"));

	// Out of it again: to the settings from the settings, and to the list from the list.
	Click(TEXT("Change it"));
	Click(TEXT("Simulate"));
	Wait(0.5);
	Click(TEXT("Cancel waiting"));
	Check(TEXT("Cancel goes back to the settings"), [this, Is] { return True(TEXT("Off"), Is(EState::Off)) + True(TEXT("Settings"), Mode.Panel->GetScreen() == EScreen::Setup) + True(TEXT("Nothing was set off"), Scene().GetSetup() != AImpactScene::ESetup::None); });
	Watch(TEXT("chicxulub")); // not the one below, which would be finished already
	for (int32 i = 1; i <= 4; ++i)
	{
		Wait(i == 1 ? 2.5 : 3.7);
		Shot(FString::Printf(TEXT("waiting_shot_%d"), i));
	}
	Press(EKeys::Escape);
	Check(TEXT("Esc goes back to the list"), [this, Is] { return True(TEXT("Off"), Is(EState::Off)) + True(TEXT("Start"), Mode.Panel->GetScreen() == EScreen::Start) + True(TEXT("Stopped"), !Scene().IsFluid()); });

	// Halfway through, with what there is by then.
	Watch(TEXT("giant"));
	Until(90, [this] { return Scene().GetFluid()->IsRunning() && Scene().GetFluid()->Progress().seconds > 100; });
	Shot(TEXT("waiting_halfway"));
	Click(TEXT("Stop here"));
	Until(60, [Is] { return Is(EState::Off); });
	Check(TEXT("Stopped halfway, it plays as far as it got"), [this, Is] {
		const impact::FluidProgress P = Scene().GetFluid()->Progress();
		return True(TEXT("Off"), Is(EState::Off)) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("Finished, and cut"), P.finished && P.cut) + True(TEXT("Ends there"), Scene().EndTime() < 3 * P.seconds) + True(TEXT("After the impact"), P.seconds > 100);
	});
	Wait(4);
	Shot(TEXT("waiting_cut"));
	Check(TEXT("No aftermath while it happens"), [this] { return True(TEXT("Not yet"), !Scene().bPlayedOut && !Tagged(TEXT("Aftermath map"))); });
	Do([this] { Scene().bAutoRate = false, Scene().Rate = 1e5; });
	Until(60, [this] { return !Scene().bPlaying; });
	Wait(1);
	Check(TEXT("The aftermath once it is over"), [this] { return Same(TEXT("Time"), Scene().GetTime(), Scene().EndTime(), 0.02) + True(TEXT("Ways to look into it"), Tagged(TEXT("Aftermath map")).IsValid() && Tagged(TEXT("Aftermath again")).IsValid()); });
	Shot(TEXT("waiting_cut_end"));
	Until(10, [this] { return Rig().IsMap(); });
	Wait(2);
	Check(TEXT("The map comes up by itself"), [this] { return True(TEXT("The map"), Rig().IsMap()) + True(TEXT("Not offered twice"), !Tagged(TEXT("Aftermath map"))); });
	Shot(TEXT("waiting_aftermath"));
	Check(TEXT("With the speed chosen by hand and every view on offer, the card and the bar have room"), [this] { return CardClear() + BarFits(); });
	Click(TEXT("Aftermath elsewhere"));
	Check(TEXT("Any other place"), [this] { return True(TEXT("Picking"), Scene().bPickingHome); });
	Press(EKeys::Escape);
	Drag(TEXT("Timeline"), 0.5);
	Check(TEXT("Back in time"), [this] { return True(TEXT("Gone"), !Scene().bPlayedOut && !Tagged(TEXT("Aftermath again"))); });
	Drag(TEXT("Timeline"), 1);
	Check(TEXT("And to the end by hand"), [this] { return True(TEXT("There again"), Tagged(TEXT("Aftermath again")).IsValid()); });
	ClickAt([this] { return Centre(Tagged(Tagged(TEXT("Aftermath shut")) ? TEXT("Aftermath shut") : TEXT("Aftermath close"))); }); // a low window has it among the other buttons
	Wait(0.3);
	Check(TEXT("Out of the way"), [this] { return True(TEXT("Gone"), !Tagged(TEXT("Aftermath again"))) + Same(TEXT("Still there"), Scene().GetTime(), Scene().EndTime(), 0.02); });
	Drag(TEXT("Timeline"), 0.6);
	Drag(TEXT("Timeline"), 1);
	Click(TEXT("Aftermath again"));
	Check(TEXT("Once more from the start"), [this] { return True(TEXT("Playing"), Scene().bPlaying && Scene().GetTime() < 0) + True(TEXT("Gone"), !Tagged(TEXT("Aftermath again"))); });
	Click(TEXT("Close up"));
	Do([this] { Scene().bAutoRate = false, Scene().Rate = 1e5; });
	Until(60, [this] { return !Scene().bPlaying; });
	Wait(1);
	Check(TEXT("First one sees how it ends"), [this] { return True(TEXT("Close up"), Rig().GetView() == AImpactPawn::EView::CloseUp); });
	Until(10, [this] { return Rig().IsMap(); });
	Click(TEXT("Aftermath again"));
	Wait(0.3);
	Check(TEXT("Again from the start, and from where it was watched"), [this] { return True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("Close up"), Rig().GetView() == AImpactPawn::EView::CloseUp); });
	ToTheEnd();
	Wait(4);
	Check(TEXT("Somebody who goes to the end by hand stays where they are"), [this] { return True(TEXT("Close up"), Rig().GetView() == AImpactPawn::EView::CloseUp); });
	Do([this] { Scene().Restart(); });
	Check(TEXT("It says that some of it is missing"), [this] { return True(TEXT("Cut"), Scene().WasCut()) + True(TEXT("Offers the rest"), Tagged(TEXT("Work out the rest")).IsValid()); });
	Click(TEXT("Work out the rest"));
	Wait(1);
	Check(TEXT("The rest is worked out from the start"), [this, Is] {
		const impact::FluidProgress P = Scene().GetFluid()->Progress();
		return True(TEXT("Working"), Is(EState::Working)) + True(TEXT("Afresh"), !P.cut && !P.finished) + True(TEXT("Not cut any more"), !Scene().WasCut());
	});
	Click(TEXT("Cancel waiting"));

	// The tsunami is the last thing to be worked out, and nobody has to wait for it.
	Watch(TEXT("eltanin"));
	Until(60, [this] { return Scene().GetOcean()->IsRunning() && !Scene().IsGrowing(); });
	Check(TEXT("It can be started before the tsunami is worked out"), [this, Is] {
		return True(TEXT("Working"), Is(EState::Working)) + True(TEXT("Start now"), Tagged(TEXT("Start now")).IsValid()) + True(TEXT("One way out"), !Tagged(TEXT("Stop here"))) + True(TEXT("An honest total"), Scene().Readying().Share() < 0.9);
	});
	Shot(TEXT("waiting_start_now"));
	Click(TEXT("Start now"));
	Check(TEXT("And the tsunami goes on"), [this, Is] { return True(TEXT("Off"), Is(EState::Off)) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("Still at it"), Scene().GetOcean()->IsRunning()); });
	Check(TEXT("The log says what is going on"), [] {
		FString Log;
		const bool bThere = FFileHelper::LoadFileToString(Log, *(FImpactLog::Folder() / TEXT("Simulator.log")), FFileHelper::EHashOptions::None, FILEREAD_AllowWrite);
		return True(TEXT("There"), bThere) + True(TEXT("Asteroid"), Log.Contains(TEXT("Now: asteroid"))) + True(TEXT("Tsunami"), Log.Contains(TEXT("Begins: sea")));
	});

	// No jokes where people died.
	Watch(TEXT("hiroshima"));
	Wait(4);
	Shot(TEXT("waiting_solemn"));
	Until(90, [Is] { return Is(EState::Done); });
	Click(TEXT("Play it"));
	Do([this] { Scene().bAutoRate = false, Scene().Rate = 1e4; });
	Until(60, [this] { return Scene().bPlayedOut; });
	Wait(0.6);
	Shot(TEXT("waiting_solemn_end"));
	for (const TCHAR* Id : {TEXT("tunguska"), TEXT("carrington"), TEXT("tohoku2011")})
	{
		Watch(Id);
		Wait(3);
		Shot(FString::Printf(TEXT("waiting_%s"), Id));
		Until(120, [Is] { return Is(EState::Done); });
		Check(FString::Printf(TEXT("%s is worked out"), Id), [Is, this] { return True(TEXT("Done"), Is(EState::Done)) + True(TEXT("Nothing left to do"), Scene().GetProgress().Tasks().IsEmpty()); });
		Do([this] { Scene().Play(); });
		Wait(0.5);
	}

	// And as it was before, for those who would rather watch it grow.
	Take(TEXT("weapon"));
	Enter(TEXT("Yield"), TEXT("0.7 Mt")); // whatever has been worked out before is still known
	Do([] { FImpactReady::Want(false); });
	Click(TEXT("Simulate"));
	Wait(0.3);
	Check(TEXT("Without it, it plays at once"), [this, Is] { return True(TEXT("Off"), Is(EState::Off)) + True(TEXT("Playing"), Scene().bPlaying); });
	Until(20, [this] { return Tagged(TEXT("Stop working")).IsValid(); });
	Shot(TEXT("waiting_none"));
	Click(TEXT("Stop working"));
	Wait(1);
	Check(TEXT("What is being worked out can be stopped"), [this] { return True(TEXT("Stopped"), !Scene().CanStop()) + True(TEXT("No button"), !Tagged(TEXT("Stop working"))) + True(TEXT("Cut"), Scene().WasCut()); });
	Click(TEXT("Change it"));
	Click(TEXT("Simulate"));
	Check(TEXT("The same once more is not cut"), [this] { return True(TEXT("Whole"), !Scene().WasCut()); });
	Until(20, [this] { return Scene().CanStop(); });
	Check(TEXT("But worked out afresh"), [this] { return True(TEXT("Working"), Scene().CanStop()); });
	Do([] { ImpactBake::Restore(); });
}

// Pre-baked ready-made results open at once with the same numbers as live, and changing a slider works it out again.
void FImpactControls::PlanBaked()
{
	using EState = FImpactReady::EState;
	const auto Is = [this](EState What) { return Scene().Readying().GetState() == What; };
	struct FLiveRef
	{
		FString RootDir, RoDir, CacheDir, Stamp;
		double SunWorld = 0, PassLast = 0, PassWorld = 0;
		double BlastP = 0, BlastArea = 0, CloudTop = 0, Killed = 0;
		double StartedAt = 0, BakedSunS = 0, BakedDarkS = 0, BakedTungS = 0;
	};
	const TSharedRef<FLiveRef> Ref = MakeShared<FLiveRef>();

	Do([Ref] {
		Ref->RootDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Controls/BakedTest"));
		Ref->RoDir = Ref->RootDir / TEXT("Ro");
		Ref->CacheDir = Ref->RootDir / TEXT("Cache");
		IFileManager::Get().DeleteDirectory(*Ref->RootDir, false, true);
		IFileManager::Get().MakeDirectory(*Ref->RoDir, true);
		IFileManager::Get().MakeDirectory(*Ref->CacheDir, true);
		Ref->Stamp = TEXT("0123456789abcdef0123456789abcdef");
		ImpactBake::Override(TEXT(""), TEXT(""), TEXT(""), 0);
		FImpactReady::Want(true);
	});

	// 1. Work out three ready-made events live and save their results into the small baked folder.
	Watch(TEXT("sunout"));
	Until(60, [Is] { return Is(EState::Done); });
	Do([this, Ref] {
		const FImpactSunlight::FKnown* K = Scene().Sunlight().Known();
		if (K && K->Years)
		{
			Ref->SunWorld = K->Years->world(3650);
			impact::BakeStore Tool;
			Tool.configureTool(std::string(TCHAR_TO_UTF8(*Ref->RoDir)));
			Tool.saveSunYears(*K->Years, 3);
		}
	});

	Watch(TEXT("dark"));
	Until(60, [Is] { return Is(EState::Done); });
	Do([this, Ref] {
		const FImpactPass::FKnown* K = Scene().Passing().Known();
		if (K && K->Pass)
		{
			Ref->PassLast = K->Pass->lastDays();
			Ref->PassWorld = K->Pass->world(FMath::Min(3650.0, K->Pass->lastDays()));
			impact::BakeStore Tool;
			Tool.configureTool(std::string(TCHAR_TO_UTF8(*Ref->RoDir)));
			Tool.saveStarPass(*K->Pass, 3);
		}
	});

	Watch(TEXT("tunguska"));
	Until(90, [Is] { return Is(EState::Done); });
	Do([this, Ref] {
		const impact::BlastMap* Map = Scene().Sim().simulatedBlast();
		const impact::CloudFilm* Film = Scene().GetCloud()->GetFilm();
		const TOptional<FImpactShare> Dead = Scene().KilledInAll();
		Ref->BlastP = Scene().Sim().overpressureAt(10000, 0);
		Ref->BlastArea = Map ? Map->windArea(35) : 0;
		Ref->CloudTop = Film && !Film->frames.empty() ? Film->frames.back().cloudTopM : 0;
		Ref->Killed = Dead ? Dead->Killed : -1;
		impact::BakeStore Tool;
		Tool.configureTool(std::string(TCHAR_TO_UTF8(*Ref->RoDir)));
		if (Map)
			Tool.saveBlast(Scene().GetScenario(), *Map, 1.0, 3);
		if (Film)
		{
			if (std::optional<impact::CloudCause> Cause = impact::CloudCause::fromImpact(Scene().Sim()))
			{
				Cause->damp = impact::snapDamp(impact::dampAt(Scene().LatitudeDeg, Scene().LongitudeDeg));
				Tool.saveCloud(*Cause, Cause->energyJ > 0 ? 128 : 192, *Film, 3);
			}
		}
		impact::writeBakeStamp(std::string(TCHAR_TO_UTF8(*Ref->RoDir)), std::string(TCHAR_TO_UTF8(*Ref->Stamp)));
	});

	// 2. Point at the small baked folder + temp cache, clear in-memory caches, and re-open the same events.
	Do([this, Ref] {
		Scene().GetBlast()->ClearCache();
		Scene().GetCloud()->ClearCache();
		ImpactBake::Override(Ref->RoDir, Ref->CacheDir, Ref->Stamp, impact::kBakeDesktopCapBytes);
	});
	Do([Ref] { Ref->StartedAt = FPlatformTime::Seconds(); });
	Watch(TEXT("sunout"));
	Until(15, [Is] { return Is(EState::Done); });
	Do([Ref] { Ref->BakedSunS = FPlatformTime::Seconds() - Ref->StartedAt; });
	Check(TEXT("Baked sunout opens at once with matching temperature"), [this, Is, Ref] {
		const FImpactSunlight::FKnown* K = Scene().Sunlight().Known();
		const double NowWorld = K && K->Years ? K->Years->world(3650) : 1e9;
		return True(TEXT("Done"), Is(EState::Done))
			+ True(TEXT("Fast"), Ref->BakedSunS < 4)
			+ Same(TEXT("World C"), NowWorld, Ref->SunWorld, 0.01);
	});

	Do([Ref] { Ref->StartedAt = FPlatformTime::Seconds(); });
	Watch(TEXT("dark"));
	Until(15, [Is] { return Is(EState::Done); });
	Do([Ref] { Ref->BakedDarkS = FPlatformTime::Seconds() - Ref->StartedAt; });
	Check(TEXT("Baked dark pass opens at once with matching orbit and temperature"), [this, Is, Ref] {
		const FImpactPass::FKnown* K = Scene().Passing().Known();
		const double Last = K && K->Pass ? K->Pass->lastDays() : 0;
		const double World = K && K->Pass ? K->Pass->world(FMath::Min(3650.0, Last)) : 1e9;
		return True(TEXT("Done"), Is(EState::Done))
			+ True(TEXT("Fast"), Ref->BakedDarkS < 4)
			+ Same(TEXT("Days"), Last, Ref->PassLast, 0.01)
			+ Same(TEXT("World C"), World, Ref->PassWorld, 0.01);
	});

	Do([this, Ref] {
		Scene().GetBlast()->ClearCache();
		Scene().GetCloud()->ClearCache();
		Ref->StartedAt = FPlatformTime::Seconds();
	});
	Watch(TEXT("tunguska"));
	Until(15, [Is] { return Is(EState::Done); });
	Do([Ref] { Ref->BakedTungS = FPlatformTime::Seconds() - Ref->StartedAt; });
	Check(TEXT("Baked tunguska opens at once with matching blast, cloud and deaths"), [this, Is, Ref] {
		const impact::BlastMap* Map = Scene().Sim().simulatedBlast();
		const impact::CloudFilm* Film = Scene().GetCloud()->GetFilm();
		const TOptional<FImpactShare> Dead = Scene().KilledInAll();
		const double NowP = Scene().Sim().overpressureAt(10000, 0);
		const double NowArea = Map ? Map->windArea(35) : 0;
		const double NowTop = Film && !Film->frames.empty() ? Film->frames.back().cloudTopM : 0;
		const double NowKilled = Dead ? Dead->Killed : -1;
		return True(TEXT("Done"), Is(EState::Done))
			+ True(TEXT("Fast"), Ref->BakedTungS < 4)
			+ True(TEXT("Has blast"), Map != nullptr)
			+ True(TEXT("Has cloud"), Film != nullptr)
			+ Same(TEXT("Blast Pa"), NowP, Ref->BlastP, FMath::Max(1.0, 0.005 * FMath::Abs(Ref->BlastP)))
			+ Same(TEXT("Wind area"), NowArea, Ref->BlastArea, FMath::Max(1.0, 0.005 * FMath::Abs(Ref->BlastArea)))
			+ Same(TEXT("Cloud top"), NowTop, Ref->CloudTop, FMath::Max(1.0, 0.005 * FMath::Abs(Ref->CloudTop)))
			+ Same(TEXT("Killed"), NowKilled, Ref->Killed, 0.5);
	});

	// 3. Changing a slider goes back to working it out live, and writes the finished result to the cache.
	Click(TEXT("Play it"));
	Wait(0.2);
	Click(TEXT("Change it"));
	Wait(0.2);
	Enter(TEXT("Diameter"), TEXT("75 m"));
	Click(TEXT("Simulate"));
	Wait(0.25);
	Check(TEXT("Changed slider goes back to working it out"), [this, Is] {
		return True(TEXT("Working"), Is(EState::Working))
			+ True(TEXT("Simulating"), Scene().GetBlast()->IsWorking() || Scene().GetCloud()->IsWorking());
	});
	Until(90, [Is] { return Is(EState::Done); });
	Wait(1.0);
	Check(TEXT("Finished user run is saved to writable cache"), [Ref] {
		TArray<FString> Cached;
		IFileManager::Get().FindFilesRecursive(Cached, *Ref->CacheDir, TEXT("*.bake"), true, false);
		return True(TEXT("Cached files written"), Cached.Num() >= 1);
	});

	Do([Ref] {
		ImpactBake::Restore();
		IFileManager::Get().DeleteDirectory(*Ref->RootDir, false, true);
	});

	// 4. With the files that ship with the app, no ready-made event is worked out again. What is lands in an empty folder.
	if (const FString Shipped = ImpactBake::Shipped(); !Shipped.IsEmpty())
	{
		// The years after a small stone, or one that boils the sea away, take a moment in the background, so they are not among the files.
		static const TSet<FString> NoYears = {TEXT("chelyabinsk"), TEXT("tunguska"), TEXT("barringer"), TEXT("2024yr4"), TEXT("giant")};
		Do([this] { Scene().SetFluid(true, 7); }); // as it is for everybody
		Do([Ref, Shipped] { ImpactBake::Override(Shipped, Ref->CacheDir, UTF8_TO_TCHAR(ImpactBake::CurrentStamp().c_str()), impact::kBakeDesktopCapBytes); });
		for (const TCHAR* Which : {TEXT("may2024"), TEXT("turkey2023"), TEXT("burst2022"), TEXT("nepal2015"), TEXT("chelyabinsk"), TEXT("tohoku2011"), TEXT("haiti2010"), TEXT("sumatra2004"), TEXT("flare2004"), TEXT("pinatubo"),
			TEXT("quebec1989"), TEXT("alaska1964"), TEXT("tsar_bomba"), TEXT("valdivia1960"), TEXT("castle_bravo"), TEXT("nagasaki"), TEXT("hiroshima"), TEXT("tunguska"), TEXT("sanfrancisco1906"), TEXT("carrington"), TEXT("tambora"),
			TEXT("barringer"), TEXT("toba"), TEXT("eltanin"), TEXT("ries"), TEXT("chicxulub"), TEXT("cascadia"), TEXT("shakeout"), TEXT("nankai"), TEXT("gnomon"), TEXT("sundial"), TEXT("miss2012"), TEXT("2024yr4"), TEXT("wr104"),
			TEXT("yellowstone"), TEXT("betelgeuse"), TEXT("levy"), TEXT("swarm"), TEXT("dark"), TEXT("taken"), TEXT("oval"), TEXT("furnace"), TEXT("moon"), TEXT("planet"), TEXT("slow"), TEXT("still"), TEXT("sudden"), TEXT("quarter"),
			TEXT("hangs"), TEXT("near"), TEXT("brighter"), TEXT("dimmer"), TEXT("sunout"), TEXT("giant")})
		{
			const TSharedRef<double> Busy = MakeShared<double>(0);
			Do([Ref, Busy] {
				IFileManager::Get().DeleteDirectory(*Ref->CacheDir, false, true);
				Ref->StartedAt = *Busy = FPlatformTime::Seconds();
			});
			Watch(Which);
			Until(300, [this, Is, Busy] {
				if (Is(EState::Working) || !Scene().GetProgress().Tasks().IsEmpty())
					*Busy = FPlatformTime::Seconds();
				return FPlatformTime::Seconds() > *Busy + 1;
			});
			Check(FString::Printf(TEXT("\"%s\" opens with what came with the app"), Which), [Ref, Busy, bNoYears = NoYears.Contains(Which)] {
				TArray<FString> Again;
				IFileManager::Get().FindFilesRecursive(Again, *Ref->CacheDir, TEXT("*.bake"), true, false);
				FString Names;
				for (const FString& One : Again)
					if (!bNoYears || !FPaths::GetCleanFilename(One).StartsWith(TEXT("dark_")))
						Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + FPaths::GetCleanFilename(One);
				const double Took = *Busy - Ref->StartedAt;
				UE_LOG(LogTemp, Display, TEXT("BAKED ready after %.1f s"), Took);
				return (Names.IsEmpty() ? FString() : FString::Printf(TEXT("worked out again: %s. "), *Names)) + (Took < 10 ? FString() : FString::Printf(TEXT("%.1f s. "), Took));
			});
		}
	}
	Do([this, Ref] {
		Scene().SetFluid(false, 5);
		FImpactReady::Want(false);
		ImpactBake::Restore();
		IFileManager::Get().DeleteDirectory(*Ref->RootDir, false, true);
	});
}

// What people want to know first: what it would do to them, and to the town next to theirs.
void FImpactControls::PlanAsk()
{
	static const TCHAR* const All[] = {TEXT("time"), TEXT("killers"), TEXT("wave"), TEXT("indoors"), TEXT("safe"), TEXT("towns"), TEXT("fallout"), TEXT("years"), TEXT("power"), TEXT("radio"), TEXT("normal"), TEXT("closer"), TEXT("really")};
	const auto Home = [this](const TCHAR* Name, double Latitude, double Longitude) { Do([this, Name, Latitude, Longitude] { Scene().SetHome({Name, Latitude, Longitude}); }); };
	// Opens the page about the user's place at the end of it all, sees that it asks just these, and opens each of them.
	const auto Look = [this](const FString& Name, const FString& Asks) {
		const TSharedRef<double> Busy = MakeShared<double>(FPlatformTime::Seconds()); // one thing can wait for another, so nothing may start for a while
		Do([Busy] { *Busy = FPlatformTime::Seconds(); });
		Until(300, [this, Busy] {
			if (!Scene().GetProgress().Tasks().IsEmpty())
				*Busy = FPlatformTime::Seconds();
			return FPlatformTime::Seconds() > *Busy + 1.5;
		});
		ToTheEnd();
		Do([this] { Mode.Panel->ShowPage(EPage::Place); });
		Wait(2.5); // for the towns
		Shot(FString::Printf(TEXT("ask_%s"), *Name));
		Check(FString::Printf(TEXT("%s: the questions that fit"), *Name), [this, Asks] {
			FString Seen;
			for (const TCHAR* One : All)
				if (Tagged(FString(TEXT("Ask ")) + One))
					Seen += (Seen.IsEmpty() ? TEXT("") : TEXT(" ")) + FString(One);
			return True(*Seen, Seen == Asks) + CutOff();
		});
		TArray<FString> Each;
		Asks.ParseIntoArray(Each, TEXT(" "));
		for (const FString& One : Each)
		{
			Click(TEXT("Ask ") + One);
			Wait(0.2);
			Reveal([this, One] { return Tagged(TEXT("Ask ") + One); });
			Shot(FString::Printf(TEXT("ask_%s_%s"), *Name, *One));
			Check(FString::Printf(TEXT("%s, %s: the answer fits"), *Name, *One), [this] { return CutOff(); });
		}
	};

	// Straight from the first screen, with the bomb right above.
	Do([this] {
		Scene().SetHome({});
		Mode.Panel->GoTo(EScreen::Start);
	});
	Click(TEXT("Me bomb"));
	Enter(TEXT("Home"), TEXT("lyon"));
	Wait(0.5);
	Check(TEXT("One click sets off a bomb overhead"), [this] { return True(TEXT("A bomb"), Scene().IsNuclear()) + True(TEXT("Results"), Mode.Panel->GetScreen() == EScreen::Results) + Same(TEXT("Metres away"), Scene().ObserverM, 0, 1) + Same(TEXT("Yield"), Scene().Attack().Plan().Weapon.yieldKt, 300); });
	Look(TEXT("bomb"), TEXT("time killers indoors safe towns closer really"));
	Do([this] { Mode.Panel->ShowPage(EPage::Damage); });
	Shot(TEXT("ask_bomb_damage"));
	Do([this] { Mode.Panel->ShowPage(EPage::Place); });

	// The town next to it, and back.
	Click(TEXT("Ask towns"));
	Until(20, [this] { return Tagged(TEXT("Town 1")).IsValid(); });
	Click(TEXT("Town 1"));
	Wait(1);
	Check(TEXT("The next town is one click away"), [this] { return True(TEXT("Somewhere else"), Scene().ObserverM > 1000 && Scene().ObserverM < 1e5) + True(TEXT("A way back"), Tagged(TEXT("Back home")).IsValid()) + CutOff(); });
	Shot(TEXT("ask_bomb_town"));
	Click(TEXT("Back home"));
	Wait(0.5);
	Check(TEXT("And so is the way back"), [this] { return Same(TEXT("Metres away"), Scene().ObserverM, 0, 1) + True(TEXT("No way back needed"), !Tagged(TEXT("Back home"))); });
	Click(TEXT("Ask safe"));
	Until(30, [this] { return Tagged(TEXT("Go there")).IsValid(); });
	Shot(TEXT("ask_bomb_safe"));
	Click(TEXT("Go there"));
	Wait(1);
	Check(TEXT("The nearest safe town is safe"), [this] { return True(TEXT("Further away"), Scene().ObserverM > 5000) + Same(TEXT("Dying"), Scene().DiesAt(Scene().ObserverPlace().X, Scene().ObserverPlace().Y).Get(1), 0, 0.001); });
	Shot(TEXT("ask_bomb_safe_there"));
	Click(TEXT("Back home"));
	Click(TEXT("Ask closer"));
	Click(TEXT("Move 10"));
	Wait(0.5);
	Check(TEXT("The bomb can be moved from there"), [this] { return Same(TEXT("Metres away"), Scene().ObserverM, 10000, 60) + True(TEXT("Results"), Mode.Panel->GetScreen() == EScreen::Results); });
	Look(TEXT("bomb_10km"), TEXT("time safe towns closer really"));

	Do([this] { Mode.Panel->GoTo(EScreen::Start); });
	Wait(1);
	Shot(TEXT("ask_start"));
	Check(TEXT("The first screen fits with a place on it"), [this] { return CutOff(); });
	const auto Me = [this](const TCHAR* Which) {
		Do([this] { Mode.Panel->GoTo(EScreen::Start); });
		Click(FString(TEXT("Me ")) + Which);
	};
	Me(TEXT("asteroid"));
	Look(TEXT("asteroid"), TEXT("time killers indoors safe towns closer really"));
	Do([this] { Mode.Panel->ShowPage(EPage::Damage); });
	Shot(TEXT("ask_asteroid_damage"));
	Me(TEXT("quake"));
	Look(TEXT("quake"), TEXT("time safe towns closer really"));
	Do([this] { Mode.Panel->ShowPage(EPage::Damage); });
	Shot(TEXT("ask_quake_damage"));
	Me(TEXT("dinosaurs"));
	Look(TEXT("dinosaurs"), TEXT("time killers indoors safe towns years closer"));
	Do([this] { Mode.Panel->ShowPage(EPage::Damage); });
	Shot(TEXT("ask_dinosaurs_damage"));
	Me(TEXT("sun"));
	Look(TEXT("sun"), TEXT("time really"));

	Take(TEXT("weapon"));
	Click(TEXT("On the ground"));
	Enter(TEXT("Yield"), TEXT("300 kt"));
	Do([this] { Scene().LongitudeDeg = 4.4, Scene().LatitudeDeg = 45.757; });
	Click(TEXT("Simulate"));
	Look(TEXT("fallout"), TEXT("time killers indoors safe towns fallout closer really"));
	Home(TEXT("Sendai, Japan"), 38.268, 141.0);
	Watch(TEXT("tohoku2011"));
	Look(TEXT("tsunami"), TEXT("time wave safe towns"));
	Check(TEXT("The sea gets dangerous between the first wave and the highest one"), [this] {
		const impact::SeaAt* Here = Scene().GetOcean()->Home();
		return !Here ? FString(TEXT("no sea. ")) : True(*FString::Printf(TEXT("%.0f, %.0f and %.0f min"), Here->arrivalSeconds / 60, Here->highSeconds / 60, Here->peakSeconds / 60), Here->highSeconds >= Here->arrivalSeconds && Here->highSeconds <= Here->peakSeconds);
	});
	Home(TEXT("Quebec, Canada"), 46.8123, -71.2145);
	Watch(TEXT("carrington"));
	Look(TEXT("storm"), TEXT("power radio"));
	Home(TEXT("Denver, United States"), 39.74, -104.99);
	Watch(TEXT("yellowstone"));
	Look(TEXT("volcano"), TEXT("time indoors safe towns years normal really"));
	Watch(TEXT("wr104"));
	Look(TEXT("star"), TEXT("indoors normal really"));
	Home(TEXT("Vienne, France"), 45.525, 4.874);
}

void FImpactControls::PlanSmooth()
{
	const auto Say = [this](const TCHAR* What) { Do([What] { UE_LOG(LogTemp, Display, TEXT("FRAMES ---- %s"), What); }); };
	const auto Memory = [this] {
		for (const TCHAR* What : {TEXT("ListTextures"), TEXT("r.DumpRenderTargetPoolMemory"), TEXT("obj list -resourcesizesort"), TEXT("rhi.DumpMemory")})
			Do([this, What] { GEngine->Exec(Mode.GetWorld(), What); });
	};
	Memory();
	Do([] { FImpactPace::Pretend(1, 2); });
	Say(TEXT("settings"));
	Take(TEXT("weapon"));
	Enter(TEXT("Impact"), TEXT("lyon"));
	Enter(TEXT("Home"), TEXT("villeurbanne"));
	Wait(6);
	Say(TEXT("simulate"));
	Click(TEXT("Simulate"));
	Wait(25);
	Say(TEXT("from your place"));
	Click(TEXT("From your place"));
	Wait(15);
	Say(TEXT("map"));
	Click(TEXT("Map"));
	Wait(10);
	Say(TEXT("close up"));
	Click(TEXT("Close up"));
	Wait(15);
	Memory();
	Do([] { FImpactPace::Pretend(0, 2); });
}

// How long the graphics card takes for each kind of picture, and what is left of it on slower machines. A computer is told apart by its
// score in 3DMark Wild Life Extreme, which has to be given for this one: IMPACT_SCORE, or else that of an M5. An RTX 4070 took 4.2 times
// less than an M5 for these pictures, on average, so it counts as 36,000.
void FImpactControls::PlanSpeed()
{
	struct FDevice
	{
		const TCHAR* Name;
		double Score;
		int32 Size, Wide, High;
		bool bPicture;
	};
	// https://benchmarks.ul.com, the middle one of all results, on 28 December 2026
	static constexpr FDevice Devices[] = {{TEXT("iPhone 15"), 2887, 0, 2556, 1179, true}, {TEXT("iPhone 17"), 4707, 0, 2622, 1206, false}, {TEXT("iPad 2025"), 2651, 0, 2360, 1640, true}, {TEXT("iPad Air 2022"), 4876, 1, 2360, 1640, false},
		{TEXT("iPad Air 2025"), 5766, 1, 2360, 1640, true}, {TEXT("MacBook Air M5"), 8603, 2, 2560, 1664, true}};
	const FString Given = FPlatformMisc::GetEnvironmentVariable(TEXT("IMPACT_SCORE"));
	const double Mine = Given.IsEmpty() ? 8603 : FCString::Atod(*Given);
	const auto Pixels = [this] {
		FIntPoint Size;
		Mode.GetWorld()->GetGameViewport()->Viewport ? Size = Mode.GetWorld()->GetGameViewport()->Viewport->GetSizeXY() : Size;
		return Size;
	};
	const auto Picture = [this](const FString& Name) {
		Do([this, Name] { FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Controls") / FString::Printf(TEXT("%02d_%s.png"), ++Shots, *Name), true, false); });
		Wait(0.3);
	};
	const auto Tell = [this, Pixels](const FString& What) {
		Do([this, Pixels, What] {
			UE_LOG(LogTemp, Display, TEXT("SPEED %s: %.1f ms, %.1f ms a frame (game %.1f, drawing %.1f and %.1f), effort %.2f, %.0f%% of %d x %d"), *What, FImpactPace::UsualMs(), 1000 * FrameSeconds,
				FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(GRHIThreadTime), FImpactPace::Effort(), 100 * FImpactPace::Pixels(), Pixels().X, Pixels().Y);
		});
	};
	const auto Measure = [this, Mine, Pixels, Tell, Picture](const FString& Name) {
		Do([] { FImpactPace::Pretend(0, 3); });
		Wait(2);
		Tell(Name + TEXT(" whole"));
		Picture(TEXT("speed_") + Name);
		// What it goes to, in the log.
		Do([this] { GEngine->Exec(Mode.GetWorld(), TEXT("ProfileGPU")); });
		Wait(0.5);
		if (!FPlatformMisc::GetEnvironmentVariable(TEXT("IMPACT_DEVICES")).IsEmpty())
		{
			Wait(1); // it takes a while to write that down
			return;
		}
		for (const FDevice& D : Devices)
		{
			Do([Pixels, Mine, &D] { FImpactPace::Pretend(Mine / D.Score * D.Wide * D.High / FMath::Max(1, Pixels().X * Pixels().Y), D.Size); });
			Wait(5);
			Tell(Name + TEXT(" as on ") + D.Name);
			if (D.bPicture)
				Picture(FString::Printf(TEXT("speed_%s_%s"), *Name, *FString(D.Name).Replace(TEXT(" "), TEXT("_"))));
			if (&D == &Devices[2]) // the slowest one
			{
				Do([this] { GEngine->Exec(Mode.GetWorld(), TEXT("ProfileGPU")); });
				Wait(0.5);
			}
		}
		Do([] { FImpactPace::Pretend(0, 2); });
	};
	const auto At = [this](AImpactPawn::EView View, TFunction<double()> Seconds) {
		Do([this, View, Seconds] { Scene().bPlaying = false, Scene().SetTime(Seconds()), Rig().Show(View), Rig().Snap(); });
		Wait(1);
		Until(30, [this] { return !Scene().GetHouses()->IsWorking() && Scene().GetOverlay()->IsReady(); });
	};
	using EView = AImpactPawn::EView;
	const auto Clouded = [this] {
		Until(5, [this] { return Scene().GetCloud()->IsWorking(); });
		Until(240, [this] { return Scene().GetCloud()->IsReady(); });
	};
	const FString Which = FPlatformMisc::GetEnvironmentVariable(TEXT("IMPACT_SCENES")); // joined with +, and all of them without
	TArray<FString> Only;
	Which.ParseIntoArray(Only, TEXT("+"));
	const auto Wants = [&](const TCHAR* Name) { return Only.IsEmpty() || Only.Contains(Name); };
	// A picture that never came would be measured as an empty landscape, and look fast.
	const auto Open = [this](const TCHAR* Id) {
		Watch(Id);
		Check(FString::Printf(TEXT("\"%s\" is on the screen"), Id), [this] { return True(TEXT("Away from the first screen"), Mode.Panel->GetScreen() != SImpactPanel::EScreen::Start); });
	};
	Do([] {
		UE_LOG(LogTemp, Display, TEXT("SPEED of %s: %.0f"), *GRHIAdapterName, FImpactPace::Measure());
		GEngine->Exec(nullptr, TEXT("r.ProfileGPU.ShowUI 0")); // its window would lie over ours and take the clicks
	});
	if (Wants(TEXT("globe")))
		Measure(TEXT("globe"));
	if (Wants(TEXT("edges")))
		for (int32 Size = 0; Size < 4; ++Size)
		{
			Do([Size] { FImpactPace::Pretend(0, Size); });
			Wait(2);
			Tell(FString::Printf(TEXT("edges %d"), Size));
			Picture(FString::Printf(TEXT("speed_edges_%d"), Size));
			Do([Size] { FImpactPace::Pretend(1, Size); });
			Wait(6);
			Tell(FString::Printf(TEXT("edges %d in time"), Size));
			Picture(FString::Printf(TEXT("speed_edges_%d_in_time"), Size));
		}
	if (Wants(TEXT("bomb")))
	{
		Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
		Open(TEXT("hiroshima"));
		Do([this] {
			impact::NuclearScenario Bomb;
			Bomb.yieldKt = 300, Bomb.burstHeightM = 1500;
			Scene().LoadExplosion({"", "", Bomb, 45.76, 4.85});
		});
		Clouded();
		At(EView::Home, [] { return 0.3; });
		Measure(TEXT("town"));
		At(EView::Home, [] { return 60.0; });
		Measure(TEXT("cloud_from_town"));
		At(EView::CloseUp, [] { return 60.0; });
		Measure(TEXT("cloud"));
		At(EView::Map, [] { return 300.0; });
		Measure(TEXT("map"));
	}
	if (Wants(TEXT("city"))) // what each part of the town at ground zero takes
	{
		const auto Parts = [this](const TCHAR* Like, TFunction<void(UPrimitiveComponent&)> Change) {
			Do([this, Like = FString(Like), Change] {
				for (UPrimitiveComponent* Part : TInlineComponentArray<UPrimitiveComponent*>(&Scene()))
					if (Part->GetName().MatchesWildcard(Like))
						Change(*Part);
			});
		};
		const auto Hide = [](bool bOff) { return [bOff](UPrimitiveComponent& Part) { Part.SetHiddenInGame(bOff); }; };
		const auto Shade = [](bool bOn) { return [bOn](UPrimitiveComponent& Part) { Part.SetCastShadow(bOn); }; };
		const auto Always = [](bool bOn) { return [bOn](UPrimitiveComponent& Part) { Part.SetBoundsScale(bOn ? 50 : 1); }; }; // so that nothing is ever out of sight
		const TCHAR* const Trees[] = {TEXT("CityRound"), TEXT("CityTall"), TEXT("CitySpreading"), TEXT("CitySpruce"), TEXT("CityPine"), TEXT("CityPalm")};
		const auto Try = [&](const FString& Name) {
			Wait(1.5);
			Tell(Name);
		};
		Open(TEXT("hiroshima"));
		for (const auto [Size, High] : {std::pair(3, TEXT("large")), std::pair(2, TEXT("laptop")), std::pair(1, TEXT("tablet"))})
			for (const bool bLow : {false, true})
			{
				Do([this, Size] {
					FImpactPace::Pretend(0, Size);
					impact::NuclearScenario Bomb;
					Bomb.yieldKt = 15, Bomb.burstHeightM = 580;
					Scene().LoadExplosion({"", "", Bomb, 34.3955 + 1e-4 * Size, 132.4536}); // a step aside, so that the town is laid out again for this size
				});
				Clouded();
				At(EView::CloseUp, [] { return -1.0; });
				Do([this, bLow] {
					if (bLow)
						Rig().Orbit(30, -28), Rig().Zoom(6);
				});
				Until(120, [this] { return !Scene().GetHills()->IsLoading() && !Scene().GetImagery()->IsLoading() && !Scene().GetCity()->IsWorking() && !Scene().GetCity()->IsGrowing(); });
				const FString From = FString::Printf(TEXT("city %s %s "), High, bLow ? TEXT("low") : TEXT("high"));
				Try(From + TEXT("whole"));
				Picture(TEXT("speed_") + From.Replace(TEXT(" "), TEXT("_")) + TEXT("whole"));
				Parts(TEXT("CityWide*"), Always(true));
				Try(From + TEXT("drawn behind the camera too"));
				Parts(TEXT("CityWide*"), Always(false));
				for (const TCHAR* Tree : Trees)
					Parts(Tree, Shade(false));
				Try(From + TEXT("no shadows of the trees"));
				Parts(TEXT("CityWide*"), Shade(false));
				Try(From + TEXT("no shadows of the outskirts either"));
				Parts(TEXT("CityWide*"), Hide(true));
				Try(From + TEXT("no outskirts"));
				for (const TCHAR* Tree : Trees)
					Parts(Tree, Hide(true));
				Try(From + TEXT("no trees either"));
				Parts(TEXT("City"), Hide(true));
				Try(From + TEXT("no houses at all"));
				Parts(TEXT("City*"), Shade(true));
				Parts(TEXT("City*"), Hide(false));
			}
		Do([] { FImpactPace::Pretend(0, 2); });
	}
	if (Wants(TEXT("weather")))
	{
		Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}); });
		Open(TEXT("hiroshima"));
		for (const auto [Hour, Name] : {std::pair(14, TEXT("weather_day")), std::pair(0, TEXT("weather_night"))})
		{
			Do([this, Hour] { Scene().SetHour(Hour), Scene().SetCover(FImpactSky::ECover::Some); });
			At(EView::Home, [] { return -1.0; });
			Wait(3);
			Measure(Name);
		}
		Do([this] { Scene().SetCover(FImpactSky::ECover::Clear); });
	}
	if (Wants(TEXT("debris")))
	{
		Do([this] { Scene().SetHome({TEXT("Lyon"), 45.757, 4.79}), Scene().SetHour(0), Scene().SetCover(FImpactSky::ECover::Clear); });
		Open(TEXT("chicxulub"));
		Until(150, [this] { return Scene().GetFluid()->Progress().finished; });
		At(EView::Home, [] { return 2500.0; });
		Measure(TEXT("debris"));
	}
	if (Wants(TEXT("loading")))
	{
		Do([] { FImpactReady::Want(true); });
		Open(TEXT("giant"));
		for (int32 i = 0; i < 4; ++i)
		{
			Wait(3);
			Tell(FString::Printf(TEXT("loading %d"), i));
		}
		Do([this] { GEngine->Exec(Mode.GetWorld(), TEXT("ProfileGPU")); });
		Wait(4);
		Picture(TEXT("speed_loading"));
		Press(EKeys::Escape);
		Do([] { FImpactReady::Want(false); });
	}
	if (Wants(TEXT("lights")))
	{
		Do([this] { Scene().SetHome({TEXT("Quebec, Canada"), 46.8, -71.2}); });
		Open(TEXT("carrington"));
		At(EView::Home, [this] { return Scene().SolarAtHome().seenBest; });
		Measure(TEXT("northern_lights"));
	}
	if (Wants(TEXT("volcano")))
	{
		Open(TEXT("pinatubo"));
		Until(5, [this] { return !Scene().GetProgress().Tasks().IsEmpty(); });
		Until(60, [this] { return Scene().GetProgress().Tasks().IsEmpty(); });
		At(EView::CloseUp, [] { return 3 * 3600.0; });
		Measure(TEXT("volcano"));
	}
	if (Wants(TEXT("giant")))
	{
		Do([this] { Scene().SetFluid(true, 5); });
		Open(TEXT("giant"));
		Until(900, [this] { return Scene().GetFluidProgress() > 0.35; });
		At(EView::Planet, [] { return 110.0; });
		Until(20, [this] { return Scene().GetFluid()->IsPictureCurrent(); });
		Measure(TEXT("giant"));
	}
	Check(TEXT("Something was measured"), [] { return True(TEXT("Graphics time"), FImpactPace::GpuMs() > 0); });
}

// Only pictures of the northern lights, which take a while to get right.
void FImpactControls::PlanLights()
{
	const auto At = [this](const TCHAR* Name, bool bSpace, TFunction<double()> Seconds) {
		Do([this, bSpace, Seconds] {
			Scene().bPlaying = false;
			Scene().SetTime(Seconds());
			bSpace ? Rig().ShowPlanet() : Rig().LookFromHome();
			Rig().Snap();
		});
		Wait(0.7);
		Shot(FString(TEXT("lights_")) + Name);
	};
	const auto Best = [this] { return Scene().Solar().Storm().strongestSeconds(); };
	const auto Seen = [this] { return Scene().SolarAtHome().seenBest; };
	Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); });
	Watch(TEXT("carrington"));
	At(TEXT("1859_space"), true, Best);
	At(TEXT("1859_flare"), true, [] { return 60.0; });
	At(TEXT("1859_geneva"), false, Seen);
	Do([this] { Scene().SetHome({TEXT("Quebec, Canada"), 46.8, -71.2}); });
	At(TEXT("1859_quebec"), false, Seen);
	At(TEXT("1859_quebec_day"), false, [this] { return Scene().Solar().Storm().strongestSeconds() + 9 * 3600; });
	Do([this] { Scene().SetHome({TEXT("Miami, United States"), 25.8, -80.2}); });
	At(TEXT("1859_miami"), false, Seen);
	Watch(TEXT("may2024"));
	At(TEXT("2024_space"), true, Best);
	Do([this] { Scene().SetHome({TEXT("Geneva, Switzerland"), 46.2, 6.15}); });
	At(TEXT("2024_geneva"), false, Seen);
}

// Storms from the Sun: the real ones, then one of the user's own.
void FImpactControls::PlanSolar()
{
	using ESetup = AImpactScene::ESetup;
	const auto Storm = [this]() -> const impact::SolarStorm& { return Scene().Solar().Storm(); };
	const auto At = [this](TFunction<double()> Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds()); Rig().Snap(); });
		Wait(0.7);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	for (const char* Id : {"miss2012", "carrington"})
	{
		Watch(UTF8_TO_TCHAR(Id));
		Check(FString::Printf(TEXT("\"%s\" in the list"), UTF8_TO_TCHAR(Id)), [this, Id] {
			return True(TEXT("The one that was picked"), Scene().Solar().Famous() && !FCStringAnsi::Strcmp(Scene().Solar().Famous(), Id)) + True(TEXT("A storm"), Scene().IsSolar() && !Scene().IsFluid()) + True(TEXT("Playing"), Scene().bPlaying) +
				True(TEXT("Seen from space"), Rig().IsPlanet()) + True(TEXT("What is known about it"), Tagged(TEXT("In reality")).IsValid());
		});
		Click(TEXT("In reality"));
		Shot(FString::Printf(TEXT("solar_%s"), UTF8_TO_TCHAR(Id)));
	}
	Do([this] { Mode.Panel->ShowPage(SImpactPanel::EPage::Place); Scene().SetHome({TEXT("Angeles"), 15.15, 120.58}); });
	Wait(0.3);
	Check(TEXT("Only the storm itself is drawn where nobody sees its lights"), [this] { return True(TEXT("The storm"), Text(ImpactText::Say(TEXT("Strength of the storm"))).IsValid()) + True(TEXT("No choice"), !Tagged(TEXT("Lights here")).IsValid()); });
	Shot(TEXT("solar_0_no_lights"));
	Do([this] { Scene().SetHome({TEXT("Ishinomaki"), 38.4344, 141.303}); });
	Wait(0.3);
	Check(TEXT("And both where somebody does"), [this] { return True(TEXT("Lights"), Text(ImpactText::Say(TEXT("The lights in the sky here"))).IsValid()) + True(TEXT("The choice"), Tagged(TEXT("Lights here")).IsValid()); });
	At([] { return 60.0; }, TEXT("solar_1_flare"));
	CheckLit(TEXT("The day side is lit, seen from space"));
	At([Storm] { return 0.6 * Storm().arrivalSeconds(); }, TEXT("solar_2_way"));
	At([Storm] { return Storm().strongestSeconds(); }, TEXT("solar_3_height"));
	Click(TEXT("From your place"));
	At([this] { return Scene().SolarAtHome().seenBest; }, TEXT("solar_4_there"));
	Check(TEXT("It is night there, with lights"), [this] { return True(TEXT("Dark"), FVector::DotProduct(Scene().ToSun(), Scene().ObserverOut()) < -0.1) + True(TEXT("Overhead"), Scene().SolarAtHome().seenDeg > 80); });
	Click(TEXT("Map"));
	ColourBy(TEXT("A storm from the Sun"), {impact::Layer::Lights, impact::Layer::Power, impact::Layer::Radio});
	Click(TEXT("Colour nothing"));
	At([Storm] { return Storm().strongestSeconds(); }, TEXT("solar_5_edge"));
	Do([this] { Rig().TurnMap(-30, 160); Rig().Snap(); });
	Wait(0.7);
	Shot(TEXT("solar_5_far"));
	CheckLit(TEXT("The map has daylight on the far side of the Earth"));
	Click(TEXT("Damage"));
	Shot(TEXT("solar_6_damage"));
	Click(TEXT("From space"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(Scene().StartTime()); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); });
	Until(150, [this] { return !Scene().bPlaying; });
	Check(TEXT("The whole storm goes by in half a minute to two minutes"), [this] { const double Took = FPlatformTime::Seconds() - Saved; return True(*FString::Printf(TEXT("%.0f seconds"), Took), Took > 30 && Took < 120); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a storm can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("hours.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("solar"));
	Check(TEXT("A storm from the Sun, on the map"), [this] { return True(TEXT("Storm"), Scene().IsSolar()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("Map"), Rig().IsMap()) + True(TEXT("No place to pick for it"), !Scene().bPlacing); });
	Enter(TEXT("Home"), TEXT("lyon"));
	Click(TEXT("Night"));
	const auto Height = [this, Storm] { return impact::sunHeight(45.75, 4.85, Storm().dayOf(Storm().strongestSeconds())); };
	Check(TEXT("Night at its height, in Lyon"), [Height] { return True(*FString::Printf(TEXT("The sun is down: %.2f"), Height()), Height() < -0.3); });
	Enter(TEXT("Cloud speed"), TEXT("3000"));
	Check(TEXT("A faster cloud, and it is still night"), [this, Height] { return Same(TEXT("Speed"), Scene().Solar().Scenario().cloudKmS, 3000) + True(TEXT("Night"), Height() < -0.3); });
	Enter(TEXT("Flare"), TEXT("M5"));
	Check(TEXT("The class of the flare can be typed"), [this] { return Same(TEXT("Class"), Scene().Solar().Scenario().flareX, 0.5); });
	Enter(TEXT("Flare"), TEXT("X20"));
	Check(TEXT("And a larger one"), [this] { return Same(TEXT("Class"), Scene().Solar().Scenario().flareX, 20); });
	Enter(TEXT("South"), TEXT("80"));
	Shot(TEXT("solar_7_settings"));
	Click(TEXT("Day"));
	Check(TEXT("Day at its height"), [Height] { return True(TEXT("The sun is up"), Height() > 0.2); });
	Click(TEXT("Night"));
	Click(TEXT("More solar"));
	Click(TEXT("December"));
	Enter(TEXT("Shield"), TEXT("30%"));
	Check(TEXT("The time of the year and the Earth's own field"), [this, Height] { return Same(TEXT("Day"), Scene().Solar().Scenario().day, 355) + Same(TEXT("Field"), Scene().Solar().Scenario().shield, 0.3, 0.001) + True(TEXT("Still night"), Height() < -0.3); });
	Shot(TEXT("solar_8_more"));
	Click(TEXT("Simulate"));
	Until(10, [this] { return Scene().GetTime() > -300; });
	Check(TEXT("It starts by itself"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().bPlaying); });
	Click(TEXT("From your place"));
	At([this] { return Scene().SolarAtHome().seenBest; }, TEXT("solar_9_lyon"));
	Click(TEXT("The storm"));
	Shot(TEXT("solar_9_chart"));
	Take(TEXT("quake"));
	Check(TEXT("An earthquake has a place of its own"), [this] { return True(TEXT("Quake"), Scene().IsQuake()); });
	Do([this] { Scene().SetObserver(50000); });
}

// An Earth that turns more and more slowly.
void FImpactControls::PlanStill()
{
	using ESetup = AImpactScene::ESetup;
	using impact::StillEarth;
	constexpr double Year = 365.25 * 86400;
	const auto Known = [this]() -> const FImpactStill::FKnown* { return Scene().Slowed().Known(); };
	const auto Ready = [this, Known] { Until(60, [this, Known] { return Known() && Scene().Slowed().Lives(0) && Scene().GetProgress().Tasks().IsEmpty(); }); };
	const auto At = [this](double Years, const TCHAR* Name) {
		Do([this, Years] { Scene().bPlaying = false; Scene().SetTime(Years * Year); Rig().Snap(); });
		Wait(1.2);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	Watch(TEXT("still"));
	Ready();
	Check(TEXT("The Earth stands still, from the list"), [this, Known] {
		return True(TEXT("An Earth that slows down"), Scene().IsStill() && !Scene().IsFluid()) + True(TEXT("Seen from space"), Rig().GetView() == AImpactPawn::EView::Planet) + (Known() ? Same(TEXT("Land in the end"), Known()->World(0).landShare, 0.245, 0.01) : FString(TEXT("Not worked out")));
	});
	At(0, TEXT("still_1_today"));
	CheckLit(TEXT("The Earth is lit, seen from space"));
	At(2, TEXT("still_1_two_years"));
	At(5, TEXT("still_1_half"));
	At(10, TEXT("still_1_end"));
	Click(TEXT("Damage"));
	Shot(TEXT("still_2_damage"));
	Click(TEXT("Your place"));
	Check(TEXT("London goes under within the first years"), [this] {
		const std::optional<double> When = Scene().Slowed().Known()->Earth->changesAt(51.51, -0.13, true);
		return True(TEXT("London stands in"), Scene().GetStand() && Scene().GetStand()->Name == TEXT("London")) + True(TEXT("It does"), When && Scene().Slowed().Slowing().secondsAt(*When) < Year) + True(TEXT("The verdict"), Scene().FloodM() > 2000);
	});
	Click(TEXT("Air"));
	Shot(TEXT("still_2_air"));
	Click(TEXT("Sea"));
	Click(TEXT("Map"));
	At(10, TEXT("still_3_map"));
	ColourBy(TEXT("A still Earth"), {impact::Layer::Height, impact::Layer::Breath});
	At(0, TEXT("still_3_map_today"));
	Click(TEXT("Colour nothing"));
	At(10, TEXT("still_3_coasts"));
	Do([this] { Rig().TurnMap(150, -50); Rig().Snap(); });
	Wait(0.7);
	Shot(TEXT("still_3_far"));
	// The moment that the sea comes, seen from there.
	Click(TEXT("From your place"));
	At(0, TEXT("still_4_before"));
	Do([this] {
		const FImpactStill& Slowed = Scene().Slowed();
		Scene().SetTime(Slowed.Slowing().secondsAt(*Slowed.Known()->Earth->changesAt(51.51, -0.13, true)) + 6 * 86400);
		Rig().Snap();
	});
	Wait(1.5);
	Shot(TEXT("still_4_comes"));
	Check(TEXT("The sea stands between the houses"), [this] { const double Deep = Scene().FloodM(); return True(*FString::Printf(TEXT("%.1f m"), Deep), Deep > 0.5 && Deep < 40); });
	Check(TEXT("One sees the water from above"), [this] {
		// Unreal draws only the front of a triangle, so the ground at home has to be wound the way that the globe is.
		const auto Upwards = [this](const TCHAR* Name) {
			TInlineComponentArray<UProceduralMeshComponent*> Meshes(&Scene());
			for (UProceduralMeshComponent* Mesh : Meshes)
				if (const FProcMeshSection* S = Mesh->GetName() == Name ? Mesh->GetProcMeshSection(0) : nullptr)
				{
					const int32 First = S->ProcIndexBuffer.Num() / 2 / 3 * 3;
					const auto At = [S, First](int32 i) { return S->ProcVertexBuffer[S->ProcIndexBuffer[First + i]].Position; };
					return FMath::Sign(FVector::DotProduct(FVector::CrossProduct(At(1) - At(0), At(2) - At(0)), At(0) + FVector(0, 0, impact::kEarthRadiusM * 100)));
				}
			return 0.0;
		};
		return True(TEXT("The globe is there"), Upwards(TEXT("Ground")) != 0) + Same(TEXT("Which way it faces"), Upwards(TEXT("HomeGround")), Upwards(TEXT("Ground")));
	});
	At(3, TEXT("still_4_sea"));
	Click(TEXT("From space"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(0); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); });
	Until(120, [this] { return !Scene().bPlaying; });
	Check(TEXT("It takes 40 to 60 seconds to watch"), [this] { const double Took = FPlatformTime::Seconds() - Saved; return True(*FString::Printf(TEXT("%.0f seconds"), Took), Took > 40 && Took < 60); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a still Earth can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("years.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});
	Watch(TEXT("slow"));
	Ready();
	At(5, TEXT("still_5_slow"));
	Check(TEXT("A day of 30 hours"), [this] { return Same(TEXT("Hours"), StillEarth::dayHours(Scene().Turning()), 30, 0.01) + True(TEXT("People who must leave"), FMath::IsWithin(Scene().Slowed().Lives(Scene().Turning())->drowned, 1e9, 1.3e9)); });

	// All at once: the sea and the air run on.
	const auto Rush = [this] { return Scene().Slowed().Rush(); };
	Watch(TEXT("sudden"));
	Until(90, [this, Rush] { return Rush() && Rush()->progress().finished && Scene().Slowed().Toll() && Scene().GetProgress().Tasks().IsEmpty(); });
	Check(TEXT("The sudden stop is worked out"), [this, Rush] {
		if (!Rush() || !Rush()->progress().finished)
			return FString(TEXT("Not finished"));
		return True(TEXT("Hours"), FMath::IsNearlyEqual(Scene().EndTime(), 120.0 * 3600)) + True(TEXT("Most of the land goes under"), Rush()->whole(12 * 3600).landWet > 0.85);
	});
	for (const double Hour : {0.0, 0.2, 1.0, 3.0, 6.0, 12.0, 24.0, 48.0, 120.0})
		At(Hour * 3600 / Year, *FString::Printf(TEXT("rush_1_%05.1f"), Hour));
	At(3 * 3600 / Year, TEXT("rush_1_three"));
	Click(TEXT("Damage"));
	Shot(TEXT("rush_2_damage"));
	Click(TEXT("Your place"));
	Check(TEXT("The sea is in London within the hour"), [this, Rush] { const impact::SuddenStop::Story Here = Rush()->story(51.51, -0.13); return True(*FString::Printf(TEXT("%.0f s, %.0f m"), Here.comesS, Here.deepestM), Here.comesS > 0 && Here.comesS < 3600 && Here.deepestM > 1000) + CutOff(); });
	Shot(TEXT("rush_2_place"));
	Click(TEXT("Air"));
	Shot(TEXT("rush_2_air"));
	Click(TEXT("Sea"));
	Click(TEXT("Map"));
	At(2 * 3600 / Year, TEXT("rush_3_map"));
	ColourBy(TEXT("A sudden stop"), {impact::Layer::Height, impact::Layer::Wind});
	Click(TEXT("Colour nothing"));
	Click(TEXT("From your place"));
	At(-1 / Year, TEXT("rush_4_before"));
	Check(TEXT("Every house is down at once"), [this] { const UImpactHouses::FFate F = Scene().HousesAtHome(); return True(TEXT("Down"), F.Down == 1 && F.Strong == 1); });
	At(0.7 / Year, TEXT("rush_4_first"));
	At(5 / Year, TEXT("rush_4_five"));
	At(20 / Year, TEXT("rush_4_wind"));
	At(60 / Year, TEXT("rush_4_minute"));
	At(180 / Year, TEXT("rush_4_three_minutes"));
	const auto Dusty = [this] { const auto* Dust = Scene().FindComponentByClass<UExponentialHeightFogComponent>(); return Dust && Dust->IsVisible(); };
	Check(TEXT("The wind has filled the air with dust"), [this, Dusty] { return True(TEXT("Dust"), Dusty()) + True(TEXT("Darker than by day"), Scene().FindComponentByClass<UDirectionalLightComponent>()->Intensity < 0.05); });
	Do([this, Rush] { Scene().SetTime(Rush()->story(51.51, -0.13).comesS + 20); Rig().Snap(); });
	Wait(1.5);
	Shot(TEXT("rush_4_comes"));
	Check(TEXT("The water stands around the observer"), [this] { const double Deep = Scene().FloodM(); return True(*FString::Printf(TEXT("%.1f m"), Deep), Deep > 0.5); });
	Click(TEXT("From space"));
	Check(TEXT("From space the air is clear"), [this, Dusty] { return True(TEXT("No dust"), !Dusty()) + Same(TEXT("The Sun"), Scene().FindComponentByClass<UDirectionalLightComponent>()->Intensity, 5); });
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(0); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); });
	Until(150, [this] { return !Scene().bPlaying; });
	Check(TEXT("The first days take 30 to 90 seconds to watch"), [this] { const double Took = FPlatformTime::Seconds() - Saved; return True(*FString::Printf(TEXT("%.0f seconds"), Took), Took > 30 && Took < 90); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a sudden stop can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("first_days.json"), TEXT("hours.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("still"));
	Click(TEXT("At once"));
	Check(TEXT("It can stop at once"), [this] { return True(TEXT("Sudden"), Scene().Slowed().Slowing().sudden) + CutOff(); });
	Shot(TEXT("rush_5_setup"));
	Click(TEXT("Slowly"));
	Check(TEXT("Its settings, beside the map"), [this] { return True(TEXT("Still"), Scene().IsStill()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + CutOff(); });
	Shot(TEXT("still_6_setup"));
	Enter(TEXT("Turning"), TEXT("50"));
	Check(TEXT("The speed can be typed"), [this] { return Same(TEXT("Turning"), Scene().Slowed().Slowing().turning, 0.5, 1e-6); });
	Enter(TEXT("Turning"), TEXT("120"));
	Check(TEXT("It cannot turn faster"), [this] { return True(TEXT("Said so"), !ErrorShown(TEXT("Turning")).IsEmpty()) + Same(TEXT("Turning"), Scene().Slowed().Slowing().turning, 0.5, 1e-6); });
	Enter(TEXT("Slowing years"), TEXT("80"));
	Check(TEXT("The time can be typed"), [this] { return Same(TEXT("Years"), Scene().Slowed().Slowing().years, 80, 1e-6); });
	Enter(TEXT("Home"), TEXT("quito"));
	Click(TEXT("Simulate"));
	Ready();
	At(80, TEXT("still_7_quito"));
	Check(TEXT("High above the sea on the equator"), [this] {
		const FVector2D Here = Scene().ObserverPlace();
		const StillEarth::Spot Spot = Scene().Slowed().Known()->Earth->at(Here.X, Here.Y, Scene().Turning(), true);
		return True(TEXT("Dry"), !Spot.water && Scene().FloodM() == 0) + True(*FString::Printf(TEXT("%.0f m, %.0f kPa"), Spot.aboveSeaM, Spot.airKPa), Spot.aboveSeaM > 4000 && Spot.airKPa < 60) + CutOff();
	});
	Do([this] { Scene().SetHome({}); });
}

// A Sun that goes out or changes: the imagined ones, then one of the user's own.
// The cold years after a large asteroid.
void FImpactControls::PlanDark()
{
	const auto Lyon = [this](double Metres) {
		Do([this, Metres] {
			impact::Scenario S;
			S.diameterM = Metres, S.speedMps = 20000;
			Scene().LatitudeDeg = 45.76, Scene().LongitudeDeg = 4.84;
			Scene().SetScenario(S, true);
			Scene().bPlaying = false;
			Scene().SetHome({TEXT("Madrid, Spain"), 40.42, -3.7});
		});
	};
	const auto Known = [this]() -> const impact::DarkSpread* { return Scene().DarkYears() ? &Scene().DarkYears()->Years : nullptr; };
	const auto World = [Known](const impact::DarkYears& Y) { return Y.coldestWorld(); };
	Watch(TEXT("chicxulub"));
	Do([this] { Scene().SetHome({TEXT("London, England"), 51.5, -0.12}); Scene().bPlaying = false; });
	Trace("dark", 120, [Known] { return Known() != nullptr; });
	CheckTrace(TEXT("The years after have a progress bar"));
	Check(TEXT("Chicxulub makes a long winter"), [Known, World] {
		if (!Known())
			return FString(TEXT("not worked out"));
		const impact::Range Most = Known()->over(World);
		return True(*FString::Printf(TEXT("%.1f, %.1f and %.1f degrees"), Most.low, Most.best, Most.high), Known()->matters() && Most.low > 9 && Most.high < 27);
	});
	Click(TEXT("Damage"));
	Click(TEXT("Whole world"));
	Reveal([this] { return Tagged(TEXT("Years after everywhere")); });
	Shot(TEXT("dark_1_world"));
	Reveal([this] { return Tagged(TEXT("Coldest after")); });
	Shot(TEXT("dark_2_world_below"));
	Click(TEXT("Coldest after"));
	Check(TEXT("The button shows the cold on the map"), [this] { return True(TEXT("Cold"), Scene().GetOverlay()->Chosen == impact::Layer::Cooling) + True(TEXT("Map"), Rig().IsMap()); });
	Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("dark_3_map"));
	Click(TEXT("Your place"));
	Click(TEXT("Ask years"));
	Reveal([this] { return Tagged(TEXT("Years after here")); });
	Shot(TEXT("dark_4_here"));
	Lyon(1000);
	Check(TEXT("A new asteroid does not keep the cold of the last one"), [Known] { return True(TEXT("Nothing yet"), Known() == nullptr); });
	Until(60, [Known] { return Known() != nullptr; });
	Check(TEXT("One of a kilometre cools the world by a few degrees"), [this, Known, World] {
		return !Known() ? FString(TEXT("not worked out")) : True(*FString::Printf(TEXT("%.1f degrees"), Known()->over(World).best), Known()->over(World).best > 1 && Known()->over(World).best < 4) + True(TEXT("On the map"), Scene().GetOverlay()->Happens(Scene(), impact::Layer::Cooling));
	});
	Click(TEXT("Damage"));
	Click(TEXT("Whole world"));
	Reveal([this] { return Tagged(TEXT("Coldest after")); });
	Shot(TEXT("dark_5_kilometre"));
	Lyon(60);
	Until(60, [Known] { return Known() != nullptr; });
	Wait(0.5);
	Check(TEXT("One of sixty metres does not"), [this, Known] { return True(TEXT("Worked out"), Known() != nullptr) + True(TEXT("No winter"), !Scene().GetsDark()) + True(TEXT("Nothing about it in the panel"), !Tagged(TEXT("Years after everywhere")).IsValid()) + True(TEXT("Not on the map"), !Scene().GetOverlay()->Happens(Scene(), impact::Layer::Cooling)); });
	Click(TEXT("Your place"));
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

void FImpactControls::PlanComet()
{
	using EView = AImpactPawn::EView;
	const auto Ready = [this] { Until(120, [this] { return Scene().Comet().IsCurrent() && Scene().GetProgress().Tasks().IsEmpty(); }); };
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(FMath::Clamp(Seconds, Scene().StartTime(), Scene().EndTime())); Rig().Snap(); });
		Wait(1.2);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	const auto Shown = [this](int32 Which) {
		const impact::CometPiece& P = Scene().Comet().Pieces()[Which];
		return Same(TEXT("Piece"), Scene().Comet().Shown, Which, 0) + Same(TEXT("Latitude"), Scene().LatitudeDeg, P.latitudeDeg, 1e-9) + Same(TEXT("Longitude"), Scene().LongitudeDeg, P.longitudeDeg, 1e-9) + Same(TEXT("Angle"), Scene().GetScenario().angleDeg, P.angleDeg, 1e-9);
	};
	Watch(TEXT("levy"));
	Do([this] { Scene().SetHome({TEXT("Naples, Campania, Italy"), 40.8518, 14.2681}); });
	Ready();
	Check(TEXT("The comet of 1994 in the list"), [this, Shown] {
		const FImpactComet::FKnown* All = Scene().AllPieces();
		return !All ? FString(TEXT("Not worked out")) : True(TEXT("A comet in pieces"), Scene().IsComet()) + Same(TEXT("Pieces"), static_cast<double>(Scene().Comet().Pieces().size()), 20, 0) + Shown(0)
			+ True(*FString::Printf(TEXT("%.2f million killed"), All->Toll.killed / 1e6), All->Toll.killed > 5e5 && All->Toll.killed < 2e7) + True(TEXT("Rings"), All->Edges.Num() > 5);
	});
	Shot(TEXT("comet_1_close_a"));
	At(20, TEXT("comet_1_close_20"));
	At(90, TEXT("comet_1_close_90"));
	Click(TEXT("Damage"));
	Shot(TEXT("comet_1_damage"));
	Check(TEXT("The page about its damage fits"), [this] { return CutOff(); });
	Click(TEXT("Map"));
	Wait(3);
	Shot(TEXT("comet_1_map"));
	Click(TEXT("Your place"));
	Shot(TEXT("comet_1_place"));
	Check(TEXT("The page about one's place fits"), [this] { return CutOff(); });
	Check(TEXT("Its worst piece is found"), [this] {
		const impact::Comet::Here* H = Scene().PiecesAtHome();
		return !H ? FString(TEXT("Not worked out")) : True(*FString::Printf(TEXT("%d, %.0f km away at the least, %.2g killed"), H->worst + 1, H->closestM / 1000, H->killed), H->worst >= 0 && H->closestM < 1e6);
	});
	ClickAt([this] { const impact::CometPiece& P = Scene().Comet().Pieces()[7]; return PlaceOnScreen(P.latitudeDeg, P.longitudeDeg); });
	Wait(1);
	Check(TEXT("A click on the dot of a piece goes there"), [Shown] { return Shown(7); });
	Do([this] { Mode.Panel->ShowPiece(0); });
	Wait(4);
	Click(TEXT("Piece after"));
	Wait(4);
	Check(TEXT("The next piece"), [Shown] { return Shown(1); });
	Shot(TEXT("comet_2_next"));
	Check(TEXT("It keeps the map and the page"), [this] { return True(TEXT("Map"), Rig().GetView() == EView::Map) + True(TEXT("Not worked out again"), Scene().Comet().IsCurrent()); });
	Click(TEXT("Piece before"));
	Click(TEXT("Piece before"));
	Wait(4);
	Check(TEXT("Before the first comes the last"), [Shown] { return Shown(19); });
	Shot(TEXT("comet_2_last"));
	Reveal([this] { return Tagged(TEXT("Worst piece")); });
	Click(TEXT("Worst piece"));
	Wait(3);
	Check(TEXT("Straight to the worst one"), [this, Shown] { return Shown(Scene().PiecesAtHome()->worst) + True(TEXT("The button has done its work"), !Tagged(TEXT("Worst piece")).IsValid() || !Tagged(TEXT("Worst piece"))->GetVisibility().IsVisible()); });
	Ready();
	Shot(TEXT("comet_2_worst"));
	Click(TEXT("From your place"));
	At(5, TEXT("comet_3_home_005"));
	At(60, TEXT("comet_3_home_060"));
	At(400, TEXT("comet_3_home_400"));
	Click(TEXT("Map"));
	ColourBy(TEXT("A comet in pieces"), {impact::Layer::Pressure, impact::Layer::Wind, impact::Layer::Shaking, impact::Layer::Debris, impact::Layer::Death});
	// Of one piece only, for the others are hours away.
	Click(TEXT("Colour arrival"));
	Until(90, [this] { return Scene().GetOverlay()->IsReady(); });
	Check(TEXT("When the blast arrives is that of the piece that is shown"), [this] {
		const std::vector<impact::CometPiece>& Pieces = Scene().Comet().Pieces();
		const auto Near = [this](double Latitude, double Longitude) { return Scene().GetOverlay()->At(Scene(), Latitude + 0.5, Longitude).has_value(); };
		int32 Others = 0;
		for (const impact::CometPiece& Piece : Pieces)
			Others += FMath::Abs(FMath::FindDeltaAngleDegrees(Piece.longitudeDeg, Scene().LongitudeDeg)) > 80 && Near(Piece.latitudeDeg, Piece.longitudeDeg);
		return True(TEXT("There"), Near(Scene().LatitudeDeg, Scene().LongitudeDeg)) + Same(TEXT("Around others"), Others, 0, 0);
	});
	Shot(TEXT("colours_A_comet_in_pieces_arrival"));
	Click(TEXT("Colour nothing"));
	Do([this] { Scene().SetTime(Scene().EndTime()); Scene().bPlaying = true; });
	Wait(1);
	Shot(TEXT("comet_4_aftermath"));

	// The settings are those of the first piece, whichever was shown.
	Click(TEXT("Change it"));
	Wait(2);
	Check(TEXT("Back to its settings"), [this, Shown] { return Shown(0) + True(TEXT("Still a comet"), Scene().IsComet()) + Same(TEXT("Size"), Scene().GetScenario().diameterM, 500, 0) + CutOff(); });
	Shot(TEXT("comet_5_settings"));
	Enter(TEXT("Pieces"), TEXT("5"));
	Wait(1);
	Check(TEXT("Fewer pieces"), [this] { return Same(TEXT("Pieces"), static_cast<double>(Scene().Comet().Pieces().size()), 5, 0); });
	Enter(TEXT("Pieces"), TEXT("99"));
	Check(TEXT("But not too many"), [this] { return Same(TEXT("Pieces"), static_cast<double>(Scene().Comet().Pieces().size()), 5, 0) + True(TEXT("Says so"), !ErrorShown(TEXT("Pieces")).IsEmpty()); });
	Enter(TEXT("Comet lasts"), TEXT("2 days"));
	Check(TEXT("Within two days"), [this] { return Same(TEXT("Seconds"), Scene().Comet().Plan.Seconds, 2 * 86400, 1); });
	Enter(TEXT("Piece size"), TEXT("4 km"));
	Click(TEXT("Within minutes"));
	Wait(1);
	Check(TEXT("Straight in, and faster"), [this] {
		const std::vector<impact::CometPiece>& All = Scene().Comet().Pieces();
		return Same(TEXT("Speed"), Scene().GetScenario().speedMps, 51000, 0) + Same(TEXT("Size"), Scene().GetScenario().diameterM, 4000, 0) + True(TEXT("Within an hour"), All.back().seconds < 3600);
	});
	Reveal([this] { return Tagged(TEXT("Comet speed value")); });
	Enter(TEXT("Comet speed"), TEXT("12 km/s"));
	Check(TEXT("But not slower than it can come"), [this] { return Same(TEXT("Speed"), Scene().GetScenario().speedMps, 51000, 0) + True(TEXT("Says so"), !ErrorShown(TEXT("Comet speed")).IsEmpty()); });
	Enter(TEXT("Comet speed"), TEXT("30 km/s"));
	Shot(TEXT("comet_5_straight"));
	Click(TEXT("Simulate"));
	Ready();
	Until(90, [this] { return Scene().GetsDark(); });
	Check(TEXT("Five of 4 km: years of cold"), [this] {
		if (!Scene().GetsDark())
			return FString(TEXT("Not worked out"));
		const double Colder = Scene().DarkYears()->Years.best->coldestWorld();
		return True(*FString::Printf(TEXT("%.1f degrees"), Colder), Colder > 3 && Colder < 9);
	});
	Click(TEXT("Whole world"));
	Shot(TEXT("comet_6_world"));
	Check(TEXT("The page about the world fits"), [this] { return CutOff(); });
	Click(TEXT("Map"));
	Wait(3);
	ColourBy(TEXT("A large comet in pieces"), {impact::Layer::SkyHeat, impact::Layer::Cooling, impact::Layer::Death});
	Click(TEXT("Colour nothing"));
	Click(TEXT("Damage"));
	Shot(TEXT("comet_6_damage"));

	// An asteroid keeps settings of its own.
	Click(TEXT("Change it"));
	Take(TEXT("asteroid"));
	Wait(1);
	Check(TEXT("And back to an asteroid"), [this] { return True(TEXT("Not a comet"), !Scene().IsComet() && Scene().IsRock()) + True(TEXT("Not its size"), Scene().GetScenario().diameterM != 4000); });
	Take(TEXT("comet"));
	Wait(1);
	Check(TEXT("And to the comet again"), [this] { return True(TEXT("A comet"), Scene().IsComet()) + Same(TEXT("Size"), Scene().GetScenario().diameterM, 4000, 0) + Same(TEXT("Pieces"), static_cast<double>(Scene().Comet().Pieces().size()), 5, 0); });
	Watch(TEXT("swarm"));
	Ready();
	Click(TEXT("Map"));
	Wait(3);
	Shot(TEXT("comet_7_swarm"));
	Check(TEXT("Thirteen within minutes"), [this] { return Same(TEXT("Pieces"), static_cast<double>(Scene().Comet().Pieces().size()), 13, 0) + CutOff(); });
	for (const int32 Which : {4, 9})
	{
		Do([this, Which] { Mode.Panel->ShowPiece(Which); });
		Ready();
		Shot(FString::Printf(TEXT("comet_7_swarm_%d"), Which + 1));
	}
	Take(TEXT("weapon"));
	Check(TEXT("A bomb after a comet"), [this] { return True(TEXT("No comet"), !Scene().IsComet() && Scene().IsNuclear()); });
}

void FImpactControls::PlanMoon()
{
	using ESetup = AImpactScene::ESetup;
	constexpr double Hour = 3600, Day = 86400;
	const auto Sea = [this] { return Scene().Nearing().Sea(); };
	const auto Ready = [this, Sea] { Until(120, [this, Sea] { return Sea() && Sea()->progress().finished && Scene().Nearing().Toll() && Scene().GetProgress().Tasks().IsEmpty(); }); };
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(FMath::Clamp(Seconds, Scene().StartTime(), Scene().EndTime())); Rig().Snap(); });
		Wait(1.2);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	const auto Name = [this] { return FString(Scene().Nearing().Imagined() ? Scene().Nearing().Imagined() : "none"); };
	// Whether the middle of the Moon is in the picture, beside the panel, and not behind the Earth.
	const auto Seen = [this] {
		const FVector Middle(0, 0, -impact::kEarthRadiusM), There = Middle + Scene().ToMoon() * Scene().MoonAway(), Eye = Player().PlayerCameraManager->GetCameraLocation() / 100;
		FVector2D Pixel;
		int32 Wide = 0, High = 0;
		Player().GetViewportSize(Wide, High);
		if (!Player().ProjectWorldLocationToScreen(There * 100, Pixel) || Pixel.X < 404.0 / 1600 * Wide || Pixel.X > Wide || Pixel.Y < 0 || Pixel.Y > High)
			return false;
		const FVector To = (There - Eye).GetSafeNormal(), Down = Middle - Eye;
		const double Along = FVector::DotProduct(Down, To);
		return Along < 0 || (Down - To * Along).Size() > impact::kEarthRadiusM || Along > FVector::Dist(There, Eye);
	};
	for (const TCHAR* Which : {TEXT("near"), TEXT("hangs"), TEXT("quarter")})
	{
		Watch(Which);
		Ready();
		Check(FString::Printf(TEXT("\"%s\" in the list"), Which), [this, Which, Name] {
			return True(TEXT("The one that was picked"), Name() == Which) + True(TEXT("A Moon that comes closer"), Scene().IsMoon() && !Scene().IsFluid()) + True(TEXT("Seen from space"), Rig().GetView() == AImpactPawn::EView::Planet) + CutOff();
		});
		At(0, *FString::Printf(TEXT("moon_1_%s_a"), Which));
		for (const double Hours : {60.0, 72.0, 74.0, 76.0, 78.0, 90.0, 120.0})
		{
			At(Hours * Hour, *FString::Printf(TEXT("moon_1_%s_%03.0f"), Which, Hours));
			Check(FString::Printf(TEXT("\"%s\": the Moon is in the picture after %.0f hours, or new"), Which, Hours), [this, Seen] {
				const double Now = Scene().GetTime(), Apart = FMath::Abs(FMath::UnwindDegrees(Scene().Nearing().Moon().moon(Now).longitudeDeg - Scene().Nearing().Moon().sunAt(Now).longitudeDeg));
				return True(*FString::Printf(TEXT("Beside the Earth, or %.0f degrees from the Sun"), Apart), Seen() || Apart < 60);
			});
		}
		Do([this] { Scene().bAutoRate = true; Scene().SetTime(72 * Hour); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); Shares = {0, 0}; });
		Until(30, [this, Seen] { Shares.X += Seen(), Shares.Y += 1; return FPlatformTime::Seconds() > Saved + 12; });
		Check(FString::Printf(TEXT("\"%s\": the Moon is in the picture most of the time while it runs"), Which), [this] { Scene().bPlaying = false; return True(*FString::Printf(TEXT("%.0f%%"), 100 * Shares.X / Shares.Y), Shares.X > 0.6 * Shares.Y); });
		Wait(3);
		Check(FString::Printf(TEXT("\"%s\": whoever stops the clock sees the Moon, if it is not new"), Which), [this, Seen] {
			const double Now = Scene().GetTime(), Apart = FMath::Abs(FMath::UnwindDegrees(Scene().Nearing().Moon().moon(Now).longitudeDeg - Scene().Nearing().Moon().sunAt(Now).longitudeDeg));
			return True(*FString::Printf(TEXT("In the picture, or %.0f degrees from the Sun"), Apart), Seen() || Apart < 60);
		});
		Click(TEXT("Damage"));
		Shot(FString::Printf(TEXT("moon_2_%s_damage"), Which));
		Check(FString::Printf(TEXT("\"%s\": the page fits"), Which), [this] { return CutOff(); });
		Click(TEXT("Your place"));
		Shot(FString::Printf(TEXT("moon_2_%s_place"), Which));
		Reveal([this] { return Tagged(TEXT("Tide here")); });
		Shot(FString::Printf(TEXT("moon_2_%s_tide"), Which));
		if (FCString::Strcmp(Which, TEXT("near")))
			continue;
		// Its tides come so far inland that there is a coast near La Paz, 4,000 m above it.
		const TSharedRef<AImpactScene::FHome> Was = MakeShared<AImpactScene::FHome>();
		Do([this, Was] { *Was = Scene().GetHome(); Scene().SetHome({TEXT("La Paz, Bolivia"), -16.5, -68.15}); });
		Wait(0.5);
		Check(TEXT("Where it stays dry, the chart shows the coast"), [this] { return True(TEXT("The coast"), Text(ImpactText::Say(TEXT("How high the sea rises on the nearest coast"))).IsValid()); });
		Do([this, Was] { Scene().SetHome(*Was); });
		Wait(0.5);
	}
	// The one at 100,000 km, which is the last of them.
	Check(TEXT("Its tides"), [this, Sea] {
		if (!Sea() || !Sea()->extremes() || !Scene().Nearing().Toll())
			return FString(TEXT("Not worked out"));
		const impact::Tides::Toll& Wet = *Scene().Nearing().Toll();
		return True(*FString::Printf(TEXT("%.0f million people"), Wet.flooded / 1e6), Wet.flooded > 2e7 && Wet.flooded < 2e9) + True(*FString::Printf(TEXT("%.2f%% of the land"), 100 * Wet.land), Wet.land > 0.002 && Wet.land < 0.06);
	});
	At(90 * Hour, TEXT("moon_3_space"));
	CheckLit(TEXT("The Earth is lit, seen from space"));
	Click(TEXT("Map"));
	At(90 * Hour, TEXT("moon_3_map"));
	ColourBy(TEXT("A Moon that comes closer"), {impact::Layer::Level, impact::Layer::Height});
	Click(TEXT("Colour nothing"));
	Shot(TEXT("moon_3_coasts"));

	// From the ground, with the near one: a day and a night of it, and the Moon in front of the Sun.
	Watch(TEXT("near"));
	Ready();
	Do([this] { Scene().SetHome({TEXT("Singapore"), 1.29, 103.85}); });
	Wait(1);
	Check(TEXT("The sea comes to a town that has only water around it on a coarse map"), [this] { return True(TEXT("It comes"), Scene().SeaComesS() > 0); });
	Do([this] { Scene().SetHome({TEXT("Madrid"), 40.42, -3.70}); });
	Wait(1);
	Click(TEXT("From your place"));
	for (const double Hours : {0.0, 40.0, 60.0, 72.0, 73.0, 74.0, 75.0, 76.0, 77.0, 78.0, 80.0, 82.0, 84.0, 86.0, 88.0, 90.0})
	{
		At(Hours * Hour, *FString::Printf(TEXT("moon_4_ground_%03.0f"), Hours));
		Check(FString::Printf(TEXT("From the ground after %.0f hours"), Hours), [this, Seen] {
			const FVector Up = Scene().ObserverOut();
			return True(TEXT("The Moon is in the picture if it is up"), Seen() || FVector::DotProduct(Scene().ToMoon() * Scene().MoonAway() - Up * impact::kEarthRadiusM, Up) < 0);
		});
	}
	// Seen from Madrid it passes below the Sun, so near is it. Not from Cairo.
	Do([this] { Scene().SetHome({TEXT("Cairo, Egypt"), 30.06, 31.25}); });
	Wait(1);
	Do([this] {
		// The first time that the Moon stands before the Sun there.
		const FVector2D Place = Scene().ObserverPlace();
		Saved = -1;
		for (double T = 0; T < Scene().EndTime() && Saved < 0; T += 240)
			if (Scene().Nearing().Moon().hides(Place.X, Place.Y, T) > 0.999)
				Saved = T;
		// That can last for a few minutes only, so go to the middle of it.
		double Last = Saved;
		while (Saved > 0 && Scene().Nearing().Moon().hides(Place.X, Place.Y, Last) > 0.999)
			Last += 10;
		while (Saved > 0 && Scene().Nearing().Moon().hides(Place.X, Place.Y, Saved) > 0.999)
			Saved -= 10;
		Saved = (Saved + Last) / 2;
	});
	Check(TEXT("The Moon hides the Sun there"), [this] { return True(TEXT("It does"), Saved > 0); });
	for (const double Later : {-600.0, -150.0, 0.0, 600.0})
	{
		Do([this, Later] { Scene().SetTime(FMath::Max(0.0, Saved + Later)); Rig().Snap(); });
		Wait(1.5);
		Shot(FString::Printf(TEXT("moon_5_eclipse_%05.0f"), Later + 600));
	}
	Click(TEXT("Map"));
	ColourBy(TEXT("A near Moon"), {impact::Layer::Flood});
	Click(TEXT("Colour nothing"));
	Click(TEXT("From space"));
	Do([this] { Scene().SetTime(FMath::Max(0.0, Saved)); /* the Moon stands before the Sun */ Rig().Snap(); });
	Wait(1.5);
	Shot(TEXT("moon_5_eclipse_space"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(0); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); });
	Until(240, [this] { return !Scene().bPlaying; });
	Check(TEXT("It takes two minutes or so to watch"), [this] { const double Took = FPlatformTime::Seconds() - Saved; return True(*FString::Printf(TEXT("%.0f seconds"), Took), Took > 60 && Took < 200); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a near Moon can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* File : {TEXT("summary.json"), TEXT("hours.csv")})
			Problem += True(File, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / File)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("moon"));
	Wait(1);
	Check(TEXT("Its settings, beside the map"), [this] { return True(TEXT("Moon"), Scene().IsMoon()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("No place to pick for it"), !Scene().bPlacing) + CutOff(); });
	Shot(TEXT("moon_6_setup"));
	Enter(TEXT("Moon distance"), TEXT("60000"));
	Check(TEXT("How far away can be typed"), [this] { return Same(TEXT("Metres"), Scene().Nearing().Moon().distanceM, 6e7, 1); });
	Enter(TEXT("Moon distance"), TEXT("9000"));
	Check(TEXT("Not so near that it breaks"), [this] { return True(TEXT("Said so"), !ErrorShown(TEXT("Moon distance")).IsEmpty()) + Same(TEXT("Metres"), Scene().Nearing().Moon().distanceM, 6e7, 1); });
	Enter(TEXT("Moon comes"), TEXT("1"));
	Check(TEXT("How long it takes can be typed"), [this] { return Same(TEXT("Days"), Scene().Nearing().Moon().comesDays, 1); });
	Enter(TEXT("Home"), TEXT("mumbai"));
	Wait(1);
	Shot(TEXT("moon_6_sixty"));
	Click(TEXT("Simulate"));
	Trace("tides", 120, [Sea] { return Sea() && Sea()->progress().finished; });
	CheckTrace(TEXT("The tides have a progress bar"));
	Ready();
	At(60 * Hour, TEXT("moon_7_mumbai"));
	Check(TEXT("The sea comes to Mumbai"), [this, Sea] { const impact::Tides::Story Here = Sea()->story(19.08, 72.88); return True(*FString::Printf(TEXT("%.0f m"), Here.deepestM), Here.deepestM > 20) + Same(TEXT("It lasts ten days"), Scene().EndTime() / Day, 10) + CutOff(); });
	Take(TEXT("quake"));
	Check(TEXT("The Moon is gone for an earthquake"), [this] { return True(TEXT("Quake"), Scene().IsQuake()) + True(TEXT("Not of the Moon"), !Scene().IsMoon()); });
	Do([this] { Scene().SetHome({}); Scene().SetObserver(50000); });
}

void FImpactControls::PlanSunlight()
{
	using ESetup = AImpactScene::ESetup;
	constexpr double Day = 86400, Year = 365.25 * Day;
	const auto Sun = [this]() -> const FImpactSunlight& { return Scene().Sunlight(); };
	const auto Ready = [this, Sun] { Until(60, [this, Sun] { return Sun().IsCurrent() && Scene().GetProgress().Tasks().IsEmpty(); }); };
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(FMath::Clamp(Seconds, Scene().StartTime(), Scene().EndTime())); Rig().Snap(); });
		Wait(1.2);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	const auto World = [this](double Seconds) { return Scene().Warm() ? Scene().Warm()->world(Seconds / Day) : 999.0; };
	for (const TCHAR* Which : {TEXT("brighter"), TEXT("dimmer"), TEXT("sunout")})
	{
		Watch(Which);
		Ready();
		Check(FString::Printf(TEXT("\"%s\" in the list"), Which), [this, Sun, Which] {
			return True(TEXT("The one that was picked"), Sun().Imagined() && FString(Sun().Imagined()) == Which) + True(TEXT("A Sun that changes"), Scene().IsSunlight() && !Scene().IsFluid()) + True(TEXT("Seen from space"), Rig().GetView() == AImpactPawn::EView::Planet) + CutOff();
		});
		At(200 * Year, *FString::Printf(TEXT("sunlight_1_%s"), Which));
		Click(TEXT("Damage"));
		Shot(FString::Printf(TEXT("sunlight_1_%s_damage"), Which));
		Check(FString::Printf(TEXT("\"%s\": the page fits"), Which), [this] { return CutOff(); });
		Click(TEXT("Your place"));
		Shot(FString::Printf(TEXT("sunlight_1_%s_place"), Which));
	}
	// The one that goes out, from the last light on.
	At(-3, TEXT("sunlight_2_before"));
	CheckLit(TEXT("The Earth is lit, seen from space"));
	At(1, TEXT("sunlight_2_dark"));
	At(1800, TEXT("sunlight_2_eyes"));
	At(30 * Day, TEXT("sunlight_2_month"));
	At(Year, TEXT("sunlight_2_year"));
	At(5 * Year, TEXT("sunlight_2_five"));
	At(20 * Year, TEXT("sunlight_2_twenty"));
	Check(TEXT("The world freezes"), [this, World] { return True(*FString::Printf(TEXT("%.1f, %.1f and %.1f degrees"), World(-3), World(Year), World(20 * Year)), World(0) > 13 && World(Year) < 0 && World(Year) > -20 && World(20 * Year) < -120); });
	Click(TEXT("Map"));
	At(30 * Day, TEXT("sunlight_3_map"));
	ColourBy(TEXT("A Sun that goes out"), {impact::Layer::Celsius, impact::Layer::Change});
	At(5 * Year, TEXT("sunlight_3_five"));
	Click(TEXT("Colour nothing"));
	Shot(TEXT("sunlight_3_snow"));
	Click(TEXT("From your place"));
	At(-3, TEXT("sunlight_4_before"));
	At(0.5, TEXT("sunlight_4_dark"));
	At(60, TEXT("sunlight_4_minute"));
	At(1800, TEXT("sunlight_4_eyes"));
	At(60 * Day, TEXT("sunlight_4_snow"));
	At(3 * Year, TEXT("sunlight_4_years"));
	Click(TEXT("From space"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(Scene().StartTime()); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); });
	Until(200, [this] { return !Scene().bPlaying; });
	Check(TEXT("It takes half a minute to two minutes to watch"), [this] { const double Took = FPlatformTime::Seconds() - Saved; return True(*FString::Printf(TEXT("%.0f seconds"), Took), Took > 30 && Took < 120); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a Sun that goes out can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("months.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("sunlight"));
	Check(TEXT("Its settings, beside the map"), [this] { return True(TEXT("Sunlight"), Scene().IsSunlight()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("No place to pick for it"), !Scene().bPlacing) + CutOff(); });
	Shot(TEXT("sunlight_5_setup"));
	Enter(TEXT("Sunlight"), TEXT("80"));
	Check(TEXT("How much is left can be typed"), [this, Sun] { return Same(TEXT("Share"), Sun().Change().share, 0.8, 1e-6); });
	Enter(TEXT("Sunlight"), TEXT("150"));
	Check(TEXT("Not more than the sea can take"), [this, Sun] { return True(TEXT("Said so"), !ErrorShown(TEXT("Sunlight")).IsEmpty()) + Same(TEXT("Share"), Sun().Change().share, 0.8, 1e-6); });
	Enter(TEXT("Sunlight years"), TEXT("40"));
	Check(TEXT("How long it takes can be typed"), [this, Sun] { return Same(TEXT("Years"), Sun().Change().years, 40, 1e-6); });
	Click(TEXT("December"));
	Check(TEXT("The time of the year"), [this, Sun] { return Same(TEXT("Day"), Sun().Change().day, 355); });
	Enter(TEXT("Home"), TEXT("singapore"));
	Ready();
	Shot(TEXT("sunlight_6_eighty"));
	Click(TEXT("Simulate"));
	At(40 * Year, TEXT("sunlight_7_singapore"));
	Check(TEXT("It fades step by step"), [this, Sun] { return Same(TEXT("Half way"), Sun().Known()->Years->share(20 * 365.25), 0.9, 1e-6) + Same(TEXT("Starts at"), Scene().StartTime(), 0) + CutOff(); });
	Take(TEXT("quake"));
	Check(TEXT("Today's Sun again for an earthquake"), [this] { return True(TEXT("Quake"), Scene().IsQuake()) + True(TEXT("Nothing of the other"), !Scene().Warm()); });
	Do([this] { Scene().SetHome({}); Scene().SetObserver(50000); });
}

// A star that passes: the imagined ones, then one of the user's own.
void FImpactControls::PlanPass()
{
	using ESetup = AImpactScene::ESetup;
	constexpr double Year = 365.25 * 86400;
	const auto Pass = [this]() -> const FImpactPass& { return Scene().Passing(); };
	const auto Ready = [this, Pass] { Until(60, [this, Pass] { return Pass().IsCurrent() && Scene().GetProgress().Tasks().IsEmpty(); }); };
	const auto At = [this](double Years, const TCHAR* Name) {
		Do([this, Years] { Scene().bPlaying = false; Scene().SetTime(FMath::Clamp(Years * Year, Scene().StartTime(), Scene().EndTime())); Rig().Snap(); });
		Wait(1.2);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		Shot(Name);
	};
	using EFate = impact::Fate;
	const TPair<const char*, EFate> Fates[] = {{"taken", EFate::WithTheStar}, {"oval", EFate::WithTheSun}, {"furnace", EFate::WithTheSun}, {"moon", EFate::WithTheSun}, {"planet", EFate::WithTheSun}, {"dark", EFate::Alone}};
	for (const TPair<const char*, EFate>& One : Fates)
	{
		Watch(UTF8_TO_TCHAR(One.Key));
		Ready();
		Check(FString::Printf(TEXT("\"%s\" in the list"), UTF8_TO_TCHAR(One.Key)), [this, One, Pass] {
			if (!Pass().Known())
				return FString(TEXT("Not worked out"));
			const impact::StarPass& P = *Pass().Known()->Pass;
			const bool bMoon = !FCStringAnsi::Strcmp(One.Key, "moon");
			return True(TEXT("The one that was picked"), Pass().Imagined() && !FCStringAnsi::Strcmp(Pass().Imagined(), One.Key)) + True(TEXT("A passing star"), Scene().IsPass() && !Scene().IsFluid()) + True(TEXT("The solar system"), Rig().IsOrbits()) +
				(bMoon ? True(TEXT("The Moon hits"), P.passage().hit() == impact::Orb::Moon) : True(TEXT("The Earth goes where it should"), P.fate() == One.Value && P.passage().hit() == impact::Orb::Earth));
		});
		At(FCStringAnsi::Strcmp(One.Key, "moon") ? 1.5 : 1, *FString::Printf(TEXT("pass_%s"), UTF8_TO_TCHAR(One.Key)));
		Click(TEXT("Damage"));
		Shot(FString::Printf(TEXT("pass_%s_damage"), UTF8_TO_TCHAR(One.Key)));
	}
	// The dark one, from start to end and from everywhere.
	Click(TEXT("Your place"));
	At(-3, TEXT("pass_1_before"));
	At(0, TEXT("pass_2_closest"));
	At(0.2, TEXT("pass_2_after"));
	At(40, TEXT("pass_3_far"));
	Click(TEXT("Map"));
	At(0.5, TEXT("pass_4_map"));
	ColourBy(TEXT("A passing star"), {impact::Layer::Celsius, impact::Layer::Change});
	At(10, TEXT("pass_4_years"));
	Click(TEXT("Colour nothing"));
	Shot(TEXT("pass_4_snow"));
	Click(TEXT("From space"));
	At(0, TEXT("pass_5_two_suns"));
	CheckLit(TEXT("The Earth is lit, seen from space"));
	At(1, TEXT("pass_5_year"));
	At(8, TEXT("pass_5_ice"));
	Click(TEXT("From your place"));
	At(0, TEXT("pass_6_two_suns"));
	At(0.15, TEXT("pass_6_weeks"));
	At(2, TEXT("pass_6_winter"));
	At(20, TEXT("pass_6_dark"));
	Click(TEXT("Solar system"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(Scene().StartTime()); Scene().bPlaying = true; Saved = FPlatformTime::Seconds(); });
	Until(200, [this] { return !Scene().bPlaying; });
	Check(TEXT("The whole passage goes by in half a minute to two and a half minutes"), [this] { const double Took = FPlatformTime::Seconds() - Saved; return True(*FString::Printf(TEXT("%.0f seconds"), Took), Took > 30 && Took < 150); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a passage can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("months.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("pass"));
	Check(TEXT("A passing star, with the solar system beside its settings"), [this] { return True(TEXT("Star"), Scene().IsPass()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("The solar system"), Rig().IsOrbits()) + True(TEXT("No place to pick for it"), !Scene().bPlacing); });
	Enter(TEXT("Home"), TEXT("lyon"));
	Enter(TEXT("Star mass"), TEXT("0.5"));
	Check(TEXT("The mass can be typed"), [this, Pass] { return Same(TEXT("Mass"), Pass().Star().massSuns, 0.5, 1e-6); });
	Enter(TEXT("Star mass"), TEXT("20 × Jupiter"));
	Check(TEXT("Also in planets"), [this, Pass] { return Same(TEXT("Mass"), Pass().Star().massSuns, 20 / 1047.35, 1e-4); });
	Enter(TEXT("Star mass"), TEXT("2 × Sun"));
	Enter(TEXT("Star closest"), TEXT("300 million km"));
	Check(TEXT("How close it comes can be typed"), [this, Pass] { return Same(TEXT("Mass"), Pass().Star().massSuns, 2, 1e-6) + Same(TEXT("Distance"), Pass().Star().closestAu, 300e9 / impact::kAuM, 1e-3); });
	Enter(TEXT("Star speed"), TEXT("20"));
	Ready();
	Until(60, [Pass] { return Pass().Odds() != nullptr; });
	Shot(TEXT("pass_7_settings"));
	const auto Room = [this] { return Tagged(TEXT("Line of work")) ? Tagged(TEXT("Line of work"))->GetCachedGeometry().GetLocalSize().Y : 0; };
	Check(TEXT("The line of progress keeps its room when nothing is worked out"), [this, Room] { return True(TEXT("At rest"), Scene().GetProgress().Tasks().IsEmpty()) + Same(TEXT("Height"), Room(), 27); });
	Do([this, Pass] { Saved = Pass().Star().fromLongitudeDeg + 1000 * Pass().Star().day; });
	Click(TEXT("Another side"));
	Check(TEXT("Another side and day"), [this, Pass] { return True(TEXT("Moved"), Saved != Pass().Star().fromLongitudeDeg + 1000 * Pass().Star().day) + Same(TEXT("The rest stays"), Pass().Star().speedKmS, 20); });
	Click(TEXT("Dark star"));
	Check(TEXT("It can be dark"), [this, Pass] { return True(TEXT("Dark"), !Pass().Star().shines); });
	Click(TEXT("Dark star"));
	Click(TEXT("More star pass"));
	Enter(TEXT("Star year"), TEXT("2060"));
	Ready(); // or the buttons would move while they are clicked
	Click(TEXT("June"));
	Check(TEXT("The date"), [this, Pass] { const double Day = Pass().Star().day - 60 * 365.25; return True(*FString::Printf(TEXT("June 2060: day %.0f"), Day), Day > 150 && Day < 190); });
	Enter(TEXT("Star from"), TEXT("52"));
	Ready();
	Enter(TEXT("Star height"), TEXT("-40"));
	Enter(TEXT("Star turn"), TEXT("250"));
	Check(TEXT("The direction"), [this, Pass] { return Same(TEXT("Side"), Pass().Star().fromLongitudeDeg, 52) + Same(TEXT("Height"), Pass().Star().fromLatitudeDeg, -40) + Same(TEXT("Turn"), Pass().Star().turnDeg, 250); });
	Ready();
	Shot(TEXT("pass_8_more"));
	Click(TEXT("Point to home"));
	Check(TEXT("Picking a place turns to the map"), [this] { return True(TEXT("Map"), Rig().IsMap()) + True(TEXT("Picking"), Scene().bPickingHome); });
	Click(TEXT("Point to home"));
	Check(TEXT("And back"), [this] { return True(TEXT("The solar system"), Rig().IsOrbits()); });
	Click(TEXT("Simulate"));
	Check(TEXT("It starts by itself"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().bPlaying); });
	At(1, TEXT("pass_9_lyon"));
	Take(TEXT("quake"));
	Check(TEXT("One sun again for an earthquake"), [this] { return True(TEXT("Quake"), Scene().IsQuake()) + True(TEXT("On the map"), Rig().IsMap()); });
	Do([this] { Scene().SetObserver(50000); });
}

// Volcanoes: the real ones and the one that people wonder about, then one of the user's own.
void FImpactControls::PlanVolcano()
{
	using ESetup = AImpactScene::ESetup;
	const auto Chosen = [this]() -> const impact::VolcanoScenario& { return Scene().Vent().Scenario(); };
	const auto Known = [this] { return Scene().Vent().Known(); };
	const auto Ready = [this] { Until(40, [this] { return Scene().Vent().IsCurrent() && Scene().GetProgress().Tasks().IsEmpty(); }); };
	const auto At = [this](double Seconds, const TCHAR* Name) {
		Do([this, Seconds] { Scene().bPlaying = false; Scene().SetTime(Seconds); Rig().Snap(); });
		Wait(0.7);
		Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
		if (Name)
			Shot(Name);
	};
	for (const char* Id : {"tambora", "yellowstone", "toba", "pinatubo"})
	{
		Watch(UTF8_TO_TCHAR(Id));
		Ready();
		Check(FString::Printf(TEXT("\"%s\" in the list"), UTF8_TO_TCHAR(Id)), [this, Id, Chosen, Known] {
			const std::vector<impact::FamousEruption>& All = impact::famousEruptions();
			const auto Of = std::find_if(All.begin(), All.end(), [Id](const impact::FamousEruption& E) { return !FCStringAnsi::Strcmp(E.id, Id); });
			if (Of == All.end())
				return FString(TEXT("Not known"));
			return Same(TEXT("Rock"), Chosen().magmaKm3, Of->scenario.magmaKm3) + Same(TEXT("Latitude"), Scene().LatitudeDeg, Of->latitudeDeg) + Same(TEXT("Longitude"), Scene().LongitudeDeg, Of->longitudeDeg) +
				True(TEXT("A volcano"), Scene().IsVolcano() && !Scene().IsFluid()) + True(TEXT("Playing"), Scene().bPlaying) + True(TEXT("What is known about it"), Tagged(Of->year ? TEXT("In reality") : TEXT("Forecast")).IsValid()) +
				True(TEXT("Worked out"), Known() && Known()->Film && Known()->Edges.Num() >= 4) + True(TEXT("People counted"), Known() && Known()->Toll.killed.best > 100) + True(TEXT("The whole world notices"), Tagged(TEXT("Whole world")).IsValid());
		});
		Click(FCStringAnsi::Strcmp(Id, "yellowstone") ? TEXT("In reality") : TEXT("Forecast"));
		Shot(FString::Printf(TEXT("volcano_%s"), UTF8_TO_TCHAR(Id)));
		Click(TEXT("Damage"));
		At(FCStringAnsi::Strcmp(Id, "pinatubo") ? 20 * 3600.0 : 3 * 3600.0, *FString::Printf(TEXT("volcano_%s_damage"), UTF8_TO_TCHAR(Id)));
	}
	// Pinatubo, from the first minute to years later.
	Click(TEXT("Your place"));
	Click(TEXT("Close up"));
	At(60, TEXT("volcano_1_minute"));
	At(400, TEXT("volcano_2_column"));
	At(1800, TEXT("volcano_3_half_hour"));
	At(3 * 3600.0, TEXT("volcano_4_three_hours"));
	At(9 * 3600.0, TEXT("volcano_5_nine_hours"));
	At(86400, TEXT("volcano_6_day"));
	At(60 * 86400.0, TEXT("volcano_7_months"));
	// Two jumps in time that make the eye come down from above the whole Earth, and go up there again.
	for (const double Seconds : {60.0, 60 * 86400.0})
	{
		Do([this, Seconds] { Scene().SetTime(Seconds); });
		Wait(4);
	}
	Check(TEXT("The eye does not go through the ground on the way"), [this] { return LowestEyeM > 0 ? FString() : FString::Printf(TEXT("%g m"), LowestEyeM); });
	Do([this] { Scene().SetHome({TEXT("Angeles"), 15.15, 120.59}); });
	Click(TEXT("From your place"));
	At(300, TEXT("volcano_8_there"));
	At(2700, TEXT("volcano_8_later"));
	Check(TEXT("The place near the volcano gets ash"), [this] {
		const impact::VolcanoHere* H = Scene().VolcanoAtHome();
		return True(TEXT("Ash"), H && H->ashKgM2.best > 20) + True(TEXT("Dark for hours"), H && H->darkUntil - H->darkFrom > 3 * 3600) + True(TEXT("Nothing at its worst before it starts"), H && H->begins > 0);
	});
	const auto Strike = [this, At](double Seconds, const TCHAR* Name) {
		At(Seconds, nullptr);
		Do([this] { Scene().bAutoRate = false; Scene().Rate = 1; Scene().bPlaying = true; });
		const TSharedRef<bool> bSaw = MakeShared<bool>(false); // it may be over by the next picture
		Until(20, [this, bSaw] { return *bSaw = Scene().IsFlashing(); });
		Check(TEXT("Lightning in the ash"), [bSaw] { return True(TEXT("Seen"), *bSaw); });
		Shot(Name);
	};
	Strike(2700, TEXT("volcano_8_lightning"));
	Strike(6 * 3600.0, TEXT("volcano_9_lightning"));
	Click(TEXT("Close up"));
	Strike(1800, TEXT("volcano_3_lightning"));
	Click(TEXT("From your place"));
	At(6 * 3600.0, TEXT("volcano_9_dark"));
	Click(TEXT("Map"));
	ColourBy(TEXT("A volcano"), {impact::Layer::Ash, impact::Layer::Death, impact::Layer::Arrival});
	Click(TEXT("Colour cooling")); // it takes months, so the map opens with none
	Click(TEXT("At its worst"));
	ColourBy(TEXT("A volcano"), {impact::Layer::Cooling});
	Click(TEXT("Whole world"));
	Shot(TEXT("volcano_10_world"));
	Click(TEXT("Coldest"));
	Check(TEXT("The button shows the cold on the map"), [this] { return True(TEXT("Cold"), Scene().GetOverlay()->Chosen == impact::Layer::Cooling) + True(TEXT("Map"), Rig().IsMap()); });
	Click(TEXT("Your place"));
	Do([this] { Scene().bAutoRate = true; Scene().SetTime(-1); Scene().bPlaying = true; });
	Until(60, [this] { return !Scene().bPlaying || Scene().GetTime() > 2 * impact::kYearS; });
	Check(TEXT("The years go by in under a minute"), [this] { return True(TEXT("Two years"), Scene().GetTime() > 2 * impact::kYearS); });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("The numbers of a volcano can be saved"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		FString Problem;
		for (const TCHAR* Name : {TEXT("summary.json"), TEXT("months.csv")})
			Problem += True(Name, IFileManager::Get().FileSize(*(ExportRoot() / New[0] / Name)) > 60);
		IFileManager::Get().DeleteDirectory(*(ExportRoot() / New[0]), false, true);
		return Problem;
	});

	// One of the user's own.
	Take(TEXT("volcano"));
	Check(TEXT("A volcano, on the map"), [this] { return True(TEXT("Volcano"), Scene().IsVolcano()) + True(TEXT("Settings"), Scene().GetSetup() == ESetup::Map) + True(TEXT("Map"), Rig().IsMap()); });
	Click(TEXT("Volcanoes"));
	Click(TEXT("Vesuvius, Italy"));
	Check(TEXT("A known volcano can be picked"), [this] { return Same(TEXT("Latitude"), Scene().LatitudeDeg, 40.821) + Same(TEXT("Longitude"), Scene().LongitudeDeg, 14.426); });
	Enter(TEXT("Magma"), TEXT("20"));
	Check(TEXT("Its size can be typed, and the sulphur follows"), [this, Chosen] { return Same(TEXT("Cubic kilometres"), Chosen().magmaKm3, 20) + Same(TEXT("Sulphur"), Chosen().sulphurMt, impact::usualSulphurMt(20), 0.5); });
	Enter(TEXT("Hours"), TEXT("2 days"));
	Check(TEXT("How long it lasts can be typed in days"), [this, Chosen] { return Same(TEXT("Hours"), Chosen().hours, 48); });
	Click(TEXT("Nov"));
	Check(TEXT("The month"), [this, Chosen] { return Same(TEXT("Month"), Chosen().month, 10); });
	Ready();
	Shot(TEXT("volcano_11_settings"));
	Enter(TEXT("Magma"), TEXT("0"));
	Check(TEXT("No rock at all is refused"), [this, Chosen] { return Same(TEXT("Cubic kilometres"), Chosen().magmaKm3, 20) + True(TEXT("Explains why"), !ErrorShown(TEXT("Magma")).IsEmpty()); });
	Click(TEXT("More volcano"));
	Enter(TEXT("Sulphur"), TEXT("100"));
	Ready(); // or the field would move while it is clicked
	Enter(TEXT("Ash share"), TEXT("80%"));
	Check(TEXT("The sulphur and the share of ash"), [this, Chosen] { return Same(TEXT("Sulphur"), Chosen().sulphurMt, 100) + Same(TEXT("Ash"), Chosen().ashShare, 0.8); });
	Shot(TEXT("volcano_12_more"));
	Click(TEXT("Simulate"));
	Until(20, [this] { return Scene().GetTime() > 0.5; });
	Check(TEXT("It starts by itself"), [this] { return True(TEXT("Running"), Scene().GetSetup() == ESetup::None && Scene().GetTime() > 0); });
	Ready();
	Shot(TEXT("volcano_13_you"));
	Take(TEXT("asteroid"));
	Check(TEXT("The asteroid is where it was"), [this] { return True(TEXT("Asteroid"), Scene().IsRock()) + True(TEXT("Not at Vesuvius"), FMath::Abs(Scene().LongitudeDeg - 14.426) > 0.5); });
}

// A published war plan, whose places are fixed.
void FImpactControls::PlanWar()
{
	const auto War = [this] { return Scene().Attack().War(); };
	Take(TEXT("war"));
	Click(TEXT("squareleg"));
	Check(TEXT("A plan to choose from"), [this, War] { return True(TEXT("Chosen"), War() && War()->id == "squareleg") + True(TEXT("Map"), Rig().IsMap()) + True(TEXT("Its places are its own"), !Scene().bPlacing); });
	Until(60, [this] { return Scene().Attack().IsReachCurrent(); });
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_1_which"));
	Enter(TEXT("Home"), TEXT("york"));
	Check(TEXT("Looks at the explosion nearest to you"), [this] {
		const FVector2D You = Scene().ObserverPlace();
		double Nearest = 1e12;
		for (const impact::Burst& B : Scene().Attack().Strike().bursts())
			Nearest = FMath::Min(Nearest, impact::bearingTo(B.latitudeDeg, B.longitudeDeg, You.X, You.Y).distanceM);
		return Same(TEXT("Distance"), Scene().ObserverM, Nearest, 1) + True(TEXT("Plan still there"), Scene().Attack().War() != nullptr);
	});
	Reveal([this] { return Tagged(TEXT("squareleg")); });
	Shot(TEXT("war_2_home"));
	Click(TEXT("Simulate"));
	Click(TEXT("Map"));
	Wait(6);
	Shot(TEXT("war_3_running"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(Scene().Attack().Strike().lastSeconds() + 6 * 3600); Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_4_fallout"));
	ColourBy(TEXT("war"), {impact::Layer::Death, impact::Layer::Fallout});
	Click(TEXT("Damage"));
	Shot(TEXT("war_5_damage"));
	Reveal([this] { return Tagged(TEXT("Source")); });
	Shot(TEXT("war_6_source"));
	Click(TEXT("Your place"));
	Do([this] {
		FImpactAttack::FPlan Plan = Scene().Attack().Plan();
		for (Plan.War = 0; FImpactAttack::Wars()[Plan.War].id != "sac1956";)
			++Plan.War;
		Saved = FPlatformTime::Seconds();
		Scene().SetPlan(Plan, true);
		Saved = FPlatformTime::Seconds() - Saved;
		bSaved = !Scene().Attack().Reach() && Scene().Zones().empty();
	});
	Check(TEXT("The largest plan does not hold up the picture"), [this] { return True(*FString::Printf(TEXT("%.2f s"), Saved), Saved < 0.5); });
	Check(TEXT("And shows nothing of the plan before it"), [this] { return True(TEXT("No old numbers"), bSaved); });
	Trace("people", 240, [this] { return Scene().Attack().IsReachCurrent(); });
	Check(TEXT("And is worked out in the end"), [this] { return True(TEXT("Done"), Scene().Attack().IsReachCurrent()); });
	CheckTrace(TEXT("With a progress bar until then"));
	Click(TEXT("Colour rings"));
	Do([this] { Scene().bPlaying = false; Scene().SetTime(Scene().EndTime()); Rig().ShowMap(); Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_7_largest"));
	Until(60, [this] { return Scene().YearsAfter() != nullptr; });
	Check(TEXT("The smoke of so many cities makes the world colder"), [this] {
		const FImpactWinter::FKnown* After = Scene().YearsAfter();
		return !After ? FString(TEXT("not worked out")) : True(*FString::Printf(TEXT("%.1f million tonnes"), After->Soot.mt.best), After->Soot.mt.best > 10 && After->Soot.mt.best < 60) + True(*FString::Printf(TEXT("%.1f degrees"), After->Years->coldestWorld()), After->Years->coldestWorld() > 1.5 && After->Years->coldestWorld() < 6);
	});
	Click(TEXT("Whole world"));
	Shot(TEXT("war_8_years_after"));
	Click(TEXT("Coldest after"));
	Check(TEXT("The button shows the cold on the map"), [this] { return True(TEXT("Cold"), Scene().GetOverlay()->Chosen == impact::Layer::Cooling) + True(TEXT("Map"), Rig().IsMap()); });
	Until(20, [this] { return !Scene().IsOverlayOn() || Scene().GetOverlay()->IsReady(); });
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("war_9_cold"));
	Click(TEXT("Your place"));
	Click(TEXT("Ask years"));
	Reveal([this] { return Tagged(TEXT("Years after here")); });
	Shot(TEXT("war_10_cold_here"));
	Click(TEXT("Colour rings"));
	Take(TEXT("weapon"));
	Check(TEXT("A weapon afterwards has no plan"), [this, War] { return True(TEXT("None"), !War()); });
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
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
	Take(TEXT("asteroid"));
	Enter(TEXT("Diameter"), TEXT("1 km"));
	Enter(TEXT("Home"), TEXT("lisbon"));
	Check(TEXT("No water inland"), [this] { return Same(TEXT("Depth"), Now().waterDepthM, 0); });
	Enter(TEXT("Impact"), TEXT("38, -30.5"));
	Check(TEXT("The sea has its real depth"), [this] { return True(*FString::Printf(TEXT("%.0f m in the mid-Atlantic"), Now().waterDepthM), Now().waterDepthM > 800 && Now().waterDepthM < 4500); });
	Do([this] { Rig().Snap(); });
	Wait(1);
	Shot(TEXT("sea_setup"));
	Click(TEXT("Simulate"));
	Check(TEXT("The timeline covers a day"), [this] { return Same(TEXT("Hours"), Scene().EndTime() / 3600, 24); });
	Until(90, Done);
	Check(TEXT("Waves are worked out"), [this, Ocean, Done] {
		if (!Done())
			return FString(TEXT("not finished"));
		const impact::SeaAt& Here = *Ocean()->Home();
		return True(*FString::Printf(TEXT("Lisbon after %.0f min"), Here.arrivalSeconds / 60), Here.arrivalSeconds > 3600 && Here.arrivalSeconds < 5 * 3600) + True(*FString::Printf(TEXT("%.1f m"), Here.peakM.best), Here.peakM.best > 0.3 && Here.peakM.best < 100) +
			True(TEXT("In the list"), Text(TEXT("The tsunami arrives")).IsValid());
	});
	Click(TEXT("Map"));
	At(3600, TEXT("sea_hour"));
	At(3 * 3600, TEXT("sea_three_hours"));
	ColourBy(TEXT("sea"), {impact::Layer::Tsunami});
	Click(TEXT("Colour rings"));
	Click(TEXT("Whole world"));
	Check(TEXT("Ports are listed"), [this] { return True(TEXT("New York"), Text(TEXT("New York")).IsValid()); });
	Reveal([this] { return Text(TEXT("New York")); });
	Press(EKeys::P);
	At(7 * 3600, TEXT("sea_seven_hours"));
	Click(TEXT("What to show"));
	Click(TEXT("Show waves"));
	Check(TEXT("Waves can be hidden"), [this, Ocean] { return True(TEXT("Hidden"), !Ocean()->IsShown()); });
	Click(TEXT("Show waves"));
	Click(TEXT("What to show"));

	// The hole in a deep sea, from beside it.
	Watch(TEXT("eltanin"));
	Do([this] { Rig().Follow(); });
	Check(TEXT("The sea is deep enough for a splash"), [this] { return True(TEXT("Splash"), Scene().Sim().splash() != nullptr); });
	for (const int32 Seconds : {5, 20, 40, 90, 130, 180, 300, 600})
		At(Seconds, *FString::Printf(TEXT("splash_%d"), Seconds));
	Do([this] { Scene().SetTime(130); });
	Wait(0.3);
	Check(TEXT("The water shoots up where the hole was"), [this] { return True(*FString::Printf(TEXT("%.0f m"), Scene().GroundHeight(0)), Scene().GroundHeight(0) > 500); });
	Press(EKeys::P);
	At(600, TEXT("splash_planet"));
	Click(TEXT("Change it"));
	Enter(TEXT("Impact"), TEXT("10, -150"));
	Enter(TEXT("Diameter"), TEXT("18 km"));
	Enter(TEXT("Home"), TEXT("los angeles"));
	Click(TEXT("Simulate"));
	Until(120, Done);
	Press(EKeys::P);
	At(1200, TEXT("sea_large_twenty_minutes"));
	At(3 * 3600, TEXT("sea_large_three_hours"));
	Click(TEXT("Map"));
	At(4 * 3600, TEXT("sea_large_map"));
	Check(TEXT("The verdict says that a tsunami comes on top, and how deep"), [this] {
		return True(TEXT("Said"), Find([](SWidget& One) { return One.GetType() == TEXT("STextBlock") && static_cast<STextBlock&>(One).GetText().ToString().StartsWith(TEXT("That does not count the tsunami. It comes after ")); }).IsValid());
	});
	Do([this] { Scene().LoadPreset(impact::presets()[0]); Scene().SetObserver(50000); });
}

void FImpactControls::PlanSave()
{
	Watch(TEXT("tunguska"));
	Do([this] { Scene().HeadingDeg = 77; });
	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Shot(TEXT("saved"));
	Check(TEXT("Saving the numbers writes three files"), [this] {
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
		Problem += True(TEXT("The summary is this scenario"), Summary.Contains(TEXT("airburst")) && Summary.Contains(TEXT("20000")) && Summary.Contains(TEXT("\"heading_deg\": 77"))) + True(TEXT("Says so"), Tagged(TEXT("Show folder")).IsValid());
		// Only removed when empty, so nothing else can go with it.
		IFileManager::Get().DeleteDirectory(*Folder, false, false);
		if (OldExports.IsEmpty())
			IFileManager::Get().DeleteDirectory(*ExportRoot(), false, false);
		return Problem;
	});

	// The picture has the view with its rings and names, but none of the lists and buttons around it.
	const auto Pictures = [] {
		TArray<FString> Out;
		IFileManager::Get().FindFiles(Out, *(ExportRoot() / TEXT("*.png")), true, false);
		return Out;
	};
	const TSharedRef<TArray<FString>> Old = MakeShared<TArray<FString>>();
	for (const TCHAR* View : {TEXT("Map"), TEXT("Close up")})
	{
		Click(View);
		Until(20, [this] { return Scene().GetCloud()->IsReady(); });
		Render(100);
		Wait(1);
		Do([Old, Pictures] { *Old = Pictures(); });
		Click(TEXT("Save picture"));
		Until(10, [Old, Pictures] { return Pictures().Num() > Old->Num(); });
		Wait(0.5);
		Shot(TEXT("saved_picture"));
		Check(TEXT("Saving the picture"), [this, Old, Pictures] {
			const TArray<FString> New = Pictures().FilterByPredicate([Old](const FString& File) { return !Old->Contains(File); });
			if (New.Num() != 1)
				return FString::Printf(TEXT("%d new pictures"), New.Num());
			FImage Image;
			FString Problem = True(TEXT("Can be opened"), FImageUtils::LoadImage(*(ExportRoot() / New[0]), Image));
			const FVector2D Window = FSlateApplication::Get().GetActiveTopLevelWindow() ? FVector2D(FSlateApplication::Get().GetActiveTopLevelWindow()->GetSizeInScreen()) : FVector2D(1, 1);
			Problem += True(*FString::Printf(TEXT("%d by %d out of %.0f by %.0f"), Image.SizeX, Image.SizeY, Window.X, Window.Y), Image.SizeX > 600 && Image.SizeY > 500 && Image.SizeX < Image.SizeY * 2);
			IFileManager::Get().Move(*(FPaths::ProjectSavedDir() / TEXT("Controls") / FString::Printf(TEXT("%02d_photo.png"), ++Shots)), *(ExportRoot() / New[0]));
			if (OldExports.IsEmpty() && Old->IsEmpty())
				IFileManager::Get().DeleteDirectory(*ExportRoot(), false, false);
			return Problem;
		});
	}
}

void FImpactControls::PlanFluid()
{
	const auto Fluid = [this]() -> const UImpactFluid& { return *Scene().GetFluid(); };
	const auto Simulated = [Fluid] { return Fluid().Progress().seconds; };
	const auto Detail = [this](const TCHAR* Which) { // chosen among the settings, and then simulated
		Click(TEXT("Change it"));
		Click(TEXT("More"));
		Click(Which);
		Click(TEXT("More"));
		Click(TEXT("Simulate"));
	};

	Do([this] { Scene().SetHome({TEXT("London, England"), 51.5, -0.12}); });
	Watch(TEXT("giant"));
	Detail(TEXT("Low"));
	Do([this] { FluidLead = -1e30; });
	Check(TEXT("Rough runs the giant with 5 particles across, from just before contact"), [this, Fluid] {
		return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Particle spacing"), Fluid().Settings().cellsAcross, 5) + True(TEXT("Playing"), Scene().bPlaying) +
			True(TEXT("Still on its way in"), Scene().FluidSeconds() < 0);
	});
	Click(TEXT("Damage"));
	Until(60, [Simulated] { return Simulated() > 0; }); // it has no results before that
	Check(TEXT("Its results take the place of the formulas"), [this] { return True(TEXT("What falls back is shown"), Text(TEXT("Rock falling back")).IsValid()) + True(TEXT("The fireball of the formulas is not"), !Text(TEXT("Fireball")).IsValid()); });
	Until(60, [Simulated] { return Simulated() > 40; });
	Until(60, [this, Fluid] { return Scene().FluidSeconds() > 5 && Fluid().HasPicture(); });
	Check(TEXT("The impact is drawn while the rest is still being worked out"), [this, Fluid] {
		return True(TEXT("Picture"), Fluid().HasPicture()) + True(TEXT("After contact"), Scene().FluidSeconds() > 5) + True(TEXT("Not finished"), !Fluid().Progress().finished);
	});
	Shot(TEXT("rock_working"));

	// How it happened does not depend on where the time is.
	Do([this, Simulated] { Saved = Simulated(); });
	Press(EKeys::R);
	Check(TEXT("Starting over keeps the simulation"), [this, Simulated] { return True(TEXT("Went on"), Simulated() >= Saved) + True(TEXT("Shown from the start"), Scene().FluidSeconds() < 0); });

	Click(TEXT("Change it"));
	Check(TEXT("The settings go by the formulas"), [this] { return True(TEXT("Stopped"), !Scene().IsFluid()) + True(TEXT("Still wanted"), Scene().WantsFluid()); });
	Enter(TEXT("Diameter"), TEXT("9 km"));
	Click(TEXT("Simulate"));
	Check(TEXT("Below 10 km so do the results"), [this] { return True(TEXT("Not running"), !Scene().IsFluid()); });
	Click(TEXT("Change it"));
	Click(TEXT("More"));
	Check(TEXT("Which need no choice of detail"), [this] { return True(TEXT("Hidden"), !Tagged(TEXT("Low"))); });
	Click(TEXT("More"));
	Enter(TEXT("Diameter"), TEXT("150 km"));
	Click(TEXT("Simulate"));
	Detail(TEXT("Off"));
	Check(TEXT("Off"), [this] { return True(TEXT("Stopped"), !Scene().IsFluid() && !Scene().WantsFluid()); });
	Detail(TEXT("High"));
	Check(TEXT("Fine"), [this, Fluid] { return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Particles across"), Fluid().Settings().cellsAcross, 10); });
	Detail(TEXT("Low"));
	Click(TEXT("Change it"));
	Click(TEXT("More"));
	Enter(TEXT("Water depth"), TEXT("4 km"));
	Click(TEXT("More"));
	Click(TEXT("Simulate"));
	Check(TEXT("In an ocean too"), [this, Fluid] { return True(TEXT("Running"), Scene().IsFluid()) + Same(TEXT("Depth"), Now().waterDepthM, 4000); });

	Click(TEXT("What to show"));
	Click(TEXT("Show inside"));
	Click(TEXT("Show sky"));
	Check(TEXT("The inside of the Earth, and no glowing sky"), [this] { return True(TEXT("Cut open"), Scene().bCutaway) + True(TEXT("Sky hidden"), !Scene().bShowSky); });
	Click(TEXT("Show inside"));
	Click(TEXT("Show sky"));
	Click(TEXT("What to show"));

	// Look ahead of the simulation while paused.
	Until(60, [Simulated] { return Simulated() > 0; });
	Do([this, Fluid] { Scene().bPlaying = false; Scene().SetTime(0.8 * Fluid().Progress().until); }); // it may be quick
	Until(20, [Fluid] { return Fluid().HasPicture() && Fluid().IsPictureEarlier(); });
	Check(TEXT("A moment not worked out yet shows the latest one meanwhile"), [Fluid] { return True(TEXT("Earlier moment"), Fluid().HasPicture() && Fluid().IsPictureEarlier()); });
	Until(200, [this, Simulated] { return Simulated() > Scene().FluidSeconds(); });
	Until(20, [Fluid] { return Fluid().IsPictureCurrent(); });
	Check(TEXT("It appears once the simulation gets there"), [this, Fluid, Simulated] {
		return True(TEXT("Worked out"), Simulated() > Scene().FluidSeconds()) + True(TEXT("Drawn"), Fluid().IsPictureCurrent() && !Fluid().IsPictureEarlier());
	});

	Until(600, [Fluid] { return Fluid().Progress().finished; });
	Check(TEXT("The simulation finishes and keeps its energy"), [Fluid] {
		const impact::FluidProgress P = Fluid().Progress();
		UE_LOG(LogTemp, Display, TEXT("CHECK    %d particles in %.0f s, crater %.0f km, energy off by %.3f%%"), static_cast<int32>(P.particles), P.workSeconds, P.widestCavityM / 1000, 100 * P.energyDrift);
		return True(TEXT("Finished"), P.finished) + True(TEXT("Energy within 2%"), FMath::Abs(P.energyDrift) < 0.02) + True(TEXT("Crater wider than the asteroid"), P.widestCavityM > 300000);
	});
	Check(TEXT("Playback never ran ahead of the simulation"), [this] { return FluidLead < 0.5 ? FString() : FString::Printf(TEXT("%g s ahead"), FluidLead); });
	Drag(TEXT("Timeline"), 1);
	Until(10, [Fluid] { return Fluid().IsPictureCurrent(); });
	Check(TEXT("The timeline runs to a day after"), [this, Fluid] { return Same(TEXT("Time"), Scene().GetTime(), 86400, 1) + True(TEXT("Drawn"), Fluid().IsPictureCurrent()); });
	Click(TEXT("Whole world"));
	Shot(TEXT("rock_end_world"));
	Check(TEXT("The largest numbers fit too"), [this] { return CutOff(); });
	Click(TEXT("Your place"));
	Until(60, [this] { return Scene().KilledHere().IsSet(); });
	Reveal([this] { return Tagged(TEXT("Day here")); });
	Shot(TEXT("rock_end_here"));
	Click(TEXT("Map"));
	Do([this] { Rig().Snap(), Scene().SetTime(2 * 3600); }); // while the blast is on its way
	ColourBy(TEXT("rock"), {impact::Layer::Pressure, impact::Layer::Wind, impact::Layer::Warming, impact::Layer::SkyHeat, impact::Layer::Debris});

	Do([this] { OldExports = ExportFolders(); });
	Click(TEXT("Save"));
	Check(TEXT("Saving adds the simulation's own files"), [this] {
		TArray<FString> New = ExportFolders().FilterByPredicate([this](const FString& Folder) { return !OldExports.Contains(Folder); });
		if (New.Num() != 1)
			return FString::Printf(TEXT("%d new folders"), New.Num());
		const FString Folder = ExportRoot() / New[0];
		FString Problem, All;
		for (const TCHAR* Name : {TEXT("fluid.json"), TEXT("air_and_sky.csv"), TEXT("whole_world.csv"), TEXT("your_location.csv"), TEXT("summary.json"), TEXT("effects_by_distance.csv"), TEXT("entry.csv")})
		{
			FString Held;
			Problem += True(Name, FFileHelper::LoadFileToString(Held, *(Folder / Name)) && Held.Len() > 100);
			All += Held;
			IFileManager::Get().Delete(*(Folder / Name));
		}
		Problem += True(TEXT("It is this scenario"), All.Contains(TEXT("150000")));
		// Only removed when empty, so nothing else can go with it.
		IFileManager::Get().DeleteDirectory(*Folder, false, false);
		if (OldExports.IsEmpty())
			IFileManager::Get().DeleteDirectory(*ExportRoot(), false, false);
		return Problem;
	});
}
