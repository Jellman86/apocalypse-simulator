// The part of the scene that shows nuclear explosions.
#include "ImpactScene.h"

#include "ImpactCloud.h"
#include "ImpactFluid.h"
#include "ImpactMap.h"
#include "ImpactOcean.h"
#include "ImpactCore/Bake.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "ProceduralMeshComponent.h"

static constexpr double UnitsPerMetre = 100;

void AImpactScene::SetEvent(EEvent Which)
{
	if (Event == Which)
		return;
	SetPiece(0);
	if (GetStand())
	{
		Stand = FHome();
		ObserverM = UsualObserverM;
	}
	// Faults and volcanoes are where they are, a star stands anywhere and the Sun and a passing star concern the whole Earth, so these
	// have places of their own.
	const auto IsApart = [](EEvent Of) { return Of == EEvent::Quake || Of == EEvent::Star || Of == EEvent::Volcano || Of == EEvent::Solar || Of == EEvent::Pass || Of == EEvent::Still || Of == EEvent::Sunlight || Of == EEvent::Moon; };
	if (!IsApart(Event))
		CommonPlace = FVector2D(LatitudeDeg, LongitudeDeg);
	const FVector2D Place = Which == EEvent::Quake ? FVector2D(Fault.Quake().latitudeDeg(), Fault.Quake().longitudeDeg()) : Which == EEvent::Star ? FVector2D(Bright.Star().latitudeDeg(), Bright.Star().longitudeDeg()) : Which == EEvent::Volcano ? Mountain.Place() : Which == EEvent::Solar ? FVector2D(LatitudeDeg, LongitudeDeg) : CommonPlace;
	LatitudeDeg = Place.X;
	LongitudeDeg = Place.Y;
	Event = Which;
	bZonesOld = true;
	KnownShares.Reset();
	if (IsNuclear())
		LayBombs(Bombs.Plan(), LatitudeDeg, LongitudeDeg);
	if (IsQuake())
		LayFault(impact::QuakeScenario(Fault.Scenario()));
	if (IsStar())
		LayStar(impact::StarScenario(Bright.Scenario()));
	if (IsVolcano())
		LayVolcano(impact::VolcanoScenario(Mountain.Scenario()));
	if (IsSolar())
		LaySolar(impact::SolarScenario(Gale.Scenario()), Gale.When());
	if (IsEverywhere())
		LayPass();
	LendMeshes();
	LayRings();
	RestartFluid(); // stops it, or starts it again
	Restart();
}

void AImpactScene::LayBombs(const FImpactAttack::FPlan& Plan, double Latitude, double Longitude)
{
	Bombs.Set(Plan, Latitude, Longitude);
	// A published plan has its own places.
	LatitudeDeg = Bombs.Burst().latitudeDeg;
	LongitudeDeg = Bombs.Burst().longitudeDeg;
	BombsAt = FVector2D(LatitudeDeg, LongitudeDeg);
	LayRings();
	SetTime(Time);
}

void AImpactScene::SetPlan(const FImpactAttack::FPlan& Plan, bool bRestart)
{
	if (!FImpactAttack::Problem(Plan).IsEmpty())
		return;
	const bool bAtEnd = Time >= EndTime() - 0.01;
	// Of a published plan, the explosion nearest to the observer is the one to look at.
	const bool bNewWar = Plan.War >= 0 && Plan.War != Bombs.Plan().War && !Home.Name.IsEmpty();
	LayBombs(Plan, bNewWar ? Home.LatitudeDeg : LatitudeDeg, bNewWar ? Home.LongitudeDeg : LongitudeDeg);
	if (bRestart)
		Restart();
	else if (bAtEnd)
		SetTime(EndTime());
}

void AImpactScene::LoadExplosion(const impact::NuclearPreset& Preset)
{
	SetEvent(EEvent::Weapon);
	if (Preset.latitudeDeg)
	{
		LatitudeDeg = *Preset.latitudeDeg;
		LongitudeDeg = *Preset.longitudeDeg;
	}
	FImpactAttack::FPlan Plan;
	Plan.Weapon = Preset.scenario;
	Plan.bBestHeight = !Preset.latitudeDeg;
	SetPlan(Plan, true);
}

FVector2D AImpactScene::PlaceOf(const FVector& Out)
{
	return FVector2D(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Out.Z, -1.0, 1.0))), FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)));
}

FVector2D AImpactScene::ObserverPlace() const
{
	return Home.Name.IsEmpty() ? PlaceOf(ToEarth(ObserverOut())) : FVector2D(Home.LatitudeDeg, Home.LongitudeDeg);
}

double AImpactScene::NuclearEnd() const
{
	if (Bombs.HasFallout())
		return FMath::Max(impact::kPlumeSeconds, Bombs.Strike().lastSeconds() + 3600);
	const impact::Nuclear& Bomb = Bombs.Bomb();
	const std::optional<impact::NuclearBlast> Here = Bomb.effectsAt(ObserverM).blast;
	const double Settled = FMath::Max3((Bomb.summary().cloudLeaves ? 2 : 1.5) * Bomb.summary().cloudStableSeconds, 60.0, Here ? 1.1 * Here->arrivalSeconds : 0.0);
	return Bombs.Strike().lastSeconds() + FMath::Min(Settled, 4 * 3600.0);
}

// The first seconds as they would be, then ever faster. On the map a drawn-out attack takes about a minute.
double AImpactScene::NuclearRate() const
{
	const double Last = Bombs.Strike().lastSeconds(), Whole = FMath::Max(1.0, FMath::RoundToDouble(Last / 60));
	if (Time < 0)
		return 1;
	if (bFromAbove && Last > 0)
		return Time < Last ? Whole : FMath::RoundToDouble(FMath::Clamp((Time - Last) / 6, Whole, 3000.0));
	const double Since = SinceBurst();
	// The cloud is at its finest between one minute and three, so they get three times as long.
	const double Finest = Since > 0 ? FMath::Exp(-FMath::Square(FMath::Loge(Since / 100) / 0.9)) : 0;
	return FMath::RoundToDouble(Since < 0 ? FMath::Clamp(-Since / 3, 1.0, 4 * Whole) : FMath::Clamp(Since / (6 + 12 * Finest), 1.0, 3000.0));
}

// The whole fireball to begin with, and the cloud as it climbs.
double AImpactScene::NuclearDistance(FVector& Target) const
{
	const impact::NuclearSummary& S = Bombs.Bomb().summary();
	const impact::NuclearFrame Frame = ExplosionNow();
	const double Burst = Bombs.Burst().weapon.burstHeightM;
	const impact::CloudFilm::Frame Picture = CloudNow();
	const double Height = FMath::Max3(Burst + 2.2 * S.fireballRadiusM, Frame.fireballHeightM + 1.5 * Frame.fireballRadiusM, FMath::Max3(1.1 * Frame.cloudTopM, 1.2 * Picture.cloudTopM, 1.3 * Picture.fogTopM));
	// The wind takes the cloud along (see AImpactCloud) and leaves the foot of its stem, and the view keeps both. After an hour there
	// is little left of it.
	const double Along = Bombs.War() ? 0 : 0.8 * 2 * Bombs.Burst().weapon.windMps * FMath::Clamp(SinceBurst(), 0.0, 3600.0);
	const double To = FMath::DegreesToRadians(Bombs.Burst().weapon.windToDeg - HeadingDeg);
	Target = FVector(0.5 * Along * FMath::Cos(To), 0.5 * Along * FMath::Sin(To), 0.44 * Height);
	const double Group = Bombs.War() || Bombs.Plan().Count == 1 ? 0 : 1.7 * Bombs.SpreadM(), Radius = FMath::Max(Frame.cloudRadiusM, Picture.cloudRadiusM);
	return FMath::Max3(1.9 * Height, FMath::Max3(2.2 * Radius, Along + 2 * Radius, 3 * Picture.fogRadiusM), Group);
}

void AImpactScene::TickNuclear()
{
	// The sliders change the place without asking.
	if (BombsAt != FVector2D(LatitudeDeg, LongitudeDeg))
	{
		if (!Bombs.War())
			ChosenPlace = FVector2D(LatitudeDeg, LongitudeDeg);
		LayBombs(Bombs.Plan(), LatitudeDeg, LongitudeDeg);
	}
	Bombs.Tick();
	Smoke.Tick(Bombs);
}

static void SetBall(UProceduralMeshComponent* Mesh, double HeightM, double RadiusM)
{
	const bool bVisible = RadiusM > 0.01;
	Mesh->SetVisibility(bVisible);
	if (bVisible)
	{
		Mesh->SetWorldLocation(FVector(0, 0, HeightM) * UnitsPerMetre);
		Mesh->SetWorldScale3D(FVector(RadiusM * UnitsPerMetre));
	}
}

void AImpactScene::UpdateExplosion(const impact::NuclearFrame& Frame)
{
	const double Since = SinceBurst(), Height = Bombs.Burst().weapon.burstHeightM;
	Rock->SetVisibility(false);
	Glow->SetVisibility(false);

	SetBall(Fireball, Frame.fireballHeightM, bShowFireball && Since > 0 && Frame.fireballK > 800 ? Frame.fireballRadiusM : 0);
	const impact::Colour Hot = impact::glowColour(Frame.fireballK);
	FireballMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(Hot.r, Hot.g, Hot.b) * static_cast<float>(FMath::Pow(2, DazzledStops) * (0.6 + 24 * Frame.lightShare) * (1 - CloudShare(Frame, Since))));

	FireballMaterial->SetScalarParameterValue(TEXT("Boil"), static_cast<float>(FMath::Max(Since, 1e-3)));

	// The shock wave: a ball around the explosion that meets the ground at the blast front.
	const double AtGround = Frame.blastRadiusM.value_or(0);
	const std::optional<impact::NuclearBlast> Below = Bombs.Bomb().effectsAt(0).blast;
	const double Reach = AtGround > 0 ? FMath::Sqrt(AtGround * AtGround + Height * Height) : Below && Since > 0 && Since < Below->arrivalSeconds ? Height * Since / Below->arrivalSeconds : 0;
	SetBall(Blast, Height, bShowBlast ? Reach : 0);
	const double Strength = OverpressureAt(AtGround) / 101325;
	BlastMaterial->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.55f, 0.78f, 1) * static_cast<float>(2 * ((7 + 6 * Strength) / (7 + Strength) - 1) / 5));
}

// The table by which a fireball climbs ends with bombs whose cloud stays in the atmosphere. Larger ones climb as their simulated hot air does.
impact::NuclearFrame AImpactScene::ExplosionNow() const
{
	impact::NuclearFrame Frame = Bombs.Bomb().frameAt(FMath::Max(SinceBurst(), 0.0));
	if (const impact::CloudFilm* Film = Cloud->GetFilm(); Film && !Film->frames.empty() && Bombs.Bomb().summary().cloudLeaves && !Bombs.Bomb().summary().cloudThin)
		Frame.fireballHeightM = Bombs.Burst().weapon.burstHeightM + FMath::Max(0.0, CloudNow().smokeMiddleM - Film->frames.front().smokeMiddleM);
	return Frame;
}

// Cut open, there is something to see as soon as the simulation begins, however bright the fireball would be.
double AImpactScene::OpenShare(double Seconds) const { return FMath::SmoothStep(0.5, 1.0, Seconds / FMath::Max(Cloud->GetFilm()->frames.front().seconds, 1e-6)); }

// The simulated cloud knows nothing of the light of the first moments, so it fades in as that is spent. High up in thin air it is the simulated air
// that glows, as soon as it reaches further than the fireball of the formulas. And hot air on its way out of the atmosphere soon is no ball any more.
double AImpactScene::CloudShare(const impact::NuclearFrame& Frame, double Seconds) const
{
	if (!bShowMushroom || !Cloud->IsReady())
		return 0;
	if (Cloud->IsOpen())
		return OpenShare(Seconds);
	const impact::CloudFilm::Frame Picture = Cloud->GetFilm()->between(Cloud->GetFilm()->frameAt(Seconds));
	const double Thin = Bombs.Bomb().summary().cloudThin && Seconds > 0 ? FMath::SmoothStep(0.7, 1.4, Picture.smokeRadiusM / FMath::Max(Frame.fireballRadiusM, 1.0)) * FMath::SmoothStep(0.3, 1.0, Seconds / Cloud->GetFilm()->frames.front().seconds) : 0;
	const double Tall = Bombs.Bomb().summary().cloudLeaves && Seconds > 0 ? FMath::SmoothStep(1.1, 1.8, Picture.smokeTopM / FMath::Max(Bombs.Burst().weapon.burstHeightM + 2 * Frame.fireballRadiusM, 1.0)) : 0;
	// As soon as the simulated one is as large it is as hot, too, and no smooth ball any more.
	const double Big = FMath::SmoothStep(0.75, 0.9, Picture.smokeRadiusM / FMath::Max(Frame.fireballRadiusM, 1.0)) * FMath::SmoothStep(1.0, 1.4, Seconds / Cloud->GetFilm()->frames.front().seconds);
	return FMath::Max(FMath::Max3(Thin, Tall, Big), FMath::SmoothStep(0.3, 0.7, Frame.heatSent));
}

// The equations let the fireball of an asteroid shine for a minute or more, and stay where it is. The simulated one is as hot, and by then it has
// long shot up into the sky. It takes over once it reaches further than the other.
double AImpactScene::CloudShare(const impact::Frame& Frame) const
{
	if (!bShowMushroom || !Cloud->IsReady() || Time <= 0 || !HasCloud())
		return 0;
	if (Cloud->IsOpen())
		return OpenShare(Time);
	// Of one that bursts in the air there is only the trail, and the simulated heat takes over from that within seconds. How fast is drawn.
	if (Simulation->summary().outcome == impact::Outcome::Airburst)
		return FMath::SmoothStep(0.0, 4.0, Time);
	const impact::CloudFilm::Frame Picture = CloudNow();
	return FMath::SmoothStep(0.7, 1.4, FMath::Max(Picture.smokeTopM, Picture.cloudTopM) / FMath::Max(FireballDrawnM(Frame), 1.0));
}

impact::CloudFilm::Frame AImpactScene::CloudNow() const
{
	const impact::CloudFilm* Film = Cloud->GetFilm();
	return Film && HasCloud() ? Film->between(Film->frameAt(SinceCloud())) : impact::CloudFilm::Frame();
}

FVector AImpactScene::CloudAxis(double HeightM, const impact::CloudFilm::Frame& Now) const
{
	const impact::CloudFilm* Film = Cloud->GetFilm();
	if (!IsRock())
		return FVector(0, 0, HeightM);
	const FVector Burst = AsteroidAt(0); // in the air it is not above the place that the asteroid was heading for
	if (!Dug || Dug->lean <= 0 || !Film)
		return FVector(Burst.X, 0, HeightM);
	return FVector(Burst.X + (Burst.Z - HeightM) * Dug->leanAt(Film->frames.front().smokeTopM, Now.smokeTopM), 0, HeightM);
}

double AImpactScene::CloudGrownM(const impact::CloudFilm::Frame& Now) const
{
	const impact::Summary& S = Simulation->summary();
	if (!IsRock() || S.outcome != impact::Outcome::Airburst || Now.cloudTopM <= 0)
		return Now.cloudTopM;
	return S.burstAltitudeM + FMath::Max(Now.cloudTopM - Cloud->GetFilm()->frames.front().cloudTopM, 0.0);
}

double AImpactScene::HighFromHomeDeg() const
{
	impact::CloudFilm::Frame Picture = CloudNow();
	if (const FImpactVolcano::FKnown* Known = IsVolcano() ? Mountain.Known() : nullptr; Known && Known->Film && !Known->Film->frames.empty() && Time > 0)
		Picture = Known->Film->between(Known->Film->frameAt(Time));
	FVector Top = CloudAxis(1.05 * CloudGrownM(Picture), Picture);
	if (IsNuclear()) // many of them stand all over the place
		Top.Z = Bombs.War() ? 0 : FMath::Max(Top.Z, Bombs.Burst().weapon.burstHeightM + 1.2 * Bombs.Bomb().summary().fireballRadiusM);
	if (const impact::Summary& S = Simulation->summary(); IsRock() && S.outcome == impact::Outcome::Airburst && 1.1 * S.burstAltitudeM > Top.Z)
		Top = FVector(AsteroidAt(0).X, 0, 1.1 * S.burstAltitudeM);
	if (Top.Z <= 0)
		return 0;
	const FVector Up = ObserverOut(), To = Top + FVector(0, 0, impact::kEarthRadiusM) - ObserverEye();
	const double Climb = FVector::DotProduct(Up, To), Away = (To - Climb * Up).Size();
	return FMath::Max(0.0, FMath::RadiansToDegrees(FMath::Atan2(Climb, Away))) * (1 - FMath::SmoothStep(0.5, 1.0, Picture.cloudRadiusM / FMath::Max(Away, 1.0)));
}

std::optional<impact::CloudCause> AImpactScene::Digging() const
{
	return !IsRock() || Fluid->IsRunning() ? std::nullopt : Dug;
}

// Of the asteroid, or of the weapon that the scene is built around and of others like it.
void AImpactScene::UpdateCloud(const impact::NuclearFrame& Explosion, const impact::Frame& Frame)
{
	std::optional<impact::CloudCause> Cause = IsNuclear() ? impact::CloudCause::fromNuclear(Bombs.Bomb()) : Digging();
	if (Cause)
	{
		// A published war spans whole countries using one cloud per weapon kind, so keep the default land air.
		// Single bombs and asteroids take the humidity (and water) of their place in coarse steps.
		if (!IsNuclear() || !Bombs.War())
		{
			const FVector2D At = IsNuclear() ? PlaceOf(FVector(Bombs.Places()[Bombs.MainIndex()])) : FVector2D(LatitudeDeg, LongitudeDeg);
			Cause->damp = impact::snapDamp(impact::dampAt(At.X, At.Y));
			if (IsNuclear())
				Cause->water = UImpactOcean::DepthAt(At.X, At.Y) > 0;
		}
	}
	Cloud->Follow(Cause ? &*Cause : nullptr, !bEditing && (IsNuclear() || Setup == ESetup::None), Setup == ESetup::None, Ready.IsWorking());
	TArray<UImpactCloud::FStand, TInlineAllocator<UImpactCloud::Most>> Stands;
	const bool bSeen = Cause && bShowMushroom && !bFromAbove && !IsOverlayOn() && Setup == ESetup::None && Cloud->IsReady();
	if (bSeen && IsRock() && Time > 0)
	{
		UImpactCloud::FStand& S = Stands.AddDefaulted_GetRef();
		S.Seconds = Time;
		S.Share = CloudShare(Frame);
		// The equations have a ball of 3000 K that fades as its heat is spent. Seen from the ground it would be a hundred times brighter than
		// any cloud. That it is only a few times brighter is drawn, or there would be nothing else to be seen.
		S.SkinK = FMath::Max(impact::cloudSkinTemperature(3000, Time), 3000 * FMath::Pow(Frame.fireballHeat, 0.25));
		S.Glare = 1 + (bLookFromHome ? 4 : 0.5) * Frame.fireballHeat;
		const impact::CloudFilm::Frame Now = CloudNow();
		S.BaseM = CloudAxis(0, Now);
		S.Lean = CloudAxis(1, Now) - S.BaseM - FVector::UpVector;
		S.bOverhead = bShaded;
		if (bShaded)
			S.Aside = RimLight;
	}
	if (bSeen && IsNuclear())
	{
		const std::vector<impact::Burst>& All = Bombs.Strike().bursts();
		const auto Add = [&](int32 i, const impact::NuclearFrame& Of) {
			const double Share = CloudShare(Of, Time - All[i].seconds);
			const impact::NuclearScenario& Weapon = All[i].weapon;
			if (Share <= 0 || Stands.Num() == UImpactCloud::Most)
				return;
			const FVector Up = FromEarth(FVector(Bombs.Places()[i]));
			const double To = FMath::DegreesToRadians(Weapon.windToDeg - HeadingDeg);
			UImpactCloud::FStand& S = Stands.AddDefaulted_GetRef();
			S.Up = Up;
			S.BaseM = Up * impact::kEarthRadiusM - FVector(0, 0, impact::kEarthRadiusM);
			S.WindMps = FVector::VectorPlaneProject(FVector(FMath::Cos(To), FMath::Sin(To), 0), Up).GetSafeNormal() * Weapon.windMps;
			S.Seconds = Time - All[i].seconds;
			S.Share = Share;
			// The formula for the light goes on for longer than the simulated air is hot enough to shine.
			const impact::CloudFilm::Frame Picture = Cloud->GetFilm()->between(Cloud->GetFilm()->frameAt(S.Seconds));
			S.SkinK = FMath::Max(FMath::Lerp(FMath::Min(Of.fireballK, Picture.skinK), Of.fireballK, FMath::SmoothStep(2000.0, 3000.0, Picture.skinK)), Picture.thinK); // thin air has no skin that cools first
		};
		const int32 Main = Bombs.MainIndex();
		Add(Main, Explosion);
		for (int32 i = 0; i < static_cast<int32>(All.size()); ++i)
			if (i != Main && Time > All[i].seconds && All[i].weapon.yieldKt == All[Main].weapon.yieldKt && All[i].weapon.burstHeightM == All[Main].weapon.burstHeightM)
				Add(i, Bombs.Bomb().frameAt(Time - All[i].seconds));
	}
	CloudOver.Seconds = -1;
	double Most = -1, Glows = 0;
	CloudFills = 0;
	const double Eyes = bLookFromHome && bHours ? FMath::Clamp(Opened, 1.0, 8.0) : 1; // which have opened in the morning, and see a fire as that much brighter. The limit is our own
	const APlayerCameraManager* Seer = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->PlayerCameraManager : nullptr;
	for (UImpactCloud::FStand& S : Stands)
	{
		S.Glare *= FMath::Pow(2, DazzledStops) * Eyes;
		// The wind carries the cloud along while its foot stays where it is, as it is drawn.
		const impact::CloudFilm::Frame Now = Cloud->GetFilm()->between(Cloud->GetFilm()->frameAt(S.Seconds));
		const FVector At = IsRock() ? CloudOut(Now) : (S.BaseM + 2 * S.WindMps * S.Seconds * FMath::Min(Now.smokeMiddleM / FMath::Max(Now.topM, 1.0), 1.0) + FVector(0, 0, impact::kEarthRadiusM)).GetSafeNormal();
		if (const double Near = FVector::DotProduct(At, ObserverOut()); Near > Most)
			Most = Near, CloudOver.Out = At, CloudOver.Seconds = S.Seconds;
		// How many times as bright as a white cloud in the Sun it is, where its hot inside shows (see M_Cloud), and how much of the picture that fills.
		if (Seer && S.Share > 0)
		{
			const double AwayM = (Seer->GetCameraLocation() / 100 - S.BaseM - S.Up * Now.smokeMiddleM).Size(), Kelvin = FMath::Max(FMath::Min(S.SkinK, Now.hottestK), 800.0);
			const double Fills = FMath::Min(1.0, UE_DOUBLE_PI * FMath::Square(Now.smokeRadiusM / FMath::Max(AwayM, 1.0)) / 0.15);
			CloudFills += S.Share * FMath::Min(1.0, UE_DOUBLE_PI * FMath::Square(Now.cloudRadiusM / FMath::Max(AwayM, 1.0)) / 0.3);
			Glows += Eyes * S.Share * Fills * FMath::Min(1.0, FMath::Pow(Kelvin / 1750, 4)) * FMath::Exp(25690 * (1 / 1620.0 - 1 / FMath::Clamp(Kelvin, 1750.0, 3000.0)));
		}
	}
	// Whoever takes pictures of that closes the lens, until the sky is dark. By how much is our own.
	StoppedDown = FMath::Max(0.0, FMath::Min(2.2, 0.35 * FMath::Log2(1 + Glows)) - DazzledStops);
	Cloud->Show(Stands, ToLight(bShaded), GroundMaterial); // what of the light gets into it is worked out there
}

// The place on the ground, as a direction from the middle of the Earth, that the middle of the dust is above.
FVector AImpactScene::CloudOut(const impact::CloudFilm::Frame& Now) const
{
	const FVector At = CloudAxis(Now.smokeMiddleM, Now);
	return FVector(FMath::Sin(At.X / impact::kEarthRadiusM), 0, FMath::Cos(At.X / impact::kEarthRadiusM));
}

// With the Sun half way up, to one side: when this happens should not depend on the time of day.
double AImpactScene::PlumeDark() const
{
	if (!IsRock() || !HasCloud() || !Cloud->IsReady())
		return 0;
	if (const FVector2D At(ObserverM, ObserverBearing()); UnderPlume.Film != Cloud->Shared() || UnderPlume.At != At)
	{
		UnderPlume.Film = Cloud->Shared(), UnderPlume.At = At, UnderPlume.Seconds = 0;
		for (const impact::CloudFilm::Frame& F : UnderPlume.Film->frames)
			if (UnderPlume.Film->shadeAt(F.seconds, impact::kEarthRadiusM * FMath::Acos(FMath::Clamp(FVector::DotProduct(ObserverOut(), CloudOut(F)), -1.0, 1.0)), 45, 90).all() < impact::kDusk)
			{
				UnderPlume.Seconds = F.seconds;
				break;
			}
	}
	return UnderPlume.Seconds;
}

// The plume of a large asteroid comes down as wide as a country, and day turns to night under it. The cloud of a bomb passes in front of the Sun.
void AImpactScene::UpdateShade()
{
	const bool bWas = bShaded;
	const bool bUnder = (IsRock() || IsNuclear()) && bLookFromHome && CloudOver.Seconds > 0 && Cloud->IsReady();
	impact::UnderCloud Light;
	if (bUnder)
	{
		const FVector Out = ObserverOut(), To = -Sun->GetForwardVector(), Middle = CloudOver.Out, Away = FVector::VectorPlaneProject(Out - Middle, Out).GetSafeNormal();
		const double High = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Out, To), -1.0, 1.0)));
		const double Round = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Out, Away), To), FVector::DotProduct(Away, To)));
		Light = Cloud->GetFilm()->shadeAt(CloudOver.Seconds, impact::kEarthRadiusM * FMath::Acos(FMath::Clamp(FVector::DotProduct(Out, Middle), -1.0, 1.0)), High, Round);
		// The film ends when there is not much more to see, and the cloud on the screen thins out from then on.
		const double Thin = FMath::Exp(-FMath::Max(0.0, CloudOver.Seconds - Cloud->GetFilm()->frames.back().seconds) / 1800);
		Light.through = FMath::Lerp(1.0, Light.through, Thin), Light.aside = FMath::Lerp(0.0, Light.aside, Thin), Light.horizon = FMath::Lerp(1.0, Light.horizon, Thin);
	}
	bShaded = bUnder && Light.all() < 0.98;
	if (!IsVolcano())
		Cloud->Sunlit = Light.through;
	if (bShaded)
		Darken(Light);
	else if (bWas)
		Sun->SetIntensity(5), Daylight->SetIntensity(5), UnderAsh = 1, RimLight = 0.12;
}

// Somebody under a wide cloud is in the dark, but for what comes from the open sky beyond its edge.
void AImpactScene::Darken(const impact::UnderCloud& Light)
{
	// How bright the whole sky is there. Without sunshine that is all there is.
	const double Around = FMath::Clamp(Light.all() / 0.15, 0.0, 1.0);
	RimLight = Around * (bHours ? FMath::Min(DaytimeAtHome().Sun * Opened, 30.0) : 1.0);
	UnderAsh = bLookFromHome ? Light.all() : 1;
	Sun->SetIntensity(static_cast<float>(5 * FMath::Max(Light.horizon, Light.through)));
	Daylight->SetIntensity(static_cast<float>(5 * Light.through));
	if (bLookFromHome)
		SkyLight->SetIntensity(static_cast<float>(FMath::Clamp(Around / FMath::Max3(Light.horizon, Light.through, 1e-6), 1e-4, 1.0))); // of a sky that is dimmer already
}

bool AImpactScene::IsBehindCloud(const FVector& EyeM, const FVector& PlaceM) const { return (IsNuclear() || IsRock()) && Cloud->Hides(EyeM, PlaceM); }

// Damage appears as the blast passes, and burns with the flash.
void AImpactScene::PaintNuclear(const impact::NuclearFrame& Frame)
{
	const impact::Nuclear& Bomb = Bombs.Bomb();
	const double Front = Frame.blastRadiusM.value_or(0);
	const bool bPaint = bShowDamage && !bFromAbove && SinceBurst() > 0;
	const auto Zone = [&](double Pascals) { return bPaint ? static_cast<float>(FMath::Min(Bomb.radiusOfOverpressure(Pascals), Front)) : 0.f; };
	GroundMaterial->SetVectorParameterValue(TEXT("Fronts"), FLinearColor(static_cast<float>(Front), -1e6f, bFromAbove ? -1e6f : static_cast<float>(ObserverM), 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Since"), FLinearColor(0, 0, Front > 0 ? static_cast<float>(impact::blastLengthM(Bomb.scenario().yieldKt, Front)) : 0.f, 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Zones"), FLinearColor(Zone(26800), Zone(impact::kWindowBreakPa),
		bPaint && Frame.heatSent > 0.1 ? static_cast<float>(Bomb.radiusOfBurn(impact::NuclearBurn::Third)) : 0.f, bShowClouds && !bFromAbove ? 1.f : 0.f));
	GroundMaterial->SetVectorParameterValue(TEXT("Look"), FLinearColor(bShowPlaces ? 1.f : 0.f, 0, static_cast<float>(ClearedM()), 0));
	GroundMaterial->SetVectorParameterValue(TEXT("Melt"), FLinearColor(0, 0, 0, 0));
}
