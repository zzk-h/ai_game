#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownPlayerPawn.h"
#include "TownServer.h"
#include "Engine/World.h"

bool ATownPlayerController::IsDueling() const
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	return GS && GetPawn() && GS->Duel().Attacker==GetPawn();
}

bool ATownPlayerController::NearMerchant() const
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	const auto* ActorPawn=Cast<ATownPlayerPawn>(GetPawn());
	if (!GS || !ActorPawn || !bInTown || bMapOpen || bGMOpen || bBagOpen || bShopOpen || LakeView || Dead() ||
		ActorPawn->GetWorkEnd()>0 || bEating || TradePending()) return false;
	const auto& E=GS->Duel();
	return E.Merchant && (!E.bBusy || (bBarter && !E.Attacker)) && E.Merchant!=E.Fallen &&
		FVector::DistSquared(ActorPawn->GetActorLocation(),E.Merchant->GetActorLocation())<=FMath::Square(double(E.Rules.Radius));
}

void ATownPlayerController::PickNPC(int32 Option)
{
	if (!NearMerchant() || RobLocked()) return;
	Route.Reset();
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	const auto& E=GS->Duel();
	if (!Option) FarmText=TEXT("阿福：早晚都要记得吃饭，路上带块面包吧。");
	else if (Option==1) { bBarter=true; SelectSale(Profile.CountItem(2) || !Profile.CountItem(1)?2:1);return; }
	else if (E.SafeUntil>GS->GetServerWorldTimeSeconds())
		FarmText=FString::Printf(TEXT("阿福受保护，还剩 %d 秒"),FMath::CeilToInt32(E.SafeUntil-GS->GetServerWorldTimeSeconds()));
	else if (Profile.Stamina<E.Rules.StaminaCost) FarmText=TEXT("体力不足，无法抢劫");
	else
	{
		QuotedPower=Stat(1);
		QuotedDefense=E.Power;
		bConfirmRob=true;
		return;
	}
	FarmNoticeUntil=FPlatformTime::Seconds()+3;
}

void ATownPlayerController::ConfirmRobbery()
{
	if (!bConfirmRob || !NearMerchant() || bWaitingRob) return;
	bConfirmRob=false;
	bWaitingRob=true;
	ServerRob(QuotedPower,QuotedDefense);
}

void ATownPlayerController::DismissRobbery()
{
	bConfirmRob=false;
	RobReceipt.Reset();
}

void ATownPlayerController::ServerRob_Implementation(int32 Power,int32 Defense)
{
	if (auto* Mode=FTownServerRuntime::From(GetWorld())) if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Combat.Rob(*Actor,Power,Defense);
}

void ATownPlayerController::ClientRob_Implementation(bool bSuccess,const FString& Message)
{
	bWaitingRob=false;
	if (bSuccess) RobReceipt=Message;
	else {FarmText=Message; FarmNoticeUntil=FPlatformTime::Seconds()+3;}
	UE_LOG(LogTemp,Display,TEXT("[Raid] result=%d %s"),bSuccess,*Message);
}
