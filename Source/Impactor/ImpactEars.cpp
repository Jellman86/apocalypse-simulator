#include "ImpactEars.h"

#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Optional.h"
#include "Misc/Parse.h"
#include "Sound/SoundGenerator.h"

namespace
{
const TCHAR* Section = TEXT("Impactor.Sound");
TOptional<bool> Wish;
bool IsTest() { return FParse::Param(FCommandLine::Get(), TEXT("ImpactShots")) || FParse::Param(FCommandLine::Get(), TEXT("ImpactControls")); }
} // namespace

// Lives on the thread that fills the loudspeakers. Everything else only leaves it messages.
class FImpactSound final : public ISoundGenerator
{
public:
	FImpactSound(double Rate, int32 InEars) : Ears(FMath::Max(InEars, 1)), Hearing(Rate, FPlatformTime::Cycles()) {}

	template <typename F> void Tell(F&& What)
	{
		SynthCommand([this, What = Forward<F>(What)]() mutable { What(Hearing); });
	}

	virtual int32 OnGenerateAudio(float* Out, int32 Samples) override
	{
		const int32 Frames = Samples / Ears;
		Left.SetNumUninitialized(Frames, EAllowShrinking::No);
		Right.SetNumUninitialized(Frames, EAllowShrinking::No);
		Hearing.fill(Left.GetData(), Right.GetData(), Frames);
		for (int32 i = 0; i < Frames; ++i)
			for (int32 e = 0; e < Ears; ++e)
				Out[i * Ears + e] = Ears == 1 ? 0.5f * (Left[i] + Right[i]) : e == 0 ? Left[i] : e == 1 ? Right[i] : 0.f;
		return Samples;
	}
	virtual int32 GetNumChannels() const override { return Ears; }

private:
	const int32 Ears;
	impact::Hearing Hearing;
	TArray<float> Left, Right;
};

UImpactEars::UImpactEars(const FObjectInitializer& Initializer) : Super(Initializer)
{
	NumChannels = 2;
	bAllowSpatialization = false; // which ear hears what is worked out already
	bIsUISound = true;			  // the clock of the simulation is not that of the engine
	bAutoActivate = false;
}

bool UImpactEars::IsWanted()
{
	if (!Wish)
	{
		bool bOn = true;
		if (!IsTest())
			GConfig->GetBool(Section, TEXT("On"), bOn, GGameUserSettingsIni);
		Wish = bOn;
	}
	return *Wish;
}

void UImpactEars::Want(bool bOn)
{
	Wish = bOn;
	if (!IsTest())
	{
		GConfig->SetBool(Section, TEXT("On"), bOn, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
}

ISoundGeneratorPtr UImpactEars::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
	Sound = MakeShared<FImpactSound, ESPMode::ThreadSafe>(Params.SampleRate, Params.NumChannels);
	Sound->Tell([Steady = Now](impact::Hearing& H) { H.set(Steady); });
	return Sound;
}

void UImpactEars::Listen(bool bOn)
{
	if (bOn == bListening)
		return;
	bListening = bOn;
	if (bOn)
		Start();
	else
	{
		Stop();
		Sound.Reset();
	}
}

void UImpactEars::Set(const impact::Hearing::Steady& Steady)
{
	Now = Steady;
	if (Sound)
		Sound->Tell([Steady](impact::Hearing& H) { H.set(Steady); });
}

void UImpactEars::Bang(std::vector<impact::Bang> Bangs, double Side)
{
	Banged += static_cast<int32>(Bangs.size());
	for (const impact::Bang& One : Bangs)
		LoudestPa = FMath::Max(LoudestPa, One.peakPa);
	if (Sound)
		Sound->Tell([All = MoveTemp(Bangs), Side](impact::Hearing& H) { H.add(All, Side); });
}

void UImpactEars::Hush()
{
	if (Sound)
		Sound->Tell([](impact::Hearing& H) { H.hush(); });
}
