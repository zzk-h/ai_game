#include "TownServer.h"
#include "TownWalkMap.h"
#include "Engine/World.h"

FTownMerchant FTownTrade::Snapshot() const
{
	const auto* NPC = R.NPCs.Afu();
	check(NPC);
	return {NPC->Stats(), NPC->Version(), NPC->SafeUntil, Market};
}
void FTownTrade::ApplyMarket(const FTownMarket& Data)
{
	Market = Data;
	Market.Board.Bonus = MarketRules.Bonus;
	Market.Board.BulkMinimum = MarketRules.BulkMinimum;
}
void FTownTrade::WriteMarket(FTownMerchant Next, ATownCharacter* Sender)
{
	const int64 Instance = Sender ? Sender->Instance() : 0;
	FTownWrite W;
	W.Merchant = MoveTemp(Next);
	R.Writes.Submit(nullptr, MoveTemp(W),
	                [Instance](FTownServerRuntime& S, ATownCharacter*, bool OK)
	                {
		                if (!OK)
			                S.Trade.MarketRetry = S.World()->GetTimeSeconds() + 3;
		                else if (S.NPCs.Afu())
		                {
			                const auto M = S.Trade.Snapshot();
			                const auto& B = M.Market.Board;
			                UE_LOG(LogTemp, Display,
			                       TEXT("[Market] day=%lld wheat=%d@%d fish=%d@%d wallet=%d cargo=%d/%d"), B.Day,
			                       B.Left(1), B.Price[0], B.Left(2), B.Price[1], M.Data.Coins, M.Market.Cargo[0],
			                       M.Market.Cargo[1]);
		                }
		                if (auto* A = S.Characters.FindPublic(Instance))
			                S.Publish.GM(*A, OK ? TEXT("采购与商人数据已保存") : TEXT("保存失败"));
	                });
}
void FTownTrade::CommitSale(ATownCharacter& Actor, FTownResident Seller, FTownMerchant Next, int64 Request,
                            FString Receipt, bool ToNPC)
{
	FTownWrite W;
	W.Player = MoveTemp(Seller);
	W.Merchant = MoveTemp(Next);
	R.Writes.Submit(&Actor, MoveTemp(W),
	                [Request, Receipt, ToNPC](FTownServerRuntime& S, ATownCharacter* A, bool OK)
	                {
		                if (!A)
			                return;
		                const FString Msg = OK ? Receipt : FString(TEXT("未确认成交，请刷新报价"));
		                if (ToNPC)
			                S.Publish.Bid(*A, Request, {}, Msg);
		                else
			                S.Publish.Sale(*A, Request, Msg, OK ? A->Stats().Coins : INDEX_NONE);
		                UE_LOG(LogTemp, Display, TEXT("[Market] sale npc=%d %s balance=%d"), ToNPC, *Msg,
		                       A->Stats().Coins);
	                });
}
void FTownTrade::TickMarket(double Now)
{
	if (!R.NPCs.Afu() || R.Writes.MerchantBusy() || Now < MarketRetry)
		return;
	const auto Time = R.Calendar.Clock.Now();

	const bool Fresh = Market.Board.Day != Time.Day();
	if (!Fresh && (!Market.Due || Market.Due > Time.TotalMinutes))
		return;
	if (Fresh)
		for (auto It = Talks.CreateIterator(); It; ++It)
			if (It.Value().BlockedUntil <= Now)
				It.RemoveCurrent();
	auto Next = Snapshot();
	if (Fresh)
		Next.Market.Refresh(Time.Day(), MarketRules);
	if (TownMarket::Deliver(Next, Time.TotalMinutes, MarketRules) || Fresh)
		WriteMarket(Next);
	else
		Market.Due = Next.Market.Due;
}

bool FTownTrade::MarketGM(ATownCharacter& Actor, const FString& Arg)
{
	if (!Arg.StartsWith(TEXT("market ")))
		return false;
	auto Reply = [&](const FString& S)
	{
		R.Publish.GM(Actor, S);
		return true;
	};
	if (!R.NPCs.Afu() || !Market.Board.Day || R.Writes.MerchantBusy())
		return Reply(TEXT("商人忙碌中"));
	auto N = Snapshot();
	auto& B = N.Market.Board;
	if (Arg == TEXT("market info"))
		return Reply(FString::Printf(TEXT("麦 %d×%d  鱼 %d×%d  阿福 %d 金  待交 %d/%d"), B.Left(1), B.Price[0],
		                             B.Left(2), B.Price[1], N.Data.Coins, N.Market.Cargo[0], N.Market.Cargo[1]));
	if (Arg == TEXT("market clear"))
	{
		for (int I = 1; I <= 2; ++I)
			Talks.Remove(Actor.Id() + FString::Printf(TEXT(":%d"), I));
		return Reply(TEXT("个人议价记录及冷却已清除"));
	}
	if (Arg == TEXT("market refresh"))
		N.Market.Refresh(R.Calendar.Clock.Now().Day(), MarketRules);
	else if (Arg == TEXT("market deliver"))
	{
		N.Market.Due = 1;
		if (N.Market.Cargo[0] + N.Market.Cargo[1] == 0 ||
		    !TownMarket::Deliver(N, FMath::Max<int64>(R.Calendar.Clock.Now().TotalMinutes, 1), MarketRules))
			return Reply(FString::Printf(TEXT("同类库存和订单余量均须达到 %d 份"), B.BulkMinimum));
	}
	else
	{
		TArray<FString> V;
		Arg.ParseIntoArrayWS(V);
		auto Num = [&](int I)
		{
			return V.IsValidIndex(I) && V[I].Len() <= 5 && V[I].IsNumeric() && !V[I].Contains(TEXT("."))
			           ? FCString::Atoi(*V[I])
			           : -1;
		};
		const int32 Count = Num(2), Price = Num(3);
		if (V.Num() == 3 && V[1] == TEXT("cash") && Count >= 0)
			N.Data.Coins = Count;
		else if (V.Num() == 4 && (V[1] == TEXT("fish") || V[1] == TEXT("wheat")) && Count >= 0 && Count <= 500 &&
		         Price >= 2 && Price <= 1000)
		{
			const int Index = V[1] == TEXT("fish") ? 1 : 0;
			B.Units[Index] = Count;
			B.Price[Index] = Price;
		}
		else
			return Reply(TEXT("示例 market fish 20 10 或 market cash 50"));
	}
	WriteMarket(N, &Actor);
	return true;
}

void FTownTrade::Bargain(ATownCharacter& Actor, int64 Request, uint8 Item, int32 Count, int32 Ask, int64 Token)
{
	if (!R.NPCs.Afu())
		return R.Publish.Bid(Actor, Request, {}, TEXT("商人暂不可用"));
	const auto Merchant = Snapshot();
	const auto& E = R.State().Duel();
	auto Fail = [&](const TCHAR* Text) { R.Publish.Bid(Actor, Request, FTownBid{}, Text); };
	const double Now = R.World()->GetTimeSeconds();
	R.Calendar.AdvanceClock(Now);
	if (Actor.IsDead() || !E.Merchant || E.Merchant.Get() == &Actor || (Item != 1 && Item != 2) ||
	    FVector::DistSquared(Actor.GetActorLocation(), E.Merchant->GetActorLocation()) >
	        FMath::Square(double(E.Rules.Radius)))
		return Fail(TEXT("请靠近阿福后再交易"));
	if (E.bBusy || E.Fallen == E.Merchant || R.Blocked(Actor) ||
	    Merchant.Market.Board.Day != R.Calendar.Clock.Now().Day())
		return Fail(TEXT("暂时无法交易，请重新询价"));
	const auto Key = Actor.Id() + FString::Printf(TEXT(":%d"), int32(Item));
	auto& Talk = Talks.FindOrAdd(Key);
	auto& Q = Talk.Bid;
	if (Talk.BlockedUntil > Now)
	{
		auto Refused = Q;
		Refused.Speech =
		    FString::Printf(TEXT("这批先不谈了，%d 秒后再来吧。"), FMath::CeilToInt32(Talk.BlockedUntil - Now));
		return R.Publish.Bid(Actor, Request, Refused, {});
	}
	const bool Changed = !Q.Token || Q.Version != Merchant.Revision || Q.bRefused;
	if (Changed)
		Talk.Open(Item, Merchant, ++NewToken, ShopPrices.Price(false, Item));
	if (Ask < 0 || Changed || Token != Q.Token)
		return R.Publish.Bid(Actor, Request, Q, Ask < 0 ? TEXT("") : TEXT("报价有变化，请重新确认"));
	if (Count < 1 || Count > Q.Limit(Actor.Stats()))
		return R.Publish.Bid(Actor, Request, Q, TEXT("请检查数量或背包库存"));
	if (Ask > 0)
	{
		if (!Talk.Quote(Count, Ask))
			return R.Publish.Bid(Actor, Request, Q, TEXT("要价须高于阿福的报价，最高 9999 金"));
		if (Q.bRefused)
			Talk.BlockedUntil = Now + MarketRules.RefusalSeconds;
		Q.Token = ++NewToken;
		return R.Publish.Bid(Actor, Request, Q, {});
	}
	auto Player = Actor.Snapshot();
	auto Next = Merchant;
	if (!TownMarket::Exchange(Player.Profile, Next, Q, Count, R.Calendar.Clock.Now().TotalMinutes, MarketRules))
		return R.Publish.Bid(Actor, Request, Q, TEXT("交易条件不满足，请检查数量或余额"));
	const FString Receipt =
	    FString::Printf(TEXT("已售出%s × %d，获得 %d 金币"), FTownProfile::ItemName(Item), Count, Count * Q.Offer);
	Q.Token = ++NewToken;
	CommitSale(Actor, MoveTemp(Player), MoveTemp(Next), Request, Receipt, true);
}

void FTownTrade::Trade(ATownCharacter& Actor, int64 Request, bool bBuy, uint8 Item, int32 Quantity, int32 Quote,
                       bool bBulk)
{

	auto Reject = [&](const FString& Reason) { R.Publish.Sale(Actor, Request, Reason, INDEX_NONE); };
	if (!R.World()->GetSubsystem<UTownWalkMap>()->AtShop(Actor.GetActorLocation()))
		return Reject(TEXT("请靠近商店正门"));
	R.Calendar.AdvanceClock(R.World()->GetTimeSeconds());
	if (Actor.Stats().Dead())
		return Reject(TEXT("本次生存已结束"));
	if (R.Blocked(Actor))
		return Reject(TEXT("正在处理其他操作，请稍后重试"));
	FTownResident Next = Actor.Snapshot();
	if (bBulk && (!R.NPCs.Afu() || Market.Board.Day != R.Calendar.Clock.Now().Day() || R.Writes.MerchantBusy()))
		return Reject(TEXT("采购单更新中，请稍后再试"));
	auto Prices = ShopPrices;
	Prices.Role = Actor.Stats().Profession;
	const FString Error = Prices.Apply(Next.Profile, bBuy, Item, Quantity, Quote, bBulk);
	if (!Error.IsEmpty())
		return Reject(Error);
	const FString Receipt =
	    FString::Printf(TEXT("%s%s ×%d  ·  金币 %+d"),
	                    bBuy    ? TEXT("已购买")
	                    : bBulk ? TEXT("已交付")
	                            : TEXT("已出售"),
	                    FTownProfile::ItemName(Item), Quantity, Next.Profile.Coins - Actor.Stats().Coins);
	if (bBulk)
	{
		auto Updated = Snapshot();
		Updated.Market.Board.Units[Item - 1] -= Quantity;
		CommitSale(Actor, MoveTemp(Next), MoveTemp(Updated), Request, Receipt, false);
	}
	else
		R.Writes.Save(Actor, MoveTemp(Next),
		              [Request, Receipt](FTownServerRuntime& S, ATownCharacter* A, bool OK)
		              {
			              if (A)
				              S.Publish.Sale(*A, Request, OK ? Receipt : FString(TEXT("交易未确认")),
				                             OK ? A->Stats().Coins : INDEX_NONE);
		              });
}
