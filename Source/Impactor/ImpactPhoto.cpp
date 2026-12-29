// Saves what the screen shows as a picture: only the view, with its rings, names and credits, but without the lists and buttons on it.
#include "ImpactPanel.h"

#include "ImpactScene.h"

#include "Async/Async.h"
#include "Engine/GameViewportClient.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"

using namespace ImpactText;
using namespace ImpactUi;

// What it is and when, for whoever sees the picture without having been here. It also says that this did not happen.
TSharedRef<SWidget> SImpactPanel::PictureCaption()
{
	return SNew(SBorder).BorderImage(&FLook::Get().White).BorderBackgroundColor(Dark.CopyWithNewOpacity(0.55f)).Padding(FMargin(14, 10))
		.Visibility_Lambda([this] { return Posing ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[ SNew(SBox).MaxDesiredWidth(560)
			[ SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[ Words([this] { return Posing ? Headline() : FString(); }, 19, true) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)[ Words([this] { return Posing ? ClockSays() + ((IsStill() && !IsRush()) || IsMoon() ? TEXT(", ") : TEXT(" ")) + ClockSince() : FString(); }, 15) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 6, 0, 0)[ Words(Say(TEXT("Common Apocalypse Simulator")), 13, false, Soft) ] ] ];
}

void SImpactPanel::TakePicture()
{
	if (Posing || !Scene.IsValid())
		return;
	Saved.Empty(), bSaved = false;
	Posing = 3; // until everything that must not be on it is gone
}

void SImpactPanel::TickPicture()
{
	if (Posing < 0 && FPlatformTime::Seconds() - Posed > 5)
	{
		// The engine never came back with one, and nobody can do without the buttons.
		UGameViewportClient::OnScreenshotCaptured().Remove(Taken);
		Posing = 0;
		Saved = Say(TEXT("That did not work. Please try again."));
	}
	if (Posing <= 0 || --Posing > 0)
		return;
	Posing = -1;
	Posed = FPlatformTime::Seconds();
	const FGeometry Whole = GetTickSpaceGeometry(), Shown = PictureArea->GetTickSpaceGeometry();
	const FVector2D Size = FVector2D(Whole.GetAbsoluteSize()), From = (FVector2D(Shown.GetAbsolutePosition()) - FVector2D(Whole.GetAbsolutePosition())) / Size;
	const FBox2D Cut(From, From + FVector2D(Shown.GetAbsoluteSize()) / Size);
	const TWeakPtr<SImpactPanel> Weak = SharedThis(this);
	Taken = UGameViewportClient::OnScreenshotCaptured().AddLambda([Weak, Cut](int32 Across, int32 Up, const TArray<FColor>& All) {
		const TSharedPtr<SImpactPanel> Panel = Weak.Pin();
		if (!Panel)
			return;
		// Not from within the list that is just being gone through.
		AsyncTask(ENamedThreads::GameThread, [Handle = Panel->Taken] { UGameViewportClient::OnScreenshotCaptured().Remove(Handle); });
		Panel->Posing = 0;
		const int32 X = FMath::Clamp(FMath::RoundToInt32(Cut.Min.X * Across), 0, Across - 1), Y = FMath::Clamp(FMath::RoundToInt32(Cut.Min.Y * Up), 0, Up - 1);
		const int32 Wide = FMath::Clamp(FMath::RoundToInt32(Cut.Max.X * Across), X + 1, Across) - X, High = FMath::Clamp(FMath::RoundToInt32(Cut.Max.Y * Up), Y + 1, Up) - Y;
		TArray<FColor> View;
		View.Reserve(Wide * High);
		for (int32 Row = 0; Row < High; ++Row)
			View.Append(All.GetData() + (Y + Row) * Across + X, Wide);
		const FString Name = AImpactScene::ExportRoot() / FString(FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M-%S"))) + TEXT(".png");
		// Making the file smaller takes a good part of a second.
		Async(EAsyncExecution::ThreadPool, [Weak, Name, Wide, High, View = MoveTemp(View)] {
			TArray64<uint8> File;
			FImageUtils::PNGCompressImageArray(Wide, High, View, File);
			const bool bOk = !File.IsEmpty() && FFileHelper::SaveArrayToFile(File, *Name);
			AsyncTask(ENamedThreads::GameThread, [Weak, bOk, Name] {
				if (const TSharedPtr<SImpactPanel> Then = Weak.Pin())
					Then->Saved = bOk ? AImpactScene::ExportRoot() : Say(TEXT("Could not save the files. Is the disk full?")), Then->bSaved = Then->bPhoto = bOk;
			});
		});
	});
	FScreenshotRequest::RequestScreenshot(true); // with what is drawn on top, such as the rings
}
