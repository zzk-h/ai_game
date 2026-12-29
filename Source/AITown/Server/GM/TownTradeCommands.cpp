#include "Server/GM/TownTradeCommands.h"
#include "Server/GM/TownDebug.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Algo/AllOf.h"

FString TownGM::ReplyToQuote(FTownServerRuntime& Server,ATownNpcPawn& NPC,int32 Count,int32 Ask,int64 Token)
{
	auto& Trade=Server.Trade;
	const auto* Before=Trade.Sessions.Find(NPC.Instance());
	const bool Matching=Before && Token && Before->Talk.Bid.Token==Token;
	// Consume the GM's observed token before stopping the agent, which releases any quote it still owns.
	const FString Message=Trade.Respond(NPC,Count,Ask,Token);
	const auto* After=Trade.Sessions.Find(NPC.Instance());
	if (Matching && (!After || After->Talk.Bid.Token!=Token)) Server.Agents.TakeOver(NPC.Id());
	return Message;
}

bool FTownDebug::TradeCommand(ATownCharacter& User,ATownNpcPawn& NPC,const TArray<FString>& Args)
{
	const auto& Op=Args[1];
	if (Op!=TEXT("sell") && Op!=TEXT("deliver") && Op!=TEXT("market") && Op!=TEXT("tradeinfo") &&
		Op!=TEXT("demand") && Op!=TEXT("inquire") && Op!=TEXT("offer") && Op!=TEXT("accept") && Op!=TEXT("reject")) return false;
	auto* PC=R.Sessions.Receiver(User);
	if (!PC || !PC->CanUseGM()) return true;
	auto Reply=[&](const FString& Msg){
		R.Publish.GM(User,NPC.DisplayName()+TEXT(" · ")+Msg);
		return true;
	};
	PC->WatchedNpc=NPC.Id();
	auto Item=[&](int32 I)->uint8{
		if (!Args.IsValidIndex(I)) return 0;
		return Args[I]==TEXT("fish") ? 2 : Args[I]==TEXT("wheat") ? 1 : 0;
	};
	auto Number=[&](int32 I,int64 Max=9999)->int64{
		int64 N=0;
		if (!Args.IsValidIndex(I) || Args[I].Len()>18 ||
			!Algo::AllOf(Args[I],[](TCHAR C){return C>='0' && C<='9';}) ||
			!LexTryParseString(N,*Args[I]) || N>Max) return 0;
		return N;
	};
	auto& T=R.Trade;
	if (Op==TEXT("tradeinfo")) return Reply(T.Describe(NPC));
	if (Op==TEXT("market"))
	{
		const auto& B=T.Market.Board;
		const auto Role=NPC.Stats().Profession;
		return Reply(FString::Printf(TEXT("麦 %d 金余 %d，鱼 %d 金余 %d，%d 份起交"),
			B.BulkPrice(1,Role),B.Left(1),B.BulkPrice(2,Role),B.Left(2),B.BulkMinimum));
	}
	if (Op==TEXT("demand"))
	{
		if (Args.Num()==3) return Reply(T.DemandInfo(NPC));
		if (Args.Num()==4 && Args[3]==TEXT("clear")) return Reply(T.SetDemand(NPC,0,{}));
		if (Args.Num()!=7 || !Item(3)) return Reply(TEXT("示例 npc demand @ wheat 5 6 8"));
		return Reply(T.SetDemand(NPC,Item(3),{int32(Number(4,500)),int32(Number(5)),int32(Number(6))}));
	}
	if (Op==TEXT("accept") || Op==TEXT("offer") || Op==TEXT("reject"))
	{
		const int32 N=Op==TEXT("offer")?5:Op==TEXT("accept")?4:3;
		if ((Args.Num()!=N && Args.Num()!=N+1) || (N>=4 && !Number(3)) || (N==5 && !Number(4)))
			return Reply(TEXT("请检查数量和单价"));
		const auto* Session=T.Sessions.Find(NPC.Instance());
		const int64 Token=Args.Num()>N ? Number(N,MAX_int64) : Session ? Session->Talk.Bid.Token : 0;
		return Reply(TownGM::ReplyToQuote(R,NPC,N>=4?int32(Number(3)):0,N==5?int32(Number(4)):N==4?0:-1,Token));
	}
	int64 Job=0;
	if (Op==TEXT("inquire"))
	{
		auto* B=R.NPCs.Find(Number(3,MAX_int64));
		if (!B || B==&NPC || B->IsDead() || Args.Num()!=5 || !Item(4)) return Reply(TEXT("请选择其他存活居民和物资"));
		Job=R.Actions.Inquire(NPC,*B,Item(4));
	}
	else
	{
		if (Args.Num()!=5 || !Item(3) || !Number(4)) return Reply(TEXT("示例 npc sell @ wheat 3"));
		Job=R.Actions.Sell(NPC,Item(3),int32(Number(4)),Op==TEXT("deliver"));
	}
	if (Job) R.Agents.TakeOver(NPC.Id());
	return Reply(Job ? FString(TEXT("已接取，请查看交易状态")) :
		R.Actions.Active(NPC.Id()) ? FString(TEXT("当前行为执行中")) : R.Actions.Describe(NPC.Id()));
}
