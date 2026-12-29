#include "Server/Gameplay/Action/TownNpcAction.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Network/TownPlayerController.h"
#include "Engine/World.h"

namespace
{
	const TCHAR* WorkName(ETownWork Type)
	{
		if (Type==ETownWork::BuyFood) return TEXT("购买");
		if (Type==ETownWork::Sell) return TEXT("出售");
		if (Type==ETownWork::Deliver) return TEXT("交货");
		if (Type==ETownWork::Inquire) return TEXT("询价");
		if (Type==ETownWork::Eat) return TEXT("进食");
		if (Type==ETownWork::CounterOffer) return TEXT("还价");
		if (Type==ETownWork::Accept) return TEXT("确认");
		if (Type==ETownWork::Decline) return TEXT("放弃");
		return Type==ETownWork::Plant ? TEXT("播种") : Type==ETownWork::Fish ? TEXT("撒网") : TEXT("收获");
	}
}

void FTownNpcAction::Start()
{
	R.Movement.OnFinished.AddRaw(this,&FTownNpcAction::Moved);
}

int32 FTownNpcAction::Target(int64 Id) const
{
	const auto* J=Jobs.Find(Id);
	return J ? J->Site : INDEX_NONE;
}

FString FTownNpcAction::Describe(int64 Id) const
{
	const auto* J=Jobs.Find(Id);
	if (!J) return Last.Contains(Id) ? Last.FindChecked(Id) : FString(TEXT("待命"));
	if (J->Type==ETownWork::Rob)
	{
		auto* B=R.Characters.FindPublic(J->Order.TargetInstance);
		return B ? FString(TEXT("追击 · "))+B->DisplayName() : FString(TEXT("目标已离场"));
	}
	if (J->Stage==EStage::Waiting)
		return FString::Printf(TEXT("等待成熟 #%d · 剩 %lld 分钟"),J->Site,
			FMath::Max<int64>(0,J->ReadyMinute-R.Calendar.Clock.Now().TotalMinutes));
	if (J->Type==ETownWork::Inquire)
		return FString::Printf(TEXT("前往询价 · %s"),FTownProfile::ItemName(J->Order.Item));
	if (!J->IsProduction())
		return FString::Printf(TEXT("%s%s ×%d"),J->Stage==EStage::Moving ? TEXT("前往商店 · ") :
			J->Stage==EStage::Executing ? TEXT("保存中 · ") : WorkName(J->Type),FTownProfile::ItemName(J->Order.Item),J->Order.Quantity);
	const bool Saving=R.Production.Sites[J->Site].Saving && J->Stage==EStage::Executing;
	const TCHAR* Stage=J->Stage==EStage::Moving ? TEXT("前往") : J->Stage==EStage::Arrived ?
		TEXT("等待开工 · ") : Saving ? TEXT("保存中 · ") : TEXT("进行中 · ");
	return FString::Printf(TEXT("%s · %s%s #%d"),WorkName(J->Type),Stage,
		R.State().GetBeds()[J->Site].bFishing ? TEXT("捕鱼点") : TEXT("农田"),J->Site);
}

void FTownNpcAction::End(int64 Id, const FString& Reason, ETownWorkResult Result)
{
	FJob Job;
	if (!Jobs.RemoveAndCopyValue(Id,Job)) return;
	if (Job.Type==ETownWork::Rob) R.Combat.Last.Add(Id,Reason);
	else if (Job.Type>=ETownWork::Sell && Job.Type!=ETownWork::WaitUntilReady) R.Trade.Results.Add(Id,Reason);
	if (!Job.IsProduction()) Last.Add(Id,Reason);
	else Last.Add(Id,FString::Printf(TEXT("%s #%d · %s"),WorkName(Job.Type),Job.Site,*Reason));
	UE_LOG(LogTemp,Display,TEXT("[NpcWork] id=%lld action=%lld site=%d result=%s"),Id,Job.Serial,Job.Site,*Reason);
	OnFinished.Broadcast(FTownWorkReceipt{Id,Job.Instance,Job.Serial,Job.Type,Result,Reason,Job.Site});
}

bool FTownNpcAction::Cancel(ATownNpcPawn& NPC)
{
	const auto* J=Jobs.Find(NPC.Id());
	if (!J) return false;
	if (J->Stage==EStage::Executing)
	{
		if (!J->IsProduction() || R.Production.Sites[J->Site].Saving) return false;
		R.Production.Cancel(NPC); // FinishPlot calls the completion on this stack.
	}
	else
	{
		R.Movement.Stop(NPC.Id());
		End(NPC.Id(),TEXT("已取消"),ETownWorkResult::Interrupted);
	}
	return true;
}

int64 FTownNpcAction::Request(ATownNpcPawn& NPC, ETownWork Type, int32 Site)
{
	const auto Id=NPC.Id();
	if (Type>ETownWork::HarvestFish) return 0;
	const auto* Current=Jobs.Find(Id);
	if (Current && Current->Stage==EStage::Executing) return 0;
	auto Reject=[&](const TCHAR* Reason)->int64 {
		Last.Add(Id,Reason);
		return 0;
	};
	if (!NPC.CanStartAction() || R.Survival.bRefillDue ||
		(Id==R.NPCs.AfuId && (R.Combat.Busy(R.NPCs.AfuId) || R.Trade.HasBuyer())))
		return Reject(TEXT("居民忙碌或状态不可用"));
	FJob Job{++Sequence,NPC.Instance(),Type,Site};
	if (!Job.Harvest() && NPC.Stats().Stamina<TownFarm::StaminaCost) return Reject(TEXT("体力不足"));
	if (Site!=INDEX_NONE)
	{
		const auto& Beds=R.State().GetBeds();
		if (!Beds.IsValidIndex(Site)) return Reject(TEXT("地点编号无效"));
		const bool Fish=Beds[Site].bFishing;
		if (Type!=ETownWork::Harvest && Fish!=(Type==ETownWork::Fish || Type==ETownWork::HarvestFish))
			return Reject(TEXT("地点类型不符"));
		const auto Check=R.Production.CheckSite(NPC,Site,Job.Harvest());
		if (Check!=ETownProductionResult::Started) return Reject(FTownProduction::Message(Check,Fish));
		Job.Site=Site;
	}
	else Job.Site=SelectSite(NPC,Job);
	if (Job.Site==INDEX_NONE)
		return Reject(Job.Harvest() ? TEXT("没有自己的成熟物资") : TEXT("没有空闲地点"));
	R.Trade.Close(NPC.Instance(),TEXT("已转去生产"));
	if (Current) Cancel(NPC);
	else R.Movement.Stop(Id);
	auto& Stored=Jobs.Add(Id,MoveTemp(Job));
	Travel(NPC,Stored);
	return Stored.Serial;
}

void FTownNpcAction::Travel(ATownNpcPawn& NPC, FJob& Job)
{
	const bool Fish=R.State().GetBeds()[Job.Site].bFishing;
	FTownDestination Goal;
	Goal.Kind=Fish ? ETownGoal::Lake : ETownGoal::Farm;
	Goal.SiteIndex=Job.Site;
	Job.Stage=EStage::Moving;
	Job.MoveId=R.Movement.MoveTo(NPC,Goal);
	UE_LOG(LogTemp,Display,TEXT("[NpcWork] id=%lld action=%lld move=%lld %s site=%d retry=%d"),
		NPC.Id(),Job.Serial,Job.MoveId,WorkName(Job.Type),Job.Site,Job.Failed.Num());
}

void FTownNpcAction::Retry(int64 Id, const FString& Reason)
{
	auto& J=Jobs.FindChecked(Id);
	auto* A=R.NPCs.Find(Id);
	if (J.Requested==INDEX_NONE && J.Failed.Num()<2 && A && A->Instance()==J.Instance)
	{
		J.Failed.Add(J.Site);
		const int32 Next=SelectSite(*A,J);
		if (Next!=INDEX_NONE) { J.Site=Next; Travel(*A,J); return; }
	}
	End(Id,Reason);
}

void FTownNpcAction::Moved(int64 Id, int64 MoveId, ETownMoveResult Result)
{
	auto* J=Jobs.Find(Id);
	if (!J || J->MoveId!=MoveId || J->Stage!=EStage::Moving) return;
	if (Result==ETownMoveResult::Unreachable || Result==ETownMoveResult::Blocked)
	{
		if (!J->IsProduction()) return End(Id,J->Type==ETownWork::Rob?TEXT("无法接近目标"):TEXT("无法到达交易地点"),ETownWorkResult::Unreachable);
		return Retry(Id,TEXT("无法到达"));
	}
	if (Result!=ETownMoveResult::Arrived) return End(Id,TEXT("移动中断"),ETownWorkResult::Interrupted);
	J->Stage=EStage::Arrived;
	J->Deadline=R.World()->GetTimeSeconds()+10.;
}

void FTownNpcAction::Execute(ATownNpcPawn& NPC, FJob& Job, double Now)
{
	using E=ETownProductionResult;
	const int64 Id=NPC.Id();
	if (!NPC.CanStartAction() || R.Movement.IsMoving(Id) ||
		(Id==R.NPCs.AfuId && (R.Combat.Busy(R.NPCs.AfuId) || R.Trade.HasBuyer())))
		return End(Id,TEXT("行动中断"),ETownWorkResult::Interrupted);
	// Movement checkpoints and daily refills can briefly own the character write fence.
	if (Now>Job.Deadline) return End(Id,TEXT("等待存档超时"),ETownWorkResult::Timeout);
	if (R.Writes.Busy(Id) || R.Survival.bRefillDue || R.Survival.NeedsSettlement(NPC)) return;
	if (Job.Type==ETownWork::Rob)
	{
		auto* TargetActor=R.Characters.FindPublic(Job.Order.TargetInstance);
		if (!TargetActor) return End(Id,TEXT("目标已离场"));
		if (R.Writes.Busy(TargetActor->Id()) && !R.Combat.Busy(TargetActor->Id())) return;
		Job.Stage=EStage::Executing;
		auto Why=R.Combat.TryStart(NPC,*TargetActor);
		if (!Why.IsEmpty()) End(Id,Why);
		return;
	}
	if (!Job.IsProduction()) return ExecuteOrder(NPC,Job);
	const bool Fish=R.State().GetBeds()[Job.Site].bFishing;
	Job.Stage=EStage::Executing;
	const E Result=R.Production.UsePlot(NPC,Job.Site,Job.Harvest(),
		[this,Id,Serial=Job.Serial,Fish](E Outcome) {
			const auto* Current=Jobs.Find(Id);
			if (!Current || Current->Serial!=Serial) return;
			End(Id,FTownProduction::Message(Outcome,Fish),Outcome==E::Completed ? ETownWorkResult::Completed :
				Outcome==E::Interrupted ? ETownWorkResult::Interrupted : ETownWorkResult::Failed);
		});
	// A synchronous completion may have already removed the job.
	if (Result==E::Started) return;
	Job.Stage=EStage::Arrived;
	if (Result==E::Busy) return;
	if (Result==E::SiteOccupied || Result==E::OutOfRange)
		return Retry(Id,FTownProduction::Message(Result,Fish));
	End(Id,FTownProduction::Message(Result,Fish));
}

int64 FTownNpcAction::WaitForSite(ATownNpcPawn& NPC,int32 Site,int64 ReadyMinute,bool Fishing)
{
	const auto& Beds=R.State().GetBeds();
	if (Active(NPC.Id()) || R.Blocked(NPC) || !Beds.IsValidIndex(Site) || Beds[Site].bFishing!=Fishing ||
		!R.Production.Sites.IsValidIndex(Site) || R.Production.Sites[Site].Owner!=NPC.Id()) return 0;
	auto& J=Jobs.Add(NPC.Id(),FJob{++Sequence,NPC.Instance(),ETownWork::WaitUntilReady,Site});
	J.Site=Site;
	J.ReadyMinute=ReadyMinute;
	J.Stage=EStage::Waiting;
	return J.Serial;
}

void FTownNpcAction::Tick(double Now)
{
	TArray<int64> Ids;
	Jobs.GetKeys(Ids);
	for (int64 Id : Ids)
	{
		if (!Jobs.Contains(Id)) continue; // Another chase can interrupt this job during this tick.
		auto& J=Jobs.FindChecked(Id);
		auto* NPC=R.NPCs.Find(Id);
		if (!NPC || NPC->Instance()!=J.Instance) { End(Id,TEXT("角色已离场")); continue; }
		if (J.Stage==EStage::Waiting)
		{
			// Game minutes may be paused or accelerated. Only the production system declares readiness.
			const auto* Site=R.Production.Sites.IsValidIndex(J.Site) ? &R.Production.Sites[J.Site] : nullptr;
			if (!Site || Site->Owner!=Id || Site->State.ReadyMinute!=J.ReadyMinute ||
				(Site->State.Stage!=ETownSiteStage::Waiting && Site->State.Stage!=ETownSiteStage::Ready))
				End(Id,TEXT("原地块已变化"),ETownWorkResult::Interrupted);
			else if (Site->State.Stage==ETownSiteStage::Ready)
				End(Id,FString::Printf(TEXT("#%d 已成熟"),J.Site),ETownWorkResult::Completed);
			continue;
		}
		if (J.Stage==EStage::Arrived) Execute(*NPC,J,Now);
	}
	for (const auto& Connection : R.Sessions.Connections)
	{
		auto* PC=Connection.Key;
		if (!PC || !PC->CanUseGM()) continue;
		auto* A=R.NPCs.Find(PC->WatchedNpc);
		auto& View=PC->GmProduction;
		if (!A) { if (View.Id) View={}; continue; }
		View.Id=A->Id();
		View.RaidStats=FString::Printf(TEXT("力 %d    体力 %d    案底 %d    %s"),A->GetEffectivePower(),A->Stats().Stamina,A->Stats().Crimes,*R.Combat.Describe(*A));
		View.RaidLast=R.Combat.Last.FindRef(A->Id());
		View.RaidTargets.Reset();
		for (int64 TargetId:PC->GmNpcIds)
		{
			auto* Other=R.NPCs.Find(TargetId);
			View.RaidTargets.Add(Other && Other!=A ? R.Combat.Preview(*A,*Other):FString());
		}
		if (auto* User=R.Sessions.Resolve(PC)) View.RaidTargets.Add(R.Combat.Preview(*A,*User));
		View.Stamina=A->Stats().Stamina;
		View.Summary=Describe(A->Id());
		View.Site=Target(A->Id());
		View.bFoodJob=Active(A->Id()) && View.Site==INDEX_NONE;
		View.bSurvival=R.Survival.Enabled(*A);
		const auto& P=A->Stats();
		const auto& M=P.Meals;
		const auto W=R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
		View.Hearts=FMath::Min(P.Hearts,FTownProfile::MaxHearts-M.Missed);
		const TCHAR* Status=A->IsDead() ? TEXT("死亡") : M.Missed==2 ? TEXT("极度饥饿") :
			M.Missed ? TEXT("饥饿") : TEXT("正常");
		const TCHAR* Meal=!W.Id ? TEXT("暂停进食") : W.Id==M.Fed ? TEXT("已完成") :
			W.Id==M.Grace && View.bSurvival ? TEXT("免罚") : TEXT("未进食");
		View.Meal=FString::Printf(TEXT("%s  ·  %s%s  ·  剩 %s  ·  漏 %d 餐"),Status,W.Name(),Meal,
			*TownMeals::Time(W.End-W.Now),M.Missed);
		const auto* Session=R.Trade.Sessions.Find(A->Instance());
		const auto& Board=R.Trade.Market.Board;
		View.TradeTarget=0;
		if (Session)
			if (auto* TargetActor=R.Characters.FindPublic(Session->Buyer)) View.TradeTarget=TargetActor->Id();
		View.TradeToken=Session ? Session->Talk.Bid.Token : 0;
		View.TradeItem=Session ? Session->Talk.Bid.Item : 0;
		View.TradeStatus=Active(A->Id()) ? View.Summary : R.Trade.Describe(*A);
		View.TradeHistory=R.Trade.History.FindRef(A->Id());
		View.TradeDemand=R.Trade.DemandInfo(*A);
		View.TradeGoods=FString::Printf(TEXT("%d 金     小麦 %d     鲜鱼 %d"),P.Coins,P.CountItem(1),P.CountItem(2));
		View.TradeMarket=FString::Printf(TEXT("散卖  麦 %d / 鱼 %d 金    ·    %d 份起交\n批量  麦 %d 金（余 %d）    鱼 %d 金（余 %d）"),
			R.Trade.ShopPrices.Price(false,1),R.Trade.ShopPrices.Price(false,2),Board.BulkMinimum,
			Board.BulkPrice(1,P.Profession),Board.Left(1),Board.BulkPrice(2,P.Profession),Board.Left(2));
		View.Assets=FString::Printf(TEXT("金币 %d     普通面包 %d     高级面包 %d     体力 %d/%d"),
			P.Coins,P.CountItem(TownMeals::Bread),P.CountItem(TownMeals::Brioche),P.Stamina,FTownProfile::MaxStamina);
		View.Attributes=FString::Printf(TEXT("力 %d → %d     技 %d → %d     %s"),P.Power,A->GetEffectivePower(),
			P.Skill,A->GetEffectiveSkill(),M.Bonus && M.Until>W.Now ?
			*FString::Printf(TEXT("%s加成至 %s"),M.Bonus==1 ? TEXT("力") : TEXT("技"),*TownMeals::Time(M.Until)) : TEXT("无临时加成"));
	}
}

FString FTownNpcAction::Pursue(ATownNpcPawn& A,ATownCharacter& B)
{
	const auto Reason=R.Combat.Check(A,B,false);
	if (!Reason.IsEmpty()) return Reason;
	if (A.Id()==R.NPCs.AfuId && R.Trade.HasBuyer()) return TEXT("阿福正在议价");
	if (Active(A.Id()) && !Cancel(A)) return TEXT("行为执行中");
	R.Trade.Close(A.Instance(),TEXT("已切换行为"));
	R.Movement.Stop(A.Id());
	auto& Job=Jobs.Add(A.Id(),FJob{++Sequence,A.Instance(),ETownWork::Rob,INDEX_NONE});
	Job.Order.TargetInstance=B.Instance();
	Job.MoveId=R.Movement.MoveTo(A,{ETownGoal::Actor,FVector::ZeroVector,B.Instance()});
	return {};
}

void FTownNpcAction::FinishRaid(ATownCharacter& A,const FString& Reason,bool Won)
{
	const auto* J=Jobs.Find(A.Id());
	if (J && J->Instance==A.Instance() && J->Type==ETownWork::Rob && J->Stage==EStage::Executing)
		End(A.Id(),Reason,Won ? ETownWorkResult::Completed : ETownWorkResult::Failed);
}
