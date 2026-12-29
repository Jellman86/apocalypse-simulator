// The part of the scene that knows what the observer's place hears. What happens there comes from the model, and ImpactCore/Sound.cpp turns
// it into sound. From space, from the map and while the simulation stands still there is nothing to hear.
#include "ImpactScene.h"

#include "ImpactEars.h"
#include "ImpactHouses.h"

#include "GameFramework/PlayerController.h"
#include "ImpactCore/Nuclear.h"
#include "ImpactCore/Sound.h"

// Everything that goes off and can be heard there, in the order in which it does.
const std::vector<impact::Arrival>& AImpactScene::HeardAtHome()
{
	const FVector2D Place = ObserverPlace();
	const impact::Effects* E = IsRock() ? &EffectsHere() : nullptr;
	const std::shared_ptr<const impact::Air> Air = IsFluid() ? GetAir() : nullptr;
	const FImpactComet::FKnown* Pieces = AllPieces();
	const void* From = Pieces ? static_cast<const void*>(Pieces->Comet.get()) : static_cast<const void*>(Air.get());
	const FVector4 Asked(ScenarioNumber + 1e6 * (IsNuclear() ? Bombs.Version() : 0), Place.X + 1e3 * Place.Y, E ? E->overpressurePa : 0, E ? E->blastArrivalSeconds : 0);
	if (SoundOf == Asked && SoundBy == From)
		return Sounds;
	SoundOf = Asked, SoundBy = From;
	Sounds.clear();
	const double Back = impact::bearingTo(Place.X, Place.Y, LatitudeDeg, LongitudeDeg).degrees;
	if (IsNuclear())
		Sounds = impact::arrivals(Bombs.Strike(), Place.X, Place.Y);
	else if (Pieces)
		Sounds = impact::arrivals(*Pieces->Comet, Place.X, Place.Y);
	else if (Air)
	{
		const impact::Outlook O = Air->outlookAt(ObserverM, ObserverBearing());
		if (O.blastSeconds > 0 && O.overpressurePa.value >= impact::kHeardPa)
			Sounds.push_back({O.blastSeconds, Back, {0, O.overpressurePa.value, impact::blastLengthM(Simulation->summary().entryEnergyMt * 1000, ObserverM) / 340.3, O.windMps.value}});
	}
	else if (IsRock() && !IsFluid() && !IsComet())
		Sounds = impact::arrivals(*Simulation, ObserverM, ObserverBearing(), Back);
	return Sounds;
}

// What goes on and on there at this moment.
impact::Hearing::Steady AImpactScene::HumAtHome(double PassedS)
{
	impact::Hearing::Steady Out;
	Out.windMps = 4; // a gentle breeze on a usual day: our own
	const FVector2D Place = ObserverPlace();
	// How hard it shakes, and which share of that is left now.
	const auto Shakes = [&](double Intensity, double Share) {
		const impact::Swing At = impact::swing(Intensity);
		Out.groundMps = 2 * UE_DOUBLE_PI * At.hertz * At.metres * Share, Out.groundHertz = At.hertz;
		Out.rattle = FMath::SmoothStep(3.0, 9.0, Intensity) * Share; // dishes and windows rattle from 4 on: the scale of Mercalli
	};
	if (IsQuake())
	{
		const double Most = impact::swing(QuakeAtHome().intensity.best).metres;
		if (Most > 0)
			Shakes(QuakeAtHome().intensity.best, SwingAtHome().metres / Most);
	}
	else if (IsRock())
	{
		double Intensity = 0, Comes = 0, FarM = ObserverM;
		if (const impact::Comet::Here* Pieces = PiecesAtHome())
			Intensity = Pieces->shaking.much, Comes = Pieces->shaking.seconds, FarM = Pieces->closestM;
		else if (!IsComet())
			Intensity = EffectsHere().shakingIntensity, Comes = EffectsHere().seismicArrivalSeconds;
		// The first waves run at 5 km/s, as in Collins et al. (2005), and the slowest strong ones along the ground at about 3. After them it
		// dies away. That it goes like this is our own.
		if (const double Since = Time - Comes, Lasts = FarM / 3000 - FarM / 5000 + Simulation->summary().excavationSeconds; Intensity >= 1.5 && Since > 0)
			Shakes(Intensity, Since < Lasts ? 1 - FMath::Exp(-Since) : FMath::Exp((Lasts - Since) / 8));

		if (const std::shared_ptr<const impact::Air> Air = IsFluid() ? GetAir() : nullptr)
			if (const std::optional<impact::AirRing> Ring = Air->airAt(ObserverM, FMath::Min(FluidSeconds(), Air->until())))
				Out.windMps = FMath::Max(Out.windMps, FMath::Abs(Ring->windMps));
		const double Lies = DebrisAtHome().DownKgM2;
		if (PassedS > 0 && Lies > LayKgM2 && DebrisGrainM() > 1e-3) // finer grains land without a sound
			Out.stonesKgM2S = FMath::Min((Lies - LayKgM2) / PassedS, 20.0), Out.stoneM = DebrisGrainM();
		LayKgM2 = Lies;
	}
	else if (IsStill() && Slowed().Slowing().sudden && Brake.Rush())
	{
		const impact::SuddenStop::Here Blows = Brake.Rush()->at(Place.X, Place.Y, Time);
		Out.windMps = FMath::Max(Out.windMps, Blows.nearGround * FMath::Sqrt(FMath::Square(Blows.windEastMps) + FMath::Square(Blows.windNorthMps)));
	}
	return Out;
}

void AImpactScene::UpdateSound(float DeltaSeconds)
{
	const double Was = SoundTo, Passed = Time - Was;
	SoundTo = Time;
	SinceBangS += DeltaSeconds;
	// A blast that comes right at the end is still heard to its end.
	const bool bGoesOn = bPlaying || (bPlayedOut && SinceBangS < 8);
	const bool bHears = UImpactEars::IsWanted() && bLookFromHome && Setup == ESetup::None && !Ready.IsOn() && bGoesOn && !(IsRock() && EffectsHere().insideCrater && Time > 0);
	Ears->Listen(bHears);
	if (!bHears)
	{
		if (IsRock())
			LayKgM2 = DebrisAtHome().DownKgM2;
		return;
	}
	// Whoever picks another moment does not hear all that was in between, but does hear what happens right then.
	const bool bJumped = Passed < 0 || Passed > 1.5 * Rate * DeltaSeconds + 0.3;
	const double From = bJumped ? Time - 0.3 : Was;
	if (bJumped)
		Ears->Hush();
	Ears->Set(HumAtHome(bJumped ? 0 : Passed));

	FVector Eye;
	FRotator Look;
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!Player)
		return;
	Player->GetPlayerViewPoint(Eye, Look);
	const FVector RightHand = Look.Quaternion().GetRightVector();
	const FVector2D Place = ObserverPlace();
	const FVector East = FromEarth(FRotator(0, Place.Y + 90, 0).Vector()), North = FromEarth(FRotator(Place.X + 90, Place.Y, 0).Vector());
	for (const impact::Arrival& One : HeardAtHome())
	{
		if (One.seconds <= From)
			continue;
		if (One.seconds > Time)
			break;
		impact::Bang Heard = One.bang;
		Heard.afterS = (One.seconds - From) / FMath::Max(Rate, 1.0); // on the clock of whoever watches
		const double Compass = FMath::DegreesToRadians(One.fromDeg);
		Ears->Bang({Heard}, FVector::DotProduct(North * FMath::Cos(Compass) + East * FMath::Sin(Compass), RightHand));
		SinceBangS = 0;
	}
}
