#include "Shared/Network/TownPlayerController.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Engine/World.h"
#include "EngineUtils.h"

bool ATownPlayerController::IsDueling() const
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	return GS && GS->Duel().Find(Cast<ATownCharacter>(GetPawn()));
}

bool ATownPlayerController::NearMerchant() const
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	const auto* ActorPawn=Cast<ATownPlayerPawn>(GetPawn());
	if (!GS || !ActorPawn || !bInTown || bMapOpen || bGMOpen || bBagOpen || bShopOpen || LakeView || Dead() ||
		ActorPawn->GetWorkEnd()>0 || bEating || TradePending()) return false;
	const auto& E=GS->Duel();
	return E.Merchant && E.Merchant->HungerLevel()<3 && (!E.bBusy || bBarter) && !E.Find(E.Merchant) && !E.Find(ActorPawn) &&
		FVector::DistSquared(ActorPawn->GetActorLocation(),E.Merchant->GetActorLocation())<=FMath::Square(double(E.Rules.Radius));
}

void ATownPlayerController::RefreshTarget()
{
	Nearby.Reset();
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	const auto* A=Cast<ATownPlayerPawn>(GetPawn());
	if (!GS || !A || bMapOpen || bGMOpen || bBagOpen || bShopOpen || LakeView || Dead() || bBarter ||
		A->GetWorkEnd()>0 || bEating || TradePending() || IsDueling()) return;
	double Best=FMath::Square(double(GS->Duel().Rules.Radius));
	for (TActorIterator<ATownNpcPawn> It(GetWorld());It;++It)
	{
		auto* N=*It;
		if (!N->Instance() || N->bUnavailable || GS->Duel().Find(N)) continue;
		if ((bConfirmRob || bWaitingRob) && N->Instance()!=SelectedInstance) continue;
		const double Distance=FVector::DistSquared(A->GetActorLocation(),N->GetActorLocation());
		if (Distance<=Best) { Best=Distance; Nearby=N; }
	}
}

void ATownPlayerController::PickNPC(int32 Option)
{
	if (RobLocked()) return;
	RefreshTarget();
	auto* Target=Nearby.Get();
	if (!Target) return;
	ClearRoute();
	if (Option==2)
	{
		SelectedInstance=Target->Instance();
		RaidName=Target->PublicName;
		DefenseTitle.Reset();
		bWaitingRob=true;
		ServerRob(SelectedInstance,-1,-1);
		return;
	}
	if (!Option && Target->DialogueMode) { OpenDialogue(Target); return; }
	if (!NearMerchant()) return;
	if (!Option) FarmText=TEXT("阿福：早晚都要记得吃饭，路上带块面包吧。");
	else if (Option==1) { bBarter=true; SelectSale(Profile.CountItem(2) || !Profile.CountItem(1)?2:1);return; }
	FarmNoticeUntil=FPlatformTime::Seconds()+3;
}

void ATownPlayerController::ClientRobPreview_Implementation(int64 Target,int32 Power,int32 Defense)
{
	if (!bWaitingRob || SelectedInstance!=Target) return;
	bWaitingRob=false;
	QuotedPower=Power;
	QuotedDefense=Defense;
	bConfirmRob=true;
}

void ATownPlayerController::ConfirmRobbery()
{
	if (!bConfirmRob || bWaitingRob) return;
	RefreshTarget();
	bConfirmRob=false;
	if (!Nearby.IsValid() || Nearby->Instance()!=SelectedInstance) return;
	bWaitingRob=true;
	ServerRob(SelectedInstance,QuotedPower,QuotedDefense);
}

void ATownPlayerController::DismissRobbery()
{
	bConfirmRob=false;
	RobReceipt.Reset();
	DefenseTitle.Reset();
}

void ATownPlayerController::ClientAmbush_Implementation(const FString& Name,int32 Chance)
{
	CloseShop();
	bGMOpen=false;
	bWaitingRob=false;
	ClearRoute();
	AmbushText=FString::Printf(TEXT("%s 正在抢劫你  ·  防守胜率 %d%%"),*Name,Chance);
	UE_LOG(LogTemp,Display,TEXT("[Raid] ambush %s"),*AmbushText);
}

void ATownPlayerController::ClientDefense_Implementation(bool Won,const FString& Text)
{
	AmbushText.Reset();
	DefenseTitle=Won?TEXT("防守成功"):Text.StartsWith(TEXT("损失"))?TEXT("遭遇抢劫"):TEXT("战斗结算");
	RobReceipt=Text;
	UE_LOG(LogTemp,Display,TEXT("[Raid] defense %s"),*Text);
}

void ATownPlayerController::ClientRob_Implementation(bool bSuccess,const FString& Message)
{
	bWaitingRob=false;
	if (bSuccess) { DefenseTitle.Reset(); RobReceipt=Message; }
	else {FarmText=Message; FarmNoticeUntil=FPlatformTime::Seconds()+3;}
	UE_LOG(LogTemp,Display,TEXT("[Raid] result=%d %s"),bSuccess,*Message);
}
