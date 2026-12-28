#include "TownFarm.h"
#include "TownGameState.h"
#include "TownServer.h"
#include "TownPlayerController.h"
#include "TownPlayerPawn.h"
#include "TownScenery.h"
#include "TownNetView.h"
#include "TownWalkMap.h"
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
#include "TownShore.inl"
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

int32 ATownGameState::NearestBed(FVector Location, const FString& Name) const
{
	double Best = DBL_MAX;
	int32 Nearest = INDEX_NONE;
	bool bHarvest = false;
	for (int32 I = 0; I < Beds.Num(); ++I)
	{
		const double D = InteractionDistanceSquared(I, Location);
		if (D == DBL_MAX || !Plots.IsValidIndex(I))
			continue;
		const bool bOwn = Plots[I].Stage == ETownSiteStage::Ready && Plots[I].OwnerName == Name;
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

void FTownProduction::Start()
{
	Sites.SetNum(R.State().GetBeds().Num());
}

void FTownProduction::UsePlot(ATownCharacter& Actor, int32 Index, bool Harvest)
{
	if (!Sites.IsValidIndex(Index) || R.Characters.Find(Actor.Id()) != &Actor)
		return;
	R.Calendar.AdvanceClock(R.World()->GetTimeSeconds());
	auto& Site = Sites[Index];
	const auto& Bed = R.State().GetBeds()[Index];
	auto& Plot = Site.State;
	auto Reject = [&](const TCHAR* Text) { R.Publish.Farm(Actor, Text); };
	if (!R.State().InReach(Index, Actor.GetActorLocation()))
		return Reject(Bed.bFishing ? TEXT("请靠近岸边") : TEXT("请靠近田地"));
	if (R.Blocked(Actor) || Site.Saving)
		return Reject(TEXT("操作进行中，请稍候"));
	if (Harvest)
	{
		if (Plot.Stage != ETownSiteStage::Ready || Site.Owner != Actor.Id())
			return Reject(Bed.bFishing ? TEXT("只能收获自己网里的鲜鱼") : TEXT("只能收获自己种下的成熟小麦"));
		auto Next = Actor.Snapshot();
		if (!Next.Profile.ChangeItem(Bed.bFishing ? TownFarm::Fish : TownFarm::Wheat, TownFarm::Yield))
			return Reject(Bed.bFishing ? TEXT("背包已满，鲜鱼仍在网里") : TEXT("背包已满，小麦仍在田里"));
		return CommitPlot(Actor, Index, MoveTemp(Next));
	}
	if (Plot.Stage != ETownSiteStage::Empty)
		return Reject(Bed.bFishing ? TEXT("此处已有渔网") : TEXT("这块田已有人种植"));
	if (Actor.Stats().Stamina < TownFarm::StaminaCost)
		return Reject(TEXT("体力不足"));
	Site.Owner = Actor.Id();
	Site.Worker = Actor.Instance();
	Site.End = R.World()->GetTimeSeconds() + Bed.Duration();
	Plot.Stage = ETownSiteStage::Working;
	Plot.OwnerName = Actor.DisplayName();
	Plot.ActiveWorker = &Actor;
	Actor.SetWork(Site.End, Bed.Center, Bed.bFishing);
	R.State().SetPlot(Index, Plot);
	UE_LOG(LogTemp, Display, TEXT("[Farm] %s site=%d seconds=%.1f"), Bed.bFishing ? TEXT("cast") : TEXT("sow"), Index,
	       Bed.Duration());
}

void FTownProduction::TickPlots(double Seconds)
{
	for (int32 I = 0; I < Sites.Num(); ++I)
	{
		auto& Site = Sites[I];
		auto& Plot = Site.State;
		if (Site.Saving)
			continue;
		if (Plot.Stage == ETownSiteStage::Waiting && R.Calendar.Clock.Now().TotalMinutes >= Plot.ReadyMinute)
		{
			Plot.Stage = ETownSiteStage::Ready;
			R.State().SetPlot(I, Plot);
			UE_LOG(LogTemp, Display, TEXT("[Farm] ripe bed=%d minute=%lld"), I, Plot.ReadyMinute);
		}
		if (Plot.Stage != ETownSiteStage::Working)
			continue;
		auto* A = R.Characters.Find(Site.Owner, Site.Worker);
		if (!A || A->IsDead() || !R.State().InReach(I, A->GetActorLocation()))
		{
			FinishPlot(I, false);
			continue;
		}
		if (Seconds < Site.End || R.Survival.bRefillDue || R.Survival.NeedsSettlement(*A) || R.Writes.Busy(A->Id()))
			continue;
		auto Next = A->Snapshot();
		if (!Next.Profile.SpendStamina(TownFarm::StaminaCost))
		{
			FinishPlot(I, false);
			continue;
		}
		CommitPlot(*A, I, MoveTemp(Next));
	}
}

void FTownProduction::Cancel(const ATownCharacter& Actor)
{
	for (int32 I = 0; I < Sites.Num(); ++I)
		if (!Sites[I].Saving && Sites[I].Worker == Actor.Instance() && Sites[I].State.Stage == ETownSiteStage::Working)
			FinishPlot(I, false);
}

void FTownProduction::CommitPlot(ATownCharacter& Actor, int32 Index, FTownResident Next)
{
	auto& Site = Sites[Index];
	Site.Saving = true;
	const bool Working = Site.State.Stage == ETownSiteStage::Working;
	const bool Fish = R.State().GetBeds()[Index].bFishing;
	R.Writes.Save(
	    Actor, MoveTemp(Next),
	    [Index, Working, Fish](FTownServerRuntime& S, ATownCharacter* A, bool OK)
	    {
		    S.Production.FinishPlot(Index, OK);
		    if (!A)
			    return;
		    if (!OK)
			    return S.Publish.Farm(*A, TEXT("存档未确认，请重试"));
		    S.Publish.Farm(
		        *A, Working ? FString::Printf(TEXT("%s完成  ·  体力 -%d"), Fish ? TEXT("撒网") : TEXT("播种"),
		                                      TownFarm::StaminaCost)
		                    : FString::Printf(TEXT("收获%s +%d"), Fish ? TEXT("鲜鱼") : TEXT("小麦"), TownFarm::Yield));
	    });
}

void FTownProduction::FinishPlot(int32 Index, bool Saved)
{
	auto& Site = Sites[Index];
	Site.Saving = false;
	if (Site.State.Stage == ETownSiteStage::Working)
	{
		if (auto* A = R.Characters.Find(Site.Owner, Site.Worker))
			A->SetWork(0, FVector::ZeroVector);
		Site.Worker = 0;
		Site.State.ActiveWorker = nullptr;
		if (Saved)
		{
			Site.State.Stage = ETownSiteStage::Waiting;
			Site.State.ReadyMinute =
			    R.Calendar.Clock.Now().TotalMinutes +
			    (R.State().GetBeds()[Index].bFishing ? TownFarm::FishingMinutes : TownFarm::GrowMinutes);
		}
		else
			Site = FSite{};
	}
	else if (Saved && Site.State.Stage == ETownSiteStage::Ready)
		Site = FSite{};
	R.State().SetPlot(Index, Site.State);
	UE_LOG(LogTemp, Display, TEXT("[Farm] commit bed=%d saved=%d stage=%d minute=%lld ready=%lld"), Index, Saved,
	       int32(Site.State.Stage), R.Calendar.Clock.Now().TotalMinutes, Site.State.ReadyMinute);
}
