#include "ImpactCloud.h"

#include "ImpactBake.h"
#include "ImpactPace.h"
#include "ImpactPicture.h"
#include "ImpactWork.h"
#include "ImpactCore/Bake.h"

#include "Async/ParallelFor.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "HAL/PlatformMisc.h"
#include "GameFramework/Actor.h"
#include "KismetProceduralMeshLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 BillowSize = 128; // points along each side, after which they repeat
constexpr double Cm = 100;

// Three independent fields of billows, for pushing the surface of a cloud about in three directions, and a finer one.
// Round lumps with creases between them: one less the distance to the nearest of some scattered points (Worley 1996).
TArray<FColor> CarveBillows()
{
	TArray<FColor> Out;
	Out.SetNumUninitialized(BillowSize * BillowSize * BillowSize);
	const auto Lumps = [](const FVector3f& At, int32 Cells, uint32 Seed) {
		const FVector3f P = At * Cells;
		const FIntVector Cell(FMath::FloorToInt32(P.X), FMath::FloorToInt32(P.Y), FMath::FloorToInt32(P.Z));
		float Nearest = 9;
		for (int32 X = -1; X <= 1; ++X)
			for (int32 Y = -1; Y <= 1; ++Y)
				for (int32 Z = -1; Z <= 1; ++Z)
				{
					const FIntVector C = Cell + FIntVector(X, Y, Z);
					const uint32 Hash = MurmurFinalize32(static_cast<uint32>((C.X + Cells) % Cells + Cells * ((C.Y + Cells) % Cells + Cells * ((C.Z + Cells) % Cells))) * 7919u + Seed);
					const FVector3f Point = FVector3f(C) + FVector3f(Hash & 1023, Hash >> 10 & 1023, Hash >> 20 & 1023) / 1023.f;
					Nearest = FMath::Min(Nearest, FVector3f::DistSquared(P, Point));
				}
		return 1 - FMath::Min(FMath::Sqrt(Nearest), 1.f);
	};
	ParallelFor(BillowSize, [&](int32 Z) {
		for (int32 Y = 0; Y < BillowSize; ++Y)
			for (int32 X = 0; X < BillowSize; ++X)
			{
				const FVector3f At = (FVector3f(X, Y, Z) + 0.5f) / BillowSize;
				const auto Field = [&](int32 Cells, uint32 Seed) { return 0.62f * Lumps(At, Cells, Seed) + 0.26f * Lumps(At, 2 * Cells, Seed + 1) + 0.12f * Lumps(At, 4 * Cells, Seed + 2); };
				const auto Byte = [](float V) { return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt32(255 * V), 0, 255)); };
				Out[(Z * BillowSize + Y) * BillowSize + X] = FColor(Byte(Field(4, 11)), Byte(Field(4, 23)), Byte(Field(4, 37)), Byte(Field(8, 51)));
			}
	}, EParallelForFlags::BackgroundPriority);
	return Out;
}
} // namespace

// How much light a tenth of the cloud's width stops, from what is in a cubic metre of it. Its surface is where that is a quarter of the light.
static double Veil(const impact::CloudFilm& Film, const impact::CloudFilm::Frame& F, double DustKg, double DropsKg, double BrownKg, double Kelvin)
{
	const double Thick = Film.power < 1 ? FMath::Min(F.radiusM, F.smokeRadiusM) : F.radiusM; // a flat cloud is much wider than it is thick
	return (impact::CloudFilm::kDustM2Kg * DustKg + impact::CloudFilm::kDropsM2Kg * DropsKg + impact::CloudFilm::kBrownM2Kg[1] * BrownKg) * 0.1 * Thick
		+ 2 * FMath::SmoothStep(900.0, 1500.0, Kelvin); // air that glows hides as much as M_Cloud makes it
}

// How far each point of a picture is outside the surface of the cloud, less than zero inside, as a share of the picture's
// width. The surface is where a tenth of that width stops a quarter of the light.
static void MeasureGaps(const impact::CloudFilm& Film, int32 Frame, TArrayView<FFloat16Color> Out)
{
	constexpr int32 Columns = impact::CloudFilm::kColumns, Rows = impact::CloudFilm::kRows;
	const impact::CloudFilm::Frame& F = Film.frames[Frame];
	const float Up = static_cast<float>((F.topM - F.baseM) / Rows / (F.radiusM / Columns)); // height of a point over its width
	const auto Out1 = [&Film](int32 i) { return static_cast<float>(Columns * Film.columnAt(i)); };
	TArray<float> Level; // above zero inside
	for (int32 i = 0; i < Columns * Rows; ++i)
	{
		const impact::CloudFilm::Point& P = Film.matter[Frame * Columns * Rows + i];
		const double Stops = Veil(Film, F, P[0], P[1], P[2], P[3]);
		Level.Add(static_cast<float>(FMath::Loge(FMath::Max(Stops, 1e-6) / 0.29)));
	}
	// The surface as short straight pieces, one or two for every square of four points that it crosses.
	TArray<TPair<FVector2f, FVector2f>> Surface;
	for (int32 Row = 0; Row + 1 < Rows; ++Row)
		for (int32 i = 0; i + 1 < Columns; ++i)
		{
			const FIntPoint Corners[] = {{i, Row}, {i + 1, Row}, {i + 1, Row + 1}, {i, Row + 1}};
			TArray<FVector2f, TInlineAllocator<4>> Crossings;
			for (int32 k = 0; k < 4; ++k)
			{
				const FIntPoint A = Corners[k], B = Corners[(k + 1) % 4];
				const float Here = Level[A.Y * Columns + A.X], There = Level[B.Y * Columns + B.X];
				if ((Here > 0) != (There > 0))
					Crossings.Add(FMath::Lerp(FVector2f(Out1(A.X), A.Y * Up), FVector2f(Out1(B.X), B.Y * Up), Here / (Here - There)));
			}
			for (int32 k = 0; k + 1 < Crossings.Num(); k += 2)
				Surface.Emplace(Crossings[k], Crossings[k + 1]);
		}
	for (int32 Row = 0; Row < Rows; ++Row)
		for (int32 i = 0; i < Columns; ++i)
		{
			const FVector2f At(Out1(i), Row * Up);
			float Best = FMath::Square(4.f * Columns);
			for (const TPair<FVector2f, FVector2f>& Piece : Surface)
			{
				const FVector2f Along = Piece.Value - Piece.Key, From = At - Piece.Key;
				const float Share = FMath::Clamp(FVector2f::DotProduct(From, Along) / FMath::Max(Along.SizeSquared(), 1e-12f), 0.f, 1.f);
				Best = FMath::Min(Best, (From - Along * Share).SizeSquared());
			}
			Out[Row * Columns + i].A = (Level[Row * Columns + i] > 0 ? -1.f : 1.f) * FMath::Sqrt(Best) / Columns;
		}
}

UImpactCloud::FPicture UImpactCloud::Prepare(std::shared_ptr<const impact::CloudFilm> Film)
{
	constexpr int32 Slice = impact::CloudFilm::kColumns * impact::CloudFilm::kRows;
	const auto Pack = [](const std::vector<impact::CloudFilm::Point>& Points, const FVector4f& Scale) {
		TArray<FFloat16Color> Texels;
		Texels.SetNumUninitialized(static_cast<int32>(Points.size()));
		for (int32 i = 0; i < Texels.Num(); ++i)
			Texels[i] = FFloat16Color(FLinearColor(Points[i][0] * Scale.X, Points[i][1] * Scale.Y, Points[i][2] * Scale.Z, Points[i][3] * Scale.W));
		return Texels;
	};
	// How much light each kind of matter stops along a kilometre, which half precision can hold, and the temperature.
	constexpr float Km = 1000;
	FPicture Out;
	Out.Matter = Pack(Film->matter, FVector4f(Km * impact::CloudFilm::kDustM2Kg, Km * impact::CloudFilm::kDropsM2Kg, Km * impact::CloudFilm::kBrownM2Kg[2], 1));
	Out.Motion = Pack(Film->motion, FVector4f(1, 1, 1, 0));
	ParallelFor(static_cast<int32>(Film->frames.size()), [&](int32 i) { MeasureGaps(*Film, i, MakeArrayView(Out.Motion).Mid(i * Slice, Slice)); }, EParallelForFlags::BackgroundPriority);
	Out.Found = impact::foundIn(*Film);
	Out.Film = MoveTemp(Film);
	return Out;
}

// ---- Cut open ------------------------------------------------------------------------------------------------

namespace
{
constexpr int32 ShadeCount = 1024;

// Where the numbers of a quantity are in the textures, and how the shader finds their colour: evenly close to zero, and logarithmically beyond.
struct FSpread
{
	bool bMotion = false;
	int32 Which = 0;
	double Unit = 1, Even = 1e30, Most = 0;

	explicit FSpread(impact::Inside What)
	{
		using impact::Inside;
		constexpr double Km = 1000;
		bMotion = What == Inside::Rise || What == Inside::Swirl;
		Which = What == Inside::Heat ? 3 : What == Inside::Dust ? 0 : What == Inside::Drops ? 1 : 2;
		if (bMotion)
			Which = What == Inside::Rise ? 1 : 2;
		Unit = What == Inside::Dust ? 1 / (Km * impact::CloudFilm::kDustM2Kg) : What == Inside::Drops ? 1 / (Km * impact::CloudFilm::kDropsM2Kg) : What == Inside::Brown ? 1 / (Km * impact::CloudFilm::kBrownM2Kg[2]) : 1;
		const impact::LayerScale& Scale = impact::scale(What);
		for (const double Stop : Scale.stops)
			if (Stop != 0)
				Even = FMath::Min(Even, 0.3 * FMath::Abs(Stop)), Most = FMath::Max(Most, FMath::Abs(Stop));
	}
	double Length() const { return Asinh(Most / Even); }
	double ValueAt(double Share) const { return Even * FMath::Sinh((2 * Share - 1) * Length()); } // from 0 to 1 across the texture
	static double Asinh(double X) { return FMath::Loge(X + FMath::Sqrt(X * X + 1)); }
};

// Half see-through from where it is worth looking at outside of the cloud. This is drawn: between which values it fades in is our choice.
double Around(impact::Inside What, double V)
{
	using impact::Inside;
	switch (What)
	{
	case Inside::Heat: return 0.85 * FMath::SmoothStep(35.0, 120.0, V);
	case Inside::Rise: return 0.7 * FMath::SmoothStep(3.0, 20.0, FMath::Abs(V));
	case Inside::Swirl: return 0.7 * FMath::SmoothStep(1.0, 5.0, V);
	default: return 0.85 * FMath::SmoothStep(0.0, 1.0, FMath::LogX(10, FMath::Max(V, 1e-30) / impact::scale(What).stops.front()));
	}
}

// From dark to bright, and from blue to orange for what goes down and up. The one for heat is that of a thermal camera.
TConstArrayView<uint32> ShadesFor(impact::Inside What)
{
	using impact::Inside;
	static constexpr uint32 Hot[] = {0x0b1030, 0x2a1a66, 0x6b1f7e, 0xb52a5f, 0xe8602c, 0xf9b233, 0xfff2b8};
	static constexpr uint32 Up[] = {0xcfeaff, 0x7fc0f5, 0x3a7fd0, 0x1f3f70, 0x232526, 0x6b3516, 0xc8602a, 0xf5a85a, 0xffe6bd};
	static constexpr uint32 Swirl[] = {0x12343b, 0x12756b, 0x2f9a6b, 0xbfd84f, 0xfff9c4};
	static constexpr uint32 Dust[] = {0x1f1710, 0x4a3420, 0x7d5a34, 0xb0834e, 0xdcbf92, 0xf7ead0};
	static constexpr uint32 Drops[] = {0x06222e, 0x0a4a5c, 0x127d90, 0x3fb0bf, 0x95dbe0, 0xeafcfa};
	static constexpr uint32 Brown[] = {0x2a1812, 0x5e3222, 0x9c5c38, 0xd9985c, 0xffdfa8}; // film cannot show purer oranges than this
	switch (What)
	{
	case Inside::Heat: return Hot;
	case Inside::Rise: return Up;
	case Inside::Swirl: return Swirl;
	case Inside::Dust: return Dust;
	case Inside::Drops: return Drops;
	default: return Brown;
	}
}

// The light that ends up on the screen as this colour. Unreal draws the picture as film would show it: this goes back along its curve
// (FilmToneMap in TonemapCommon.ush, with the settings that FPostProcessSettings starts with), but for what that does to glowing reds.
FLinearColor BeforeFilm(const FLinearColor& Shown)
{
	constexpr double Slope = 0.88, Toe = 0.55, Shoulder = 0.26, White = 0.04, ToeScale = 1 - Toe, ShoulderScale = 1 + White - Shoulder, Middle = 0.18;
	const double Bend = Middle / ToeScale - 1, ToeAt = FMath::LogX(10, Middle) - 0.5 * FMath::Loge((1 + Bend) / (1 - Bend)) * (ToeScale / Slope);
	const double Straight = (1 - Toe) / Slope - ToeAt, ShoulderAt = Shoulder / Slope - Straight;
	const auto Film = [&](double LogLight) {
		const double Line = Slope * (LogLight + Straight);
		const double Low = LogLight < ToeAt ? 2 * ToeScale / (1 + FMath::Exp(-2 * Slope / ToeScale * (LogLight - ToeAt))) : Line;
		const double High = LogLight > ShoulderAt ? 1 + White - 2 * ShoulderScale / (1 + FMath::Exp(2 * Slope / ShoulderScale * (LogLight - ShoulderAt))) : Line;
		double T = FMath::Clamp((LogLight - ToeAt) / (ShoulderAt - ToeAt), 0.0, 1.0);
		T = ShoulderAt < ToeAt ? 1 - T : T;
		return FMath::Lerp(Low, High, (3 - 2 * T) * T * T);
	};
	const auto Undo = [&](double Tone) {
		double From = -6, To = 2;
		for (int32 i = 0; i < 40; ++i)
			(Film(0.5 * (From + To)) < Tone ? From : To) = 0.5 * (From + To);
		return FMath::Pow(10, 0.5 * (From + To));
	};
	// To the wider colours that the curve works in, and back.
	const FVector In(0.613097 * Shown.R + 0.339523 * Shown.G + 0.047379 * Shown.B, 0.070194 * Shown.R + 0.916354 * Shown.G + 0.013452 * Shown.B, 0.020616 * Shown.R + 0.109570 * Shown.G + 0.869815 * Shown.B);
	const FVector Grey(0.272229, 0.674082, 0.053690);
	const FVector Tone = FVector(In | Grey) + (In - FVector(In | Grey)) / 0.93;
	const FVector Light(Undo(FMath::Clamp(Tone.X, 1e-4, 0.98)), Undo(FMath::Clamp(Tone.Y, 1e-4, 0.98)), Undo(FMath::Clamp(Tone.Z, 1e-4, 0.98)));
	const FVector L = FVector(Light | Grey) + (Light - FVector(Light | Grey)) / 0.96;
	const auto Some = [](double V) { return static_cast<float>(FMath::Max(V, 0.0)); };
	return FLinearColor(Some(1.704859 * L.X - 0.621715 * L.Y - 0.083299 * L.Z), Some(-0.130078 * L.X + 1.140734 * L.Y - 0.010560 * L.Z), Some(-0.023964 * L.X - 0.128975 * L.Y + 1.153013 * L.Z));
}
} // namespace

FLinearColor UImpactCloud::Colour(impact::Inside What, double Place)
{
	const TConstArrayView<uint32> Colours = ShadesFor(What);
	const double Stops = static_cast<double>(impact::scale(What).stops.size()), Along = FMath::Clamp(Place * Stops / (Stops - 1), 0.0, 1.0) * (Colours.Num() - 1);
	const int32 First = FMath::Min(static_cast<int32>(Along), Colours.Num() - 2);
	const auto Byte = [&](int32 Shift) { return static_cast<uint8>(FMath::RoundToInt32(FMath::Lerp(static_cast<double>(Colours[First] >> Shift & 255), static_cast<double>(Colours[First + 1] >> Shift & 255), Along - First))); };
	return FLinearColor::FromSRGBColor(FColor(Byte(16), Byte(8), Byte(0)));
}

void UImpactCloud::MakeShades()
{
	if (ShadesOf == Chosen && Shades)
		return;
	ShadesOf = Chosen;
	if (!Shades)
		Shades = ImpactPicture::Make(ShadeCount, 1, PF_FloatRGBA, false);
	const FSpread Scale(*Chosen);
	TArray<FFloat16> Values;
	for (int32 i = 0; i < ShadeCount; ++i)
	{
		const double V = Scale.ValueAt((i + 0.5) / ShadeCount);
		const FLinearColor C = BeforeFilm(Colour(*Chosen, impact::scale(*Chosen).place(V)));
		Values.Append({FFloat16(C.R), FFloat16(C.G), FFloat16(C.B), FFloat16(static_cast<float>(Around(*Chosen, V)))});
	}
	ImpactPicture::Send(Shades, Values);
}

void UImpactCloud::Meter(double Stops)
{
	White = static_cast<float>(FMath::Pow(2, -Stops));
	if (!IsOpen())
		return;
	const FSpread Scale(*Chosen);
	for (UMaterialInstanceDynamic* Material : Materials)
		Material->SetVectorParameterValue(TEXT("Cut"), FLinearColor(Scale.bMotion ? 2 : 1, static_cast<float>(Scale.Even), static_cast<float>(0.5 / Scale.Length()), White));
}

TOptional<UImpactCloud::FReading> UImpactCloud::At(const FVector& EyeM, const FVector& Ray) const
{
	TOptional<FReading> Best;
	double Nearest = UE_DOUBLE_BIG_NUMBER;
	if (!IsOpen())
		return Best;
	for (const FAxis& A : Axes)
	{
		// As in M_Cloud: upright again, and then where the line of sight goes through the plane.
		const auto Upright = [&A](const FVector& V, double High) { return FVector::VectorPlaneProject(V, A.Up) - FVector::VectorPlaneProject(A.Lean, A.Up) * High; };
		const FVector From = EyeM - A.BaseM;
		const double High = From | A.Up, Climb = Ray | A.Up;
		const FVector Out = Upright(From, High), Goes = Upright(Ray, Climb), Face = Out.GetSafeNormal();
		const double Onward = -(Goes | Face), Along = Onward > 1e-9 ? Out.Size() / Onward : -1;
		if (Along <= 0 || Along >= Nearest)
			continue;
		const FVector There = Out + Goes * Along;
		// The Earth is round.
		const double Z = High + Climb * Along, Flat = There.Size(), Up = impact::kEarthRadiusM + Z;
		const double Side = impact::kEarthRadiusM * FMath::Atan2(Flat, Up), Height = FMath::Sqrt(Flat * Flat + Up * Up) - impact::kEarthRadiusM;
		if (const std::optional<impact::CloudSample> Is = Height >= 0 ? impact::sampleCloud(*Film, A.Seconds, Side, Height) : std::nullopt)
			Best = FReading{*Is, Height, Side, Veil(*Film, Film->between(Film->frameAt(A.Seconds)), Is->dustKgM3, Is->dropsKgM3, Is->brownKgM3, Is->celsius + 273.15)}, Nearest = Along;
	}
	return Best;
}

void UImpactCloud::Build(AActor& Owner)
{
	UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Cloud.M_Cloud"));
	if (!Parent)
		UE_LOG(LogTemp, Error, TEXT("Missing M_Cloud. Run Tools/unreal.sh materials."));
	TArray<FVector> Points, Normals;
	TArray<int32> Triangles;
	TArray<FVector2D> Uvs;
	TArray<FProcMeshTangent> Tangents;
	UKismetProceduralMeshLibrary::GenerateBoxMesh(FVector(1), Points, Triangles, Normals, Uvs, Tangents);
	// Seen from inside, so that there is something to draw on from within the cloud as well.
	for (int32 i = 0; i + 2 < Triangles.Num(); i += 3)
		Swap(Triangles[i + 1], Triangles[i + 2]);
	for (int32 i = 0; i < Most; ++i)
	{
		UProceduralMeshComponent* Box = NewObject<UProceduralMeshComponent>(&Owner);
		Box->SetupAttachment(Owner.GetRootComponent());
		Box->RegisterComponent();
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetCastShadow(false);
		Box->CreateMeshSection(0, Points, Triangles, Normals, {}, {}, {}, false);
		Materials.Add(UMaterialInstanceDynamic::Create(Parent, this));
		Box->SetMaterial(0, Materials.Last());
		Box->SetVisibility(false);
		Boxes.Add(Box);
	}
}

void UImpactCloud::Stop()
{
	// Ending it waits for the step under way, so leave that to another thread.
	if (Run)
	{
		Run->cancel();
		FImpactWork::Start([Old = MoveTemp(Run)]() mutable { Old.reset(); });
	}
	Run = nullptr;
	Loading = {};
}

void UImpactCloud::Settle()
{
	bSettled = Now.IsSet() && (Run || Loading.IsValid() || !Latest);
	Stop();
}

void UImpactCloud::Renew()
{
	if (bSettled)
		Now.Reset();
	bSettled = false; // nor does it stick to what comes next, which may have no cloud
}

void UImpactCloud::BeginDestroy()
{
	if (Run)
		Run->cancel();
	Run = nullptr;
	Loading = {};
	Super::BeginDestroy();
}

void UImpactCloud::Follow(const impact::CloudCause* Cause, bool bMayStart, bool bImmediate, bool bCovered)
{
	const double Clock = FPlatformTime::Seconds();
	if (Now.IsSet() != (Cause != nullptr) || (Cause && !(*Now == *Cause)))
	{
		Now = Cause ? TOptional<impact::CloudCause>(*Cause) : TOptional<impact::CloudCause>();
		Since = Clock;
		bSettled = false;
		bLoadFailed = false;
		Stop();
		const FResult* Known = Cause ? Results.FindByPredicate([&](const FResult& R) { return R.Of == *Cause; }) : nullptr;
		Film = nullptr;
		Latest = Known ? Known->Film : nullptr;
		Preparing = {};
	}
	if (!Cause)
		return;
	const int32 Cols = Cause->energyJ > 0 ? 128 : 192; // the hot channel of an airburst is narrow
	if (Run)
	{
		const bool bFinished = Run->progress().finished;
		if (std::shared_ptr<const impact::CloudFilm> New = Run->film())
			Latest = MoveTemp(New);
		if (bFinished)
		{
			constexpr int32 Kept = 6;
			if (Results.Num() == Kept)
				Results.RemoveAt(0);
			Results.Add({*Cause, Latest});
			if (Latest && ImpactBake::CanCache() && !impact::BakeStore::global().hasInReadOnly(impact::BakeStore::cloudKey(*Cause, Cols)))
				ImpactBake::SaveAsync([C = *Cause, Cols, Saved = Latest] { impact::BakeStore::global().saveCloud(C, Cols, *Saved, 3); });
			Stop();
		}
	}
	else if (Loading.IsValid())
	{
		if (Loading.IsReady())
		{
			if (std::shared_ptr<const impact::CloudFilm> Loaded = Loading.Consume())
			{
				constexpr int32 Kept = 6;
				if (Results.Num() == Kept)
					Results.RemoveAt(0);
				Results.Add({*Cause, Loaded});
				Latest = MoveTemp(Loaded);
			}
			else
				bLoadFailed = true;
		}
	}
	else if (!Latest && !bSettled)
	{
		if (bMayStart && !bLoadFailed && impact::BakeStore::global().has(impact::BakeStore::cloudKey(*Cause, Cols)))
			Loading = FImpactWork::Start([C = *Cause, Cols] { return impact::BakeStore::global().loadCloud(C, Cols); });
		else if (bMayStart && (bImmediate || Clock - Since > 1))
		{
			const int32 Threads = FMath::Max(1, FPlatformMisc::NumberOfCoresIncludingHyperthreads() - (bCovered ? 1 : 4));
			Run = std::make_shared<impact::CloudRun>(*Cause, Cols, Threads);
		}
	}

	Develop();
}

void UImpactCloud::Use(const std::shared_ptr<const impact::CloudFilm>& Ready)
{
	if (Ready != Latest)
	{
		Stop();
		Now.Reset();
		Film = nullptr;
		Latest = Ready;
		Preparing = {};
	}
	Develop();
}

void UImpactCloud::Develop()
{
	if ((Latest || Run) && !Billows && !Carving.IsValid())
		Carving = FImpactWork::Start(CarveBillows);
	if (Preparing.IsValid() && Preparing.IsReady())
	{
		FPicture Picture = Preparing.Consume();
		Film = MoveTemp(Picture.Film);
		Found = Picture.Found;
		const FIntVector Size(impact::CloudFilm::kColumns, impact::CloudFilm::kRows, impact::CloudFilm::kFrames);
		Matter = ImpactPicture::MakeVolume(Size, PF_FloatRGBA, Picture.Matter.GetData(), Picture.Matter.Num() * sizeof(FFloat16Color), TA_Clamp);
		Motion = ImpactPicture::MakeVolume(Size, PF_FloatRGBA, Picture.Motion.GetData(), Picture.Motion.Num() * sizeof(FFloat16Color), TA_Clamp);
	}
	else if (!Preparing.IsValid() && Latest && Latest != Film)
		Preparing = FImpactWork::Start([Of = Latest] { return Prepare(Of); });
}

bool UImpactCloud::Hides(const FVector& EyeM, const FVector& PlaceM) const
{
	for (const FBall& B : Seen)
	{
		// Where the line of sight comes closest to the axis.
		const FVector From = EyeM - B.BaseM, Ray = PlaceM - EyeM, Side = Ray - B.Up * FVector::DotProduct(Ray, B.Up), Out = From - B.Up * FVector::DotProduct(From, B.Up);
		const double Along = FMath::Clamp(-FVector::DotProduct(Out, Side) / FMath::Max(Side.SizeSquared(), 1.0), 0.0, 1.0), High = FVector::DotProduct(From + Ray * Along, B.Up);
		if ((Out + Side * Along).Size() < B.RadiusM && High > B.LowM && High < B.HighM)
			return true;
	}
	return false;
}

void UImpactCloud::Show(TConstArrayView<FStand> Stands, const FVector& ToSun, UMaterialInstanceDynamic* Ground)
{
	if (Carving.IsValid() && Carving.IsReady())
	{
		const TArray<FColor> Made = Carving.Consume();
		Billows = ImpactPicture::MakeVolume(FIntVector(BillowSize), PF_B8G8R8A8, Made.GetData(), Made.Num() * sizeof(FColor), TA_Wrap);
	}
	const auto Pack = [](double X, double Y, double Z, double W) { return FLinearColor(static_cast<float>(X), static_cast<float>(Y), static_cast<float>(Z), static_cast<float>(W)); };
	Ground->SetVectorParameterValue(TEXT("MistLean"), FLinearColor(0, 0, 0, 0));
	Seen.Reset();
	Axes.Reset();
	const bool bCut = IsOpen();
	FVector4f Cut(0, 1, 1, 1), Pick(0, 0, 0, 0);
	if (bCut)
	{
		MakeShades();
		const FSpread Scale(*Chosen);
		Cut = FVector4f(Scale.bMotion ? 2 : 1, static_cast<float>(Scale.Even), static_cast<float>(0.5 / Scale.Length()), 1);
		Pick[Scale.Which] = static_cast<float>(Scale.Unit);
	}
	for (int32 i = 0; i < Boxes.Num(); ++i)
	{
		const bool bOn = Film && Matter && Billows && Stands.IsValidIndex(i) && Stands[i].Seconds > 0;
		Boxes[i]->SetVisibility(bOn);
		if (!bOn)
			continue;
		const FStand& S = Stands[i];
		using FFrame = impact::CloudFilm::Frame;
		const double Shown = Film->frameAt(S.Seconds);
		const FFrame F = Film->between(Shown);
		// How fast the picture itself moves and grows.
		const double Step = 0.02 * FMath::Max(S.Seconds, 0.1);
		const FFrame A = Film->between(Film->frameAt(S.Seconds - Step)), B = Film->between(Film->frameAt(S.Seconds + Step));
		const auto Speed = [&](double FFrame::*What) { return (B.*What - A.*What) / FMath::Max(B.seconds - A.seconds, 1e-6); };
		// The wind grows with height, so that it carries the cloud along and leaves the foot of the stem. Afterwards the
		// cloud thins out over an hour or so. Neither is simulated.
		const double Late = S.bLasting ? 0 : FMath::Max(0.0, S.Seconds - Film->frames.back().seconds), Thin = FMath::Exp(-Late / 1800);
		const FVector Lean = S.Lean + 2 * S.WindMps * S.Seconds / FMath::Max(F.topM, 1.0);
		const double Wide = F.radiusM + Lean.Size() * F.topM;
		if (S.Share > 0.3)
			Seen.Add({S.BaseM + Lean * F.smokeTopM, S.Up, 0.9 * F.smokeRadiusM, F.smokeTopM > 100e3 ? -1e5 : FMath::Max(F.smokeTopM - 1.6 * F.smokeRadiusM, 0.0), F.smokeTopM}); // a plume into space is as wide at its foot
		const double Bottom = F.baseM - F.radiusM * F.radiusM / (2 * impact::kEarthRadiusM); // the Earth is round
		Boxes[i]->SetWorldLocationAndRotation((S.BaseM + S.Up * 0.5 * (Bottom + F.topM)) * Cm, FRotationMatrix::MakeFromZ(S.Up).Rotator());
		Boxes[i]->SetWorldScale3D(FVector(Wide, Wide, 0.5 * (F.topM - Bottom)) * Cm);
		// The billows turn over as time goes by in proportion to their age, or, where new ash keeps coming, as fast as that rises
		// by the length of one. When the clock runs fast that would only flicker, so then they do so every second and a half.
		double Turns = FMath::Loge(FMath::Max(S.Seconds, 0.01)) / FMath::Loge(1.15), Swing = 0.14 * S.Seconds;
		if (S.bLasting)
		{
			const double Clock = FPlatformTime::Seconds();
			Swing = 0.65 * F.smokeRadiusM / 250;
			Turned = FMath::Fmod(Turned + FMath::Min(FMath::Abs(S.Seconds - TurnedAt) / Swing, (Clock - TurnedClock) / 1.5), 1000.0);
			TurnedAt = S.Seconds, TurnedClock = Clock, Turns = Turned;
		}

		UMaterialInstanceDynamic* M = Materials[i];
		M->SetTextureParameterValue(TEXT("Matter"), Matter);
		M->SetTextureParameterValue(TEXT("Motion"), Motion);
		M->SetTextureParameterValue(TEXT("Billows"), Billows);
		M->SetVectorParameterValue(TEXT("Base"), Pack(S.BaseM.X, S.BaseM.Y, S.BaseM.Z, Thin));
		M->SetVectorParameterValue(TEXT("Axis"), Pack(S.Up.X, S.Up.Y, S.Up.Z, S.Seconds));
		M->SetVectorParameterValue(TEXT("Turn"), Pack(Turns, Swing, Film->power, S.bLasting ? 0.25 : 1));
		M->SetVectorParameterValue(TEXT("Size"), Pack(F.radiusM, F.baseM, F.topM, (Shown + 0.5) / impact::CloudFilm::kFrames));
		M->SetVectorParameterValue(TEXT("Grow"), Pack(Speed(&FFrame::radiusM) / F.radiusM, Speed(&FFrame::baseM), Speed(&FFrame::topM), S.Share));
		M->SetVectorParameterValue(TEXT("Lean"), Pack(Lean.X, Lean.Y, Lean.Z, F.footM));
		M->SetVectorParameterValue(TEXT("SunDirection"), Pack(ToSun.X, ToSun.Y, ToSun.Z, 0));
		M->SetVectorParameterValue(TEXT("Smoke"), F.fogRadiusM > 0 ? Pack(F.smokeRadiusM, F.smokeTopM, F.smokeRadiusM, 0) : Pack(1e9, 1e9, F.smokeRadiusM, 0));
		M->SetScalarParameterValue(TEXT("Aside"), static_cast<float>(S.Aside));
		M->SetScalarParameterValue(TEXT("Under"), S.bOverhead ? 1 : 0);
		M->SetVectorParameterValue(TEXT("Bolt"), Pack(S.Bolt.X, S.Bolt.Y, S.Bolt.Z, S.Bolt.W));
		M->SetScalarParameterValue(TEXT("Seed"), static_cast<float>(S.BoltSeed));
		M->SetScalarParameterValue(TEXT("Glare"), static_cast<float>(S.Glare));
		M->SetScalarParameterValue(TEXT("Bare"), F.thinK > 900 ? 1 : 0);
		M->SetScalarParameterValue(TEXT("Strides"), FImpactPace::Strides());
		M->SetScalarParameterValue(TEXT("Skin"), static_cast<float>(S.SkinK));
		M->SetScalarParameterValue(TEXT("Edge"), static_cast<float>(2 * F.cellM));
		M->SetVectorParameterValue(TEXT("Cut"), FLinearColor(Cut.X, Cut.Y, Cut.Z, White));
		M->SetVectorParameterValue(TEXT("Pick"), FLinearColor(Pick.X, Pick.Y, Pick.Z, Pick.W));
		if (bCut)
			M->SetTextureParameterValue(TEXT("Shades"), Shades);
		Axes.Add({S.BaseM, S.Up, Lean, S.Seconds});
		if (i == 0 && bShadow)
		{
			Ground->SetTextureParameterValue(TEXT("Mist"), Matter);
			Ground->SetVectorParameterValue(TEXT("MistSize"), Pack(F.radiusM, F.baseM, F.topM, (Shown + 0.5) / impact::CloudFilm::kFrames));
			Ground->SetVectorParameterValue(TEXT("MistLean"), Pack(Lean.X, Lean.Y, S.BaseM.X, S.Share * Thin * Sunlit));
			Ground->SetVectorParameterValue(TEXT("MistSun"), Pack(ToSun.X, ToSun.Y, ToSun.Z, Film->power));
		}
	}
}
