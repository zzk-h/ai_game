#include "TownMeadowLayer.h"
#include "TownMeadowStudio.h"

#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/Box2D.h"
#include "Math/RandomStream.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"
#include "UObject/StrongObjectPtr.h"
#include "StaticMeshResources.h"
#include "Rendering/ColorVertexBuffer.h"
#include "Rendering/StaticMeshVertexBuffer.h"

// ---------------------------------------------------------------------------------------------------------------------
// Console variables (client-local, decorative only - never gameplay)
// ---------------------------------------------------------------------------------------------------------------------
static TAutoConsoleVariable<float> CVarMeadowWindStrength(
	TEXT("Town.Meadow.WindStrength"), 1.0f,
	TEXT("P12 client-local meadow wind strength multiplier (runtime MID update)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMeadowWindSpeed(
	TEXT("Town.Meadow.WindSpeed"), 1.0f,
	TEXT("P12 client-local meadow wind time multiplier (runtime MID update)."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMeadowWindDir(
	TEXT("Town.Meadow.WindDirDeg"), 38.0f,
	TEXT("P12 client-local meadow wind world azimuth in degrees."), ECVF_Default);
static TAutoConsoleVariable<float> CVarMeadowBrightness(
	TEXT("Town.Meadow.Brightness"), 1.0f,
	TEXT("P12 client-local meadow colour brightness multiplier."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMeadowDensity(
	TEXT("Town.Meadow.Density"), 1,
	TEXT("P12 client-local meadow density tier: 0 low, 1 medium, 2 high (rebuilds HISM)."), ECVF_Default);
static TAutoConsoleVariable<int32> CVarMeadowPalette(
	TEXT("Town.Meadow.Palette"), 0,
	TEXT("P12 client-local meadow palette preset index (order from GrassTuning.json)."), ECVF_Default);

/** Small weighted-id record shared by the parsed tuning (must have external linkage: used in a non-anonymous struct). */
struct FWeightedId
{
	FString Id;
	float Weight = 0.0f;
};

namespace
{
	const TCHAR* const GMeadowMaterialDir = TEXT("/Game/AITown/Art/Created/Grass/Materials/");

	float JsonNum(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key, float Default)
	{
		double V = 0.0;
		if (Obj.IsValid() && Obj->TryGetNumberField(Key, V)) return static_cast<float>(V);
		return Default;
	}

	bool JsonBool(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key, bool Default)
	{
		bool V = Default;
		if (Obj.IsValid() && Obj->TryGetBoolField(Key, V)) return V;
		return Default;
	}

	FString JsonStr(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key, const FString& Default = FString())
	{
		FString V;
		if (Obj.IsValid() && Obj->TryGetStringField(Key, V)) return V;
		return Default;
	}

	TSharedPtr<FJsonObject> JsonObj(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key)
	{
		const TSharedPtr<FJsonObject>* Ptr = nullptr;
		if (Obj.IsValid() && Obj->TryGetObjectField(Key, Ptr) && Ptr) return *Ptr;
		return nullptr;
	}

	const TArray<TSharedPtr<FJsonValue>>* JsonArr(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* Ptr = nullptr;
		if (Obj.IsValid() && Obj->TryGetArrayField(Key, Ptr) && Ptr) return Ptr;
		return nullptr;
	}

	bool ReadRgb(const TSharedPtr<FJsonValue>& V, FLinearColor& Out, FLinearColor Default = FLinearColor(1, 1, 1, 1))
	{
		Out = Default;
		if (!V.IsValid()) return false;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!V->TryGetArray(A) || !A || A->Num() < 3) return false;
		Out = FLinearColor((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber(), 1.0f);
		return true;
	}

	FLinearColor JsonRgb(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Key, const FLinearColor& Default)
	{
		FLinearColor Out = Default;
		if (Obj.IsValid()) ReadRgb(Obj->TryGetField(Key), Out, Default);
		return Out;
	}

	/** UE 5.9 JSON object keys are UE::FSharedString; convert explicitly to FString. */
	FString KeyStr(const UE::FSharedString& Key)
	{
		return FString(Key.ToView());
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Parsed tuning + runtime-only state (never replicated, not part of any save game).
// ---------------------------------------------------------------------------------------------------------------------
struct FTownMeadowTuningData
{
	struct FTier { FString Name; float SpacingCm = 17.5f; float FlowerScale = 1.0f; };
	struct FZone { FString Palette; float X = 0, Y = 0, Radius = 0, Weight = 0; };
	struct FColorDef { FLinearColor Root = FLinearColor(0.02f, 0.1f, 0.02f), Tip = FLinearColor(0.3f, 0.6f, 0.1f), DryTip = FLinearColor(0.7f, 0.55f, 0.2f); float Dryness = 0.0f; };
	struct FPreset { FString Name; float Brightness = 1.0f; float DrynessShift = 0.0f; FLinearColor Tint = FLinearColor::White; };
	struct FSpecies
	{
		FString Id; FString Kind; FString MeshPath;
		TArray<FString> MaterialNames; TArray<FString> ColorKeys;
		float Scale = 1.0f; int32 SourceTriangles = 0; int32 SlotCount = 0; bool bBlade = false;
		TStrongObjectPtr<UStaticMesh> Mesh;
	};
	struct FTintPatch { float X = 0, Y = 0, Radius = 100, Opacity = 0.15f; FString Kind; };
	struct FReedZone { float X = 0, Y = 0, Radius = 60, Count = 4; };
	struct FKeepOut { float X = 0, Y = 0, Radius = 50; };

	bool bParsed = false;
	int32 Seed = 20261226;
	float GroundZ = 0.0f;

	// open-lawn mask (row-major, '1' = safe green ground sampled at the cell centre)
	float MaskOriginX = 0, MaskOriginY = 0, MaskCell = 10.0f;
	int32 MaskCols = 0, MaskRows = 0;
	TArray<uint8> Mask;
	/** Per-cell open-lawn clearance level for the Art Studio road-setback slider: 255 = never green, 0..9 = survives N 10cm erosion steps. */
	TArray<uint8> Clearance;
	/** Session-only Art Studio brush bitmap: 0 untouched, 1 forced tuft, 2 erased. Never serialized by the runtime. */
	TArray<uint8> StudioBrush;

	// sample region ellipse
	float RegionCX = 150, RegionCY = 360, RegionRX = 560, RegionRY = 430;

	TArray<FTier> Tiers; FString DefaultTier;
	TArray<FString> PaletteOrder;
	TMap<FString, float> PaletteMix;
	TArray<FZone> Zones;
	float FlowerFrequency = 0.0f;

	struct FSpeciesWeightLists
	{
		TMap<FString, TArray<FWeightedId>> ByPalette;
		TArray<FWeightedId> Flowers;
	};
	FSpeciesWeightLists Weights;

	float HeightJitter = 0.24f, WidthJitter = 0.18f, YawRange = 360.0f, TiltDeg = 3.0f;

	float WindStrength = 1.0f, WindSpeed = 1.0f, WindDirDeg = 38.0f;
	float AmplitudeCm = 6.5f, FlutterCm = 2.0f, WaveLengthCm = 240.0f, GustStrength = 0.55f;
	float WeightFromVC = 1.0f, InvertUVWind = 1.0f, UseVCRandom = 1.0f;
	float Roughness = 0.82f, Specular = 0.22f, ColorGamma = 0.85f;

	TMap<FString, FString> PaletteMI;
	TMap<FString, FColorDef> Colors;
	TArray<FPreset> Presets; FString DefaultPreset;

	int32 CullStart = 3200, CullEnd = 4200;
	bool bCastShadows = true;
	float SolidPad = 12.0f, TreeRadius = 46.0f;

	// faint procedural ground colour patches (translucent unlit planes above the untouched KayKit tiles)
	bool bTint = false;
	int32 TintPatchCount = 0;
	float TintMinR = 70, TintMaxR = 140, TintMinOpacity = 0.08f, TintMaxOpacity = 0.20f, TintFalloff = 1.7f;
	TMap<FString, FLinearColor> TintColors;
	TMap<FString, FString> TintMI;
	TArray<FWeightedId> TintWeights;
	// a few hand-placed reed clumps on the lake bank (separate from the shop-lawn sample)
	bool bReedAccent = false;
	float ReedSpacing = 34.0f;
	TArray<FWeightedId> ReedWeights;
	TArray<FReedZone> ReedZones;
	/** Extra keep-out discs (NPC idle pads from GrassTuning.json) merged into Circles when obstacles are collected. */
	TArray<FKeepOut> KeepOut;

	TArray<FSpecies> Species;
	TStrongObjectPtr<UStaticMesh> PlaneMesh;
	TArray<FBox2D> Rects;
	TArray<FVector3f> Circles;
	TArray<FTintPatch> TintPatches;

	// last applied values (console-variable change detection)
	float AppliedWindStrength = -999, AppliedWindSpeed = -999, AppliedWindDir = -9999, AppliedBrightness = -999;
	int32 AppliedDensityIndex = -1, AppliedPresetIndex = -1;

	FSpecies* FindSpecies(const FString& Id)
	{
		for (FSpecies& S : Species) if (S.Id == Id) return &S;
		return nullptr;
	}
};

using FMeadowTuning = FTownMeadowTuningData;

// The actor header only forward-declares the private implementation type; its definition lives here with all members.
struct ATownMeadowLayer::FImpl : public FTownMeadowTuningData
{
};

// ---------------------------------------------------------------------------------------------------------------------
// Construction / teardown
// ---------------------------------------------------------------------------------------------------------------------
ATownMeadowLayer::ATownMeadowLayer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MeadowRoot"));
	RootComponent = SceneRoot;
	bReplicates = false;
	SetCanBeDamaged(false);
}

ATownMeadowLayer::~ATownMeadowLayer()
{
	delete Impl;
	Impl = nullptr;
}

void ATownMeadowLayer::BeginPlay()
{
	Super::BeginPlay();
	Impl = new FImpl();
	bDisabledByCommandLine = FParse::Param(FCommandLine::Get(), TEXT("TownMeadowOff"));
	if (bDisabledByCommandLine)
	{
		UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=DISABLED_BY_COMMANDLINE flag=-TownMeadowOff"));
		return;
	}
	LoadTuning();
	if (!Impl->bParsed)
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_UNAVAILABLE meadow layer stays empty"));
		return;
	}

	ApplyTuningCVarDefaults();

	CollectObstacles();
	bMeadowEnabled = true;
	Impl->AppliedDensityIndex = -1;
	Impl->AppliedPresetIndex = -1;
	Impl->AppliedWindStrength = -999;
	SyncFromConsoleVariables();
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=READY species=%d obstaclesRects=%d obstaclesTrees=%d seed=%d"), Impl->Species.Num(), Impl->Rects.Num(), Impl->Circles.Num(), Impl->Seed);
	// P12 Art Studio: opt-in client-local PCG-style art tuning overlay (never in normal play unless the flag is passed).
	if (FParse::Param(FCommandLine::Get(), TEXT("TownArtStudio")))
	{
		bStudioRequested = true;
		CreateStudio();
	}
}


void ATownMeadowLayer::ApplyTuningCVarDefaults()
{
	// Seed the client console variables from the external tuning JSON (dev overrides only; no gameplay exposure).
	CVarMeadowWindStrength.AsVariable()->Set(Impl->WindStrength, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	CVarMeadowWindSpeed.AsVariable()->Set(Impl->WindSpeed, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	CVarMeadowWindDir.AsVariable()->Set(Impl->WindDirDeg, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	CVarMeadowBrightness.AsVariable()->Set(1.0f, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	int32 DensityIdx = Impl->Tiers.IndexOfByPredicate([this](const FMeadowTuning::FTier& T) { return T.Name == Impl->DefaultTier; });
	if (DensityIdx == INDEX_NONE) DensityIdx = FMath::Clamp(1, 0, FMath::Max(Impl->Tiers.Num() - 1, 0));
	int32 PresetIdx = Impl->Presets.IndexOfByPredicate([this](const FMeadowTuning::FPreset& P) { return P.Name == Impl->DefaultPreset; });
	if (PresetIdx == INDEX_NONE) PresetIdx = 0;
	CVarMeadowDensity.AsVariable()->Set(DensityIdx, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	CVarMeadowPalette.AsVariable()->Set(PresetIdx, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));

	// Optional command-line overrides for A/B review runs.
	FString TierArg;
	if (FParse::Value(FCommandLine::Get(), TEXT("TownMeadowTier="), TierArg))
	{
		const int32 Idx = Impl->Tiers.IndexOfByPredicate([&TierArg](const FMeadowTuning::FTier& T) { return T.Name.Equals(TierArg, ESearchCase::IgnoreCase); });
		if (Idx != INDEX_NONE) CVarMeadowDensity.AsVariable()->Set(Idx, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	}
	FString PresetArg;
	if (FParse::Value(FCommandLine::Get(), TEXT("TownMeadowPalette="), PresetArg))
	{
		const int32 Idx = Impl->Presets.IndexOfByPredicate([&PresetArg](const FMeadowTuning::FPreset& P) { return P.Name.Equals(PresetArg, ESearchCase::IgnoreCase); });
		if (Idx != INDEX_NONE) CVarMeadowPalette.AsVariable()->Set(Idx, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	}

}

void ATownMeadowLayer::EndPlay(const EEndPlayReason::Type Reason)
{
	if (StudioPanel.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(StudioPanel.ToSharedRef());
	}
	StudioPanel.Reset();
	DestroyInstanceComponents();
	Super::EndPlay(Reason);
}

void ATownMeadowLayer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bMeadowEnabled)
	{
		SyncFromConsoleVariables();
		StudioTick(DeltaSeconds);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Tuning JSON
// ---------------------------------------------------------------------------------------------------------------------
void ATownMeadowLayer::LoadTuning()
{
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("AITown/Data/GrassTuning.json")));
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_MISSING path=%s"), *Path);
		return;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_PARSE_FAILED path=%s"), *Path);
		return;
	}
	const TSharedPtr<FJsonObject> MaskObj = JsonObj(Root, TEXT("groundMask"));
	if (!MaskObj.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_NO_MASK"));
		return;
	}

	Impl->Seed = static_cast<int32>(JsonNum(Root, TEXT("seed"), 20261226));
	Impl->GroundZ = JsonNum(Root, TEXT("groundZ"), 0.0f);
	StudioSetbackCm = FMath::Clamp(JsonNum(Root, TEXT("setbackCm"), 10.0f), 0.0f, 80.0f);

	Impl->MaskOriginX = JsonNum(MaskObj, TEXT("originX"), 0.0f);
	Impl->MaskOriginY = JsonNum(MaskObj, TEXT("originY"), 0.0f);
	Impl->MaskCell = FMath::Max(1.0f, JsonNum(MaskObj, TEXT("cellCm"), 10.0f));
	Impl->MaskCols = static_cast<int32>(JsonNum(MaskObj, TEXT("cols"), 0));
	Impl->MaskRows = static_cast<int32>(JsonNum(MaskObj, TEXT("rows"), 0));
	const TArray<TSharedPtr<FJsonValue>>* Rows = JsonArr(MaskObj, TEXT("bits"));
	if (!Rows || Rows->Num() != Impl->MaskRows || Impl->MaskCols <= 0 || Impl->MaskRows <= 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_BAD_MASK rows=%d expectedRows=%d cols=%d"), Rows ? Rows->Num() : 0, Impl->MaskRows, Impl->MaskCols);
		return;
	}
	Impl->Mask.Init(0, Impl->MaskCols * Impl->MaskRows);
	for (int32 y = 0; y < Impl->MaskRows; ++y)
	{
		const FString Row = (*Rows)[y]->AsString();
		if (Row.Len() != Impl->MaskCols)
		{
			UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_BAD_MASK_ROW row=%d len=%d expected=%d"), y, Row.Len(), Impl->MaskCols);
			return;
		}
		for (int32 x = 0; x < Impl->MaskCols; ++x) Impl->Mask[y * Impl->MaskCols + x] = Row[x] == TEXT('1') ? 1 : 0;
	}
	// Clearance levels (Art Studio setback slider). 'x' = never green; digit k = open lawn surviving k erosion steps.
	// Older tuning files without clearanceRows fall back to bits (eroded cells treated as deepest level).
	const int32 NumMaskCells = Impl->MaskCols * Impl->MaskRows;
	Impl->Clearance.Init(255, NumMaskCells);
	const TArray<TSharedPtr<FJsonValue>>* ClearRows = JsonArr(MaskObj, TEXT("clearanceRows"));
	bool bClearanceOk = ClearRows && ClearRows->Num() == Impl->MaskRows;
	if (bClearanceOk)
	{
		for (int32 y = 0; y < Impl->MaskRows && bClearanceOk; ++y)
		{
			const FString Row = (*ClearRows)[y]->AsString();
			if (Row.Len() != Impl->MaskCols) { bClearanceOk = false; break; }
			for (int32 x = 0; x < Impl->MaskCols; ++x)
			{
				const TCHAR C = Row[x];
				Impl->Clearance[y * Impl->MaskCols + x] = (C >= TEXT('0') && C <= TEXT('9')) ? static_cast<uint8>(C - TEXT('0')) : 255;
			}
		}
	}
	if (!bClearanceOk)
	{
		for (int32 i = 0; i < NumMaskCells; ++i) Impl->Clearance[i] = Impl->Mask[i] ? 9 : 255;
	}
	Impl->StudioBrush.Init(0, NumMaskCells);

	const TSharedPtr<FJsonObject> Region = JsonObj(Root, TEXT("region"));
	Impl->RegionCX = JsonNum(Region, TEXT("centerX"), 0.0f);
	Impl->RegionCY = JsonNum(Region, TEXT("centerY"), 0.0f);
	Impl->RegionRX = FMath::Max(1.0f, JsonNum(Region, TEXT("radiusX"), 500.0f));
	Impl->RegionRY = FMath::Max(1.0f, JsonNum(Region, TEXT("radiusY"), 400.0f));

	// --- tiers ---
	const TSharedPtr<FJsonObject> TiersObj = JsonObj(Root, TEXT("tiers"));
	if (TiersObj.IsValid())
	{
		for (const auto& KV : TiersObj->Values)
		{
			const FString KeyName = KeyStr(KV.Key);
			if (KeyName == TEXT("default")) { Impl->DefaultTier = KV.Value->AsString(); continue; }
			const TSharedPtr<FJsonObject> T = KV.Value->AsObject();
			FMeadowTuning::FTier Tier;
			Tier.Name = KeyName;
			Tier.SpacingCm = FMath::Clamp(JsonNum(T, TEXT("tuftSpacingCm"), 17.5f), 5.0f, 80.0f);
			Tier.FlowerScale = JsonNum(T, TEXT("flowerFrequencyScale"), 1.0f);
			Impl->Tiers.Add(Tier);
		}
	}
	Impl->Tiers.Sort([](const FMeadowTuning::FTier& A, const FMeadowTuning::FTier& B) { return A.SpacingCm > B.SpacingCm; }); // low (sparse) -> high (dense)
	TSharedPtr<FJsonObject> Jitter = JsonObj(Root, TEXT("jitter"));
	Impl->HeightJitter = JsonNum(Jitter, TEXT("height"), 0.24f);
	Impl->WidthJitter = JsonNum(Jitter, TEXT("width"), 0.18f);
	Impl->YawRange = JsonNum(Jitter, TEXT("yawDeg"), 360.0f);
	Impl->TiltDeg = JsonNum(Jitter, TEXT("tiltDeg"), 3.0f);

	// --- wind / channels / surface ---
	TSharedPtr<FJsonObject> Wind = JsonObj(Root, TEXT("wind"));
	Impl->WindStrength = FMath::Max(0.0f, JsonNum(Wind, TEXT("strength"), 1.0f));
	Impl->WindSpeed = FMath::Max(0.0f, JsonNum(Wind, TEXT("speed"), 1.0f));
	Impl->WindDirDeg = JsonNum(Wind, TEXT("directionDeg"), 38.0f);
	Impl->AmplitudeCm = FMath::Max(0.0f, JsonNum(Wind, TEXT("amplitudeCm"), 6.5f));
	Impl->FlutterCm = FMath::Max(0.0f, JsonNum(Wind, TEXT("flutterCm"), 2.0f));
	Impl->WaveLengthCm = FMath::Max(1.0f, JsonNum(Wind, TEXT("wavelengthCm"), 240.0f));
	Impl->GustStrength = FMath::Clamp(JsonNum(Wind, TEXT("gust"), 0.55f), 0.0f, 1.0f);
	TSharedPtr<FJsonObject> Channels = JsonObj(Root, TEXT("channels"));
	Impl->WeightFromVC = JsonBool(Channels, TEXT("useVertexColorForWeight"), true) ? 1.0f : 0.0f;
	Impl->InvertUVWind = JsonBool(Channels, TEXT("invertUVWind"), true) ? 1.0f : 0.0f;
	Impl->UseVCRandom = JsonBool(Channels, TEXT("useVertexColorRandom"), true) ? 1.0f : 0.0f;
	TSharedPtr<FJsonObject> Surface = JsonObj(Root, TEXT("surface"));
	Impl->Roughness = JsonNum(Surface, TEXT("roughness"), 0.82f);
	Impl->Specular = JsonNum(Surface, TEXT("specular"), 0.22f);
	Impl->ColorGamma = JsonNum(Surface, TEXT("colorGamma"), 0.85f);

	TSharedPtr<FJsonObject> Cull = JsonObj(Root, TEXT("cull"));
	Impl->CullStart = FMath::Max(100, static_cast<int32>(JsonNum(Cull, TEXT("startCm"), 3200.0f)));
	Impl->CullEnd = FMath::Max(Impl->CullStart + 100, static_cast<int32>(JsonNum(Cull, TEXT("endCm"), 4200.0f)));
	Impl->bCastShadows = JsonBool(Root, TEXT("castShadows"), true);
	TSharedPtr<FJsonObject> Obstacles = JsonObj(Root, TEXT("obstacles"));
	Impl->SolidPad = JsonNum(Obstacles, TEXT("solidPadCm"), 12.0f);
	Impl->TreeRadius = JsonNum(Obstacles, TEXT("treeRadiusCm"), 46.0f);

	// --- materials: colours, palette MIs, presets ---
	TSharedPtr<FJsonObject> Materials = JsonObj(Root, TEXT("materials"));
	const TSharedPtr<FJsonObject> PaletteMIObj = JsonObj(Materials, TEXT("paletteMI"));
	if (PaletteMIObj.IsValid())
	{
		for (const auto& KV : PaletteMIObj->Values) Impl->PaletteMI.Add(KeyStr(KV.Key), KV.Value->AsString());
	}
	const TSharedPtr<FJsonObject> ColorsObj = JsonObj(Materials, TEXT("colors"));
	if (ColorsObj.IsValid())
	{
		for (const auto& KV : ColorsObj->Values)
		{
			const TSharedPtr<FJsonObject> O = KV.Value->AsObject();
			if (!O.IsValid()) continue;
			FMeadowTuning::FColorDef D;
			D.Root = JsonRgb(O, TEXT("root"), D.Root);
			D.Tip = JsonRgb(O, TEXT("tip"), D.Tip);
			D.DryTip = JsonRgb(O, TEXT("dryTip"), D.DryTip);
			D.Dryness = FMath::Clamp(JsonNum(O, TEXT("dryness"), 0.0f), 0.0f, 1.0f);
			Impl->Colors.Add(KeyStr(KV.Key), D);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* PaletteOrder = JsonArr(Materials, TEXT("paletteOrder"));
	if (PaletteOrder)
	{
		for (const auto& V : *PaletteOrder) Impl->PaletteOrder.Add(V->AsString());
	}
	if (Impl->PaletteOrder.Num() == 0)
	{
		for (const auto& KV : Impl->PaletteMix) Impl->PaletteOrder.Add(KV.Key);
	}
	const TSharedPtr<FJsonObject> PresetsObj = JsonObj(Materials, TEXT("presets"));
	Impl->DefaultPreset = JsonStr(Materials, TEXT("defaultPreset"), TEXT("default"));
	const TArray<TSharedPtr<FJsonValue>>* PresetOrder = JsonArr(Materials, TEXT("presetOrder"));
	if (PresetsObj.IsValid() && PresetOrder)
	{
		for (const auto& V : *PresetOrder)
		{
			const FString Name = V->AsString();
			const TSharedPtr<FJsonObject>* PO = nullptr;
			if (!PresetsObj->TryGetObjectField(Name, PO) || !PO) continue;
			FMeadowTuning::FPreset P;
			P.Name = Name;
			P.Brightness = JsonNum(*PO, TEXT("brightness"), 1.0f);
			P.DrynessShift = JsonNum(*PO, TEXT("drynessShift"), 0.0f);
			P.Tint = JsonRgb(*PO, TEXT("tint"), FLinearColor::White);
			Impl->Presets.Add(P);
		}
	}
	if (Impl->Presets.Num() == 0) { FMeadowTuning::FPreset P; P.Name = TEXT("default"); Impl->Presets.Add(P); Impl->DefaultPreset = P.Name; }

	// --- species (only meshes that actually loaded are kept) ---
	const TArray<TSharedPtr<FJsonValue>>* SpeciesArr = JsonArr(Root, TEXT("species"));
	if (!SpeciesArr || SpeciesArr->Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_NO_SPECIES"));
		return;
	}
	for (const auto& V : *SpeciesArr)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) continue;
		FMeadowTuning::FSpecies Sp;
		Sp.Id = JsonStr(O, TEXT("id"));
		Sp.Kind = JsonStr(O, TEXT("kind"), TEXT("blade"));
		Sp.bBlade = Sp.Kind == TEXT("blade");
		Sp.MeshPath = JsonStr(O, TEXT("mesh"));
		Sp.Scale = FMath::Max(0.05f, JsonNum(O, TEXT("scale"), 1.0f));
		Sp.SourceTriangles = static_cast<int32>(JsonNum(O, TEXT("sourceTriangles"), 0));
		const TArray<TSharedPtr<FJsonValue>>* Names = JsonArr(O, TEXT("materialNames"));
		if (Names) for (const auto& N : *Names) Sp.MaterialNames.Add(N->AsString());
		const TArray<TSharedPtr<FJsonValue>>* Keys = JsonArr(O, TEXT("colorKeys"));
		if (Keys) for (const auto& N : *Keys) Sp.ColorKeys.Add(N->AsString());
		UStaticMesh* Loaded = LoadObject<UStaticMesh>(nullptr, *Sp.MeshPath);
		if (!Loaded)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=SPECIES_MESH_MISSING id=%s path=%s"), *Sp.Id, *Sp.MeshPath);
			continue;
		}
		Sp.SlotCount = Loaded->GetStaticMaterials().Num();
		Sp.Mesh.Reset(Loaded);
		if (!Sp.bBlade && (Sp.MaterialNames.Num() < Sp.SlotCount || Sp.ColorKeys.Num() < Sp.SlotCount))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=SPECIES_SLOT_TABLE_SHORT id=%s slots=%d names=%d keys=%d"), *Sp.Id, Sp.SlotCount, Sp.MaterialNames.Num(), Sp.ColorKeys.Num());
		}
		UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=SPECIES_LOADED id=%s kind=%s slots=%d tris=%d path=%s"), *Sp.Id, *Sp.Kind, Sp.SlotCount, Loaded->GetNumTriangles(0), *Sp.MeshPath);
		Impl->Species.Add(MoveTemp(Sp));
	}
	if (Impl->Species.Num() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=TUNING_NO_LOADED_SPECIES"));
		return;
	}

	// --- mixes (strings in JSON must match loaded species; silently drop unknown ids) ---
	const TSharedPtr<FJsonObject> MixObj = JsonObj(Root, TEXT("mix"));
	if (MixObj.IsValid())
	{
		for (const auto& KV : MixObj->Values)
		{
			const TSharedPtr<FJsonObject> O = KV.Value->AsObject();
			if (!O.IsValid()) continue;
			TArray<FWeightedId>& Arr = Impl->Weights.ByPalette.FindOrAdd(KeyStr(KV.Key));
			for (const auto& W : O->Values)
			{
				const FString WeightId = KeyStr(W.Key);
				if (Impl->FindSpecies(WeightId) && W.Value->AsNumber() > 0.0) Arr.Add({WeightId, static_cast<float>(W.Value->AsNumber())});
			}
		}
	}
	const TSharedPtr<FJsonObject> FlowerObj = JsonObj(Root, TEXT("flowerMix"));
	if (FlowerObj.IsValid())
	{
		for (const auto& W : FlowerObj->Values)
		{
			const FString WeightId = KeyStr(W.Key);
			if (Impl->FindSpecies(WeightId) && W.Value->AsNumber() > 0.0) Impl->Weights.Flowers.Add({WeightId, static_cast<float>(W.Value->AsNumber())});
		}
	}
	Impl->FlowerFrequency = FMath::Clamp(JsonNum(Root, TEXT("flowerFrequency"), 0.0f), 0.0f, 1.0f);

	// --- optional reed accent by the lake (same HISM wind materials, separate placement zones) ---
	const TSharedPtr<FJsonObject> ReedObj = JsonObj(Root, TEXT("reedAccent"));
	if (ReedObj.IsValid() && JsonBool(ReedObj, TEXT("enabled"), false))
	{
		Impl->ReedSpacing = FMath::Max(10.0f, JsonNum(ReedObj, TEXT("spacingCm"), 34.0f));
		const TSharedPtr<FJsonObject> RMix = JsonObj(ReedObj, TEXT("mix"));
		if (RMix.IsValid())
		{
			for (const auto& W : RMix->Values)
			{
				const FString WeightId = KeyStr(W.Key);
				const FMeadowTuning::FSpecies* Sp = Impl->FindSpecies(WeightId);
				if (Sp && Sp->Kind == TEXT("reed") && W.Value->AsNumber() > 0.0) Impl->ReedWeights.Add({WeightId, static_cast<float>(W.Value->AsNumber())});
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* RZones = JsonArr(ReedObj, TEXT("zones"));
		if (RZones)
		{
			for (const auto& V : *RZones)
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				if (!O.IsValid()) continue;
				FMeadowTuning::FReedZone Z;
				Z.X = JsonNum(O, TEXT("x"), 0.0f); Z.Y = JsonNum(O, TEXT("y"), 0.0f);
				Z.Radius = FMath::Max(5.0f, JsonNum(O, TEXT("radiusCm"), 60.0f));
				Z.Count = FMath::Clamp(static_cast<int32>(JsonNum(O, TEXT("count"), 0.0f)), 0, 40);
				if (Z.Count > 0) Impl->ReedZones.Add(Z);
			}
		}
		Impl->bReedAccent = Impl->ReedWeights.Num() > 0 && Impl->ReedZones.Num() > 0;
	}

	const TSharedPtr<FJsonObject> PalMixObj = JsonObj(Root, TEXT("paletteMix"));
	if (PalMixObj.IsValid())
	{
		for (const auto& KV : PalMixObj->Values) Impl->PaletteMix.Add(KeyStr(KV.Key), static_cast<float>(KV.Value->AsNumber()));
	}
	const TArray<TSharedPtr<FJsonValue>>* Zones = JsonArr(Root, TEXT("paletteZones"));
	if (Zones)
	{
		for (const auto& V : *Zones)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) continue;
			FMeadowTuning::FZone Z;
			Z.Palette = JsonStr(O, TEXT("palette"));
			Z.X = JsonNum(O, TEXT("x"), 0.0f); Z.Y = JsonNum(O, TEXT("y"), 0.0f);
			Z.Radius = JsonNum(O, TEXT("radiusCm"), 0.0f); Z.Weight = JsonNum(O, TEXT("weight"), 0.0f);
			if (Z.Radius > 0 && Z.Weight > 0) Impl->Zones.Add(Z);
		}
	}
	// explicit keep-out discs (resident spawn/idle pads) merged with the actor-derived obstacles
	const TArray<TSharedPtr<FJsonValue>>* KeepOutArr = JsonArr(Root, TEXT("keepOut"));
	if (KeepOutArr)
	{
		for (const auto& V : *KeepOutArr)
		{
			const TSharedPtr<FJsonObject> O = V->AsObject();
			if (!O.IsValid()) continue;
			FMeadowTuning::FKeepOut K;
			K.X = JsonNum(O, TEXT("x"), 0.0f); K.Y = JsonNum(O, TEXT("y"), 0.0f);
			K.Radius = FMath::Max(5.0f, JsonNum(O, TEXT("radiusCm"), 50.0f));
			Impl->KeepOut.Add(K);
		}
	}

	// --- optional soft ground tint ---
	const TSharedPtr<FJsonObject> Tint = JsonObj(Root, TEXT("groundTint"));
	if (Tint.IsValid())
	{
		Impl->bTint = JsonBool(Tint, TEXT("enabled"), false);
		Impl->TintPatchCount = static_cast<int32>(JsonNum(Tint, TEXT("maxPatches"), 0));
		Impl->TintMinR = JsonNum(Tint, TEXT("minRadiusCm"), 70.0f);
		Impl->TintMaxR = JsonNum(Tint, TEXT("maxRadiusCm"), 140.0f);
		Impl->TintMinOpacity = JsonNum(Tint, TEXT("minOpacity"), 0.08f);
		Impl->TintMaxOpacity = JsonNum(Tint, TEXT("maxOpacity"), 0.20f);
		Impl->TintFalloff = JsonNum(Tint, TEXT("falloffPower"), 1.7f);
		const TSharedPtr<FJsonObject> TColors = JsonObj(Tint, TEXT("colors"));
		if (TColors.IsValid())
		{
			for (const auto& KV : TColors->Values) { FLinearColor C; if (ReadRgb(KV.Value, C)) Impl->TintColors.Add(KeyStr(KV.Key), C); }
		}
		const TSharedPtr<FJsonObject> TWeights = JsonObj(Tint, TEXT("weights"));
		if (TWeights.IsValid())
		{
			for (const auto& KV : TWeights->Values)
			{
				const FString Kind = KeyStr(KV.Key);
				const FString MIName = JsonStr(Tint, TEXT("materialPrefix"), TEXT("MI_Meadow_GroundTint_")) + Kind;
				Impl->TintMI.Add(Kind, MIName);
				Impl->TintWeights.Add({Kind, static_cast<float>(KV.Value->AsNumber())});
			}
		}
		Impl->PlaneMesh.Reset(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		if (!Impl->PlaneMesh.IsValid()) Impl->bTint = false;
	}

	Impl->bParsed = true;
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=TUNING_LOADED path=%s seed=%d species=%d tiers=%d presets=%d mask=%dx%d tint=%d"), *Path, Impl->Seed, Impl->Species.Num(), Impl->Tiers.Num(), Impl->Presets.Num(), Impl->MaskCols, Impl->MaskRows, Impl->bTint ? 1 : 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Obstacles: every existing scene static mesh block (buildings, farm plots, shop goods, rocks, ...) minus ground tiles.
// Trees only keep out their trunk radius so shade grass can grow under the canopy. Never modifies those actors.
// ---------------------------------------------------------------------------------------------------------------------
void ATownMeadowLayer::CollectObstacles()
{
	Impl->Rects.Reset();
	Impl->Circles.Reset();
	const float Pad = Impl->SolidPad;
	const float TreeR = Impl->TreeRadius;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || Actor == this) continue;
		// Characters (player pawn + replicated NPC actors) are transient, client-interpolated and can appear after this
		// layer's first build. Never bake their current bounds into the art layout: residents are kept clear deterministically
		// by the `keepOut` NPC idle pads + the dirt-path mask instead (so Studio reset always reproduces the same sample).
		if (Actor->IsA<APawn>() || Actor->GetClass()->GetName().Contains(TEXT("Npc"))) continue;
		const FString Folder = Actor->GetFolderPath().ToString();
		if (Folder.StartsWith(TEXT("Town/01_Ground")) || Folder.StartsWith(TEXT("Town/Meadow")) || Folder.StartsWith(TEXT("Studio"))) continue;
		const FString Label = Actor->GetActorNameOrLabel().ToLower();
		if (Label.Contains(TEXT("meadowlayer")) || Label.StartsWith(TEXT("grass_"))) continue;
		const bool bTree = Label.Contains(TEXT("tree")) || Label.Contains(TEXT("grove"));
		if (bTree)
		{
			const FVector L = Actor->GetActorLocation();
			Impl->Circles.Add(FVector3f(static_cast<float>(L.X), static_cast<float>(L.Y), TreeR));
			continue;
		}
		TArray<UStaticMeshComponent*> Comps;
		Actor->GetComponents<UStaticMeshComponent>(Comps);
		for (UStaticMeshComponent* Comp : Comps)
		{
			if (!Comp || !Comp->IsRegistered() || !Comp->GetStaticMesh()) continue;
			const FBox Box = Comp->Bounds.GetBox();
			if (Box.Max.Z <= 4.0) continue; // submerged/below-ground ornaments (lilies etc.)
			if (!FMath::IsFinite(Box.Min.X) || Box.GetSize().GetMax() > 20000.0) continue;
			Impl->Rects.Add(FBox2D(FVector2D(Box.Min.X - Pad, Box.Min.Y - Pad), FVector2D(Box.Max.X + Pad, Box.Max.Y + Pad)));
		}
	}
	for (const FMeadowTuning::FKeepOut& K : Impl->KeepOut)
	{
		Impl->Circles.Add(FVector3f(K.X, K.Y, K.Radius));
	}
}

bool ATownMeadowLayer::IsBlocked(float X, float Y) const
{
	for (const FBox2D& R : Impl->Rects) if (R.IsInside(FVector2D(X, Y))) return true;
	for (const FVector3f& C : Impl->Circles)
	{
		const float DX = X - C.X, DY = Y - C.Y;
		if (DX * DX + DY * DY < C.Z * C.Z) return true;
	}
	return false;
}

bool ATownMeadowLayer::IsOpenGround(float X, float Y) const
{
	const int32 IX = FMath::FloorToInt((X - Impl->MaskOriginX) / Impl->MaskCell);
	const int32 IY = FMath::FloorToInt((Y - Impl->MaskOriginY) / Impl->MaskCell);
	if (IX < 0 || IY < 0 || IX >= Impl->MaskCols || IY >= Impl->MaskRows) return false;
	const int32 Idx = IY * Impl->MaskCols + IX;
	if (!Impl->Clearance.IsValidIndex(Idx)) return Impl->Mask[Idx] != 0;
	const uint8 Level = Impl->Clearance[Idx];
	if (Level == 255) return false;
	// Art Studio road-setback slider: 0 cm accepts raw green right next to a dirt path; default 10 cm = JSON mask level 1.
	const int32 RequiredLevel = FMath::Clamp(FMath::RoundToInt(StudioSetbackCm / FMath::Max(Impl->MaskCell, 1.0f)), 0, 9);
	return Level >= RequiredLevel;
}

// ---------------------------------------------------------------------------------------------------------------------
// MID + instancing
// ---------------------------------------------------------------------------------------------------------------------
UMaterialInstanceDynamic* ATownMeadowLayer::MakeMid(const FString& MaterialAssetName, const FString& ColorKey, int32 SlotIndex)
{
	const FString Path = FString::Printf(TEXT("%s%s.%s"), GMeadowMaterialDir, *MaterialAssetName, *MaterialAssetName);
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *Path);
	if (!Base)
	{
		UE_LOG(LogTemp, Error, TEXT("[Town][Meadow][Client] event=MI_MISSING mi=%s slot=%d"), *MaterialAssetName, SlotIndex);
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
	if (!Mid) return nullptr;
	// Source-channel switches (audited imported data): COLOR_0.G canonical wind weight, UV0.y fallback with inversion.
	Mid->SetScalarParameterValue(TEXT("WeightFromVertexColor"), Impl->WeightFromVC);
	Mid->SetScalarParameterValue(TEXT("InvertUVWind"), Impl->InvertUVWind);
	Mid->SetScalarParameterValue(TEXT("UseVertexColorRandom"), Impl->UseVCRandom);
	Mid->SetScalarParameterValue(TEXT("AmplitudeCm"), Impl->AmplitudeCm);
	Mid->SetScalarParameterValue(TEXT("FlutterCm"), Impl->FlutterCm);
	Mid->SetScalarParameterValue(TEXT("WaveLengthCm"), Impl->WaveLengthCm);
	Mid->SetScalarParameterValue(TEXT("GustStrength"), Impl->GustStrength);
	Mid->SetScalarParameterValue(TEXT("Roughness"), Impl->Roughness);
	Mid->SetScalarParameterValue(TEXT("Specular"), Impl->Specular);
	Mid->SetScalarParameterValue(TEXT("ColorGamma"), Impl->ColorGamma);
	return Mid;
}

void ATownMeadowLayer::ApplyWindParameters()
{
	if (!Impl) return;
	Impl->AppliedWindStrength = CVarMeadowWindStrength.GetValueOnGameThread();
	Impl->AppliedWindSpeed = CVarMeadowWindSpeed.GetValueOnGameThread();
	Impl->AppliedWindDir = CVarMeadowWindDir.GetValueOnGameThread();
	for (UMaterialInstanceDynamic* Mid : MeadowMids)
	{
		if (!Mid) continue;
		Mid->SetScalarParameterValue(TEXT("WindStrength"), Impl->AppliedWindStrength);
		Mid->SetScalarParameterValue(TEXT("WindSpeed"), Impl->AppliedWindSpeed);
		Mid->SetScalarParameterValue(TEXT("WindDirectionDeg"), Impl->AppliedWindDir);
	}
}

void ATownMeadowLayer::ApplyColorParameters()
{
	if (!Impl || Impl->Presets.Num() == 0) return;
	const int32 PresetIdx = FMath::Clamp(CVarMeadowPalette.GetValueOnGameThread(), 0, Impl->Presets.Num() - 1);
	const FMeadowTuning::FPreset& Preset = Impl->Presets[PresetIdx];
	Impl->AppliedPresetIndex = PresetIdx;
	ActivePreset = Preset.Name;
	const float Bright = FMath::Max(0.0f, CVarMeadowBrightness.GetValueOnGameThread());
	Impl->AppliedBrightness = Bright;
	for (int32 i = 0; i < MeadowMids.Num(); ++i)
	{
		UMaterialInstanceDynamic* Mid = MeadowMids[i];
		if (!Mid) continue;
		const FMeadowTuning::FColorDef* C = Impl->Colors.Find(MeadowMidColorKeys[i]);
		if (!C) continue;
		const FString& Key = MeadowMidColorKeys[i];
		const bool bFoliageLike = Impl->PaletteMI.Contains(Key) || Key.EndsWith(TEXT("Foliage"));
		const float Dryness = FMath::Clamp(C->Dryness + (bFoliageLike ? Preset.DrynessShift : 0.0f), 0.0f, 1.0f);
		Mid->SetVectorParameterValue(TEXT("RootColor"), FLinearColor(C->Root.R, C->Root.G, C->Root.B, 1.0f));
		Mid->SetVectorParameterValue(TEXT("TipColor"), FLinearColor(C->Tip.R, C->Tip.G, C->Tip.B, 1.0f));
		Mid->SetVectorParameterValue(TEXT("DryTipColor"), FLinearColor(C->DryTip.R, C->DryTip.G, C->DryTip.B, 1.0f));
		Mid->SetScalarParameterValue(TEXT("Dryness"), Dryness);
		Mid->SetScalarParameterValue(TEXT("Brightness"), Bright * Preset.Brightness);
		Mid->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Preset.Tint.R, Preset.Tint.G, Preset.Tint.B, 1.0f));
	}
}

void ATownMeadowLayer::SyncFromConsoleVariables()
{
	if (!bMeadowEnabled || !Impl || !Impl->bParsed) return;
	const int32 DensityIdx = FMath::Clamp(CVarMeadowDensity.GetValueOnGameThread(), 0, Impl->Tiers.Num() - 1);
	if (DensityIdx != Impl->AppliedDensityIndex)
	{
		Impl->AppliedDensityIndex = DensityIdx;
		ActiveTier = Impl->Tiers[DensityIdx].Name;
		RebuildInstances();
		LogState(TEXT("REBUILT"));
	}
	if (!FMath::IsNearlyEqual(CVarMeadowWindStrength.GetValueOnGameThread(), Impl->AppliedWindStrength) ||
		!FMath::IsNearlyEqual(CVarMeadowWindSpeed.GetValueOnGameThread(), Impl->AppliedWindSpeed) ||
		!FMath::IsNearlyEqual(CVarMeadowWindDir.GetValueOnGameThread(), Impl->AppliedWindDir))
	{
		ApplyWindParameters();
		LogState(TEXT("WIND_APPLIED"));
	}
	if (!FMath::IsNearlyEqual(CVarMeadowBrightness.GetValueOnGameThread(), Impl->AppliedBrightness) ||
		CVarMeadowPalette.GetValueOnGameThread() != Impl->AppliedPresetIndex)
	{
		ApplyColorParameters();
		LogState(TEXT("COLOR_APPLIED"));
	}
}

void ATownMeadowLayer::DestroyInstanceComponents()
{
	for (UHierarchicalInstancedStaticMeshComponent* Comp : MeadowComponents)
	{
		if (Comp) { Comp->ClearInstances(); Comp->DestroyComponent(); }
	}
	MeadowComponents.Reset();
	for (UStaticMeshComponent* Comp : TintComponents)
	{
		if (Comp) Comp->DestroyComponent();
	}
	TintComponents.Reset();
	MeadowMids.Reset();
	MeadowMidColorKeys.Reset();
	TintMids.Reset();
	InstanceCount = 0;
	TriangleCount = 0;
	ReedAccentCount = 0;
}

void ATownMeadowLayer::RebuildInstances()
{
	if (!Impl || !Impl->bParsed) return;
	DestroyInstanceComponents();
	ScatterAndCreate();
}

void ATownMeadowLayer::ScatterAndCreate()
{
	const FMeadowTuning& T = *Impl;
	const int32 DensityIdx = FMath::Clamp(T.AppliedDensityIndex, 0, T.Tiers.Num() - 1);
	const FMeadowTuning::FTier& Tier = T.Tiers[DensityIdx];
	const float AcceptProb = FMath::Clamp((T.MaskCell * T.MaskCell) / (Tier.SpacingCm * Tier.SpacingCm), 0.0f, 1.0f);

	struct FGroup { int32 SpeciesIndex = INDEX_NONE; FString Palette; TArray<FTransform> Xforms; };
	TArray<FGroup> Groups;
	TMap<FString, int32> GroupLookup;
	TArray<FVector2D> FreePoints;
	FreePoints.Reserve(2048);

	auto PickWeighted = [](const TArray<FWeightedId>& W, float Roll01) -> const FWeightedId*
	{
		float Total = 0.0f; for (const FWeightedId& E : W) Total += E.Weight;
		if (Total <= 0.0f) return nullptr;
		float R = FMath::Clamp(Roll01, 0.0f, 0.999999f) * Total;
		for (const FWeightedId& E : W) { if (R < E.Weight) return &E; R -= E.Weight; }
		return &W.Last();
	};

	for (int32 IY = 0; IY < T.MaskRows; ++IY)
	{
		for (int32 IX = 0; IX < T.MaskCols; ++IX)
		{
			const int32 CellIdx = IY * T.MaskCols + IX;
			const uint8 Level = T.Clearance.IsValidIndex(CellIdx) ? T.Clearance[CellIdx] : 0;
			if (Level == 255) continue; // never green ground (water, dirt path, hex rim)
			const uint8 Brush = T.StudioBrush.IsValidIndex(CellIdx) ? T.StudioBrush[CellIdx] : 0;
			if (Brush == 2) continue; // Art Studio erase brush
			const bool bStudioForced = Brush == 1;
			const int32 RequiredLevel = FMath::Clamp(FMath::RoundToInt(StudioSetbackCm / FMath::Max(T.MaskCell, 1.0f)), 0, 9);
			const uint32 H = HashCombineFast(HashCombineFast(static_cast<uint32>(T.Seed), static_cast<uint32>(IY) * 73856093u), static_cast<uint32>(IX) * 19349663u);
			FRandomStream R(static_cast<int32>(H & 0x7fffffff));
			const float KeepRoll = R.FRand();
			// tier membership is a strict prefix relation: low subset medium subset high. Studio-painted cells bypass
			// density/level/region filters (they are explicit artist input) but still respect water/dirt/obstacle checks.
			if (!bStudioForced && KeepRoll > AcceptProb) continue;
			const float PX = T.MaskOriginX + (IX + R.FRand()) * T.MaskCell;
			const float PY = T.MaskOriginY + (IY + R.FRand()) * T.MaskCell;
			if (!bStudioForced)
			{
				if (Level < RequiredLevel) continue;
				const float EX = (PX - T.RegionCX) / T.RegionRX, EY = (PY - T.RegionCY) / T.RegionRY;
				if (EX * EX + EY * EY > 1.0f) continue;
			}
			if (IsBlocked(PX, PY)) continue;
			FreePoints.Emplace(PX, PY);

			// --- palette roll: base mix + additive palette zones (rings around trees / dry road edges etc.) ---
			float PW[3] = {0.0f, 0.0f, 0.0f};
			for (int32 p = 0; p < T.PaletteOrder.Num() && p < 3; ++p)
			{
				if (const float* Base = T.PaletteMix.Find(T.PaletteOrder[p])) PW[p] = FMath::Max(0.0f, *Base);
			}
			for (const FMeadowTuning::FZone& Z : T.Zones)
			{
				const float DX = PX - Z.X, DY = PY - Z.Y;
				if (DX * DX + DY * DY <= Z.Radius * Z.Radius)
				{
					for (int32 p = 0; p < T.PaletteOrder.Num() && p < 3; ++p) if (T.PaletteOrder[p] == Z.Palette) PW[p] += Z.Weight;
				}
			}
			const float PTotal = PW[0] + PW[1] + PW[2];
			if (PTotal <= 0.0f) continue;
			float PR = R.FRand() * PTotal;
			FString PaletteName = T.PaletteOrder[0];
			for (int32 p = 0; p < T.PaletteOrder.Num() && p < 3; ++p) { if (PR < PW[p]) { PaletteName = T.PaletteOrder[p]; break; } PR -= PW[p]; }

			// --- species roll: occasional blossoms win over blades ---
			const FWeightedId* Picked = nullptr;
			if (T.Weights.Flowers.Num() > 0 && T.FlowerFrequency > 0.0f && R.FRand() < T.FlowerFrequency * Tier.FlowerScale)
			{
				Picked = PickWeighted(T.Weights.Flowers, R.FRand());
			}
			else if (const TArray<FWeightedId>* Sp = T.Weights.ByPalette.Find(PaletteName))
			{
				Picked = PickWeighted(*Sp, R.FRand());
			}
			if (!Picked) continue;
			int32 SpeciesIndex = INDEX_NONE;
			for (int32 s = 0; s < T.Species.Num(); ++s) if (T.Species[s].Id == Picked->Id) { SpeciesIndex = s; break; }
			if (SpeciesIndex == INDEX_NONE) continue;
			const FMeadowTuning::FSpecies& Sp = T.Species[SpeciesIndex];

			const float Yaw = R.FRand() * T.YawRange;
			const float HeightJit = 1.0f + T.HeightJitter * (R.FRand() * 2.0f - 1.0f);
			const float WidthJit = 1.0f + T.WidthJitter * (R.FRand() * 2.0f - 1.0f);
			const float Tilt = T.TiltDeg * (R.FRand() * 2.0f - 1.0f);
			const float TiltAz = R.FRand() * 2.0f * PI;
			const FRotator Rot(Tilt * FMath::Sin(TiltAz), Yaw, Tilt * FMath::Cos(TiltAz));
			const FVector Scale(WidthJit * Sp.Scale, WidthJit * Sp.Scale, HeightJit * Sp.Scale);
			const FTransform Xf(Rot.Quaternion(), FVector(PX, PY, T.GroundZ), Scale);

			const FString PaletteKey = Sp.bBlade ? PaletteName : FString(TEXT("fixed"));
			const FString GroupKey = Sp.Id + TEXT("|") + PaletteKey;
			int32* GI = GroupLookup.Find(GroupKey);
			if (!GI)
			{
				FGroup G; G.SpeciesIndex = SpeciesIndex; G.Palette = PaletteKey;
				GI = &GroupLookup.Add(GroupKey, Groups.Add(MoveTemp(G)));
			}
			Groups[*GI].Xforms.Add(Xf);
		}
	}

	// --- tiny reed accent on the lake bank (same determinism; not part of the shop-lawn mask/ellipse) ---
	ReedAccentCount = 0;
	if (T.bReedAccent)
	{
		FRandomStream RR(static_cast<int32>((static_cast<uint32>(T.Seed) * 2654435761u + 0x9e3779b9u) & 0x7fffffffu));
		TArray<FVector2D> ReedPts;
		float ReedTotal = 0.0f; for (const FWeightedId& E : T.ReedWeights) ReedTotal += E.Weight;
		for (const FMeadowTuning::FReedZone& Z : T.ReedZones)
		{
			int32 Placed = 0, Attempts = 0;
			while (Placed < Z.Count && Attempts < Z.Count * 160)
			{
				++Attempts;
				const float Ang = RR.FRand() * 2.0f * PI;
				const float Rad = Z.Radius * FMath::Sqrt(RR.FRand());
				const float PX = Z.X + FMath::Cos(Ang) * Rad, PY = Z.Y + FMath::Sin(Ang) * Rad;
				if (!IsOpenGround(PX, PY) || IsBlocked(PX, PY)) continue;
				bool bTooClose = false;
				for (const FVector2D& Q : ReedPts) { if (FVector2D::DistSquared(Q, FVector2D(PX, PY)) < T.ReedSpacing * T.ReedSpacing) { bTooClose = true; break; } }
				if (bTooClose) continue;
				float Roll = RR.FRand() * ReedTotal;
				const FWeightedId* Picked = &T.ReedWeights.Last();
				for (const FWeightedId& E : T.ReedWeights) { if (Roll < E.Weight) { Picked = &E; break; } Roll -= E.Weight; }
				int32 SpeciesIndex = INDEX_NONE;
				for (int32 s = 0; s < T.Species.Num(); ++s) if (T.Species[s].Id == Picked->Id) { SpeciesIndex = s; break; }
				if (SpeciesIndex == INDEX_NONE) continue;
				const FMeadowTuning::FSpecies& Sp = T.Species[SpeciesIndex];
				const float Yaw = RR.FRand() * 360.0f;
				const float HeightJit = 1.0f + T.HeightJitter * 0.7f * (RR.FRand() * 2.0f - 1.0f);
				const float WidthJit = 1.0f + T.WidthJitter * 0.7f * (RR.FRand() * 2.0f - 1.0f);
				const FRotator Rot(0.0f, Yaw, 0.0f);
				const FVector Scale(WidthJit * Sp.Scale, WidthJit * Sp.Scale, HeightJit * Sp.Scale);
				const FTransform Xf(Rot.Quaternion(), FVector(PX, PY, T.GroundZ), Scale);
				const FString GroupKey = Sp.Id + TEXT("|fixed");
				int32* GI = GroupLookup.Find(GroupKey);
				if (!GI)
				{
					FGroup G; G.SpeciesIndex = SpeciesIndex; G.Palette = TEXT("fixed");
					GI = &GroupLookup.Add(GroupKey, Groups.Add(MoveTemp(G)));
				}
				Groups[*GI].Xforms.Add(Xf);
				ReedPts.Add(FVector2D(PX, PY));
				++Placed;
				++ReedAccentCount;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=REED_ACCENT placed=%d zones=%d"), ReedAccentCount, T.ReedZones.Num());
	}

	int32 NumComps = 0;
	for (FGroup& G : Groups)
	{
		const FMeadowTuning::FSpecies& Sp = T.Species[G.SpeciesIndex];
		UHierarchicalInstancedStaticMeshComponent* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
		if (!Comp) continue;
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetupAttachment(SceneRoot);
		Comp->SetStaticMesh(Sp.Mesh.Get());
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCastShadow(T.bCastShadows);
		Comp->bReceivesDecals = false;
		Comp->SetCullDistances(T.CullStart, T.CullEnd);
		Comp->RegisterComponent();
		const TArray<int32> AddedIndices = Comp->AddInstances(G.Xforms, true, false, false);
		const int32 Added = AddedIndices.Num();
		if (Added <= 0) { Comp->DestroyComponent(); continue; }

		// --- material slots: blades use the palette MI, flowers/reeds use their per-slot MI table ---
		const int32 Slots = FMath::Min(Sp.SlotCount, 8);
		for (int32 s = 0; s < Slots; ++s)
		{
			FString MIName; FString ColorKey;
			if (Sp.bBlade)
			{
				if (const FString* N = T.PaletteMI.Find(G.Palette)) { MIName = *N; ColorKey = G.Palette; }
			}
			else if (Sp.MaterialNames.IsValidIndex(s) && Sp.ColorKeys.IsValidIndex(s))
			{
				MIName = Sp.MaterialNames[s]; ColorKey = Sp.ColorKeys[s];
			}
			if (MIName.IsEmpty() || ColorKey.IsEmpty()) continue;
			UMaterialInstanceDynamic* Mid = MakeMid(MIName, ColorKey, s);
			if (!Mid) continue;
			MeadowMids.Add(Mid);
			MeadowMidColorKeys.Add(ColorKey);
			Comp->SetMaterial(s, Mid);
		}
		MeadowComponents.Add(Comp);
		InstanceCount += Added;
		TriangleCount += Added * FMath::Max(Sp.Mesh->GetNumTriangles(0), 0);
		++NumComps;
	}
	ApplyWindParameters();
	ApplyColorParameters();
	CreateTintPatches(FreePoints);
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=SCATTER tier=%s spacingCm=%.1f freePoints=%d groups=%d components=%d instances=%d triangles=%d mids=%d"), *Tier.Name, Tier.SpacingCm, FreePoints.Num(), Groups.Num(), NumComps, InstanceCount, TriangleCount, MeadowMids.Num());
}

// ---------------------------------------------------------------------------------------------------------------------
// Soft ground-colour patches: a few translucent unlit radial-gradient planes 3.5 mm above the untouched ground tiles.
// They only sit where the whole patch footprint is open lawn; grass blades remain opaque and are depth-correct.
// ---------------------------------------------------------------------------------------------------------------------
void ATownMeadowLayer::CreateTintPatches(const TArray<FVector2D>& FreePoints)
{
	const FMeadowTuning& T = *Impl;
	Impl->TintPatches.Reset();
	if (!T.bTint || T.TintPatchCount <= 0 || FreePoints.Num() == 0 || !T.PlaneMesh.IsValid()) return;

	FRandomStream R(static_cast<int32>((static_cast<uint32>(T.Seed) ^ 0x51ed270bu) & 0x7fffffffu));
	const TArray<FWeightedId>& KindWeights = T.TintWeights;
	if (KindWeights.Num() == 0) return;
	const int32 MaxAttempts = T.TintPatchCount * 60;
	int32 Attempts = 0;
	while (Impl->TintPatches.Num() < T.TintPatchCount && Attempts < MaxAttempts)
	{
		++Attempts;
		const FVector2D C = FreePoints[R.RandRange(0, FreePoints.Num() - 1)];
		const float Radius = R.FRandRange(T.TintMinR, T.TintMaxR);
		// The opaque core of the radial gradient is ~0.6 R; require that core (plus centre) to be open lawn. The soft fringe
		// fades to zero alpha, so it may brush a path rim without painting over the road.
		bool bSupported = IsOpenGround(static_cast<float>(C.X), static_cast<float>(C.Y)) && !IsBlocked(static_cast<float>(C.X), static_cast<float>(C.Y));
		for (int32 k = 0; k < 8 && bSupported; ++k)
		{
			const float A = (k / 8.0f) * 2.0f * PI;
			const float SX = C.X + FMath::Cos(A) * Radius * 0.62f;
			const float SY = C.Y + FMath::Sin(A) * Radius * 0.62f;
			const float EX = (SX - T.RegionCX) / T.RegionRX, EY = (SY - T.RegionCY) / T.RegionRY;
			if (EX * EX + EY * EY > 0.99f || !IsOpenGround(SX, SY) || IsBlocked(SX, SY)) bSupported = false;
		}
		if (!bSupported) continue;
		for (const FMeadowTuning::FTintPatch& P : Impl->TintPatches)
		{
			const float MinDist = (P.Radius + Radius) * 0.52f;
			const float DX = P.X - C.X, DY = P.Y - C.Y;
			if (DX * DX + DY * DY < MinDist * MinDist) { bSupported = false; break; }
		}
		if (!bSupported) continue;
		FMeadowTuning::FTintPatch P;
		P.X = static_cast<float>(C.X); P.Y = static_cast<float>(C.Y); P.Radius = Radius;
		P.Opacity = R.FRandRange(T.TintMinOpacity, T.TintMaxOpacity);
		const FWeightedId* K = nullptr;
		{
			float Total = 0.0f; for (const FWeightedId& E : KindWeights) Total += E.Weight;
			float Roll = R.FRand() * Total;
			for (const FWeightedId& E : KindWeights) { if (Roll < E.Weight) { K = &E; break; } Roll -= E.Weight; }
		}
		if (!K) continue;
		P.Kind = K->Id;
		Impl->TintPatches.Add(P);
	}

	for (const FMeadowTuning::FTintPatch& P : Impl->TintPatches)
	{
		const FString* MIName = T.TintMI.Find(P.Kind);
		const FLinearColor* Col = T.TintColors.Find(P.Kind);
		if (!MIName || !Col) continue;
		const FString Path = FString::Printf(TEXT("%s%s.%s"), GMeadowMaterialDir, **MIName, **MIName);
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, *Path);
		if (!Base) { UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=TINT_MI_MISSING mi=%s"), **MIName); continue; }
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
		if (!Comp) continue;
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetupAttachment(SceneRoot);
		Comp->SetStaticMesh(T.PlaneMesh.Get());
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCastShadow(false);
		Comp->bReceivesDecals = false;
		Comp->RegisterComponent();
		Comp->SetWorldLocation(FVector(P.X, P.Y, T.GroundZ + 0.35f));
		Comp->SetWorldRotation(FRotator(0.0f, 0.0f, 0.0f));
		Comp->SetWorldScale3D(FVector(2.0f * P.Radius / 100.0f, 2.0f * P.Radius / 100.0f, 1.0f));
		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
		if (!Mid) { Comp->DestroyComponent(); continue; }
		Mid->SetVectorParameterValue(TEXT("Color"), FLinearColor(Col->R, Col->G, Col->B, 1.0f));
		Mid->SetScalarParameterValue(TEXT("Opacity"), P.Opacity);
		Mid->SetScalarParameterValue(TEXT("FalloffPower"), T.TintFalloff);
		Mid->SetScalarParameterValue(TEXT("Brightness"), 1.0f);
		Comp->SetMaterial(0, Mid);
		TintMids.Add(Mid);
		TintComponents.Add(Comp);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Dev controls
// ---------------------------------------------------------------------------------------------------------------------
void ATownMeadowLayer::SetWindStrength(float Value)
{
	CVarMeadowWindStrength.AsVariable()->Set(FMath::Max(0.0f, Value), IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	SyncFromConsoleVariables();
}
void ATownMeadowLayer::SetWindSpeed(float Value)
{
	CVarMeadowWindSpeed.AsVariable()->Set(FMath::Max(0.0f, Value), IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	SyncFromConsoleVariables();
}
void ATownMeadowLayer::SetWindDirectionDeg(float Value)
{
	CVarMeadowWindDir.AsVariable()->Set(Value, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	SyncFromConsoleVariables();
}
void ATownMeadowLayer::SetBrightness(float Value)
{
	CVarMeadowBrightness.AsVariable()->Set(FMath::Max(0.0f, Value), IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	SyncFromConsoleVariables();
}
bool ATownMeadowLayer::SetDensityTier(const FString& TierName)
{
	if (!Impl) return false;
	const int32 Idx = Impl->Tiers.IndexOfByPredicate([&TierName](const FMeadowTuning::FTier& T) { return T.Name.Equals(TierName, ESearchCase::IgnoreCase); });
	if (Idx == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=UNKNOWN_TIER tier=%s"), *TierName); return false; }
	CVarMeadowDensity.AsVariable()->Set(Idx, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	SyncFromConsoleVariables();
	return true;
}
bool ATownMeadowLayer::SetPalettePreset(const FString& PresetName)
{
	if (!Impl) return false;
	const int32 Idx = Impl->Presets.IndexOfByPredicate([&PresetName](const FMeadowTuning::FPreset& P) { return P.Name.Equals(PresetName, ESearchCase::IgnoreCase); });
	if (Idx == INDEX_NONE) { UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=UNKNOWN_PRESET preset=%s"), *PresetName); return false; }
	CVarMeadowPalette.AsVariable()->Set(Idx, IConsoleVariable::FSetContext(ECVF_SetByConsole, NAME_None));
	SyncFromConsoleVariables();
	return true;
}

FString ATownMeadowLayer::GetSummary() const
{
	if (!Impl) return TEXT("meadow=empty");
	const float WS = CVarMeadowWindStrength.GetValueOnGameThread();
	const float WSpd = CVarMeadowWindSpeed.GetValueOnGameThread();
	const float WDir = CVarMeadowWindDir.GetValueOnGameThread();
	const float Bright = CVarMeadowBrightness.GetValueOnGameThread();
	return FString::Printf(TEXT("enabled=%d instances=%d components=%d triangles=%d tintPatches=%d reedAccent=%d tier=%s preset=%s spacingCm=%.1f windStrength=%.2f windSpeed=%.2f windDirDeg=%.1f brightness=%.2f cull=%d..%d"),
		bMeadowEnabled ? 1 : 0, InstanceCount, MeadowComponents.Num(), TriangleCount, TintComponents.Num(), ReedAccentCount, *ActiveTier, *ActivePreset,
		Impl->Tiers.Num() ? Impl->Tiers[FMath::Clamp(Impl->AppliedDensityIndex, 0, Impl->Tiers.Num() - 1)].SpacingCm : 0.0f,
		WS, WSpd, WDir, Bright, Impl->CullStart, Impl->CullEnd);
}

void ATownMeadowLayer::LogState(const TCHAR* Event) const
{
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=%s %s"), Event, *GetSummary());
}

// ---------------------------------------------------------------------------------------------------------------------
// Channel audit: what actually landed in the imported UE vertex buffers (UV0 / COLOR_0).
// ---------------------------------------------------------------------------------------------------------------------
void ATownMeadowLayer::AuditImportedChannels() const
{
	if (!Impl) return;
	for (const FMeadowTuning::FSpecies& Sp : Impl->Species)
	{
		UStaticMesh* Mesh = Sp.Mesh.Get();
		if (!Mesh) continue;
#if WITH_EDITOR
		const FStaticMeshRenderData* RD = Mesh->GetRenderData();
		if (!RD || RD->LODResources.Num() == 0)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=CHANNEL_AUDIT id=%s noRenderData"), *Sp.Id);
			continue;
		}
		const FStaticMeshLODResources& LOD = RD->LODResources[0];
		const FStaticMeshVertexBuffer& VB = LOD.VertexBuffers.StaticMeshVertexBuffer;
		const FColorVertexBuffer& CB = LOD.VertexBuffers.ColorVertexBuffer;
		const uint32 NumVerts = VB.GetNumVertices();
		const uint32 NumColor = CB.GetNumVertices();
		float UMin = 1e9f, UMax = -1e9f, VMin = 1e9f, VMax = -1e9f;
		float RMin = 1e9f, RMax = -1e9f, GMin = 1e9f, GMax = -1e9f, BMin = 1e9f, BMax = -1e9f, AMin = 1e9f, AMax = -1e9f;
		float Mismatch = 0.0f, ZeroWeight = 0.0f;
		const uint32 Step = FMath::Max(1u, NumVerts / 20000u);
		uint32 Sampled = 0;
		for (uint32 i = 0; i < NumVerts && i < NumColor; i += Step)
		{
			const FVector2f UV = VB.GetVertexUV(i, 0);
			const FColor C = CB.VertexColor(i);
			UMin = FMath::Min(UMin, UV.X); UMax = FMath::Max(UMax, UV.X);
			VMin = FMath::Min(VMin, UV.Y); VMax = FMath::Max(VMax, UV.Y);
			const float R = C.R / 255.0f, G = C.G / 255.0f, B = C.B / 255.0f, A = C.A / 255.0f;
			RMin = FMath::Min(RMin, R); RMax = FMath::Max(RMax, R);
			GMin = FMath::Min(GMin, G); GMax = FMath::Max(GMax, G);
			BMin = FMath::Min(BMin, B); BMax = FMath::Max(BMax, B);
			AMin = FMath::Min(AMin, A); AMax = FMath::Max(AMax, A);
			Mismatch = FMath::Max(Mismatch, FMath::Abs(UV.Y + G - 1.0f));
			if (G <= 0.002f) ZeroWeight += 1.0f;
			++Sampled;
		}
		UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Client] event=CHANNEL_AUDIT id=%s verts=%u colorVerts=%u tris=%d uvChannels=%d sampled=%u uv0u=[%.4f,%.4f] uv0v=[%.4f,%.4f] colorR=[%.3f,%.3f] colorG=[%.3f,%.3f] colorB=[%.3f,%.3f] colorA=[%.3f,%.3f] maxAbs(uvV+colorG-1)=%.4f zeroWindSamples=%.1f%%"),
			*Sp.Id, NumVerts, NumColor, Mesh->GetNumTriangles(0), VB.GetNumTexCoords(), Sampled,
			UMin, UMax, VMin, VMax, RMin, RMax, GMin, GMax, BMin, BMax, AMin, AMax, Mismatch, Sampled > 0 ? 100.0f * ZeroWeight / Sampled : 0.0f);
#else
		UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Client] event=CHANNEL_AUDIT id=%s skipped (non-editor build has no CPU mesh buffers)"), *Sp.Id);
#endif
	}
}


// =====================================================================================================================
// P12 Art Studio - client-local PCG-style art tuning debug overlay (only created with -TownArtStudio).
// In-memory overrides only: nothing here writes GrassTuning.json, the map, gameplay, the server or any replicated state.
// =====================================================================================================================
namespace
{
	int32 StudioSpeciesGroup(const FString& Id)
	{
		if (Id.StartsWith(TEXT("Short"))) return 0; // short blades
		if (Id.StartsWith(TEXT("Lush"))) return 1;  // lush blades
		if (Id.StartsWith(TEXT("Dry"))) return 2;   // dry straw blades
		return -1;
	}
}

float ATownMeadowLayer::GetWindStrength() const { return CVarMeadowWindStrength.GetValueOnGameThread(); }
float ATownMeadowLayer::GetWindSpeed() const { return CVarMeadowWindSpeed.GetValueOnGameThread(); }
float ATownMeadowLayer::GetWindDirectionDeg() const { return CVarMeadowWindDir.GetValueOnGameThread(); }
float ATownMeadowLayer::GetBrightness() const { return CVarMeadowBrightness.GetValueOnGameThread(); }

void ATownMeadowLayer::MarkStudioRebuild()
{
	bStudioDirty = true;
	StudioDirtyAt = FPlatformTime::Seconds();
}

void ATownMeadowLayer::CreateStudio()
{
	if (StudioPanel.IsValid()) return;
	if (!GEngine || !GEngine->GameViewport)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Meadow][Studio] event=NO_VIEWPORT -TownArtStudio overlay not created"));
		return;
	}
	StudioPanel = SNew(STownMeadowStudioPanel).Layer(TWeakObjectPtr<ATownMeadowLayer>(this));
	GEngine->GameViewport->AddViewportWidgetContent(StudioPanel.ToSharedRef(), 90);
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Studio] event=STUDIO_OPEN flag=-TownArtStudio panel=left F8=toggle client-only=1"));
}

void ATownMeadowLayer::ToggleStudioPanel()
{
	if (!StudioPanel.IsValid()) return;
	const bool bVisible = StudioPanel->GetVisibility() != EVisibility::Collapsed;
	StudioPanel->SetVisibility(bVisible ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
	if (bVisible) StudioBrushMode = 0; // never leave a hidden brush active
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Studio] event=STUDIO_TOGGLE visible=%d"), bVisible ? 0 : 1);
}

void ATownMeadowLayer::StudioTick(float DeltaSeconds)
{
	if (!bStudioRequested || !bMeadowEnabled || !Impl || !Impl->bParsed) return;
	// Brush: hold left mouse button over the 3D world (right of the fixed 372 px panel) to paint radius cells.
	if (StudioBrushMode != 0 && GetWorld())
	{
		if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			float MX = 0.0f, MY = 0.0f;
			if (PC->IsLocalController() && PC->GetMousePosition(MX, MY) && MX > 392.0f && PC->IsInputKeyDown(EKeys::LeftMouseButton))
			{
				FVector Origin, Dir;
				if (PC->DeprojectScreenPositionToWorld(MX, MY, Origin, Dir) && Dir.Z < -0.001f)
				{
					const float T = (Impl->GroundZ - Origin.Z) / Dir.Z;
					if (T > 0.0f)
					{
						const FVector Hit = Origin + Dir * T;
						StudioPaintWorld(static_cast<float>(Hit.X), static_cast<float>(Hit.Y), StudioBrushRadiusCm, StudioBrushMode == 1);
					}
				}
			}
		}
	}
	if (bStudioDirty)
	{
		const double Now = FPlatformTime::Seconds();
		if (Now - StudioDirtyAt >= 0.07)
		{
			bStudioDirty = false;
			RebuildInstances();
			LogState(TEXT("STUDIO_REBUILT"));
		}
	}
}

bool ATownMeadowLayer::StudioPaintAt(float X, float Y, float RadiusCm, uint8 Mode)
{
	if (!Impl || !Impl->bParsed || !Impl->StudioBrush.IsValidIndex(0)) return false;
	if (Mode != 1 && Mode != 2) return false;
	const int32 CR = FMath::CeilToInt(FMath::Max(RadiusCm, 1.0f) / Impl->MaskCell);
	const int32 CX = FMath::FloorToInt((X - Impl->MaskOriginX) / Impl->MaskCell);
	const int32 CY = FMath::FloorToInt((Y - Impl->MaskOriginY) / Impl->MaskCell);
	bool bChanged = false;
	for (int32 DY = -CR; DY <= CR; ++DY)
	{
		for (int32 DX = -CR; DX <= CR; ++DX)
		{
			const float EX = static_cast<float>(DX) * Impl->MaskCell, EY = static_cast<float>(DY) * Impl->MaskCell;
			if (EX * EX + EY * EY > RadiusCm * RadiusCm) continue;
			const int32 IX = CX + DX, IY = CY + DY;
			if (IX < 0 || IY < 0 || IX >= Impl->MaskCols || IY >= Impl->MaskRows) continue;
			const int32 Idx = IY * Impl->MaskCols + IX;
			// Only raw green ground is paintable: water, dirt roads, hex rims (255) are never turned into lawn.
			if (!Impl->Clearance.IsValidIndex(Idx) || Impl->Clearance[Idx] == 255) continue;
			if (Impl->StudioBrush[Idx] != Mode) { Impl->StudioBrush[Idx] = Mode; bChanged = true; }
		}
	}
	return bChanged;
}

bool ATownMeadowLayer::StudioPaintWorld(float X, float Y, float RadiusCm, bool bAdd)
{
	if (!Impl || !Impl->bParsed) return false;
	const bool bChanged = StudioPaintAt(X, Y, FMath::Clamp(RadiusCm, 1.0f, 200.0f), bAdd ? 1 : 2);
	if (bChanged) MarkStudioRebuild();
	return bChanged;
}

float ATownMeadowLayer::StudioGetSpacingCm() const
{
	if (!Impl || !Impl->Tiers.IsValidIndex(Impl->AppliedDensityIndex)) return 17.0f;
	return Impl->Tiers[Impl->AppliedDensityIndex].SpacingCm;
}

void ATownMeadowLayer::StudioSetSpacingCm(float Value)
{
	if (!Impl || !Impl->bParsed || !Impl->Tiers.IsValidIndex(Impl->AppliedDensityIndex)) return;
	Impl->Tiers[Impl->AppliedDensityIndex].SpacingCm = FMath::Clamp(Value, 7.0f, 45.0f);
	MarkStudioRebuild();
}

float ATownMeadowLayer::StudioGetHeightJitter() const { return Impl ? Impl->HeightJitter : 0.0f; }
void ATownMeadowLayer::StudioSetHeightJitter(float Value)
{
	if (!Impl || !Impl->bParsed) return;
	Impl->HeightJitter = FMath::Clamp(Value, 0.0f, 0.6f);
	MarkStudioRebuild();
}

float ATownMeadowLayer::StudioGetWidthJitter() const { return Impl ? Impl->WidthJitter : 0.0f; }
void ATownMeadowLayer::StudioSetWidthJitter(float Value)
{
	if (!Impl || !Impl->bParsed) return;
	Impl->WidthJitter = FMath::Clamp(Value, 0.0f, 0.5f);
	MarkStudioRebuild();
}

float ATownMeadowLayer::StudioGetFlowerFrequency() const { return Impl ? Impl->FlowerFrequency : 0.0f; }
void ATownMeadowLayer::StudioSetFlowerFrequency(float Value)
{
	if (!Impl || !Impl->bParsed) return;
	Impl->FlowerFrequency = FMath::Clamp(Value, 0.0f, 0.5f);
	MarkStudioRebuild();
}

void ATownMeadowLayer::StudioSetSetbackCm(float Value)
{
	StudioSetbackCm = FMath::Clamp(Value, 0.0f, 80.0f);
	MarkStudioRebuild();
}

float ATownMeadowLayer::StudioGetPaletteMix(const FString& Palette) const
{
	if (!Impl) return 0.0f;
	const float* V = Impl->PaletteMix.Find(Palette);
	return V ? *V : 0.0f;
}

void ATownMeadowLayer::StudioSetPaletteMix(const FString& Palette, float Value)
{
	if (!Impl || !Impl->bParsed) return;
	Impl->PaletteMix.FindOrAdd(Palette) = FMath::Clamp(Value, 0.0f, 1.5f);
	MarkStudioRebuild();
}

void ATownMeadowLayer::StudioSelectPalette(int32 Index)
{
	if (!Impl || !Impl->bParsed) return;
	StudioSelectedPalette = FMath::Clamp(Index, 0, FMath::Max(Impl->PaletteOrder.Num() - 1, 0));
}

float ATownMeadowLayer::StudioGetGroupWeight(int32 PaletteIndex, int32 Group) const
{
	if (!Impl || !Impl->PaletteOrder.IsValidIndex(PaletteIndex)) return 0.0f;
	const TArray<FWeightedId>* List = Impl->Weights.ByPalette.Find(Impl->PaletteOrder[PaletteIndex]);
	if (!List) return 0.0f;
	float Sum = 0.0f;
	for (const FWeightedId& E : *List) if (StudioSpeciesGroup(E.Id) == Group) Sum += E.Weight;
	return Sum;
}

void ATownMeadowLayer::StudioSetGroupWeight(int32 PaletteIndex, int32 Group, float TargetWeight)
{
	if (!Impl || !Impl->bParsed || !Impl->PaletteOrder.IsValidIndex(PaletteIndex)) return;
	TArray<FWeightedId>* List = Impl->Weights.ByPalette.Find(Impl->PaletteOrder[PaletteIndex]);
	if (!List) return;
	const float Target = FMath::Clamp(TargetWeight, 0.0f, 2.5f);
	float Sum = 0.0f;
	TArray<FWeightedId*> Members;
	for (FWeightedId& E : *List) if (StudioSpeciesGroup(E.Id) == Group) { Sum += E.Weight; Members.Add(&E); }
	if (Members.Num() == 0) return;
	if (Sum > 1e-4f)
	{
		const float Factor = Target / Sum;
		for (FWeightedId* E : Members) E->Weight *= Factor;
	}
	else
	{
		// was zero: restore the group with equal species shares so the slider can bring it back
		for (FWeightedId* E : Members) E->Weight = Target / Members.Num();
	}
	MarkStudioRebuild();
}

void ATownMeadowLayer::StudioSetBrushMode(int32 Mode) { StudioBrushMode = FMath::Clamp(Mode, 0, 2); }
void ATownMeadowLayer::StudioSetBrushRadius(float Cm) { StudioBrushRadiusCm = FMath::Clamp(Cm, 5.0f, 120.0f); }

int32 ATownMeadowLayer::StudioGetBrushCellCount() const
{
	if (!Impl) return 0;
	int32 Count = 0;
	for (uint8 B : Impl->StudioBrush) if (B != 0) ++Count;
	return Count;
}

void ATownMeadowLayer::StudioClearBrush()
{
	if (!Impl) return;
	Impl->StudioBrush.Init(0, Impl->StudioBrush.Num());
	StudioMessage = TEXT("已清空笔触");
	MarkStudioRebuild();
}

void ATownMeadowLayer::StudioResetDefaults()
{
	if (!bMeadowEnabled) return;
	DestroyInstanceComponents();
	delete Impl;
	Impl = new FImpl();
	StudioBrushMode = 0;
	StudioSelectedPalette = 0;
	bStudioDirty = false;
	StudioSetbackCm = 10.0f;
	StudioMessage = TEXT("已还原 JSON 默认");
	LoadTuning();
	if (!Impl || !Impl->bParsed)
	{
		bMeadowEnabled = false;
		return;
	}
	ApplyTuningCVarDefaults();
	CollectObstacles();
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Studio] event=RESET_OBSTACLES rects=%d circles=%d"), Impl->Rects.Num(), Impl->Circles.Num());
	Impl->AppliedDensityIndex = -1;
	Impl->AppliedPresetIndex = -1;
	Impl->AppliedWindStrength = -999.0f;
	Impl->AppliedWindSpeed = -999.0f;
	Impl->AppliedWindDir = -9999.0f;
	Impl->AppliedBrightness = -999.0f;
	SyncFromConsoleVariables();
	LogState(TEXT("STUDIO_RESET"));
}

void ATownMeadowLayer::StudioExportPreset()
{
	if (!Impl || !Impl->bParsed) return;
	TSharedRef<FJsonObject> RootObj = MakeShared<FJsonObject>();
	RootObj->SetStringField(TEXT("schema"), TEXT("aitown.grass.studio-export.v1"));
	RootObj->SetStringField(TEXT("note"), TEXT("Art Studio session snapshot (in-memory debug overrides). Nothing was applied to GrassTuning.json. Merge the values you want into Content/AITown/Data/GrassTuning.json and restart."));
	RootObj->SetStringField(TEXT("exportedAt"), FDateTime::Now().ToString());
	RootObj->SetStringField(TEXT("densityTier"), ActiveTier);
	auto R3 = [](float V) { return FMath::RoundToDouble(static_cast<double>(V) * 1000.0) / 1000.0; };
	RootObj->SetNumberField(TEXT("tuftSpacingCm"), R3(StudioGetSpacingCm()));
	RootObj->SetNumberField(TEXT("heightJitter"), R3(StudioGetHeightJitter()));
	RootObj->SetNumberField(TEXT("widthJitter"), R3(StudioGetWidthJitter()));
	RootObj->SetNumberField(TEXT("flowerFrequency"), R3(StudioGetFlowerFrequency()));
	RootObj->SetNumberField(TEXT("setbackCm"), R3(StudioSetbackCm));
	TSharedRef<FJsonObject> PalMix = MakeShared<FJsonObject>();
	for (const FString& Pal : Impl->PaletteOrder) PalMix->SetNumberField(Pal, R3(StudioGetPaletteMix(Pal)));
	RootObj->SetObjectField(TEXT("paletteMix"), PalMix);
	TSharedRef<FJsonObject> Mix = MakeShared<FJsonObject>();
	for (const auto& KV : Impl->Weights.ByPalette)
	{
		TSharedRef<FJsonObject> Sub = MakeShared<FJsonObject>();
		for (const FWeightedId& E : KV.Value) Sub->SetNumberField(E.Id, R3(E.Weight));
		Mix->SetObjectField(KV.Key, Sub);
	}
	RootObj->SetObjectField(TEXT("mix"), Mix);
	TSharedRef<FJsonObject> WindObj = MakeShared<FJsonObject>();
	WindObj->SetNumberField(TEXT("strength"), R3(CVarMeadowWindStrength.GetValueOnGameThread()));
	WindObj->SetNumberField(TEXT("speed"), R3(CVarMeadowWindSpeed.GetValueOnGameThread()));
	WindObj->SetNumberField(TEXT("directionDeg"), R3(CVarMeadowWindDir.GetValueOnGameThread()));
	RootObj->SetObjectField(TEXT("wind"), WindObj);
	RootObj->SetNumberField(TEXT("brightness"), R3(CVarMeadowBrightness.GetValueOnGameThread()));
	RootObj->SetNumberField(TEXT("palettePresetIndex"), static_cast<double>(CVarMeadowPalette.GetValueOnGameThread()));
	RootObj->SetStringField(TEXT("palettePreset"), ActivePreset);
	// Brush cells as [mask column, mask row] pairs for the 10 cm lawn mask (origin in groundMask of GrassTuning.json).
	TArray<TSharedPtr<FJsonValue>> AddArr, EraseArr;
	for (int32 Y = 0; Y < Impl->MaskRows; ++Y)
	{
		for (int32 X = 0; X < Impl->MaskCols; ++X)
		{
			const uint8 B = Impl->StudioBrush[Y * Impl->MaskCols + X];
			if (B == 0) continue;
			TArray<TSharedPtr<FJsonValue>> Pair;
			Pair.Add(MakeShared<FJsonValueNumber>(X));
			Pair.Add(MakeShared<FJsonValueNumber>(Y));
			(B == 1 ? AddArr : EraseArr).Add(MakeShared<FJsonValueArray>(Pair));
		}
	}
	TSharedRef<FJsonObject> BrushObj = MakeShared<FJsonObject>();
	BrushObj->SetArrayField(TEXT("addCells"), AddArr);
	BrushObj->SetArrayField(TEXT("eraseCells"), EraseArr);
	RootObj->SetObjectField(TEXT("brush"), BrushObj);

	FString Out;
	const TSharedRef<TJsonWriter<TCHAR>> Writer = TJsonWriterFactory<TCHAR>::Create(&Out);
	if (!FJsonSerializer::Serialize(RootObj, Writer))
	{
		StudioMessage = TEXT("导出失败：JSON 序列化错误");
		return;
	}
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ArtStudio")));
	FPlatformFileManager::Get().GetPlatformFile().CreateDirectoryTree(*Dir);
	const FString Path = FPaths::Combine(Dir, TEXT("grass-studio-export.json"));
	const bool bSaved = FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	StudioMessage = bSaved ? FString(TEXT("已导出 Saved/ArtStudio/grass-studio-export.json")) : FString(TEXT("导出失败：无法写入 Saved/ArtStudio/"));
	UE_LOG(LogTemp, Display, TEXT("[Town][Meadow][Studio] event=STUDIO_EXPORT ok=%d path=%s"), bSaved ? 1 : 0, *Path);
}

FString ATownMeadowLayer::GetStudioStatusText() const
{
	if (!Impl || !Impl->bParsed) return TEXT("草甸层未加载");
	return FString::Printf(TEXT("实例 %d · 组件 %d · 三角 %d · 色片 %d · 芦苇 %d · 笔触格 %d%s%s"),
		InstanceCount, MeadowComponents.Num(), TriangleCount, TintComponents.Num(), ReedAccentCount, StudioGetBrushCellCount(),
		StudioMessage.IsEmpty() ? TEXT("") : TEXT(" · "), *StudioMessage);
}
