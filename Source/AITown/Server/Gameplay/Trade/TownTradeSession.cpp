#include "Server/Gameplay/Trade/TownTrade.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Engine/World.h"

void FTownTrade::Say(ATownCharacter& A,const FString& Text)
{
	if (auto* NPC=Cast<ATownNpcPawn>(&A))
	{
		NPC->TradingLine=Text;
		NPC->TradingUntil=R.State().GetServerWorldTimeSeconds()+3.5;
		NPC->ForceNetUpdate();
	}
}

void FTownTrade::Face(ATownCharacter& A,ATownCharacter& B)
{
	const auto Delta=(B.GetActorLocation()-A.GetActorLocation()).GetSafeNormal2D();
	if (Delta.IsNearlyZero()) return;
	if (A.IsA<ATownNpcPawn>()) A.SetActorRotation(Delta.Rotation());
	B.SetActorRotation((-Delta).Rotation());
}

bool FTownTrade::HasBuyer()
{
	for (const auto& Pair:Sessions)
		if (auto* B=R.Characters.FindPublic(Pair.Value.Buyer); B && B->Id()==R.NPCs.AfuId) return true;
	return false;
}

void FTownTrade::Close(int64 Seller,const FString& Reason)
{
	if (!Sessions.Remove(Seller)) return;
	if (auto* A=R.Characters.FindPublic(Seller); A && A->IsA<ATownNpcPawn>())
		Results.Add(A->Id(),Reason);
}

void FTownTrade::Interrupt(int64 Instance)
{
	Close(Instance,TEXT("交易已中断"));
	TArray<int64> Keys;
	for (const auto& Pair:Sessions)
		if (Pair.Value.Buyer==Instance) Keys.Add(Pair.Key);
	for (auto Key:Keys) Close(Key,TEXT("买家状态已变化"));
}

void FTownTrade::TickSessions(double Now)
{
	for (auto It=Cooldowns.CreateIterator(); It; ++It)
		if (It.Value()<=Now) It.RemoveCurrent();
	for (auto It=Sessions.CreateIterator(); It; ++It)
	{
		const auto& Session=It.Value();
		auto* A=R.Characters.FindPublic(Session.Seller);
		auto* B=R.Characters.FindPublic(Session.Buyer);
		const TCHAR* Why=nullptr;
		if (!A || !B || !A->CanStartAction() || !B->CanStartAction()) Why=TEXT("交易中断");
		else if (Now>=Session.Expires) Why=TEXT("报价已过期");
		else if (FVector::Dist(A->GetActorLocation(),B->GetActorLocation())>R.State().Duel().Rules.Radius)
			Why=TEXT("已离开交易范围");
		else if (B->Version()!=Session.Talk.Bid.Version) Why=TEXT("买家状态变化，请重新询价");
		if (Why)
		{
			if (A && A->IsA<ATownNpcPawn>()) Results.Add(A->Id(),Why);
			It.RemoveCurrent();
		}
	}
}

FString FTownTrade::SetDemand(ATownNpcPawn& Buyer,uint8 Item,FTownDemand Demand)
{
	if (Buyer.Id()==R.NPCs.AfuId) return TEXT("阿福按世界采购单自动报价");
	if (Buyer.IsDead() || R.Writes.Busy(Buyer.Id())) return TEXT("买家状态不可用或正在结算");
	if (Item && ((Item!=1 && Item!=2) || Demand.Left<1 || Demand.Left>500 || Demand.Price<1 ||
		Demand.Maximum<Demand.Price || Demand.Maximum>9999)) return TEXT("数量 1–500，初价 ≤ 上限 ≤ 9999");
	TArray<int64> Old;
	for (const auto& Pair:Sessions)
		if (Pair.Value.Buyer==Buyer.Instance() && (!Item || Pair.Value.Talk.Bid.Item==Item)) Old.Add(Pair.Key);
	for (auto Key:Old) Close(Key,TEXT("收购意愿已变，请重新询价"));
	if (!Item) Demands.Remove(Buyer.Id());
	else Demands.FindOrAdd(Buyer.Id()).Add(Item,Demand);
	return DemandInfo(Buyer);
}

FString FTownTrade::DemandInfo(const ATownNpcPawn& A) const
{
	if (A.Id()==R.NPCs.AfuId) return TEXT("阿福按世界采购单和库存报价");
	FString Info;
	if (const auto* List=Demands.Find(A.Id()))
		for (uint8 I=1;I<=2;++I)
			if (const auto* D=List->Find(I); D && D->Left>0)
				Info+=FString::Printf(TEXT("%s余 %d · %d–%d 金    "),FTownProfile::ItemName(I),D->Left,D->Price,D->Maximum);
	return Info.IsEmpty() ? FString(TEXT("暂无个人收购意愿")) : Info;
}

FString FTownTrade::Describe(const ATownNpcPawn& A) const
{
	if (const auto* Session=Sessions.Find(A.Instance()))
		if (const auto* B=R.Characters.FindPublic(Session->Buyer))
		{
			const auto& Q=Session->Talk.Bid;
			return FString::Printf(TEXT("%s · %s %d 金/份 · %s %d · 余 %d 秒"),*B->DisplayName(),
				FTownProfile::ItemName(Q.Item),Q.Offer,Q.Fixed()?TEXT("定量"):TEXT("可卖"),
				Q.Fixed()?Q.LockedCount:Q.Limit(A.Stats()),FMath::Max(0,FMath::CeilToInt32(Session->Expires-R.World()->GetTimeSeconds())));
		}
	if (const auto* Result=Results.Find(A.Id())) return *Result;
	return TEXT("待命");
}

void FTownTrade::Bargain(ATownCharacter& Actor,int64 Request,uint8 Item,int32 Count,int32 Ask,int64 Token)
{
	auto* Buyer=R.NPCs.Afu();
	if (!Buyer) return R.Publish.Bid(Actor,Request,{},TEXT("商人暂不可用"));
	Negotiate(Actor,*Buyer,Item,Count,Ask,Token,[this,Instance=Actor.Instance(),Request](const FTownBid& Bid,const FString& Msg,bool) {
		if (auto* A=R.Characters.FindPublic(Instance)) R.Publish.Bid(*A,Request,Bid,Msg);
	});
}

FString FTownTrade::Respond(ATownNpcPawn& A,int32 Count,int32 Ask,int64 Token,FResult Done)
{
	auto Finish=[&](bool OK,const FString& Message) {
		if (Done) Done(OK,Message);
		return Message;
	};
	const auto* Session=Sessions.Find(A.Instance());
	if (!Session || !Token || Session->Talk.Bid.Token!=Token) return Finish(false,TEXT("没有有效报价，请重新询价"));
	if (Ask<0)
	{
		Close(A.Instance(),TEXT("已放弃交易"));
		Say(A,TEXT("下次再谈"));
		return Finish(true,Describe(A));
	}
	auto* B=Cast<ATownNpcPawn>(R.Characters.FindPublic(Session->Buyer));
	if (!B) return Finish(false,TEXT("买家已离场"));
	const int64 Id=A.Id();
	Negotiate(A,*B,Session->Talk.Bid.Item,Count,Ask,Token,[this,Id,Done=MoveTemp(Done)](const FTownBid& Bid,const FString& Text,bool OK){
		const FString Message=Text.IsEmpty()?Bid.Speech:Text;
		Results.Add(Id,Message);
		if (Done) Done(OK,Message);
	});
	return Results.FindRef(Id);
}

void FTownTrade::Negotiate(ATownCharacter& A,ATownNpcPawn& B,uint8 Item,int32 Count,int32 Ask,int64 Token,FBidResult Reply)
{
	const double Now=R.World()->GetTimeSeconds();
	R.Calendar.AdvanceClock(Now);
	const int64 Key=A.Instance(), Buyer=B.Id();
	const bool MarketBuyer=Buyer==R.NPCs.AfuId;
	const auto& E=R.State().Duel();
	auto Fail=[&](const FString& Why){ Reply({},Why,false); };
	if (&A==&B || (Item!=1 && Item!=2) || FVector::Dist(A.GetActorLocation(),B.GetActorLocation())>E.Rules.Radius)
		return Fail(TEXT("请靠近另一位居民"));
	if (R.Blocked(A) || R.Blocked(B) ||
		((MarketBuyer || A.Id()==R.NPCs.AfuId) && R.Combat.Busy(R.NPCs.AfuId)) ||
		(MarketBuyer && Market.Board.Day!=R.Calendar.Clock.Now().Day()))
		return Fail(TEXT("暂时无法交易，请重新询价"));
	const auto CoolKey=FString::Printf(TEXT("%lld:%lld:%d"),A.Id(),Buyer,int32(Item));
	const double Left=Cooldowns.FindRef(CoolKey)-Now;
	if (Left>0) return Fail(FString::Printf(TEXT("已谢绝，%d 秒后再谈"),FMath::CeilToInt32(Left)));
	auto* Previous=Sessions.Find(Key);
	const bool Reuse=Previous && Previous->Buyer==B.Instance() && Previous->Talk.Bid.Item==Item &&
		Previous->Expires>Now && Previous->Talk.Bid.Version==B.Version();
	if (!Reuse && Ask>=0)
	{
		Close(Key,TEXT("报价失效"));
		return Fail(TEXT("报价失效，请重新询价"));
	}
	if (!Reuse)
	{
		Close(Key,{});
		FTownTradeSession New;
		New.Seller=Key;
		New.Buyer=B.Instance();
		if (MarketBuyer) New.Talk.Open(Item,Snapshot(),++NewToken,ShopPrices.Price(false,Item));
		else
		{
			const auto* List=Demands.Find(Buyer);
			const auto D=List ? List->FindRef(Item) : FTownDemand{};
			New.Talk.OpenPersonal(Item,B.Stats(),B.DisplayName(),B.Version(),++NewToken,D.Left,D.Price,D.Maximum);
		}
		if (!New.Talk.Bid.Available)
		{
			Say(B,TEXT("暂时不收"));
			if (A.IsA<ATownNpcPawn>()) return Fail(New.Talk.Bid.Speech);
			return Reply(New.Talk.Bid,{},false);
		}
		// Do not cancel an unrelated production or purchase order to answer an inquiry.
		if (R.Actions.Active(Buyer)) return Fail(TEXT("买家正在执行任务"));
		R.Movement.Stop(Buyer,ETownMoveResult::Interrupted);
		Sessions.Add(Key,MoveTemp(New));
	}
	auto& Session=Sessions.FindChecked(Key);
	auto& Talk=Session.Talk;
	auto& Q=Talk.Bid;
	if (Ask>=0 && Token!=Q.Token) return Reply(Q,TEXT("报价有变化，请重新确认"),false);
	Session.Expires=Now+60.;
	Face(A,B);
	if (Ask<0)
	{
		if (A.IsA<ATownNpcPawn>()) History.Add(A.Id(),Q.History);
		Say(A,FString::Printf(TEXT("%s收吗？"),FTownProfile::ItemName(Item)));
		Say(B,FString::Printf(TEXT("%d 金一份"),Q.Offer));
		return Reply(Q,{},true);
	}
	if (Count<1 || Count>Q.Limit(A.Stats()) || (Q.Fixed() && Q.LockedCount!=Count))
		return Reply(Q,TEXT("请检查物资和约定数量"),false);
	if (Ask>0)
	{
		if (!Talk.Quote(Count,Ask)) return Reply(Q,TEXT("已谈妥或还价无效"),false);
		Q.Token=++NewToken;
		if (A.IsA<ATownNpcPawn>()) History.Add(A.Id(),Q.History.Replace(TEXT("你 "),*FString(A.DisplayName()+TEXT(" "))));
		Say(A,FString::Printf(TEXT("%d 金如何？"),Ask));
		Say(B,Q.bRefused ? FString(TEXT("下次再谈")) : FString::Printf(TEXT("%s %d 金"),Q.Fixed()?TEXT("就定"):TEXT("出价"),Q.Offer));
		if (Q.bRefused)
		{
			Cooldowns.Add(CoolKey,Now+MarketRules.RefusalSeconds);
			const auto Final=Q;
			Close(Key,TEXT("议价未达成"));
			return Reply(Final,{},false);
		}
		return Reply(Q,{},true);
	}
	auto Seller=A.Snapshot();
	FTownWrite Write;
	if (MarketBuyer)
	{
		auto Next=Snapshot();
		if (!TownMarket::Exchange(Seller.Profile,Next,Q,Count,R.Calendar.Clock.Now().TotalMinutes,MarketRules))
			return Fail(TEXT("收购条件变化，请重新询价"));
		Write.SetMerchant(B,Next);
	}
	else
	{
		const auto* List=Demands.Find(Buyer);
		auto Next=B.Snapshot();
		if (!List || List->FindRef(Item).Left<Count ||
			!TownMarket::Transfer(Seller.Profile,Next.Profile,Q,B.Version(),Count))
			return Fail(TEXT("收购条件变化，请重新询价"));
		Write.Characters.Add(MoveTemp(Next));
	}
	Write.Characters.Add(MoveTemp(Seller));
	const int32 Sum=Count*Q.Offer;
	Close(Key,TEXT("已提交成交请求"));
	R.Writes.Submit(&A,MoveTemp(Write),[this,Buyer,MarketBuyer,Item,Count,Sum,Reply=MoveTemp(Reply)]
		(FTownServerRuntime& S,ATownCharacter* SellerActor,bool OK)
	{
		if (!OK) return Reply({},TEXT("交易未确认，请重新询价"),false);
		if (!MarketBuyer)
			if (auto* List=Demands.Find(Buyer))
				if (auto* D=List->Find(Item)) D->Left-=Count;
		const auto* Goods=FTownProfile::ItemName(Item);
		const auto Receipt=FString::Printf(TEXT("已售出%s ×%d，获得 %d 金币"),Goods,Count,Sum);
		if (SellerActor) Say(*SellerActor,FString::Printf(TEXT("+%d 金"),Sum));
		if (auto* Target=R.NPCs.Find(Buyer))
		{
			Say(*Target,FString::Printf(TEXT("%s +%d"),Goods,Count));
			Results.Add(Buyer,FString::Printf(TEXT("收购%s ×%d · 支付 %d 金"),Goods,Count,Sum));
		}
		UE_LOG(LogTemp,Display,TEXT("[Exchange] buyer=%lld item=%d count=%d total=%d"),Buyer,Item,Count,Sum);
		Reply({},Receipt,true);
	});
}
