#include "Server/Gameplay/Production/TownProduction.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownCharacter.h"
#include "Shared/Network/TownGameState.h"
#include "Engine/World.h"

void FTownProduction::Start()
{
	Sites.SetNum(R.State().GetBeds().Num());
}

const TCHAR* FTownProduction::Message(ETownProductionResult Result, bool Fish)
{
	using E = ETownProductionResult;
	switch (Result)
	{
	case E::InvalidSite: return TEXT("地点无效");
	case E::OutOfRange: return Fish ? TEXT("请靠近岸边") : TEXT("请靠近田地");
	case E::Busy: return TEXT("操作进行中，请稍候");
	case E::NotOwner: return Fish ? TEXT("只能收获自己网里的鲜鱼") : TEXT("只能收获自己种下的成熟小麦");
	case E::NotReady: return Fish ? TEXT("鱼网暂不可收获") : TEXT("小麦暂不可收获");
	case E::SiteOccupied: return Fish ? TEXT("此处已有渔网") : TEXT("这块田已有人种植");
	case E::NoStamina: return TEXT("体力不足");
	case E::InventoryFull: return Fish ? TEXT("背包已满，鲜鱼仍在网里") : TEXT("背包已满，小麦仍在田里");
	case E::SaveFailed: return TEXT("存档未确认，请重试");
	case E::Interrupted: return TEXT("工作已中断");
	case E::Completed: return TEXT("已完成");
	default: return TEXT("已开始");
	}
}

ETownProductionResult FTownProduction::CheckSite(const ATownCharacter& Actor, int32 Index, bool Harvest) const
{
	using E = ETownProductionResult;
	if (!Sites.IsValidIndex(Index)) return E::InvalidSite;
	const auto& Site = Sites[Index];
	if (Harvest)
	{
		if (Site.Owner != Actor.Id()) return E::NotOwner;
		if (Site.State.Stage != ETownSiteStage::Ready) return E::NotReady;
	}
	else
	{
		if (Site.State.Stage != ETownSiteStage::Empty) return E::SiteOccupied;
		if (Actor.Stats().Stamina < TownFarm::StaminaCost) return E::NoStamina;
	}
	return E::Started;
}

// Only accepted operations own a completion callback. Rejections are synchronous.
ETownProductionResult FTownProduction::UsePlot(ATownCharacter& Actor, int32 Index, bool Harvest, FDone Done)
{
	using E = ETownProductionResult;
	if (!Sites.IsValidIndex(Index) || R.Characters.Find(Actor.Id()) != &Actor)
		return E::InvalidSite;
	R.Calendar.AdvanceClock(R.World()->GetTimeSeconds());
	auto& Site = Sites[Index];
	const auto& Bed = R.State().GetBeds()[Index];
	auto& Plot = Site.State;
	auto Reject = [&](E Reason) {
		R.Publish.Farm(Actor, Message(Reason,Bed.bFishing));
		return Reason;
	};
	if (!R.State().InReach(Index, Actor.GetActorLocation())) return Reject(E::OutOfRange);
	if (R.Blocked(Actor) || Site.Saving) return Reject(E::Busy);
	const E Check = CheckSite(Actor,Index,Harvest);
	if (Check!=E::Started) return Reject(Check);
	if (Harvest)
	{
		auto Next = Actor.Snapshot();
		if (!Next.Profile.ChangeItem(Bed.bFishing ? TownFarm::Fish : TownFarm::Wheat, TownFarm::Yield))
			return Reject(E::InventoryFull);
		Site.Done = MoveTemp(Done);
		CommitPlot(Actor, Index, MoveTemp(Next));
		return E::Started;
	}
	Site.Done = MoveTemp(Done);
	Site.Owner = Actor.Id();
	Site.Worker = Actor.Instance();
	Site.End = R.World()->GetTimeSeconds() + Bed.Duration();
	Plot.Stage = ETownSiteStage::Working;
	Plot.OwnerId = Actor.Id();
	Plot.ActiveWorker = &Actor;
	Actor.SetWork(Site.End, Bed.Center, Bed.bFishing);
	R.State().SetPlot(Index, Plot);
	UE_LOG(LogTemp, Display, TEXT("[Farm] %s site=%d seconds=%.1f"), Bed.bFishing ? TEXT("cast") : TEXT("sow"), Index,
	       Bed.Duration());
	return E::Started;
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
		    S.Production.FinishPlot(Index, OK, ETownProductionResult::SaveFailed);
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

void FTownProduction::FinishPlot(int32 Index, bool Saved, ETownProductionResult Failure)
{
	auto& Site = Sites[Index];
	auto Done = MoveTemp(Site.Done);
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
	if (Done) Done(Saved ? ETownProductionResult::Completed : Failure);
}
