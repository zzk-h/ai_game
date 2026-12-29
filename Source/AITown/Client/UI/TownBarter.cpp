#include "Shared/Network/TownGameState.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Character/TownPlayerPawn.h"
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
	if (bBarter) ServerLeaveBarter();
	bBarter=false;
	OfferText.Reset();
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
