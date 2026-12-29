#include "Server/Gameplay/Action/TownNpcAction.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/World/TownWalkMap.h"
#include "Engine/World.h"

int64 FTownNpcAction::Sell(ATownNpcPawn& NPC,uint8 Item,int32 Quantity,bool Bulk)
{
	FOrderData Order;
	Order.Item=Item;
	Order.Quantity=Quantity;
	auto Prices=R.Trade.ShopPrices;
	Prices.Role=NPC.Stats().Profession;
	Order.Quote=Prices.Price(false,Item,Bulk);
	Order.Day=R.Calendar.Clock.Now().Day();
	return StartOrder(NPC,Bulk ? ETownWork::Deliver : ETownWork::Sell,Order);
}

int64 FTownNpcAction::Inquire(ATownNpcPawn& NPC,ATownNpcPawn& Buyer,uint8 Item)
{
	if (&NPC==&Buyer || Buyer.IsDead() || (Item!=1 && Item!=2)) return 0;
	FOrderData Order;
	Order.Item=Item;
	Order.TargetInstance=Buyer.Instance();
	return StartOrder(NPC,ETownWork::Inquire,Order);
}

int64 FTownNpcAction::StartOrder(ATownNpcPawn& NPC, ETownWork Type, FOrderData Order)
{
	const int64 Id=NPC.Id();
	const auto* Current=Jobs.Find(Id);
	if (Current && Current->Stage==EStage::Executing) return 0;
	auto Reject=[&](const FString& Text)->int64 { Last.Add(Id,Text); return 0; };
	if (NPC.IsDead()) return Reject(TEXT("居民已死亡"));
	if (!NPC.CanStartAction() || R.Survival.bRefillDue ||
		(Id==R.NPCs.AfuId && (R.Combat.Busy(R.NPCs.AfuId) || R.Trade.HasBuyer())))
		return Reject(TEXT("居民忙碌中"));
	const bool Buy=Type==ETownWork::BuyFood;
	const bool Shop=Buy || Type==ETownWork::Sell || Type==ETownWork::Deliver;
	if (Shop)
	{
		auto Prices=R.Trade.ShopPrices;
		Prices.Role=NPC.Stats().Profession;
		const auto Error=Prices.Check(NPC.Stats(),Buy,Order.Item,Order.Quantity,Order.Quote,Type==ETownWork::Deliver);
		if (!Error.IsEmpty()) return Reject(Error);
	}
	const auto* Prior=R.Trade.Sessions.Find(NPC.Instance());
	if (Type!=ETownWork::Inquire || !Prior || Prior->Buyer!=Order.TargetInstance || Prior->Talk.Bid.Item!=Order.Item)
		R.Trade.Close(NPC.Instance(),TEXT("已切换行为"));
	if (Type>=ETownWork::Sell)
	{
		R.Trade.Results.Remove(Id);
		R.Trade.History.Remove(Id);
	}
	if (Current) Cancel(NPC);
	else R.Movement.Stop(Id);
	auto& Job=Jobs.Add(Id,FJob{++Sequence,NPC.Instance(),Type,INDEX_NONE});
	Job.Order=Order;
	if (Type==ETownWork::Inquire)
		Job.MoveId=R.Movement.MoveTo(NPC,{ETownGoal::Actor,FVector::ZeroVector,Order.TargetInstance});
	else if (Shop && !R.World()->GetSubsystem<UTownWalkMap>()->AtShop(NPC.GetActorLocation()))
		Job.MoveId=R.Movement.MoveTo(NPC,{ETownGoal::Shop});
	else
	{
		Job.Stage=EStage::Arrived;
		Job.Deadline=R.World()->GetTimeSeconds()+10.;
	}
	return Job.Serial;
}

int64 FTownNpcAction::ReplyToBid(ATownNpcPawn& NPC,int64 Buyer,int64 Token,int32 Count,int32 Ask)
{
	const auto* Session=R.Trade.Sessions.Find(NPC.Instance());
	if (Active(NPC.Id()) || R.Blocked(NPC) || !Session || !Token || Session->Buyer!=Buyer ||
		Session->Talk.Bid.Token!=Token) return 0;
	const auto Type=Ask<0 ? ETownWork::Decline : Ask>0 ? ETownWork::CounterOffer : ETownWork::Accept;
	auto& J=Jobs.Add(NPC.Id(),FJob{++Sequence,NPC.Instance(),Type,INDEX_NONE});
	J.Order.TargetInstance=Buyer;
	J.Order.Item=Session->Talk.Bid.Item;
	J.Order.Token=Token;
	J.Order.Quantity=Count;
	J.Order.Quote=Ask;
	// Defer even synchronous replies until the caller owns the serial.
	J.Stage=EStage::Arrived;
	J.Deadline=R.World()->GetTimeSeconds()+10.;
	return J.Serial;
}

void FTownNpcAction::ExecuteOrder(ATownNpcPawn& NPC, FJob& Job)
{
	if (Job.Order.Token)
	{
		const auto& O=Job.Order;
		const auto* Session=R.Trade.Sessions.Find(NPC.Instance());
		if (!Session || Session->Buyer!=O.TargetInstance || Session->Talk.Bid.Token!=O.Token)
			return End(NPC.Id(),TEXT("报价失效"));
		Job.Stage=EStage::Executing;
		R.Trade.Respond(NPC,O.Quantity,O.Quote,O.Token,[this,Id=NPC.Id(),Serial=Job.Serial](bool OK,const FString& Message) {
			if (Owns(Id,Serial)) End(Id,Message,OK ? ETownWorkResult::Completed : ETownWorkResult::Rejected);
		});
		return;
	}
	if (Job.Type==ETownWork::Inquire)
	{
		auto* Target=Cast<ATownNpcPawn>(R.Characters.FindPublic(Job.Order.TargetInstance));
		if (!Target || Target->IsDead()) return End(NPC.Id(),TEXT("交易对象不可用"));
		if (R.Writes.Busy(Target->Id()) || R.Survival.NeedsSettlement(*Target)) return;
		Job.Stage=EStage::Executing;
		R.Trade.Negotiate(NPC,*Target,Job.Order.Item,0,-1,0,[this,Id=NPC.Id(),Serial=Job.Serial](const FTownBid& Q,const FString& Msg,bool OK) {
			const auto* Current=Jobs.Find(Id);
			if (Current && Current->Serial==Serial) End(Id,Msg.IsEmpty()?Q.Speech:Msg,
				OK && Q.Available ? ETownWorkResult::Completed : ETownWorkResult::Rejected);
		});
		return;
	}
	if (Job.Type==ETownWork::Deliver && R.Calendar.Clock.Now().Day()!=Job.Order.Day)
		return End(NPC.Id(),TEXT("采购已跨日，请重新交货"));
	Job.Stage=EStage::Executing;
	const bool Buy=Job.Type==ETownWork::BuyFood;
	const auto Order=Job.Order;
	auto Done=[this,Id=NPC.Id(),Serial=Job.Serial,Buy,Order](bool OK,const FString& Text) {
		const auto* Current=Jobs.Find(Id);
		if (!Current || Current->Serial!=Serial) return;
		auto* A=R.NPCs.Find(Id);
		if (OK && A && Current->Type>=ETownWork::Sell)
			R.Trade.Say(*A,FString::Printf(TEXT("+%d 金"),Order.Quantity*Order.Quote));
		else if (OK && A && A->Instance()==Current->Instance)
		{
			A->FoodIcon=Order.Item;
			A->bPurchased=Buy;
			A->FoodUntil=R.State().GetServerWorldTimeSeconds()+2.;
			A->ForceNetUpdate();
		}
		End(Id,OK ? Text : FString(TEXT("未完成 · "))+Text,OK ? ETownWorkResult::Completed : ETownWorkResult::Failed);
	};
	// Both interfaces may reject synchronously. Do not touch Job after dispatch.
	if (Job.Type!=ETownWork::Eat) R.Trade.Trade(NPC,Job.Serial,Buy,Order.Item,Order.Quantity,Order.Quote,Job.Type==ETownWork::Deliver,MoveTemp(Done));
	else R.Survival.Eat(NPC,Order.Item,Order.Choice,Order.Meal,MoveTemp(Done));
}
