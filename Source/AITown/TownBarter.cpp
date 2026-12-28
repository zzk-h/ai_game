#include "TownServer.h"
#include "TownGameState.h"
#include "TownPlayerController.h"
#include "TownPlayerPawn.h"
#include "Engine/World.h"
#include "Async/Async.h"

void ATownPlayerController::SelectSale(uint8 Item)
{
	if (!bBarter || WaitingBid) return;
	OfferCount=1;
	OfferText.Reset();
	ActiveBid=FTownBid{};ActiveBid.Item=Item;
	WaitingBid=++BidSeq;
	ServerBid(WaitingBid,Item,0,-1,0);
}

void ATownPlayerController::ChangeSaleQty(int32 Delta)
{
	if (WaitingBid || ActiveBid.Fixed()) return;
	const int32 Max=FMath::Max(1,ActiveBid.Limit(Profile));
	OfferCount=Delta?FMath::Clamp(OfferCount+Delta,1,Max):Max;
	OfferText.Reset();
}

void ATownPlayerController::MakeBid(int32 Ask)
{
	if (!bBarter || WaitingBid || !ActiveBid.Token || ActiveBid.bRefused || ActiveBid.Limit(Profile)<OfferCount) return;
	if (Ask<0 || (Ask>0 && Ask<=ActiveBid.Offer)){OfferText=TEXT("请输入高于阿福出价的整数");return;}
	WaitingBid=++BidSeq;
	ServerBid(WaitingBid,ActiveBid.Item,OfferCount,Ask,ActiveBid.Token);
}

void ATownPlayerController::CloseBarter()
{
	bBarter=false;
	OfferText.Reset();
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

void ATownPlayerController::ClientBid_Implementation(int64 Request,const FTownBid& State,const FString& Message)
{
	if (Request!=WaitingBid) return;
	WaitingBid=0;
	if(!State.Token)
	{
		CloseBarter();
		FarmText=Message; FarmNoticeUntil=FPlatformTime::Seconds()+4;
	}
	else if(bBarter)
	{
		ActiveBid=State;
		DesiredPrice=FString::FromInt(State.Offer+1);
		OfferCount=State.Fixed()?State.LockedCount:FMath::Clamp(OfferCount,1,FMath::Max(1,State.Limit(Profile)));
		OfferText=Message;
	}
	UE_LOG(LogTemp,Display,TEXT("[Market] reply=%lld item=%d price=%d qty=%d rounds=%d refused=%d %s"),Request,State.Item,State.Offer,OfferCount,State.Rounds,State.bRefused,*Message);
}
