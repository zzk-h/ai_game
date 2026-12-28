#include "TownPlayerController.h"
#include "TownServer.h"
#include "TownGameState.h"
#include "TownPlayerPawn.h"
#include "Engine/World.h"

FTownMealWindow ATownPlayerController::Meal() const
{
	const auto* GS=GetWorld()?GetWorld()->GetGameState<ATownGameState>():nullptr;
	return GS?MealRules.At(GS->GetTownTime().TotalMinutes):FTownMealWindow{};
}

int32 ATownPlayerController::Stat(uint8 Attribute) const
{
	return Profile.Meals.Effective(Attribute==1?Profile.Power:Profile.Skill,Attribute,MealRules,Meal().Now);
}

void ATownPlayerController::UpdateMealNotice()
{
	const auto W=Meal();
	if (!W.Id || W.Id==WarnedMeal || W.Id==Profile.Meals.Fed || W.End-W.Now>MealRules.WarningMinutes) return;
	WarnedMeal=W.Id;
	FarmText=FString::Printf(TEXT("%s剩余 %lld 分钟  ·  %s"),W.Name(),W.End-W.Now,
		W.Id==Profile.Meals.Grace?TEXT("新居民本餐免罚"):Profile.Meals.Missed==2?TEXT("再漏一餐将死亡"):TEXT("点击右上角进食"));
	FarmNoticeUntil=FPlatformTime::Seconds()+4;
}

void ATownPlayerController::SelectFood(uint8 Item)
{
	if (!bBagOpen || bEating || !Profile.CountItem(Item)) return;
	BagItem=Item;
	FoodWindow=Meal().Id;
	BonusChoice=0;
}

void ATownPlayerController::ChooseBonus(uint8 Choice)
{
	if (bBagOpen && !bEating && BagItem==TownMeals::Brioche && (Choice==1 || Choice==2))
		BonusChoice=Choice;
}

void ATownPlayerController::OpenFood()
{
	if (!bInTown || Dead() || RobLocked() || bGMOpen || bShopOpen || bMapOpen || bEating) return;
	bBagOpen=true;
	BagItem=0;
	if (Profile.CountItem(TownMeals::Bread)) SelectFood(TownMeals::Bread);
	else if (Profile.CountItem(TownMeals::Brioche)) SelectFood(TownMeals::Brioche);
	else
	{
		FarmText=FString::Printf(TEXT("没有面包  ·  前往小镇商店购买（%d 金币起）"),ShopPrices.Price(true,TownMeals::Bread));
		FarmNoticeUntil=FPlatformTime::Seconds()+3;
	}
}

FString ATownPlayerController::EatProblem() const
{
	if (bEating) return TEXT("进食中…");
	if (BagItem!=TownMeals::Bread && BagItem!=TownMeals::Brioche) return TEXT("不可直接食用");
	if (const auto* Resident=Cast<ATownPlayerPawn>(GetPawn()); Resident && Resident->GetWorkEnd()>0)
		return TEXT("请先完成当前动作");
	const auto W=Meal();
	if (W.Id && FoodWindow!=W.Id) return TEXT("餐次已切换，请重选面包");
	return TownMeals::Check(Profile,W,BagItem,BonusChoice,FoodWindow);
}

void ATownPlayerController::EatSelected()
{
	if (!bBagOpen || !EatProblem().IsEmpty()) return;
	bEating=true;
	ServerEat(BagItem,BonusChoice,FoodWindow);
}

void ATownPlayerController::ServerEat_Implementation(uint8 Item,uint8 Choice,int64 Expected)
{
	const double Now=GetWorld()->GetTimeSeconds();
	auto* Mode=FTownServerRuntime::From(GetWorld());
	if (!Mode || Now<NextEatTime) { ClientEatResult(TEXT("请稍后重试"),0); return; }
	NextEatTime=Now+.25;
	if (auto* Actor=Mode->Sessions.Resolve(this)) Mode->Survival.Eat(*Actor,Item,Choice,Expected);
}

void ATownPlayerController::ClientEatResult_Implementation(const FString& Message,uint8 Item)
{
	bEating=false;
	if (Item)
	{
		CloseBag();
		LastFood=Item;
		FoodFlashUntil=FPlatformTime::Seconds()+1.6;
	}
	FarmText=Message;
	FarmNoticeUntil=FPlatformTime::Seconds()+2.6;
	UE_LOG(LogTemp,Display,TEXT("[Meals] item=%d %s"),Item,*Message);
}
