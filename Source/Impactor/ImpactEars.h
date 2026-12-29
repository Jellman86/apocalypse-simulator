#pragma once

#include "Components/SynthComponent.h"
#include "CoreMinimal.h"
#include "ImpactCore/Sound.h"

#include <vector>

#include "ImpactEars.generated.h"

// Plays what the observer's place hears. ImpactCore/Sound.h makes it, and ImpactSound.cpp knows what there is to hear.
UCLASS()
class UImpactEars : public USynthComponent
{
	GENERATED_BODY()

public:
	explicit UImpactEars(const FObjectInitializer& Initializer);

	void Listen(bool bOn); // costs nothing while it is off
	bool IsListening() const { return bListening; }
	void Set(const impact::Hearing::Steady& Steady);
	void Bang(std::vector<impact::Bang> Bangs, double Side); // from -1 for the left to 1 for the right
	void Hush();

	// What it was asked to play, also on a computer without loudspeakers.
	int32 Banged = 0;
	double LoudestPa = 0;
	impact::Hearing::Steady Now; // written with the gate closed, as the thread of the sound reads it too

	static bool IsWanted(); // "Sound" on the picture page. Remembered
	static void Want(bool bOn);

protected:
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;

private:
	TSharedPtr<class FImpactSound, ESPMode::ThreadSafe> Player(); // nothing before the engine has asked for it

	FCriticalSection Gate; // the engine asks for the generator from a thread of its own
	TSharedPtr<class FImpactSound, ESPMode::ThreadSafe> Sound;
	TArray<TPair<std::vector<impact::Bang>, double>> Early; // bangs from before there was one
	bool bListening = false;
};
