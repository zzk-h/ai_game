#include "Server/Gameplay/Movement/TownMovement.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Network/TownGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"

namespace
{
	const TCHAR* ResultText(ETownMoveResult Result)
	{
		switch (Result)
		{
		case ETownMoveResult::Arrived: return TEXT("已到达");
		case ETownMoveResult::Unreachable: return TEXT("不可达");
		case ETownMoveResult::Blocked: return TEXT("受阻");
		case ETownMoveResult::Interrupted: return TEXT("已中断");
		case ETownMoveResult::TargetLost: return TEXT("目标丢失");
		case ETownMoveResult::InvalidState: return TEXT("当前状态不可移动");
		default: return TEXT("已取消");
		}
	}
}

int64 FTownMovement::MoveTo(ATownNpcPawn& NPC, FTownDestination Goal)
{
	const FOrder Next{NPC.Id(), NPC.Instance(), ++Sequence, Goal};
	for (int I=Waiting.Num()-1; I>=0; --I)
		if (Waiting[I].Id==Next.Id)
		{
			Complete(Waiting[I],ETownMoveResult::Cancelled);
			Waiting.RemoveAt(I);
		}
	Waiting.Add(Next);
	return Next.MoveId;
}

bool FTownMovement::Allowed(const ATownNpcPawn& NPC) const
{
	return NPC.CanMove() && (NPC.Id()!=R.NPCs.AfuId ||
		(!R.Combat.Busy(R.NPCs.AfuId) && !R.Trade.HasBuyer()));
}

bool FTownMovement::IsMoving(int64 Id) const
{
	return Active.Contains(Id) || Waiting.ContainsByPredicate([Id](const FOrder& O){return O.Id==Id;});
}

void FTownMovement::Complete(const FOrder& Order, ETownMoveResult Reason)
{
	const FCompletion Event{Order.Id,Order.MoveId,Reason};
	Last.Add(Order.Id,Event);
	Finished.Add(Event);
	UE_LOG(LogTemp,Display,TEXT("[Move] npc=%lld move=%lld result=%s retries=%d"),
		Order.Id,Order.MoveId,ResultText(Reason),Order.Retries);
}

void FTownMovement::EndActive(int64 Id, ETownMoveResult Reason)
{
	FOrder Order;
	if (!Active.RemoveAndCopyValue(Id,Order)) return;
	if (auto* A=R.Characters.Find(Id,Order.Instance))
	{
		A->Path.Reset();
		A->ConsumeMovementInputVector();
		A->GetCharacterMovement()->StopMovementImmediately();
		A->ForceNetUpdate();
		Dirty.Add(Id,0.);
		UE_LOG(LogTemp,Display,TEXT("[Move] npc=%lld stop=%s site=%d"),Id,*A->GetActorLocation().ToString(),Order.Site);
	}
	Complete(Order,Reason);
}

void FTownMovement::Stop(int64 Id, ETownMoveResult Reason)
{
	for (int I=Waiting.Num()-1; I>=0; --I)
		if (Waiting[I].Id==Id)
		{
			Complete(Waiting[I],Reason);
			Waiting.RemoveAt(I);
		}
	EndActive(Id,Reason);
}

void FTownMovement::Tick(double Now, float Delta)
{
	int Budget = 2;
	auto TryPlan = [&](ATownNpcPawn& A, FOrder& Order) {
		--Budget;
		const double Started=FPlatformTime::Seconds();
		TArray<FVector> Route;
		const bool OK=Plan(A,Order,Route);
		UE_LOG(LogTemp,Display,TEXT("[Move] npc=%lld move=%lld kind=%d waypoints=%d end=%s plan=%.2fms"),
			Order.Id,Order.MoveId,int32(Order.Goal.Kind),Route.Num(),*Order.End.ToString(),(FPlatformTime::Seconds()-Started)*1000.);
		if (!OK) return false;
		A.Path.Begin(A.GetActorLocation(),MoveTemp(Route));
		Order.CheckAt=Now+.5;
		Order.Replan=false;
		return true;
	};
	auto Lost = [&](const FOrder& Order) {
		if (Order.Goal.Kind!=ETownGoal::Actor) return false;
		auto* T=R.Characters.FindPublic(Order.Goal.TargetInstance);
		return !T || T->IsDead() || T->Id()==Order.Id;
	};
	while (Budget>0 && !Waiting.IsEmpty())
	{
		FOrder Order=Waiting[0];
		Waiting.RemoveAt(0,1,EAllowShrinking::No);
		auto* A=R.NPCs.Find(Order.Id);
		if (!A || A->Instance()!=Order.Instance || !Allowed(*A))
			Complete(Order,ETownMoveResult::InvalidState);
		else if (Lost(Order)) Complete(Order,ETownMoveResult::TargetLost);
		else if (!TryPlan(*A,Order)) Complete(Order,ETownMoveResult::Unreachable);
		else
		{
			// Replace a valid path only after the new path succeeds.
			Order.SaveAt=Now+30.;
			if (auto* Old=Active.Find(Order.Id))
			{
				Order.SaveAt=Old->SaveAt;
				Complete(*Old,ETownMoveResult::Cancelled);
			}
			Active.Add(Order.Id,Order);
		}
	}
	TArray<int64> Ids;
	Active.GetKeys(Ids);
	for (int64 Id : Ids)
	{
		auto& O=Active.FindChecked(Id);
		auto* A=R.NPCs.Find(Id);
		if (!A || A->Instance()!=O.Instance || !Allowed(*A))
		{
			EndActive(Id,ETownMoveResult::Interrupted);
			continue;
		}
		if (Lost(O)) { EndActive(Id,ETownMoveResult::TargetLost); continue; }
		if (Now>=O.SaveAt) { Dirty.FindOrAdd(Id); O.SaveAt=Now+30.; }
		if (O.Goal.Kind==ETownGoal::Actor && Now>=O.CheckAt)
		{
			const auto P=R.Characters.FindPublic(O.Goal.TargetInstance)->GetActorLocation();
			const double Gap=FVector::DistSquared2D(P,O.End);
			O.Replan |= FVector::DistSquared2D(P,O.LastTarget)>60.*60. || Gap<40.*40. || Gap>90.*90.;
			O.CheckAt=Now+.5;
		}
		if (O.Replan)
		{
			if (!Budget) continue;
			if (!TryPlan(*A,O)) { EndActive(Id,ETownMoveResult::Unreachable); continue; }
		}
		const auto Step=A->Path.Advance(*A,Delta);
		if (Step==ETownPathStep::Walking) continue;
		if (Step==ETownPathStep::Arrived && Reached(*A,O))
			EndActive(Id,ETownMoveResult::Arrived);
		else if (O.Retries>=2) EndActive(Id,ETownMoveResult::Blocked);
		else { ++O.Retries; O.Replan=true; }
	}
	Checkpoint(Now);
	PublishPaths();
	auto Events=MoveTemp(Finished);
	for (const auto& Event : Events) OnFinished.Broadcast(Event.Id,Event.MoveId,Event.Result);
}

void FTownMovement::Checkpoint(double Now)
{
	if (R.Survival.bRefillRunning) return;
	TArray<int64> Ids;
	Dirty.GetKeys(Ids);
	for (int64 Id : Ids)
	{
		auto* NPC=R.NPCs.Find(Id);
		if (!NPC) { Dirty.Remove(Id); continue; }
		if (R.Writes.Busy(Id) || Now<Dirty.FindRef(Id) || (Id==R.NPCs.AfuId && R.Trade.HasBuyer())) continue;
		Dirty.Remove(Id);
		R.Writes.SavePosition(*NPC, [Id](FTownServerRuntime& S,ATownCharacter* A,bool OK) {
			if (A && !OK)
			{
				S.Movement.Dirty.Add(Id,S.World()->GetTimeSeconds()+3.);
				UE_LOG(LogTemp,Warning,TEXT("[Move] checkpoint retry npc=%lld"),Id);
			}
		});
	}
}

void FTownMovement::Shutdown()
{
	for (int64 Id : R.NPCs.Ids) Stop(Id,ETownMoveResult::Interrupted);
	Checkpoint(DBL_MAX);
}

FString FTownMovement::Describe(const ATownNpcPawn& NPC) const
{
	const int64 Id=NPC.Id();
	const FVector P=NPC.GetActorLocation();
	FString State=TEXT("待命");
	if (const auto* O=Active.Find(Id))
	{
		double Left=0;
		FVector Prev=P;
		for (const auto& V : NPC.Path.Route) { Left+=FVector::Dist2D(Prev,V); Prev=V; }
		State=FString::Printf(TEXT("#%lld 行走中  %.1f 米  ·  %d 路点  ·  重试 %d"),O->MoveId,Left/100.,NPC.Path.Route.Num(),O->Retries);
		if (const auto* Event=Last.Find(Id); Event && Event->MoveId>O->MoveId)
			State+=FString::Printf(TEXT("  ·  新目标%s"),ResultText(Event->Result));
	}
	else if (const auto* Event=Last.Find(Id))
		State=FString::Printf(TEXT("#%lld %s"),Event->MoveId,ResultText(Event->Result));
	return FString::Printf(TEXT("%s (%.0f, %.0f)   %s"),*NPC.DisplayName(),P.X,P.Y,*State);
}

void FTownMovement::PublishPaths()
{
	for (const auto& Pair : R.Sessions.Connections)
	{
		auto* PC=Pair.Key;
		if (!PC || !PC->WatchedNpc || !PC->CanUseGM()) continue;
		auto* A=R.NPCs.Find(PC->WatchedNpc);
		auto& View=PC->GmRoute;
		if (!A) { View={}; PC->WatchedNpc=0; continue; }
		if (View.Subject!=A || View.Points!=A->Path.Route)
		{
			View.Subject=A;
			View.Points=A->Path.Route;
			PC->ForceNetUpdate();
		}
		// Only transmit state changes. The view derives distance from the replicated pawn.
		const auto* Current=Active.Find(A->Id());
		const auto* Event=Last.Find(A->Id());
		const bool Rejected=Current && Event && Event->MoveId>Current->MoveId;
		const TCHAR* State=Current ? (Rejected ? TEXT("原路行走 · 新目标失败") : TEXT("行走中")) :
			Event ? ResultText(Event->Result) : TEXT("待命");
		View.Status=A->DisplayName()+TEXT("  ·  ")+State;
	}
}
