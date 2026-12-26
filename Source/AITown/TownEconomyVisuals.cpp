#include "TownEconomyVisuals.h"
#include "TownEconomyRules.h"
#include "TownGameState.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	// Raw GLB deliverables imported by Tools/Unreal/import_created_art.py. Bounds were measured in UE:
	//   paddy  ~45..55 x 47..49 cm footprint, 38.8 cm (unripe) / 52.6 cm (ripe) tall, pivot on the ground.
	//   fish   44.4 x 21.0 x 25.9 cm, +X nose, waterline at local Z = -2.8 cm.
	const TCHAR* const RiceUnripePath = TEXT("/Game/AITown/Art/Created/Rice/SM_Rice_Unripe_Paddy/StaticMeshes/SM_Rice_Unripe_Paddy.SM_Rice_Unripe_Paddy");
	const TCHAR* const RiceMaturePath = TEXT("/Game/AITown/Art/Created/Rice/SM_Rice_Mature_Paddy/StaticMeshes/SM_Rice_Mature_Paddy.SM_Rice_Mature_Paddy");
	const TCHAR* const FishUnripePath = TEXT("/Game/AITown/Art/Created/Fishing/Fish_Normal_Unripe/StaticMeshes/SM_Fish_Normal_Unripe.SM_Fish_Normal_Unripe");
	const TCHAR* const FishRipePath = TEXT("/Game/AITown/Art/Created/Fishing/Fish_Normal_Ripe/StaticMeshes/SM_Fish_Normal_Ripe.SM_Fish_Normal_Ripe");

	/** The three authored plant stations inside one field cell (same offsets the placeholder bulbs used). */
	const FVector GPlantOffsets[3] = {FVector(72.0, 0.0, 0.0), FVector(-36.0, 62.0, 0.0), FVector(-36.0, -62.0, 0.0)};
	/** Fan the three paddies' asymmetric leaves in different directions; plots get a tiny extra variation. */
	const float GPaddyYaw[3] = {8.0f, 128.0f, 247.0f};
	constexpr float GPaddyScale = 1.0f;
	constexpr float GPaddyYoungScale = 0.86f;
	/**
	 * KayKit building_grain is a raised farm plate, not a flat ground tile: sampling the raw building_grain.gltf
	 * top triangles gives Z = 24.2..25.9 cm at the centre and the three plant stations (tiles are spawned at
	 * Z=+0.15; stubble pegs reach 39.4 cm). That is why the old Z=5 cm placeholder crops looked half-buried and any
	 * disc below ~6 cm was invisible. The tilled base now sits at Z 25.4..27.8 cm with the paddy meshes grounded on
	 * its top face (27.8 cm); it uses the rice package's own dark-brown mud material (MAT_Rice_PaddyMud) so it reads
	 * as warm tilled soil. The tile's little stubble pegs poke naturally through the mud as leftovers.
	 * Disc = Engine cylinder: radius 50 cm, height 100 cm at scale 1 -> 87 cm radius, 2.4 cm thick here.
	 */
	constexpr float GSoilCenterZ = 26.6f;
	constexpr float GSoilThickness = 2.4f;    // cylinder Z scale (base shape is 100 cm tall)
	constexpr float GSoilRadiusScale = 1.74f; // 87 cm radius disc under the three 27 cm-radius paddy bowls
	constexpr float GPaddyBaseZ = GSoilCenterZ + GSoilThickness * 0.5f;

	/** Lake water tiles: hex_water top face is at Z=-20 (bounds -100..-20), matching the -20 lily/reed props. */
	constexpr float GWaterSurfaceZ = -20.0f;
	/** Art manifest waterline: origin sits 2.8 cm above the water at model scale 1 (local Z=-2.8). */
	constexpr float GFishOriginAboveWater = 2.8f;
	constexpr float GFishScale = 1.18f;
	/** Side-on to the fixed follow camera (view yaw -126 deg) so two-tone colour bands, eyes and fins read. */
	const float GFishRestYaw[2] = {-34.0f, -42.0f};
}

ATownEconomyVisuals::ATownEconomyVisuals()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = SceneRoot;
}

void ATownEconomyVisuals::BeginPlay()
{
	Super::BeginPlay();

	RiceUnripeMesh = LoadObject<UStaticMesh>(nullptr, RiceUnripePath);
	RiceMatureMesh = LoadObject<UStaticMesh>(nullptr, RiceMaturePath);
	FishUnripeMesh = LoadObject<UStaticMesh>(nullptr, FishUnripePath);
	FishRipeMesh = LoadObject<UStaticMesh>(nullptr, FishRipePath);
	bArtWarmup = FParse::Param(FCommandLine::Get(), TEXT("TownArtWarmup"));
	ArtWarmupFramesLeft = bArtWarmup ? 24 : 0;
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=CreatedArtLoaded riceUnripe=%d riceMature=%d fishUnripe=%d fishRipe=%d"),
		RiceUnripeMesh ? 1 : 0, RiceMatureMesh ? 1 : 0, FishUnripeMesh ? 1 : 0, FishRipeMesh ? 1 : 0);

	auto MakePart = [this](UStaticMesh* Mesh) -> UStaticMeshComponent*
	{
		if (!Mesh) return nullptr;
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetupAttachment(SceneRoot);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetStaticMesh(Mesh);
		Part->RegisterComponent();
		Part->SetCastShadow(true);
		return Part;
	};

	// Empty-field read: a dark tilled-soil disc stays visible on every plot; real paddies are shown only when
	// the replicated plot actually holds rice. The disc is just above the hex tile (top Z=0), slightly raised.
	UStaticMesh* Disc = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* SoilSurface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/AITown/Art/Created/Rice/SM_Rice_Mature_Paddy/Materials/MAT_Rice_PaddyMud.MAT_Rice_PaddyMud"));
	if (Disc && SoilSurface)
	{
		for (int32 i = 0; i < TownEconomyRules::NumPlots; ++i)
		{
			UStaticMeshComponent* Soil = MakePart(Disc);
			if (!Soil) break;
			Soil->SetWorldLocation(TownEconomyRules::GPlotLocations[i] + FVector(0.0, 0.0, GSoilCenterZ));
			Soil->SetRelativeScale3D(FVector(GSoilRadiusScale, GSoilRadiusScale, GSoilThickness * 0.01f));
			// The rice package's authored dark-brown mud MIC; falls back to the old tinted basic material if missing.
			Soil->SetMaterial(0, SoilSurface);
			PlotSoils.Add(Soil);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Economy][Client] event=SoilBaseUnavailable disc=%d material=%d"), Disc ? 1 : 0, SoilSurface ? 1 : 0);
	}

	// Real rice: three paddy models per cell, at the original three stations. They start hidden and as the
	// young green paddy; Tick only swaps mesh / growth scale from the replicated completion + readiness.
	if (RiceUnripeMesh)
	{
		for (int32 i = 0; i < TownEconomyRules::NumPlots; ++i)
		{
			const FVector Base = TownEconomyRules::GPlotLocations[i];
			for (int32 k = 0; k < 3; ++k)
			{
				UStaticMeshComponent* Paddy = MakePart(RiceUnripeMesh);
				if (!Paddy) break;
				Paddy->SetWorldLocationAndRotation(Base + GPlantOffsets[k] + FVector(0.0, 0.0, GPaddyBaseZ),
					FRotator(0.0f, GPaddyYaw[k] + 7.0f * i, 0.0f));
				Paddy->SetRelativeScale3D(FVector(GPaddyScale * GPaddyYoungScale));
				Paddy->SetVisibility(false);
				PlotCrops.Add(Paddy);
			}
		}
	}

	// Real fish: one mesh per fishing spot, floating on the actual lake surface (Z=-20) with its authored
	// waterline 2.8 cm below the pivot, so the back, head, dorsal and tail fin stay above the water.
	if (FishUnripeMesh)
	{
		for (int32 i = 0; i < TownEconomyRules::NumFishingSpots; ++i)
		{
			UStaticMeshComponent* Fish = MakePart(FishUnripeMesh);
			if (!Fish) break;
			Fish->SetWorldLocationAndRotation(
				FVector(TownEconomyRules::GFishingBuoys[i].X, TownEconomyRules::GFishingBuoys[i].Y, GWaterSurfaceZ + GFishOriginAboveWater * GFishScale),
				FRotator(0.0f, GFishRestYaw[i], 0.0f));
			Fish->SetRelativeScale3D(FVector(GFishScale));
			Fish->SetVisibility(false);
			FishingBuoys.Add(Fish);
		}
	}

	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=VisualsReady plots=%d soilDiscs=%d paddies=%d fishingBuoys=%d art=Created"),
		TownEconomyRules::NumPlots, PlotSoils.Num(), PlotCrops.Num(), FishingBuoys.Num());
}

void ATownEconomyVisuals::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	const ATownGameState* GS = World ? World->GetGameState<ATownGameState>() : nullptr;
	if (!GS) return;
	const FTownEconomyWorldView& View = GS->GetEconomyWorldView();
	const int64 NowTick = GS->GetEstimatedServerTick();
	if (ArtWarmupFramesLeft > 0)
	{
		// Optional capture-run render preload (see header). The normal state machine resumes the very next frame
		// after the 24 warm-up frames; nothing here is authoritative or persisted.
		APlayerController* LocalPC = World->GetFirstPlayerController();
		APawn* LocalPawn = LocalPC ? LocalPC->GetPawn() : nullptr;
		if (LocalPawn && FishingBuoys.IsValidIndex(0) && FishingBuoys[0])
		{
			FishingBuoys[0]->SetWorldLocationAndRotation(LocalPawn->GetActorLocation() + FVector(0.0, 0.0, 95.0), FRotator(0.0f, GFishRestYaw[0], 0.0f));
			FishingBuoys[0]->SetVisibility(true);
			--ArtWarmupFramesLeft;
			return;
		}
		// Pawn not replicated yet: wait without consuming frames, and do not show any world fish meanwhile.
		return;
	}

	// Six rice plots: 3 real paddy models each; 0 -> hidden (empty soil base only), growing = green unripe
	// paddy (gently scaling up with replicated progress), ready = golden mature paddy.
	for (int32 i = 0; i < TownEconomyRules::NumPlots; ++i)
	{
		if (!View.Plots.IsValidIndex(i)) continue;
		const FTownPlotSnapshot& Plot = View.Plots[i];
		const bool bGrown = Plot.Crop == ETownProductType::Rice && Plot.CompletedTick > 0;
		const bool bReady = bGrown && NowTick >= Plot.ReadyTick;
		const float Duration = static_cast<float>(FMath::Max<int64>(1, Plot.ReadyTick - Plot.CompletedTick));
		const float Progress = FMath::Clamp((static_cast<float>(NowTick) - Plot.CompletedTick) / Duration, 0.0f, 1.0f);
		const float GrowScale = bReady ? GPaddyScale : FMath::Lerp(GPaddyScale * GPaddyYoungScale, GPaddyScale, Progress);
		UStaticMesh* DesiredMesh = bReady ? RiceMatureMesh.Get() : RiceUnripeMesh.Get();
		for (int32 k = 0; k < 3; ++k)
		{
			const int32 PlantIndex = i * 3 + k;
			if (!PlotCrops.IsValidIndex(PlantIndex) || !PlotCrops[PlantIndex]) continue;
			UStaticMeshComponent* Paddy = PlotCrops[PlantIndex];
			if (!bGrown || !DesiredMesh)
			{
				if (Paddy->IsVisible()) Paddy->SetVisibility(false);
				continue;
			}
			if (Paddy->GetStaticMesh() != DesiredMesh) Paddy->SetStaticMesh(DesiredMesh);
			Paddy->SetRelativeScale3D(FVector(GrowScale));
			if (!Paddy->IsVisible()) Paddy->SetVisibility(true);
		}
	}

	// Two fishing spots: a completed catch floats at the real waterline. Unripe = cool blue fish; ready = warm
	// golden-orange fish. A tiny bob and rocking keeps it alive without touching any replicated state.
	const float Time = World->GetTimeSeconds();
	for (int32 i = 0; i < FishingBuoys.Num(); ++i)
	{
		UStaticMeshComponent* Fish = FishingBuoys[i];
		if (!Fish) continue;
		if (!View.FishingSpots.IsValidIndex(i))
		{
			Fish->SetVisibility(false);
			continue;
		}
		const FTownFishingSpotSnapshot& Spot = View.FishingSpots[i];
		const bool bHasFish = Spot.CompletedTick > 0 && !Spot.OwnerAccount.IsEmpty();
		if (!bHasFish)
		{
			if (Fish->IsVisible()) Fish->SetVisibility(false);
			continue;
		}
		const bool bReady = NowTick >= Spot.ReadyTick;
		UStaticMesh* DesiredMesh = bReady ? FishRipeMesh.Get() : FishUnripeMesh.Get();
		if (!DesiredMesh) continue;
		if (Fish->GetStaticMesh() != DesiredMesh) Fish->SetStaticMesh(DesiredMesh);
		const float Bob = FMath::Sin(Time * 1.9f + i * 1.7f) * 0.95f * GFishScale;
		const float Pitch = 2.6f * FMath::Sin(Time * 2.15f + i * 0.8f);
		const float Roll = 3.4f * FMath::Sin(Time * 1.55f + i * 1.3f);
		const float Yaw = GFishRestYaw[i] + 9.0f * FMath::Sin(Time * 0.62f + i * 2.1f);
		const FVector Rest = TownEconomyRules::GFishingBuoys[i];
		Fish->SetWorldLocationAndRotation(FVector(Rest.X, Rest.Y, GWaterSurfaceZ + GFishOriginAboveWater * GFishScale + Bob),
			FRotator(Pitch, Yaw, Roll));
		Fish->SetRelativeScale3D(FVector(GFishScale));
		if (!Fish->IsVisible()) Fish->SetVisibility(true);
	}
}
