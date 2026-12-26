#include "TownEconomyVisuals.h"
#include "TownEconomyRules.h"
#include "TownGameState.h"
#include "TownPlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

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
	UStaticMesh* Disc = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UStaticMesh* Bulb = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Source = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Disc || !Bulb || !Source) return;

	auto MakePart = [this, Source](UStaticMesh* Mesh, const FVector& Location, const FVector& Scale, const FLinearColor& Color)
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
		Part->SetupAttachment(SceneRoot);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetStaticMesh(Mesh);
		Part->RegisterComponent();
		Part->SetWorldLocation(Location);
		Part->SetRelativeScale3D(Scale);
		Part->SetCastShadow(true);
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Source, this);
		Material->SetVectorParameterValue(TEXT("Color"), Color);
		Material->SetScalarParameterValue(TEXT("Roughness"), 0.72f);
		Part->SetMaterial(0, Material);
		return MakeTuple(Part, Material);
	};

	for (int32 i = 0; i < TownEconomyRules::NumPlots; ++i)
	{
		const FVector Base = TownEconomyRules::GPlotLocations[i];
		auto Soil = MakePart(Disc, Base + FVector(0, 0, 2.5), FVector(1.50, 1.50, 0.05), FLinearColor(0.22f, 0.11f, 0.055f));
		PlotSoils.Add(Soil.Get<0>());
		// Three plants per plot stay readable around the player standing at the centre.
		static const FVector LocalOffsets[3] = {FVector(72, 0, 0), FVector(-36, 62, 0), FVector(-36, -62, 0)};
		for (int32 k = 0; k < 3; ++k)
		{
			auto Crop = MakePart(Bulb, Base + LocalOffsets[k] + FVector(0, 0, 12), FVector(0.08, 0.08, 0.12), FLinearColor(0.16f, 0.50f, 0.16f));
			PlotCrops.Add(Crop.Get<0>());
			PlotCropMaterials.Add(Crop.Get<1>());
			PlotCrops.Last()->SetVisibility(false);
		}
	}
	for (int32 i = 0; i < TownEconomyRules::NumFishingSpots; ++i)
	{
		// Each completed catch is a floating fish silhouette (body + tail), not an idle buoy.
		auto Buoy = MakePart(Bulb, TownEconomyRules::GFishingBuoys[i] + FVector(0, 0, 8.0), FVector(0.42, 0.14, 0.115), FLinearColor(0.36f, 0.48f, 0.50f));
		FishingBuoys.Add(Buoy.Get<0>());
		BuoyMaterials.Add(Buoy.Get<1>());
		FishingBuoys.Last()->SetVisibility(false);
		auto Tail = MakePart(Bulb, TownEconomyRules::GFishingBuoys[i] + FVector(-26.0, 0, 8.0), FVector(0.25, 0.105, 0.16), FLinearColor(0.36f, 0.48f, 0.50f));
		FishingTails.Add(Tail.Get<0>());
		TailMaterials.Add(Tail.Get<1>());
		FishingTails.Last()->SetVisibility(false);
	}
	UE_LOG(LogTemp, Display, TEXT("[Town][Economy][Client] event=VisualsReady plots=%d fishingBuoys=%d"), PlotSoils.Num(), FishingBuoys.Num());
}

void ATownEconomyVisuals::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const ATownGameState* GS = GetWorld() ? GetWorld()->GetGameState<ATownGameState>() : nullptr;
	if (!GS) return;
	const FTownEconomyWorldView& View = GS->GetEconomyWorldView();
	const int64 NowTick = GS->GetEstimatedServerTick();
	for (int32 i = 0; i < TownEconomyRules::NumPlots; ++i)
	{
		if (!View.Plots.IsValidIndex(i)) continue;
		const FTownPlotSnapshot& Plot = View.Plots[i];
		for (int32 k = 0; k < 3; ++k)
		{
			const int32 PlantIndex = i * 3 + k;
			if (!PlotCrops.IsValidIndex(PlantIndex) || !PlotCrops[PlantIndex] || !PlotCropMaterials[PlantIndex]) continue;
			if (Plot.Crop != ETownProductType::Rice || Plot.CompletedTick <= 0)
			{
				PlotCrops[PlantIndex]->SetVisibility(false);
				continue;
			}
			static const FVector LocalOffsets[3] = {FVector(72, 0, 0), FVector(-36, 62, 0), FVector(-36, -62, 0)};
			const float Duration = static_cast<float>(FMath::Max(1, Plot.ReadyTick - Plot.CompletedTick));
			const float Progress = FMath::Clamp((static_cast<float>(NowTick) - Plot.CompletedTick) / Duration, 0.0f, 1.0f);
			const bool bReady = NowTick >= Plot.ReadyTick;
			const float Width = bReady ? 0.36f : FMath::Lerp(0.19f, 0.30f, Progress);
			const float Height = bReady ? 0.57f : FMath::Lerp(0.28f, 0.46f, Progress);
			const FVector Base = TownEconomyRules::GPlotLocations[i] + LocalOffsets[k];
			PlotCrops[PlantIndex]->SetWorldLocation(Base + FVector(0, 0, 5.0f + 50.0f * Height));
			PlotCrops[PlantIndex]->SetRelativeScale3D(FVector(Width, Width, Height));
			PlotCrops[PlantIndex]->SetVisibility(true);
			PlotCropMaterials[PlantIndex]->SetVectorParameterValue(TEXT("Color"), bReady ? FLinearColor(0.98f, 0.48f, 0.035f) : FMath::Lerp(FLinearColor(0.12f, 0.55f, 0.18f), FLinearColor(0.25f, 0.66f, 0.20f), Progress));
		}
	}
	for (int32 i = 0; i < FishingBuoys.Num(); ++i)
	{
		if (!FishingBuoys.IsValidIndex(i) || !FishingBuoys[i] || !FishingTails.IsValidIndex(i) || !FishingTails[i]) continue;
		const bool bHasFish = View.FishingSpots.IsValidIndex(i) && View.FishingSpots[i].CompletedTick > 0 && !View.FishingSpots[i].OwnerAccount.IsEmpty();
		FishingBuoys[i]->SetVisibility(bHasFish);
		FishingTails[i]->SetVisibility(bHasFish);
		if (!bHasFish) continue;
		const FTownFishingSpotSnapshot& Spot = View.FishingSpots[i];
		const bool bReady = NowTick >= Spot.ReadyTick;
		const float Bob = FMath::Sin(GetWorld()->GetTimeSeconds() * 2.4f + i * 1.7f) * 1.6f;
		FishingBuoys[i]->SetWorldLocation(TownEconomyRules::GFishingBuoys[i] + FVector(0, 0, 8.0f + Bob));
		FishingTails[i]->SetWorldLocation(TownEconomyRules::GFishingBuoys[i] + FVector(-27.0f, 0, 8.0f + Bob + 0.6f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.0f + i)));
		FishingTails[i]->SetWorldRotation(FRotator(0, 16.0f * FMath::Sin(GetWorld()->GetTimeSeconds() * 4.0f + i), 0));
		const FLinearColor Tint = bReady ? FLinearColor(1.0f, 0.46f, 0.045f) : FLinearColor(0.28f, 0.42f, 0.46f);
		if (BuoyMaterials[i]) BuoyMaterials[i]->SetVectorParameterValue(TEXT("Color"), Tint);
		if (TailMaterials[i]) TailMaterials[i]->SetVectorParameterValue(TEXT("Color"), Tint * 0.86f);
	}
}
