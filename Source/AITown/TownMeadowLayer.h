#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownMeadowLayer.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * P12 client-only decorative meadow layer (no collision, no navigation, no replication, never authoritative).
 *
 * A small deterministic sample of wind-animated grass tufts (HISM) plus soft ground colour patches around the village shop
 * in L_ToyTown_Residential_v3. Placement is driven entirely by Content/AITown/Data/GrassTuning.json (open-lawn mask from
 * KayKit hex tops, region ellipse, density tiers, palette/species weights, wind, colours and presets).
 *
 * Runtime dev controls (client console ~; not player gameplay):
 *   Town.Meadow.WindStrength <float>    wind strength multiplier
 *   Town.Meadow.WindSpeed <float>       wind time multiplier
 *   Town.Meadow.WindDirDeg <float>      wind direction (world azimuth, degrees)
 *   Town.Meadow.Brightness <float>      colour brightness multiplier
 *   Town.Meadow.Density <0|1|2>         low / medium / high instance density (rebuilds HISM)
 *   Town.Meadow.Palette <0|1|2>         palette preset order from the tuning JSON (default / golden / lush)
 * Command line: -TownMeadowOff disables the whole layer for A/B runs, -TownMeadowTier=<low|medium|high>,
 *               -TownMeadowPalette=<preset>.
 * The owner PlayerController spawns this actor only on the locally controlled client. Nothing here reads or writes
 * gameplay, NPC, server or economy state; the grass exists only on this client's renderer.
 */
UCLASS()
class AITOWN_API ATownMeadowLayer : public AActor
{
	GENERATED_BODY()

public:
	ATownMeadowLayer();
	virtual ~ATownMeadowLayer();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Client-local dev controls: write the matching console variable and apply to MIDs immediately. */
	void SetWindStrength(float Value);
	void SetWindSpeed(float Value);
	void SetWindDirectionDeg(float Value);
	void SetBrightness(float Value);
	bool SetDensityTier(const FString& TierName);
	bool SetPalettePreset(const FString& PresetName);

	bool IsMeadowEnabled() const { return bMeadowEnabled; }
	bool IsDisabledByCommandLine() const { return bDisabledByCommandLine; }
	int32 GetInstanceCount() const { return InstanceCount; }
	int32 GetComponentCount() const { return MeadowComponents.Num(); }
	int32 GetTriangleCount() const { return TriangleCount; }
	int32 GetTintPatchCount() const { return TintComponents.Num(); }
	int32 GetReedAccentCount() const { return ReedAccentCount; }
	const FString& GetDensityTier() const { return ActiveTier; }
	const FString& GetPalettePreset() const { return ActivePreset; }
	FString GetSummary() const;
	/** Logs measured imported vertex channels (UV0 / COLOR_0) of every species static mesh - evidence for the material backup design. */
	void AuditImportedChannels() const;

private:
	void LoadTuning();
	void CollectObstacles();
	bool IsBlocked(float X, float Y) const;
	bool IsOpenGround(float X, float Y) const;
	void RebuildInstances();
	void DestroyInstanceComponents();
	void ScatterAndCreate();
	void CreateTintPatches(const TArray<FVector2D>& FreePoints);
	void ApplyWindParameters();
	void ApplyColorParameters();
	void SyncFromConsoleVariables();
	UMaterialInstanceDynamic* MakeMid(const FString& MaterialAssetName, const FString& ColorKey, int32 SlotIndex);
	void LogState(const TCHAR* Event) const;

	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY()
	TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> MeadowComponents;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> TintComponents;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> MeadowMids;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> TintMids;

	/** Parallel to MeadowMids: key into the tuning colours table for each MID. */
	TArray<FString> MeadowMidColorKeys;

	struct FImpl;
	FImpl* Impl = nullptr;

	bool bMeadowEnabled = false;
	bool bDisabledByCommandLine = false;
	int32 InstanceCount = 0;
	int32 TriangleCount = 0;
	int32 ReedAccentCount = 0;
	FString ActiveTier;
	FString ActivePreset;
	double LastStateLogTime = 0.0;
};
