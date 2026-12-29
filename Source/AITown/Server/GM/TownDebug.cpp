#include "Server/GM/TownDebug.h"
#include "Server/Core/TownServer.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Character/TownCharacter.h"
#include "Engine/World.h"
#include "Algo/AllOf.h"

void FTownDebug::Save(ATownCharacter& Actor, FTownResident Next, FString Receipt)
{
	const bool Spent = Next.Profile.Stamina < Actor.Stats().Stamina;
	R.Writes.Save(Actor, MoveTemp(Next),
	              [Spent, Receipt](FTownServerRuntime& S, ATownCharacter* A, bool OK)
	              {
		              if (!A)
			              return;
		              if (!OK)
			              return S.Publish.GM(*A, TEXT("保存失败"));
		              if (!Receipt.IsEmpty())
			              return S.Publish.GM(*A, Receipt);
		              S.Publish.GM(*A, Spent ? FString::Printf(TEXT("剩余体力  %d/%d，次日 00:00 回满"),
		                                                       A->Stats().Stamina, FTownProfile::MaxStamina)
		                                     : FString(TEXT("个人资料已保存")));
	              });
}
void FTownDebug::RunGM(ATownPlayerController* PC, const FString& Command)
{
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
	auto* Current = R.Sessions.Resolve(PC);
	if (!Current || !PC->CanUseGM() || !PC->GetPawn())
		return;
	const FString Arg = Command.TrimStartAndEnd().ToLower();
	if (Arg==TEXT("battle list"))
	{
		TArray<FString> List;
		for (const auto& Pair:R.Combat.Battles)
		{
			const auto& P=Pair.Value.Plan;
			List.Add(P.Attacker.Nickname+TEXT(" 对 ")+P.Defender.Nickname);
		}
		return R.Publish.GM(*Current,List.IsEmpty()?FString(TEXT("当前没有战斗")):FString::Join(List,TEXT("  /  ")));
	}
	if (Arg.StartsWith(TEXT("time ")) || Arg.StartsWith(TEXT("speed ")) || Arg == TEXT("meal edge") ||
	    Arg == TEXT("meal next"))
	{
		R.Publish.GM(*Current, R.Calendar.RunClockCommand(Arg));
		return;
	}
	R.Calendar.AdvanceClock(R.World()->GetTimeSeconds());
	if (R.Survival.bRefillDue || R.Survival.NeedsSettlement(*Current))
	{
		R.Publish.GM(*Current, TEXT("餐次或体力结算中，请稍后重试"));
		return;
	}

	if (Current->GetWorkEnd() > 0)
	{
		R.Publish.GM(*Current, TEXT("操作中，暂时不能修改个人资料"));
		return;
	}
	if (R.Writes.Busy(Current->Id()))
	{
		R.Publish.GM(*Current, TEXT("上次修改正在保存"));
		return;
	}
	if (Arg.StartsWith(TEXT("npc ")) && Arg!=TEXT("npc reset") && Arg!=TEXT("npc clear") && !Arg.StartsWith(TEXT("npc power ")))
		return Resident(*Current,Arg);
	if (R.Trade.MarketGM(*Current, Arg) || R.Combat.RobGM(*Current, Arg))
		return;
	if (Arg == TEXT("meal reset"))
	{
		auto Next = Current->Snapshot();
		Next.Profile.Meals = FTownMeals{};
		Next.Profile.Meals.Through = R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes).Closed;
		Save(*Current, MoveTemp(Next), TEXT("已重置饥饿、本餐及加成"));
		return;
	}
	FString Kind, Amount;
	Arg.Split(TEXT(" "), &Kind, &Amount);
	const FString Digits = Amount.StartsWith(TEXT("-")) || Amount.StartsWith(TEXT("+")) ? Amount.Mid(1) : Amount;
	if (Digits.IsEmpty() || Digits.Len() > 9 || !Algo::AllOf(Digits, [](TCHAR C) { return C >= '0' && C <= '9'; }))
	{
		R.Publish.GM(*Current, TEXT("示例  stamina -1、coins 5、wheat 3"));
		return;
	}
	const int32 Value = FCString::Atoi(*Amount);
	auto Next = Current->Snapshot();
	auto& P = Next.Profile;
	bool Changed = false;
	if (Kind == TEXT("coins"))
		Changed = P.ChangeCoins(Value);
	else if (Kind == TEXT("bread") || Kind == TEXT("brioche"))
		Changed = P.ChangeItem(Kind == TEXT("bread") ? TownMeals::Bread : TownMeals::Brioche, Value);
	else if (Kind == TEXT("hunger") && Value >= 0 && Value <= 3)
	{
		P.Meals.Missed = Value;
		if (Value > 0)
		{
			P.Meals.Bonus = 0;
			P.Meals.Until = 0;
			P.Meals.Fed = 0;
			P.Meals.Grace = 0;
		}
		Save(*Current, MoveTemp(Next), FString::Printf(TEXT("连续漏餐 %d 次"), Value));
		return;
	}
	else if (Kind == TEXT("stamina"))
	{
		if (Value >= 0)
		{
			R.Publish.GM(*Current, TEXT("体力扣减指令  stamina -1"));
			return;
		}
		if (!P.SpendStamina(-Value))
		{
			R.Publish.GM(*Current, TEXT("体力不足，未扣减"));
			return;
		}
		Changed = true;
	}
	else if (Kind == TEXT("wheat") || Kind == TEXT("fish"))
		Changed = P.ChangeItem(Kind == TEXT("wheat") ? 1 : 2, Value);
	else if (Kind == TEXT("hp") && Value >= 0 && Value <= P.MaxHearts)
	{
		P.Hearts = Value;
		Changed = true;
	}
	else if (Kind == TEXT("power") && Value > 0 && Value < P.MaxAttribute)
	{
		P.Power = Value;
		P.Skill = P.MaxAttribute - Value;
		Changed = true;
	}
	if (!Changed || !P.IsValid())
	{
		R.Publish.GM(*Current, TEXT("请检查指令、余额、数量或背包容量"));
		return;
	}
	Save(*Current, MoveTemp(Next));
#endif
}
