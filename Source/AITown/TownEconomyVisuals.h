#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownEconomyVisuals.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** Client-only readable geometry for plots and fishing buoys. Never authoritative. */
UCLASS()
class AITOWN_API ATownEconomyVisuals : public AActor
{
	GENERATED_BODY()

public:
	ATownEconomyVisuals();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PlotSoils;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PlotCrops;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FishingBuoys;
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> FishingTails;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> PlotCropMaterials;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BuoyMaterials;
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> TailMaterials;
};
