#include "Shared/Network/TownPlayerController.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownCharacter.h"
#include "Engine/World.h"

void ATownPlayerController::ServerEntry_Implementation(const FString& Name, const FString& Code, bool bRegister)
{
	if (GetWorld()->GetTimeSeconds() < NextRequest)
	{
		ClientEntryReply(TEXT("操作太快，请稍后再试"), false);
		return;
	}
	NextRequest = GetWorld()->GetTimeSeconds() + 0.35;
	if (auto* GM = FTownServerRuntime::From(GetWorld())) GM->Sessions.EnterTown(this, Name, Code, bRegister);
}

void ATownPlayerController::ServerSayToNpc_Implementation(int64 Target,int64 Seq,const FTownDialogueText& Text)
{
	if (auto* S=FTownServerRuntime::From(GetWorld())) S->Agents.Say(*this,Target,Seq,Text.Value);
}

void ATownPlayerController::ServerWatchAgent_Implementation(int64 Id)
{
	WatchedAgent=0;
	GmAgent={};
	if (!Id || !CanUseGM()) return;
	auto* S=FTownServerRuntime::From(GetWorld());
	if (S && S->Sessions.Resolve(this) && S->NPCs.Find(Id) && S->Agents.Find(Id))
		WatchedAgent=Id; // Coalesce changes. Only the manager builds snapshots on its refresh timer.
}

void ATownPlayerController::ServerGM_Implementation(const FString& Command)
{
	if (!bGMAllowed || Command.Len() > 80) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextGMRequest) { ClientGMReply(TEXT("操作太快，请稍后重试")); return; }
	NextGMRequest = Now + 0.15;
	if (auto* Mode = FTownServerRuntime::From(GetWorld()))
		Mode->Debug.RunGM(this, Command);
}

void ATownPlayerController::ServerTrade_Implementation(int64 Request, bool bBuy, uint8 Item, int32 Count, int32 Quote,bool bOrder)
{
	// Reliable ordered RPCs. Consume each sequence number only once in this session.
	if (Request<=LastTradeRequest) return;
	LastTradeRequest=Request;
	const double Now=GetWorld()->GetTimeSeconds();
	auto* Mode=FTownServerRuntime::From(GetWorld());
	if (!Mode || Now<NextTradeTime)
	{
		ClientTradeResult(Request,TEXT("请稍后重试"),INDEX_NONE);
		return;
	}
	NextTradeTime=Now+.2;
	if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Trade.Trade(*Actor,Request,bBuy,Item,Count,Quote,bOrder);
}

void ATownPlayerController::ServerFarm_Implementation(int32 Index, bool bHarvest)
{
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextFarmRequest) return;
	NextFarmRequest = Now + .25;
	if (auto* Mode=FTownServerRuntime::From(GetWorld())) if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Production.UsePlot(*Actor,Index,bHarvest);
}

void ATownPlayerController::ServerEat_Implementation(uint8 Item,uint8 Choice,int64 Expected)
{
	const double Now=GetWorld()->GetTimeSeconds();
	auto* Mode=FTownServerRuntime::From(GetWorld());
	if (!Mode || Now<NextEatTime) { ClientEatResult(TEXT("请稍后重试"),0); return; }
	NextEatTime=Now+.25;
	if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Survival.Eat(*Actor,Item,Choice,Expected);
}

void ATownPlayerController::ServerBid_Implementation(int64 Request,uint8 Item,int32 Count,int32 Ask,int64 Token)
{
	if(Request<=LastBidRequest) return;
	LastBidRequest=Request;
	auto* Mode=FTownServerRuntime::From(GetWorld());
	const double Now=GetWorld()->GetTimeSeconds();
	if(!Mode || Now<BidDelay) return ClientBid(Request,FTownBid{},TEXT("操作太快，请重新询价"));
	BidDelay=Now+.10;
	if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Trade.Bargain(*Actor,Request,Item,Count,Ask,Token);
}

void ATownPlayerController::ServerRob_Implementation(int64 Target,int32 Power,int32 Defense)
{
	if (auto* Mode=FTownServerRuntime::From(GetWorld())) if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Combat.Rob(*Actor,Target,Power,Defense);
}

void ATownPlayerController::ServerLeaveBarter_Implementation()
{
	if (auto* S=FTownServerRuntime::From(GetWorld()))
		if (auto* A=S->Sessions.Resolve(this)) S->Trade.Close(A->Instance(),{});
}
