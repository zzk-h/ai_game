#include "TownTileRework.h"

#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "TownMeadowLayer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

// ---- Slice definition: small contiguous foreground region used for the first visible UE sample.
// These are the only original actors this layer ever touches (render visibility only). All other tiles are left alone.
// FULL MAP (2026-12-27, 主理人确认全图更换): all 169 ground tiles. FarmPlot overlays (grain) stay original for now.

// Triangle counts of the converted game-ready GLBs (from convert_tiles_game_ready.py report). Used only for logging.
namespace
{
	enum class ETileReworkKind : uint8 { None, Grass, RoadA, RoadB, RoadE, RoadF, RoadH, RoadM, RoadK, Water };

	struct FKindInfo { ETileReworkKind Kind; const TCHAR* Label; const TCHAR* AssetPath; int32 Tris; };

	const FKindInfo GTileKinds[] = {
		{ ETileReworkKind::Grass, TEXT("grass"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_Grass/StaticMeshes/SM_TileRework_Grass.SM_TileRework_Grass"), 11478 },
		{ ETileReworkKind::RoadA, TEXT("roadA"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadA/StaticMeshes/SM_TileRework_RoadA.SM_TileRework_RoadA"), 5852 },
		{ ETileReworkKind::RoadB, TEXT("roadB"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadB/StaticMeshes/SM_TileRework_RoadB.SM_TileRework_RoadB"), 6024 },
		{ ETileReworkKind::RoadE, TEXT("roadE"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadE/StaticMeshes/SM_TileRework_RoadE.SM_TileRework_RoadE"), 6132 },
		{ ETileReworkKind::RoadF, TEXT("roadF"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadF/StaticMeshes/SM_TileRework_RoadF.SM_TileRework_RoadF"), 6032 },
		{ ETileReworkKind::RoadH, TEXT("roadH"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadH/StaticMeshes/SM_TileRework_RoadH.SM_TileRework_RoadH"), 6140 },
		{ ETileReworkKind::RoadM, TEXT("roadM"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadM/StaticMeshes/SM_TileRework_RoadM.SM_TileRework_RoadM"), 6062 },
		{ ETileReworkKind::RoadK, TEXT("roadK"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_RoadK/StaticMeshes/SM_TileRework_RoadK.SM_TileRework_RoadK"), 9956 },
		{ ETileReworkKind::Water, TEXT("water"), TEXT("/Game/AITown/Art/Created/Tiles/Rework/SM_TileRework_Water/StaticMeshes/SM_TileRework_Water.SM_TileRework_Water"), 4454 },
	};

	const FKindInfo* KindInfo(ETileReworkKind K)
	{
		for (const FKindInfo& I : GTileKinds) if (I.Kind == K) return &I;
		return nullptr;
	}

	ETileReworkKind ClassifyActor(const FString& Label)
	{
		if (!Label.StartsWith(TEXT("Base_Grass_")) && !Label.StartsWith(TEXT("Road_hex_road_")) && !Label.StartsWith(TEXT("CenterFoundation_hex_road_K")) && !Label.StartsWith(TEXT("Pond_")))
		{
			return ETileReworkKind::None;
		}
		if (Label.StartsWith(TEXT("Base_Grass_"))) return ETileReworkKind::Grass;
		if (Label.StartsWith(TEXT("CenterFoundation_hex_road_K"))) return ETileReworkKind::RoadK;
		if (Label.StartsWith(TEXT("Pond_"))) return ETileReworkKind::Water;
		if (Label.StartsWith(TEXT("Road_hex_road_A_"))) return ETileReworkKind::RoadA;
		if (Label.StartsWith(TEXT("Road_hex_road_B_"))) return ETileReworkKind::RoadB;
		if (Label.StartsWith(TEXT("Road_hex_road_E_"))) return ETileReworkKind::RoadE;
		if (Label.StartsWith(TEXT("Road_hex_road_F_"))) return ETileReworkKind::RoadF;
		if (Label.StartsWith(TEXT("Road_hex_road_H_"))) return ETileReworkKind::RoadH;
		if (Label.StartsWith(TEXT("Road_hex_road_M_"))) return ETileReworkKind::RoadM;
		// Any road variant not converted for this slice stays untouched (visible) so the slice never leaves a hole.
		return ETileReworkKind::None;
	}
}

struct ATownTileReworkLayer::FImpl
{
	bool bDisabledByCommandLine = false;
	bool bEnabled = false;
	int32 Spawned = 0;
	int32 VisualTris = 0;
	int32 Counts[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	int32 TotalGround = 0;
	TArray<TWeakObjectPtr<AActor>> HiddenOriginals;
	TArray<TWeakObjectPtr<AActor>> ReviewHidden; // -TownTilesOnly: client-local review mode hides non-ground actors (rendering only)
	TArray<TWeakObjectPtr<AActor>> SpawnedActors;
	TArray<TObjectPtr<UStaticMesh>> LoadedMeshes;
	double ElapsedMs = 0.0;
};

ATownTileReworkLayer::ATownTileReworkLayer()
{
	PrimaryActorTick.bCanEverTick = false;
	Impl = new FImpl();
}

void ATownTileReworkLayer::BeginPlay()
{
	Super::BeginPlay();
	const double T0 = FPlatformTime::Seconds();
	UWorld* World = GetWorld();
	if (!World) return;
	Impl->bDisabledByCommandLine = FParse::Param(FCommandLine::Get(), TEXT("TownTileReworkOff"));
	if (World->GetNetMode() == NM_DedicatedServer || Impl->bDisabledByCommandLine)
	{
		UE_LOG(LogTemp, Display, TEXT("TownTileRework event=%s enabled=0 sliceCount=0"), Impl->bDisabledByCommandLine ? TEXT("DISABLED_BY_FLAG") : TEXT("NOT_CLIENT"));
		return;
	}

	// Load the shared game-ready meshes once. Missing asset => keep original tile visible (no holes).
	TMap<ETileReworkKind, UStaticMesh*> Meshes;
	for (const FKindInfo& Info : GTileKinds)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Info.AssetPath);
		if (Mesh)
		{
			Meshes.Add(Info.Kind, Mesh);
			Impl->LoadedMeshes.Add(Mesh);
		}
		else
		{
			UE_LOG(LogTemp, Error, TEXT("TownTileRework event=MESH_MISSING kind=%s path=%s"), Info.Label, Info.AssetPath);
		}
	}
	if (Meshes.Num() == 0) return;

	// Collect + transform-copy. We only hide originals whose replacement spawned successfully.
	TArray<AStaticMeshActor*> Targets;
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		AStaticMeshActor* Actor = *It;
		if (!Actor || !Actor->GetStaticMeshComponent()) continue;
		const ETileReworkKind Kind = ClassifyActor(Actor->GetActorLabel());
		if (Kind != ETileReworkKind::None && Meshes.Contains(Kind)) Targets.Add(Actor);
	}
	// Stable order (does not matter for appearance; makes logs reproducible).
	Targets.Sort([](const AStaticMeshActor& A, const AStaticMeshActor& B) { return A.GetActorLabel() < B.GetActorLabel(); });

	for (AStaticMeshActor* Orig : Targets)
	{
		if (Orig->Tags.Contains(TEXT("TileReworkVisual"))) continue;
		const ETileReworkKind Kind = ClassifyActor(Orig->GetActorLabel());
		const FKindInfo* Info = KindInfo(Kind);
		UStaticMesh* Mesh = Meshes.FindRef(Kind);
		if (!Info || !Mesh) continue;
		const FTransform Xf = Orig->GetActorTransform();

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* Visual = World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (!Visual) continue;
		UStaticMeshComponent* Comp = Visual->GetStaticMeshComponent();
		if (!Comp) { World->DestroyActor(Visual); continue; }
		Comp->SetMobility(EComponentMobility::Movable);
		Visual->SetActorTransform(Xf, false, nullptr, ETeleportType::TeleportPhysics);
		Comp->SetStaticMesh(Mesh);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCastShadow(true);
		Comp->bCastDynamicShadow = true;
#if WITH_EDITOR
		Visual->SetActorLabel(FString::Printf(TEXT("TileRework_%s_Visual"), *Orig->GetActorLabel()));
#endif
		Visual->Tags.AddUnique(TEXT("TileReworkVisual"));
		// Only now hide the ORIGINAL: rendering only, never collision / navigation / actor removal / transform / map save.
		Orig->SetActorHiddenInGame(true);
		Impl->HiddenOriginals.Add(Orig);
		Impl->SpawnedActors.Add(Visual);
		Impl->Spawned++;
		Impl->VisualTris += Info->Tris;
		Impl->Counts[static_cast<int32>(Kind)]++;
	}
	Impl->bEnabled = Impl->Spawned > 0;
	// Local clean review modes: -TownTilesOnly (legacy tile-only switch), -TownTileInspect (playable clean view) and
	// -TownTileSurvey (orthographic whole-map capture) all start by hiding all non-ground map StaticMeshActors here.
	// This is rendering only: every original actor, its collision/navigation and all server state stay untouched.
	const bool bTilesOnly = FParse::Param(FCommandLine::Get(), TEXT("TownTilesOnly"));
	const bool bTileInspect = FParse::Param(FCommandLine::Get(), TEXT("TownTileInspect"));
	const bool bTileSurvey = FParse::Param(FCommandLine::Get(), TEXT("TownTileSurvey"));
	const bool bGroundOnly = bTilesOnly || bTileInspect || bTileSurvey;
	if (bGroundOnly)
	{
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			AStaticMeshActor* Actor = *It;
			if (!Actor || Actor->Tags.Contains(TEXT("TileReworkVisual")) || Actor->IsHidden()) continue;
			if (ClassifyActor(Actor->GetActorLabel()) != ETileReworkKind::None) continue; // ground originals already handled
			Actor->SetActorHiddenInGame(true); Impl->ReviewHidden.Add(Actor);
		}
		// Hide the decorative grass HISM + tint-patch layer on this client only (rendering only; its actor remains alive).
		for (TActorIterator<ATownMeadowLayer> It(World); It; ++It)
		{
			if (ATownMeadowLayer* Meadow = *It) { Meadow->SetActorHiddenInGame(true); Impl->ReviewHidden.Add(Meadow); }
		}
	}
	Impl->ElapsedMs = (FPlatformTime::Seconds() - T0) * 1000.0;
	UE_LOG(LogTemp, Display, TEXT("TownTileRework event=%s mode=FULL_MAP enabled=%d totalGround=169 hiddenOriginals=%d spawned=%d visualTris=%d meshAssets=%d grass=%d roadA=%d roadB=%d roadE=%d roadF=%d roadH=%d roadM=%d roadK=%d water=%d grainLeftRaw=1 tilesOnly=%d tileInspect=%d tileSurvey=%d reviewNonGroundHidden=%d setupMs=%.2f"),
		Impl->bEnabled ? TEXT("READY") : TEXT("EMPTY"), Impl->bEnabled ? 1 : 0, Impl->HiddenOriginals.Num(), Impl->Spawned, Impl->VisualTris, Impl->LoadedMeshes.Num(),
		Impl->Counts[(int32)ETileReworkKind::Grass], Impl->Counts[(int32)ETileReworkKind::RoadA], Impl->Counts[(int32)ETileReworkKind::RoadB], Impl->Counts[(int32)ETileReworkKind::RoadE], Impl->Counts[(int32)ETileReworkKind::RoadF], Impl->Counts[(int32)ETileReworkKind::RoadH],
		Impl->Counts[(int32)ETileReworkKind::RoadM], Impl->Counts[(int32)ETileReworkKind::RoadK], Impl->Counts[(int32)ETileReworkKind::Water], bTilesOnly ? 1 : 0, bTileInspect ? 1 : 0, bTileSurvey ? 1 : 0, Impl->ReviewHidden.Num(), Impl->ElapsedMs);
}

void ATownTileReworkLayer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (TWeakObjectPtr<AActor>& Weak : Impl->HiddenOriginals)
	{
		if (AActor* A = Weak.Get()) A->SetActorHiddenInGame(false); // restore render state for this client only
	}
	for (TWeakObjectPtr<AActor>& Weak : Impl->SpawnedActors)
	{
		if (AActor* A = Weak.Get()) A->Destroy();
	}
	for (TWeakObjectPtr<AActor>& Weak : Impl->ReviewHidden)
	{
		if (AActor* A = Weak.Get()) A->SetActorHiddenInGame(false);
	}
	Impl->HiddenOriginals.Reset(); Impl->ReviewHidden.Reset(); Impl->SpawnedActors.Reset(); Impl->LoadedMeshes.Reset(); Impl->bEnabled = false;
	Super::EndPlay(EndPlayReason);
}

ATownTileReworkLayer::~ATownTileReworkLayer()
{
	delete Impl; Impl = nullptr;
}

bool ATownTileReworkLayer::IsEnabled() const { return Impl && Impl->bEnabled; }
bool ATownTileReworkLayer::IsDisabledByCommandLine() const { return Impl && Impl->bDisabledByCommandLine; }
int32 ATownTileReworkLayer::GetSpawnedActorCount() const { return Impl ? Impl->Spawned : 0; }
int32 ATownTileReworkLayer::GetHiddenOriginalCount() const { return Impl ? Impl->HiddenOriginals.Num() : 0; }
int32 ATownTileReworkLayer::GetVisualTriangleCount() const { return Impl ? Impl->VisualTris : 0; }
FString ATownTileReworkLayer::GetSummary() const
{
	return Impl ? FString::Printf(TEXT("enabled=%d spawned=%d visualTris=%d setupMs=%.2f"), Impl->bEnabled ? 1 : 0, Impl->Spawned, Impl->VisualTris, Impl->ElapsedMs) : FString(TEXT("none"));
}
