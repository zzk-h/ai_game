#include "Shared/World/TownFarm.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Character/TownCharacter.h"
#include "Shared/World/TownScenery.h"
#include "Client/Environment/TownNetView.h"
#include "Shared/World/TownWalkMap.h"
#include "GameFramework/PlayerState.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

double FTownBed::DistanceSquared(FVector Position) const
{
	Position.Z = 0;
	if (Bounds.ComputeSquaredDistanceToPoint(Position) > FMath::Square(Radius()))
		return DBL_MAX;
	double Best = DBL_MAX;
	for (const FVector& P : Roots)
		Best = FMath::Min(Best, FVector::DistSquared2D(Position, P));
	return Best;
}

void ATownGameState::BeginPlay()
{
	Super::BeginPlay();
	if (!GetWorld()->GetMapName().Contains(TEXT("Breeze_Paved_Avenue")))
		return;

	// The placed actors carry authored root transforms. A stable tag sort gives both ends the same IDs.
	TMap<FString, ATownScenery*> Tagged;
	for (TActorIterator<ATownScenery> It(GetWorld()); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("FarmPlanting")))
			continue;
		for (FName Tag : It->Tags)
		{
			const FString Key = Tag.ToString();
			if (Key.StartsWith(TEXT("Plot=")))
				Tagged.Add(Key, *It);
		}
	}
	Tagged.KeySort([](const FString& A, const FString& B) { return A < B; });
	for (const auto& Pair : Tagged)
	{
		auto* Pieces = Pair.Value->Pieces.Get();
		auto& Bed = Beds.AddDefaulted_GetRef();
		Bed.Actor = Pair.Value;
		for (int32 I = 0; I < Pieces->GetInstanceCount(); ++I)
		{
			FTransform T;
			if (!Pieces->GetInstanceTransform(I, T, true))
				continue;
			const FVector P(T.GetLocation().X, T.GetLocation().Y, 0);
			Bed.Roots.Add(P);
			Bed.Bounds += P;
			Bed.Center += P;
		}
		if (!Bed.Roots.IsEmpty())
			Bed.Center /= Bed.Roots.Num();
		Pieces->SetVisibility(false);
		if (GetNetMode() != NM_DedicatedServer)
			Pieces->SetMobility(EComponentMobility::Movable);
		UE_LOG(LogTemp, Verbose, TEXT("[Farm] id=%d %s roots=%d center=%s"), Beds.Num() - 1, *Pair.Key, Bed.Roots.Num(),
		       *Bed.Center.ToString());
	}
	// Shore anchors are baked in world units. The stand point participates in range checks.
	static constexpr int32 Shore[][4] = {
#include "Shared/World/TownShore.inl"
	};
	for (const auto& Point : Shore)
	{
		auto& Spot = Beds.AddDefaulted_GetRef();
		Spot.bFishing = true;
		Spot.Roots.Emplace(Point[0], Point[1], 0);
		Spot.Bounds += Spot.Roots[0];
		Spot.Center = FVector(Point[2], Point[3], -19);
	}
	if (HasAuthority())
		Plots.SetNum(Beds.Num());
	UE_LOG(LogTemp, Display, TEXT("[Farm] sites=%d shore=%d authority=%d"), Beds.Num(), int32(UE_ARRAY_COUNT(Shore)),
	       HasAuthority());
	OnRep_Plots();
}

double ATownGameState::InteractionDistanceSquared(int32 Index, FVector Location) const
{
	const FTownBed& Bed = Beds[Index];
	const double Distance = Bed.DistanceSquared(Location);
	if (Distance > FMath::Square(Bed.Radius()))
		return DBL_MAX;
	if (Bed.bFishing)
	{
		const auto* Map = GetWorld()->GetSubsystem<UTownWalkMap>();
		if (!Map || !Map->IsNearWater(Location, TownFarm::MaxBankDistance))
			return DBL_MAX;
	}
	return Distance;
}

bool ATownGameState::InReach(int32 Index, FVector Location) const
{
	return Beds.IsValidIndex(Index) && InteractionDistanceSquared(Index, Location) < DBL_MAX;
}

const ATownCharacter* ATownGameState::Worker(int32 Index) const
{
	if (!Plots.IsValidIndex(Index) || Plots[Index].Stage != ETownSiteStage::Working)
		return nullptr;
	return Plots[Index].ActiveWorker.Get();
}

int32 ATownGameState::NearestBed(FVector Location, int64 ResidentId) const
{
	double Best = DBL_MAX;
	int32 Nearest = INDEX_NONE;
	bool bHarvest = false;
	for (int32 I = 0; I < Beds.Num(); ++I)
	{
		const double D = InteractionDistanceSquared(I, Location);
		if (D == DBL_MAX || !Plots.IsValidIndex(I))
			continue;
		const bool bOwn = Plots[I].Stage == ETownSiteStage::Ready && Plots[I].OwnerId == ResidentId;
		if (!bOwn && Plots[I].Stage != ETownSiteStage::Empty)
			continue;
		if ((bOwn && !bHarvest) || (bOwn == bHarvest && D < Best))
		{
			Nearest = I;
			Best = D;
			bHarvest = bOwn;
		}
	}
	return Nearest;
}

void ATownGameState::SetPlot(int32 Index, const FTownPlot& Value)
{
	check(HasAuthority());
	Plots[Index] = Value;
	ForceNetUpdate();
	if (GetNetMode() != NM_DedicatedServer)
		OnRep_Plots();
}

void ATownGameState::OnRep_Plots()
{
	if (GetNetMode() == NM_DedicatedServer || Plots.Num() != Beds.Num())
		return;
	for (int32 I = 0; I < Plots.Num(); ++I)
	{
		auto& Bed = Beds[I];
		const auto Stage = Plots[I].Stage;
		if (Bed.bFishing)
		{
			if (Stage == ETownSiteStage::Empty)
			{
				if (Bed.Net.IsValid())
					Bed.Net->Destroy();
				Bed.Net.Reset();
			}
			else if (!Bed.Net.IsValid())
			{
				Bed.Net = GetWorld()->SpawnActor<ATownNetView>(Bed.Center, FRotator::ZeroRotator);
				if (Bed.Net.IsValid())
					Bed.Net->Site = I;
			}
			continue;
		}
		if (!Bed.Actor.IsValid() || Bed.Shown == Stage)
			continue;
		auto* Pieces = Bed.Actor->Pieces.Get();
		Bed.Shown = Stage;
		if (Stage == ETownSiteStage::Empty)
		{
			Pieces->SetVisibility(false);
			continue;
		}
		const TCHAR* MeshName = Stage == ETownSiteStage::Ready     ? TEXT("WheatGold")
		                        : Stage == ETownSiteStage::Waiting ? TEXT("WheatYoung")
		                                                           : TEXT("WheatSown");
		const FString Path =
		    FString::Printf(TEXT("/Game/AITown/Art/Farm/%s/StaticMeshes/%s.%s"), MeshName, MeshName, MeshName);
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		if (!ensure(Mesh))
			continue;
		Pieces->SetStaticMesh(Mesh);
		const TCHAR* Material = Stage == ETownSiteStage::Ready ? TEXT("/Game/AITown/Art/Breeze/M_RyeGold.M_RyeGold")
		                                                       : TEXT("/Game/AITown/Art/Breeze/M_RyeYoung.M_RyeYoung");
		Pieces->SetMaterial(0, Stage == ETownSiteStage::Working ? Mesh->GetMaterial(0)
		                                                        : LoadObject<UMaterialInterface>(nullptr, Material));
		Pieces->SetVisibility(true);
		UE_LOG(LogTemp, Display, TEXT("[Farm] bed=%d mesh=%s roots=%d"), I, MeshName, Pieces->GetInstanceCount());
	}
}
