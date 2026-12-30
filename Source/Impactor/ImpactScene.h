#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "GameFramework/Actor.h"
#include "ImpactAttack.h"
#include "ImpactComet.h"
#include "ImpactCore/Danger.h"
#include "ImpactCore/Cloud.h"
#include "ImpactCore/Fluid.h"
#include "ImpactCore/Reentry.h"
#include "ImpactCore/Sound.h"
#include "ImpactCore/Zones.h"
#include "ImpactPass.h"
#include "ImpactSunlight.h"
#include "ImpactMoon.h"
#include "ImpactStill.h"
#include "ImpactProgress.h"
#include "ImpactDark.h"
#include "ImpactReady.h"
#include "ImpactQuake.h"
#include "ImpactStar.h"
#include "ImpactSky.h"
#include "ImpactSun.h"
#include "ImpactVolcano.h"
#include "ImpactWinter.h"
#include "ImpactText.h"
#include "ImpactHouses.h"
#include "ImpactScene.generated.h"

class UDirectionalLightComponent;
class UPointLightComponent;
class UImpactCloud;
class UImpactFluid;
class UImpactHills;
class UImpactImagery;
class UImpactBlast;
class UImpactOcean;
class UImpactOverlay;
class UMaterialInstanceDynamic;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class UProceduralMeshComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;

// Holds what is being simulated, an asteroid, a nuclear attack, an earthquake, an exploding star, a volcano, a storm from the Sun or a passing star, and draws it. Everything it shows is read from the
// physics core, at true scale: one Unreal unit is one centimetre, with ground zero at the origin and the asteroid
// arriving from -X.
UCLASS()
class AImpactScene : public AActor
{
	GENERATED_BODY()

public:
	AImpactScene();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	const impact::Scenario& GetScenario() const { return Scenario; }
	const impact::Simulation& Sim() const { return *Simulation; }
	uint32 Number() const { return ScenarioNumber; } // grows with every change to the scenario

	// Ignored when the scenario is not valid. Keeps the current moment unless bRestart is set.
	void SetScenario(const impact::Scenario& NewScenario, bool bRestart);

	// OnScenarioChanged fires at every change to the scenario, so many times while a slider is dragged.
	// OnEditFinished fires once the change is complete: when the slider is let go, or at once for anything
	// else. Turning the heading fires neither, and nor does moving ground zero from land to land.
	FSimpleMulticastDelegate OnScenarioChanged;
	FSimpleMulticastDelegate OnEditFinished;
	void BeginEdit() { bEditing = true; }
	void EndEdit();
	bool IsEditing() const { return bEditing; }

	// All of them are kept, so that one can go back to any.
	using EEvent = EImpactEvent;
	EEvent GetEvent() const { return Event; }
	void SetEvent(EEvent Which);
	bool IsRock() const { return Event == EEvent::Asteroid; }
	bool IsNuclear() const { return Event == EEvent::Weapon; }
	bool IsQuake() const { return Event == EEvent::Quake; }
	bool IsStar() const { return Event == EEvent::Star; }
	bool IsVolcano() const { return Event == EEvent::Volcano; }
	bool IsBehindCloud(const FVector& EyeM, const FVector& PlaceM) const;
	bool IsUnderAsh(const FVector& From, const FVector& Place) const;
	double LightHere() const { return bShaded ? UnderAsh : 1; } // the share of daylight that the cloud of an explosion leaves at home
	bool IsDarkUnderPlume() const { return bShaded && UnderAsh < impact::kDusk; } // at home, right now
	bool IsSolar() const { return Event == EEvent::Solar; }
	bool IsPass() const { return Event == EEvent::Pass; }
	bool IsSunlight() const { return Event == EEvent::Sunlight; }
	bool IsWarmth() const { return IsPass() || IsSunlight(); } // the years after a change of the light that the Earth gets
	bool IsStill() const { return Event == EEvent::Still; }
	bool IsFast() const { return IsFluid() || (IsStill() && Brake.Slowing().sudden); } // the winds need the scale that goes up to thousands of km/h
	const impact::LayerScale& ScaleOf(impact::Layer Of) const { return impact::scale(Of, IsWide(Of), IsVolcano()); }
	bool IsWide(impact::Layer Of) const; // whether it takes the scale that goes further up
	const impact::Dangers& DangersOf(impact::Layer Of) const; // from where on it kills, in this event
	bool IsMoon() const { return Event == EEvent::Moon; }
	bool IsEverywhere() const { return IsWarmth() || IsStill() || IsMoon(); } // it happens to the whole Earth, and ground zero is the observer's place

	// A comet in pieces. In ImpactPieces.cpp. The piece that is shown is the asteroid in everything else here, and the map, the rings and
	// the people killed are of all of them.
	const FImpactComet& Comet() const { return Swarm; }
	bool IsComet() const { return IsRock() && Swarm.bOn; }
	const FImpactComet::FKnown* AllPieces() const { return IsComet() ? Swarm.Known() : nullptr; } // null until worked out
	const impact::Comet::Here* PiecesAtHome() const; // where the observer is, likewise
	double SinceFirst() const { return IsComet() ? Swarm.Piece().seconds : 0; } // when the one that is shown hits, after the first
	void SetComet(bool bOn); // or a single asteroid. Each keeps its settings
	void SetCometPlan(const FImpactComet::FPlan& Plan); // ignored when it cannot be used
	void LoadComet(const impact::ImaginedComet& One);
	const char* WhichComet() const; // the id of the example that this is, or null
	void SetPiece(int32 Which);		// shows this one, from its start. The settings are those of the first

	// Nuclear weapons. In ImpactNuclear.cpp.
	const FImpactAttack& Attack() const { return Bombs; }
	const FImpactWinter::FKnown* YearsAfter() const { return IsNuclear() ? Smoke.Known(Bombs) : nullptr; } // the smoke and the cold. Null until worked out
	const FImpactDark::FKnown* DarkYears() const { return IsRock() ? Haze.Known(HazeOf()) : nullptr; } // the same for an asteroid
	bool GetsDark() const { return DarkYears() && DarkYears()->Years.matters(); }
	TOptional<double> GetDarkProgress() const { return IsRock() ? Haze.GetProgress() : TOptional<double>(); }
	void SetPlan(const FImpactAttack::FPlan& Plan, bool bRestart); // ignored when it cannot be used
	void LoadExplosion(const impact::NuclearPreset& Preset);	   // with its place, if it has one
	double SinceBurst() const { return Time - Bombs.Burst().seconds; } // the main one
	double SinceCloud() const { return IsNuclear() ? SinceBurst() : Time; }
	impact::CloudFilm::Frame CloudNow() const; // empty as long as there is none
	bool HasCloud() const { return IsNuclear() || Digging().has_value(); } // whether a mushroom cloud can be simulated

	// Earthquakes. In ImpactTremor.cpp.
	const FImpactQuake& Tremor() const { return Fault; }
	void SetQuake(const impact::QuakeScenario& Scenario, bool bRestart); // ignored when it cannot be used
	void LoadQuake(const impact::FamousQuake& Famous);
	std::optional<impact::PlateEdges::Near> NearestEdge() const;
	impact::QuakeScenario UsualFault(std::optional<impact::FaultKind> Kind, double Magnitude) const; // at the place where it starts
	bool HasPlate() const; // whether one plate slides under another there, shallow enough to stick
	const impact::QuakeHere& QuakeAtHome() const; // where the observer is
	double ShakenAtHome() const;				  // the strength of the shaking there, on Mercalli's scale
	impact::Swing SwingAtHome() const;			  // how the ground there moves at this moment
	FQuat JoltAtHome() const;					  // how a blast that has just come by there shakes whoever looks. In ImpactSound.cpp

	// Exploding stars. In ImpactShine.cpp. Ground zero is the place right under the star when its rays arrive.
	const FImpactStar& Shine() const { return Bright; }
	void SetStar(const impact::StarScenario& Scenario, bool bRestart); // ignored when it cannot be used
	void LoadStar(const impact::FamousStar& Famous);
	const impact::StarHere& StarAtHome() const; // where the observer is

	// Volcanoes. In ImpactAsh.cpp. Ground zero is the volcano.
	const FImpactVolcano& Vent() const { return Mountain; }
	void SetVolcano(const impact::VolcanoScenario& Scenario, bool bRestart); // ignored when it cannot be used
	void LoadVolcano(const impact::FamousEruption& Famous);
	const impact::VolcanoHere* VolcanoAtHome() const; // where the observer is. Null until it has been worked out

	// Storms from the Sun. In ImpactAurora.cpp. Ground zero is a place under the lights, at midnight when they are at their best.
	const FImpactSun& Solar() const { return Gale; }
	void SetSolar(const impact::SolarScenario& Scenario, FImpactSun::EWhen When, bool bRestart); // ignored when it cannot be used
	void LoadSolar(const impact::FamousSolarStorm& Famous);
	const impact::SolarHere& SolarAtHome() const; // where the observer is
	FVector ToSun() const;	// at this moment, in the scene's axes
	FVector ToLights() const; // the magnetic pole on the observer's half of the Earth, likewise

	// A star that passes through the solar system. In ImpactPassing.cpp. Time counts from when it is closest to the Sun, and ground zero is
	// the observer's place.
	const FImpactPass& Passing() const { return Wanderer; }
	void SetPass(const impact::PassingStar& Star, bool bRestart); // ignored when it cannot be used
	void LoadPass(const impact::ImaginedPass& Pass);
	double PassDays() const; // the moment shown, on the clock of impact::StarPass
	FVector ToLamp(impact::Orb Which) const; // towards the Sun, the star or, for the Earth, whatever is brighter, in the scene's axes
	// What lights the Earth at the moment shown, as shares of today's sunlight, how far away it is in au, and how warm the world is.
	struct FLamps
	{
		double Sun = 1, Star = 0, SunAu = 1, StarAu = 0, World = 15;
		double All() const { return Sun + Star; }
	};
	FLamps Lamps() const;
	// The years that follow, whether a star passes or the Sun changes, and the moment shown on their clock.
	std::shared_ptr<const impact::WarmYears> Warm() const; // null until worked out
	uint32 WarmVersion() const { return IsPass() ? Wanderer.Version() : Dimmer.Version(); }
	double WarmDays() const { return IsPass() ? PassDays() : SunlightDays(); }

	// A Sun that fades, brightens or goes out. In ImpactFading.cpp. Time counts from when that begins.
	const FImpactSunlight& Sunlight() const { return Dimmer; }
	void SetSunlight(const impact::SunChange& Change, bool bRestart); // ignored when it cannot be used
	void LoadSunlight(const impact::ImaginedSun& One);

	// An Earth that turns more and more slowly. In ImpactStopping.cpp. Time counts from when that begins.
	const FImpactStill& Slowed() const { return Brake; }
	void SetStill(const impact::Slowing& Slowing, bool bRestart); // ignored when it cannot be used
	void LoadStill(const impact::ImaginedStop& Stop);
	double Turning() const; // how fast it turns at the moment shown, as a share of today's speed
	double SeaComesS() const; // to the observer's place after a sudden stop or with the Moon, or -1
	double FloodM() const;  // how deep the observer's place is under the sea by then

	// A Moon that comes closer. In ImpactNearing.cpp. Time counts from when it sets out.
	const FImpactMoon& Nearing() const { return Orbiter; }
	void SetMoon(const impact::NearMoon& Moon, bool bRestart); // ignored when it cannot be used
	void LoadMoon(const impact::ImaginedMoon& One);
	static constexpr double MoonAside = 38; // how many degrees from the middle of the day it is seen from in space
	double MoonAway() const; // from the middle of the Earth at the moment shown
	double MoonMonthS() const; // how long it takes to go round from there
	double MoonSkyS() const;   // and until it stands over the same place again, on an Earth that turns
	double MoonFromEyeDeg() const; // how far east of the eye that looks from space it stands
	FVector ToMoon() const;	 // from there, in the scene's axes
	// What the observer sees by, as shares of the light that reaches the Earth from the Sun: at the ground from the Sun and from the Moon,
	// and that of the Moon above the air.
	struct FMoonlight
	{
		double Sun = 0, Moon = 0, Above = 0, Hidden = 0; // the last is how much of the Sun the Moon hides
		FVector ToMoon = FVector::UpVector;				 // from the observer
	};
	FMoonlight MoonlightAtHome() const;

	// The time of day at the observer's place when it happens, in hours by the Sun, for the events that can come at any time. Those that
	// really happened keep their own until the user picks another. ImpactSky.cpp.
	bool HasHours() const;
	bool HasLater() const;
	double HomeSunkM() const { return SunkM; } // how far the round ground around the observer is out of the way
	const char* Famous() const; // the id of the real event that this is, or null
	TOptional<double> RealHour() const;
	double GetHour() const;
	void SetHour(double Hour);
	void UseRealHour() { bOwnHour = false; }
	FImpactSky::ECover GetCover() const { return Heavens.Cover; }
	void SetCover(FImpactSky::ECover Cover);
	struct FDaytime
	{
		FVector ToSun = FVector::UpVector; // in the scene's axes
		double SunHighDeg = 90, Sun = 1, Moon = 0, Veiled = 1; // the light of both as in FMoonlight, and the share of it that debris and smoke in the air leave
		double Night = 0; // goes from 0 at dusk to 1
		double Starry = 0; // the same for the stars, which come out later
	};
	FDaytime DaytimeAtHome() const;

	double SpinDeg() const; // how far the view from space has gone around the Earth, to the east

	// Where the observer is, whether a place was chosen or only a distance.
	FVector2D ObserverPlace() const; // latitude and longitude
	static FVector2D Ashore(const FVector2D& Place); // latitude and longitude of the nearest land, for a town that ShorePlace() is meant for
	FVector2D ShorePlace() const;	 // the same, or the nearest land where a town stands by the sea and the relief, in steps of some 10 km, has only water
	static FVector2D PlaceOf(const FVector& EarthDirection);

	// The warmed air and the glowing sky after a large impact. From the fluid simulation where it runs, otherwise from
	// the debris of the scaling laws, which takes a second or two. Null until then, and where nothing of the kind happens.
	std::shared_ptr<const impact::Air> GetAir() const;
	double ClearedM() const;
	double AirSeconds() const { return IsFluid() ? FluidSeconds() : Time; } // on its clock, at the moment shown

	// Large impacts are worked out by the fluid simulation in the background and drawn from it. It restarts when
	// the scenario changes, but not while a slider is still being dragged.
	void SetFluid(bool bOn, double Detail);
	bool IsFluid() const; // on, and the scenario suits it
	bool WantsFluid() const { return bFluid; }
	double FluidDetail() const { return Detail; } // particles across the asteroid
	const UImpactFluid* GetFluid() const { return Fluid; }
	double GetFluidProgress() const; // share of the whole run that is done
	std::vector<impact::RiskRing> FluidRisks() const; // the chance of dying at each distance, from the run
	const FImpactProgress& GetProgress() const { return Progress; }
	TOptional<double> GetSkyProgress() const { return SkyWork.IsValid() && SkyTask ? SkyTask->done.load() : TOptional<double>(); }
	// Working everything out before it is played, and leaving it at what there is by now.
	const FImpactReady& Readying() const { return Ready; }
	void Play();		// once it is ready, or right now
	void StopWorking(); // on the simulations that take long. What they have shown so far is kept, and the timeline ends there
	bool CanStop() const;
	bool IsGrowing() const;	  // what the picture itself is made from is still being simulated
	bool AwaitsWaves() const; // the tsunami is worked out once the impact is
	bool HasPendingWork() const; // something for this event has not finished or started yet
	bool WasCut() const;
	bool IsWaiting() const { return bWaiting; } // playback has caught up with the simulation
	double FluidSeconds() const; // since first contact, at the moment shown

	void SetTime(double Seconds);
	double GetTime() const { return Time; }
	double StartTime() const;
	double EndTime() const;
	void Restart();

	// Where the camera should look by default at the current moment, in metres.
	double SuggestedDistance() const;
	FVector SuggestedTarget() const;

	bool bPlaying = true;
	bool bPlayedOut = false; // it has run to the end, and there it still is
	double Rate = 1.0;
	bool bAutoRate = true; // slows down for the impact and speeds up as events slow down, until a speed is chosen

	// While things are being chosen nothing moves, and the asteroid's way in is shown instead. Begin() sets it off.
	enum class ESetup
	{
		None,
		Path,
		Map, // seen from above
	};
	void SetSetup(ESetup Stage);
	ESetup GetSetup() const { return Setup; }
	void Begin();

	// Middle of the asteroid at a time before the impact, in metres, and how fast it is going. Follows its orbit in
	// from space, then the numbers of whichever model is running.
	FVector AsteroidAt(double Seconds, double* SpeedMps = nullptr) const;
	const TArray<FVector>& WayIn() const { return Way; } // its whole path from space to the ground
	// Somebody watching: at a real place if one has been chosen, otherwise this far away to the right of the asteroid's
	// path. Moving ground zero changes the distance to a real place.
	struct FHome
	{
		FString Name; // empty = none chosen
		double LatitudeDeg = 0, LongitudeDeg = 0;
	};
	double ObserverM = UsualObserverM;
	void SetObserver(double Metres); // forgets the real place
	void SetHome(const FHome& Place);
	const FHome& GetHome() const { return Home; }
	void Visit(const FHome& Place); // to see what it is like there, without forgetting where the user is
	const FHome* GetOwn() const { return TrueHome.Name.IsEmpty() ? nullptr : &TrueHome; } // while visiting
	void GoHome();
	FString PlaceWord() const; // what ground zero is called on the map
	// The city that a well-known earthquake or a passing star is seen from until a real place is chosen. Null if there is none.
	const FHome* GetStand() const { return Home.Name.IsEmpty() && !Stand.Name.IsEmpty() && (IsQuake() || IsEverywhere()) && FVector2D(LatitudeDeg, LongitudeDeg) == StandsFor ? &Stand : nullptr; }
	double ObserverBearing() const; // radians from the asteroid's direction of travel, towards the right
	FVector ObserverOut() const; // from Earth's centre, in the scene's axes
	double ObserverEyeM() const; // height of their eyes above the undisturbed ground
	// How high above their horizon the top of the cloud stands, or the place where a bomb or an asteroid bursts. Less if it is about to be overhead, where
	// nobody could look at it and at the horizon as well.
	FVector CloudOut(const impact::CloudFilm::Frame& Now) const;
	FVector CloudAxis(double HeightM, const impact::CloudFilm::Frame& Now) const; // the middle of an asteroid's cloud at that height. It leans if it burst in the air
	double CloudGrownM(const impact::CloudFilm::Frame& Now) const; // how high its top is. A burst begins where it is brightest, not at the top of its trail
	double HighFromHomeDeg() const;
	double MoonEyeRadii() const; // how far from the Earth's centre it is seen from in space, so that the Moon gets into the picture
	FVector ObserverEye() const;  // where they are, in metres from the Earth's centre: on a roof nearby if houses stand in the way
	FVector ToLight(bool bAsh = false) const; // the sun that lights them, or the cloud of a volcano, which works out for itself what gets through
	FVector ObserverLook() const; // which way along the ground there is something to see

	// Where on Earth it happens, and the compass direction the asteroid travels. The scene always has it arriving from
	// -X. Moving the place sets the depth of the water to that of the sea there.
	double LatitudeDeg = 0.0;
	double LongitudeDeg = 0.0;
	double HeadingDeg = 90.0;

	void SetGroundZero(double Latitude, double Longitude); // and starts again
	void SetNearby(); // where the user has chosen last. Or else close to them, and then it moves along with them until it starts
	TOptional<FVector2D> ChosenPlace; // the last one that the user has set
	FVector2D PlaceNearby() const;	 // close to the observer. New York until anybody says where they are
	TOptional<FVector2D> Nearby;	 // the one that nobody has chosen
	static FVector2D PlaceFrom(double Latitude, double Longitude, double Metres, double Degrees); // so far away, clockwise from north

	// The nearest town, or the coordinates where there is none.
	static FString NameOf(double Latitude, double Longitude, bool* bNear = nullptr); // "Near Zurich", or just the town if the caller wants to know that it is only near

	// Directions in the scene and in Earth's own axes: X through 0° N 0° E, Y through 90° E, Z through the north pole.
	FVector ToEarth(const FVector& SceneDirection) const;
	FVector FromEarth(const FVector& EarthDirection) const;

	// The place where a line of sight meets the ground. Returns the distance to it in metres, or -1 if the line
	// misses Earth. The ground is taken as a smooth sphere.
	double FindPlace(const FVector& EyeM, const FVector& Ray, double& Latitude, double& Longitude) const;

	// How far each kind of harm reaches: from the simulation where it runs, otherwise from the formulas. Empty until the
	// simulation has got far enough to say.
	const std::vector<impact::Zone>& Zones() const;
	// How far one of them goes in one direction, in radians from the asteroid's. The blast of an asteroid reaches further
	// to some sides than to others. Between the least and the most of it, in words.
	double EdgeOf(const impact::Zone& Zone, double Bearing) const;
	FString ReachOf(const impact::Zone& Zone) const;
	TOptional<double> PeopleIn(int32 Zone) const; // of those. Unset until they have been counted
	// How many are killed inside it. Unset until that is known, and for fallout.
	TOptional<FImpactShare> KilledIn(int32 Zone) const;
	TOptional<FImpactShare> KilledNearEdge(int32 Zone) const; // between it and the next ring within it
	TOptional<FImpactShare> KilledInAll() const; // in the whole world, by a rock or a comet
	TOptional<double> KilledByAny() const; // the same for whatever it is, as the Damage page has it
	TOptional<FImpactShare> KilledHere() const;	  // by an asteroid or an earthquake, of the people around the observer
	// The chance of dying on the first day for somebody who lives at that place, and whether the fallout of that day could kill people
	// outdoors. Unset until it is known, and for what kills nobody at once.
	TOptional<double> DiesAt(double Latitude, double Longitude, bool* bFallout = nullptr) const;
	uint64 DeathsOf() const; // another number whenever DiesAt() may say something else, and 0 while it says nothing
	// The lines around everywhere that something reaches, for what has no one middle. Null for an asteroid, and until known.
	const TArray<FImpactAttack::FEdge>* Edges() const;
	bool HasCounted() const; // the people inside them
	double OverpressureAt(double Metres) const;	  // from the formulas, at its peak, averaged over all directions
	bool HasShaking() const { return IsRock() && Simulation->summary().hasSeismic; }
	// How far the air blast and the first shaking have got by now, or 0.
	double BlastNowM() const;
	double ShakingNowM() const;
	bool IsRingOn(const impact::Zone& Zone) const;
	void SwitchRing(const impact::Zone& Zone);
	// What a map has to show: the latitude and longitude of its middle, and how far it is from there to the edge. That
	// takes in every ring that is on, all explosions, and the observer if not much further.
	FVector2D MapMiddle(double& ReachM) const;
	FVector PicturesAt() const;
	bool bShowRings = true;

	bool bNothingYet = false;  // nothing has been chosen, so there is only the Earth to show
	bool bPlacing = false;	   // a click on the map moves ground zero there
	FVector DazzleAt = FVector::ZeroVector; // the asteroid that shines in the air, in metres, and how wide it is drawn
	double DazzleM = 0;
	double PlacingFrom = 0;	   // but not before this moment, by FPlatformTime
	bool bPickingHome = false; // the next click on the map says where the observer is
	bool bShowFireball = true;
	bool bShowMushroom = true;
	bool bShowDebris = true;
	bool bShowBlast = true;
	bool bShowDamage = true;
	bool bShowClouds = true;
	bool bShowHouses = true;
	bool bCutaway = false; // see the shock wave inside the rock
	bool bShowSky = true;
	bool bShowPlaces = true; // borders and town names
	bool bShakeView = true;	 // with the ground and with a blast, when looking from the observer's place
	bool bShowHills = true;
	bool bSatellite = true;  // fetch detailed pictures of the ground
	void ShowSatellite(bool bOn); // and remember it
	const UImpactImagery* GetImagery() const { return Imagery; }
	const UImpactHills* GetHills() const { return Hills; }
	bool HillsShown() const { return HasHills(); }
	double GetStoppedDown() const { return StoppedDown; }
	bool HasTownAtZero() const; // whether the close-up can show one
	bool HasHills() const, CanHaveHills() const;
	double HillM(const FVector& Out) const; // how high the land lies there, as it is drawn, against ground zero
	bool IsBehindHill(const FVector& Eye, const FVector& There) const; // both from the Earth's centre
	bool bShowWaves = true;
	const UImpactOcean* GetOcean() const { return Ocean; }
	UImpactOcean* GetOcean() { return Ocean; }
	const UImpactBlast* GetBlast() const { return Shock; }
	UImpactBlast* GetBlast() { return Shock; }
	UImpactCloud* GetCloud() const { return Cloud; }
	const class UImpactEars* GetEars() const { return Ears; }
	const std::vector<impact::Arrival>& HeardAtHome(); // the bangs that reach the observer's place, in order

	// Where the ground should be sharp: ground zero, or the observer's place while looking from there.
	bool bLookFromHome = false;
	bool bFromAbove = false; // the map: lit from above, without clouds
	FVector2D ViewMiddle = FVector2D::ZeroVector; // of the map: latitude and longitude, and how far it shows
	double ViewReachM = 1e6;
	FVector CloseTo = FVector::UpVector; // the way to what the close-up looks at, and how far that shows
	double CloseReachM = 1e30;
	FVector Watches = FVector::ZeroVector; // which way the viewer looks from home

	// The quantity that the map is coloured by.
	UImpactOverlay* GetOverlay() const { return Overlay; }
	UImpactHouses* GetHouses() const { return Houses; }
	bool IsAblaze() const; // the fireball lights the land
	const TArray<UImpactHouses::FRing>& GetRings() const { return AroundZero; }
	UImpactHouses* GetCity() const { return City; } // the one at ground zero, for the close-up
	double PowerAgainstQuebec() const;
	double PlumeDark() const; // from when on the cloud of a large asteroid makes it as dark, seconds since it hit. 0 for never
	FVector2D DebrisDark() const;  // from when to when it is darker below it than once dusk has ended, seconds on the clock of the air. 0 for never
	double DebrisSinksFor() const; // from high up in the air to the ground at the observer's place, seconds. In ImpactFalling.cpp
	bool IsFlashing() const { return bFlashing; } // lightning over a volcano
	UImpactHouses::FFate HousesAtHome() const; // what happens to those around the observer. In ImpactHouses.cpp
	bool IsOverlayOn() const;

	void LoadPreset(const impact::Preset& Preset);

	// Writes a JSON summary and two CSV tables. Returns the folder, or an empty string on failure.
	static FString ExportRoot(); // where saved numbers go
	FString Export() const;

	double GroundHeight(double DistanceM) const; // now, by whichever formulas apply
private:
	struct FDeadly
	{
		uint64 Of = 0;
		impact::Dangers Known;
	};
	mutable FDeadly Deadly[impact::kLayers];
	EEvent Event = EEvent::Asteroid;
	FImpactQuake Fault;
	FVector2D FaultAt = FVector2D::ZeroVector; // where it was laid
	FVector2D CommonPlace = FVector2D::ZeroVector; // of asteroids and bombs, to go back to from an earthquake or a star
	void LayFault(const impact::QuakeScenario& Scenario);
	void MoveFault(); // to a new place, where other faults are to be expected
	double QuakeShown() const; // how long the shaking takes to get to all the main rings
	double QuakeEnd() const;
	double QuakeRate() const;
	double QuakeDistance(FVector& Target) const;
	double SunkM = 0;
	int32 HomeRings = 0, HomeSegments = 0;
	double ZeroM = 0; // how high ground zero lies, or the observer if that is far away. The scene counts from there
	double RimM() const; // how far out from ground zero the ground has a shape of its own
	struct
	{
		FVector Out = FVector::ZeroVector;
		double ShapedM = 0, FloodM = 0, ZeroM = 0;
		const void* Hills = nullptr;
	} HomeLaid; // what the round ground there was made for
	void UpdateHours();
	// In ImpactFalling.cpp: what falls back from space over the observer.
	struct FDebris
	{
		double AloftKgM2 = 0, DownKgM2 = 0; // still sinking, and on the ground
		double Through = 1;		    // the share of daylight that gets through what is aloft
		double CandelaM2 = 0, Kelvin = 0;   // how bright the sky glows, and how hot the grains are that do it
	};
	double DebrisGrainM() const;
	FDebris DebrisAt(double DistanceM, double Bearing, double GrainM, double Sinks, double Now) const; // so many seconds after it hit
	const FDebris& DebrisAtHome() const;
	void BuildFalling(TFunctionRef<UMaterialInstanceDynamic*(const TCHAR*)> Instance);
	void UpdateFalling(double Light, double Gain);
	mutable FDebris Fallen;
	mutable FVector4 FallenOf = FVector4(-1, 0, 0, 0);
	mutable const void* FallenBy = nullptr;
	mutable FVector4 DarkenedOf = FVector4(-1, 0, 0, 0);
	mutable const void* DarkenedBy = nullptr;
	mutable FVector2D Darkened = FVector2D::ZeroVector;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Falling;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FallingMaterial;
	TArray<FVector> FallPoints;
	double FallClock = 0;
	FVector4 DrawnOf = FVector4(-1, 0, 0, 0); // what the sky above was last worked out for
	const void* DrawnBy = nullptr;
	bool bFalls = false;
	void UpdateClouds(const FDaytime& Now, double Share, double SunGain, const FVector& ToLamp, double LampLit, const FLinearColor& Glowing, double Gain);
	void BuildClouds(TFunctionRef<UMaterialInstanceDynamic*(const TCHAR*)> Instance);
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Clouds; // of the weather: those nearer than the event, and those farther away
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> CloudMaterials;
	UPROPERTY() TObjectPtr<UVolumeTexture> Billowing;
	TFuture<TArray<uint8>> Carving;
	double Drifted = 0, DriftedAt = 0;
	double Lessened = 1; // what of the light of Lamp the ash of a volcano leaves, or the dust of a town
	double Streetlit = 0; // how much light the lamps around the observer give, against a town where all are on
	double AirLit = 1; // the share of the air around the observer that is not in the shade of the ash, or of a town's dust
	double DustClear = 1; // what gets through that dust
	bool bHazy = false;	  // the air is as hazy as it is
	FVector Lamp = FVector::UpVector;  // towards what lights the smoke at home, as long as that is bright against the full Sun
	FVector Shone = FVector::UpVector; // towards the fireball, and its light in suns
	double ShoneSuns = 0;
	double UnderAsh = 1; // the share of daylight that a volcano's cloud leaves at home, or that of an explosion
	bool bShaded = false; // by the cloud of an asteroid or a bomb
	struct
	{
		FVector Out = FVector::UpVector; // from the middle of the Earth
		double Seconds = -1; // since its explosion, or none at all
	} CloudOver; // of the clouds that are to be seen, the one that the observer is nearest to
	mutable struct
	{
		std::shared_ptr<const impact::CloudFilm> Film;
		FVector2D At = FVector2D(-1, 0); // how far away and in which direction
		double Seconds = 0;
	} UnderPlume;
	void UpdateShade();
	void Darken(const impact::UnderCloud& Light);
	double RimLight = 0.12; // the light from the open sky beyond its edge, deep under it
	double Opened = 1; // how many times brighter than by day everything is shown at the observer's place
	FImpactSky Heavens = FImpactSky::Remembered();
	bool bOwnHour = false; // picked by the user for this event
	bool bHours = false;   // the lights are set by it
	const char* HourOf = nullptr; // the real event that was there last
	EImpactEvent LaidFor = EImpactEvent::Asteroid; // the rings of the ground
	void TickQuake();
	void PaintQuake();
	FImpactStar Bright;
	FVector2D BrightAt = FVector2D::ZeroVector; // the place it was worked out for
	void LayStar(const impact::StarScenario& Scenario);
	double StarEnd() const;
	double StarRate() const;
	double StarDistance(FVector& Target) const;
	void TickStar();
	void UpdateStar(const FVector& Eye);
	void LendMeshes();
	FImpactVolcano Mountain;
	void LayVolcano(const impact::VolcanoScenario& Scenario);
	double VolcanoEnd() const;
	double VolcanoRate() const;
	double VolcanoDistance(FVector& Target) const;
	const impact::Effects& EffectsHere() const;
	const impact::StrikeHere& AttackedHere() const;
	void UpdateHouses();
	void UpdateCity(double ViewM);
	void UpdateBlaze(double ViewM);
	double DaylightStops(double ViewM) const; // by how many steps of two a camera takes less light by day
	TPair<uint32, double> BlazeFor{0, 0}; // the bombs, and how far away `BlazePeak` holds
	double BlazePeak = 0; // W/m2 at the brightest
	bool RingsAtZero(UImpactHouses::FRings& Out, UImpactHouses::FFate& Fate);
	const void* RingsOf = nullptr; // the bombs or the asteroid that `AroundZero` is for
	uint32 RingsFor = 0, RingsVersion = 0;
	TArray<UImpactHouses::FRing> AroundZero;
	TArray<double> Heats; // for each of them: heat against what sets houses on fire, or the distance
	bool bFlashing = false;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Wake; // the trail of dust that an asteroid leaves in the air
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> WakeMaterial;
	const impact::Simulation* WakeOf = nullptr;
	double WakeShortM = 0, WakeWideM = 0;
	void UpdateWake();
	// The light of an asteroid that falls apart in the air, on what stands `Out` from the Earth's centre: suns, and which way it is.
	double ShineOn(const FVector& Out, FVector& ToFire) const;
	mutable FVector2D ShoreOf = FVector2D(1e9, 0), ShoreAt = FVector2D::ZeroVector;
	double StoppedDown = 0; // the same because of the glow of the cloud, which gets darker with the rest
	double CloudFills = 0; // how much of the picture a cloud takes that is as bright as the land is dark, up to 1 or so for each
	double DazzledStops = 0; // how far the picture is darkened because of the fireball, in steps of two
	mutable const impact::Simulation* HitBy = nullptr;
	mutable FVector2D HitAt = FVector2D(1e9);
	mutable impact::Effects HitHere;
	mutable uint32 StruckBy = 0;
	mutable FVector2D StruckAt = FVector2D(1e9);
	mutable impact::StrikeHere StruckHere;
	mutable TSharedPtr<impact::Nuclear> StruckBomb; // whose fireball shines on the observer
	double VolcanoLater() const; // 0 while the cloud spreads to 1 when only the haze around the whole Earth is left
	static const TArray<double>& VeilRings(); // metres from the volcano
	double AshOver(const FVector& Out) const; // how deep the ash is optically above a place
	void TickVolcano();
	void UpdateVolcano(const FVector& Eye);
	FImpactSun Gale;
	FVector2D GaleFor = FVector2D::ZeroVector; // the observer's place that it was laid out for
	double DanceS = 0; // of the lights
	FImpactPass Wanderer;
	FVector2D WandererFor = FVector2D(1e9); // the observer's place that it was laid out for
	void LayPass();
	double PassStart() const;
	double PassEnd() const;
	double PassRate() const;
	double PassDistance(FVector& Target) const;
	void TickPass();
	void UpdateWarmth(double Space);
	double PeopleLeft() const; // to keep the lamps lit, 0 to 1
	FImpactSunlight Dimmer;
	double SlowUntil = 0; // days
	double SunlightDays() const;
	double SunlightEnd() const;
	double SunlightRate() const;
	void TickSunlight();
	double SnowAt(double Latitude, double Longitude) const; // how white the ground is there, 0 to 1
	bool bRelit = false; // the last picture was of this
	uint32 SnowedBy = 0;
	double SnowedAt = -1e9;
	UPROPERTY() TObjectPtr<UTexture2D> Snow; // on land, and ice on the sea
	FImpactMoon Orbiter;
	double MoonEnd() const;
	double MoonRate() const;
	double MoonSpin() const;
	void TickMoon();
	void UpdateTides();
	void UpdateMoon();
	bool bMoonlit = false; // the last picture was of this
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Luna;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MoonMaterial;
	UPROPERTY() TObjectPtr<UTexture2D> SeaFloor;
	FImpactStill Brake;
	double StillEnd() const;
	double StillRate() const;
	double StillDistance(FVector& Target) const;
	double StillSpin() const;
	void UpdateDust(const FVector& Eye);
	void UpdateAir();
	void TickStill();
	void UpdateStill(const FVector& Eye);
	bool bStilled = false;				// the last picture was of this
	UPROPERTY() TObjectPtr<UTexture2D> NewSea; // when it comes to each place or leaves it
	static constexpr int32 RushWide = 1080;
	UPROPERTY() TObjectPtr<UTexture2D> RushSea; // how high it stands at this moment after a sudden stop, in kilometres
	TFuture<TArray<FFloat16>> Rushed;
	const void* RushedOf = nullptr;
	double RushedAt = 0;
	bool bRushShown = false;
	UPROPERTY() TObjectPtr<UExponentialHeightFogComponent> Dust; // that the wind takes off the ground then, seen from the ground
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Streaks; // and what of it flies past the viewer
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StreakMaterial;
	double StreakM = 0; // how far that has flown
	mutable double ComesS = -1;
	mutable double ComesBy = -1; // how far the run was when that was looked up, for which run and where
	mutable const void* ComesOf = nullptr;
	mutable FVector2D ComesAt = FVector2D(1e9);
	void LaySolar(const impact::SolarScenario& Scenario, FImpactSun::EWhen When);
	double SolarRate() const;
	double SolarDistance(FVector& Target) const;
	void TickSolar();
	void UpdateSolar(double Space, const FVector& Eye); // 0 on the ground to 1 out in space, and where that is, in centimetres
	void DrawCurtains(const FVector& Pole, const FVector& Eye); // as far as they go by the direction around the pole alone
	mutable impact::SolarHere GaleHere;
	mutable uint32 GaleBy = 0;
	mutable FVector2D GaleAt = FVector2D(1e9);
	mutable impact::VolcanoHere AshHere;
	mutable uint32 AshBy = 0;
	mutable FVector2D AshAt = FVector2D(1e9);
	uint32 LaidBy = 0;			  // what the ground was last covered with, and when
	double LaidAt = -1;
	bool bVeiled = false;		  // the last picture was of a volcano
	double EyeStops = 0;		  // how much wider than by day the eyes have opened in the dark, in powers of two
	std::vector<float> Aloft;
	TArray<FVector> VeilPoints;
	TArray<FColor> VeilCover;
	mutable impact::StarHere ShoneHere;
	mutable uint32 ShoneBy = 0;
	mutable FVector2D ShoneAt = FVector2D(1e9);
	mutable impact::QuakeHere FeltHere;
	mutable uint32 FeltBy = 0;
	mutable FVector2D FeltAt = FVector2D(1e9);
	FImpactComet Swarm;
	void TickComet();
	mutable const impact::Comet* PelteredBy = nullptr;
	mutable FVector2D PelteredAt = FVector2D(1e9);
	mutable impact::Comet::Here Peltered;
	FImpactAttack Bombs;
	FImpactWinter Smoke;
	FImpactDark Haze;
	uint64 HazeOf() const; // which impact it is about
	FVector2D BombsAt = FVector2D::ZeroVector; // where they were laid out
	void LayBombs(const FImpactAttack::FPlan& Plan, double Latitude, double Longitude);
	double NuclearEnd() const;
	double NuclearRate() const;
	double NuclearDistance(FVector& Target) const;
	void TickNuclear();
	void UpdateExplosion(const impact::NuclearFrame& Frame);
	void PaintNuclear(const impact::NuclearFrame& Frame);
	void UpdateCloud(const impact::NuclearFrame& Explosion, const impact::Frame& Frame);
	double CloudShare(const impact::NuclearFrame& Frame, double Seconds) const; // how far the cloud has taken over from the fireball
	impact::NuclearFrame ExplosionNow() const;
	double CloudShare(const impact::Frame& Frame) const; // the same for an asteroid
	double OpenShare(double Seconds) const;				 // the same while the cloud is cut open
	std::optional<impact::CloudCause> Digging() const; // what makes the cloud of an asteroid
	std::optional<impact::CloudCause> Dug;

	double FireballDrawnM(const impact::Frame& Frame) const; // 0 when hidden or outside the model
	double SuggestedRate() const;
	double BestRate() const; // for the moment shown
	void LayPath();
	ESetup Setup = ESetup::Path;
	std::vector<impact::Approach> Orbit; // on the scene's clock
	TArray<FVector> Way;
	FMatrix EarthAxes() const;
	void BuildRock();
	void UpdateGround();
	void UpdateHomeGround();
	void UpdateTrail(const impact::Frame& Frame, const FVector& Eye, double ViewM);
	void UpdateCurtain(const impact::Frame& Frame);
	FLinearColor FireballLight(const impact::Frame& Frame) const;
	void UpdateMaterials(const impact::Frame& Frame);
	void UpdateSpheres(const impact::Frame& Frame, const FVector& Eye, double ViewM);

	impact::Scenario Scenario;
	TUniquePtr<impact::Simulation> Simulation;
	uint32 ScenarioNumber = 0; // of changes to it
	void SetDepth();
	FVector2D DepthOf = FVector2D(1e9), DepthNext = FVector2D(1e9); // the place whose depth of water is set, and the next
	double DepthSince = 0;
	void FollowSea();
	void FollowBlast();
	TFuture<std::shared_ptr<const impact::Reentry>> SkyWork;
	std::shared_ptr<impact::Work> SkyTask;
	FImpactProgress Progress;
	FImpactReady Ready;
	uint32 SkyOf = 0, SkyNext = 0; // the scenario it is being worked out for, and the last one seen
	double SkySince = 0;
	void FollowSky();
	double Time = 0.0;
	double GroundTime = -1.0;
	bool bGroundDirty = true;
	double PeakDeposition = 1.0;
	void RestartFluid();
	void LayRings();
	std::vector<double> SurfaceHeights(const std::vector<double>& DistancesM, double Seconds) const; // of the ground, or of a sea too deep for its floor to matter
	void FollowHome();
	mutable std::vector<impact::Zone> KnownZones;
	mutable bool bZonesOld = true;
	mutable uint64 ZonesFrame = 0;
	mutable const void* ZonesOf = nullptr; // the reach of the attack that they come from
	mutable TMap<double, double> PeopleKnown; // within each distance of PeopleAt
	mutable FVector2D PeopleAt = FVector2D(1e9);
	// Shares for the rings they were worked out for. The last one is the whole world.
	FImpactDeaths Deaths;
	mutable TArray<FImpactShare> KnownShares;
	mutable std::vector<impact::RiskRing> KnownRisks;
	mutable uint64 SharesOf = 0;
	const TArray<FImpactShare>* Shares() const;
	double ChanceAt(double DistanceM, double Bearing) const;
	TMap<FName, bool> RingSwitches; // those changed by hand
	FHome Home, Stand, TrueHome;
	FVector2D StandsFor = FVector2D::ZeroVector;
	static constexpr double UsualObserverM = 50000;
	double FluidSpacing() const { return Scenario.diameterM / Detail; }
	impact::Approach Contact{}; // where the running simulation starts

	bool bFluid = true;
	double Detail = 7;
	bool bWaiting = false;

	bool bEditing = false;
	bool bEdited = false;

	std::vector<double> RingM;
	double SurfaceContactTime() const; // when the front of the asteroid touches the ground
	TArray<FVector> GroundPoints, GroundNormals;

	UPROPERTY() TObjectPtr<UImpactFluid> Fluid;
	UPROPERTY() TObjectPtr<UImpactCloud> Cloud;
	UPROPERTY() TObjectPtr<UImpactHouses> Houses;
	UPROPERTY() TObjectPtr<UImpactHouses> City;
	UPROPERTY() TObjectPtr<class UImpactEars> Ears;
	// What the observer's place hears. In ImpactSound.cpp.
	impact::Hearing::Steady HumAtHome(double PassedS);
	void UpdateSound(float DeltaSeconds);
	std::vector<impact::Arrival> Sounds;
	FVector4 SoundOf = FVector4(-1, 0, 0, 0);
	const void* SoundBy = nullptr;
	double SoundTo = 0, SinceBangS = 1e9, LayKgM2 = 0; // up to which moment it has been played, and the debris on the ground then
	double JoltPa = 0, JoltS = 1e9;
	FVector JoltTo = FVector::ZeroVector; // away from the blast
	UPROPERTY() TObjectPtr<UImpactImagery> Imagery;
	UPROPERTY() TObjectPtr<UImpactHills> Hills;
	UPROPERTY() TObjectPtr<UImpactOcean> Ocean;
	UPROPERTY() TObjectPtr<UImpactBlast> Shock;
	UPROPERTY() TObjectPtr<UImpactOverlay> Overlay;
	UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
	UPROPERTY() TObjectPtr<USkyAtmosphereComponent> Sky;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Ground;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> HomeGround;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Trail;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Curtain;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Rock;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Stars;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Veil; // of ash
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> VeilMaterial;
	UPROPERTY() TObjectPtr<UTexture2D> Laid; // the ash on the ground
	UPROPERTY() TObjectPtr<USkyLightComponent> SkyLight;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Glow;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Lights; // the northern and southern ones
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Fireball;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Blast;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Sun;
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Flare; // the light of a fireball, for somebody who sees it from the ground
	UPROPERTY() TObjectPtr<UPointLightComponent> Blaze; // the light of a nuclear fireball on the land around it, in the close-up
	UPROPERTY() TObjectPtr<UDirectionalLightComponent> Daylight; // on the ground, in views of the whole globe
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GroundMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GlowMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LightsMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CurvesMaterial;
	UPROPERTY() TObjectPtr<UTextureRenderTarget2D> Curves;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FireballMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BlastMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DustMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> StarMaterial;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> RockMaterial;
};
