#include "Server/GM/TownDebug.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Algo/AllOf.h"

bool FTownDebug::FoodCommand(ATownCharacter& User, ATownNpcPawn& NPC, const TArray<FString>& Args)
{
	const auto& Op=Args[1];
	if (Op!=TEXT("buy") && Op!=TEXT("eat") && Op!=TEXT("meal") && Op!=TEXT("survival") &&
		Op!=TEXT("hunger") && Op!=TEXT("revive")) return false;
	auto* PC=R.Sessions.Receiver(User);
	if (!PC || !PC->CanUseGM()) return true;
	const auto Id=NPC.Id();
	PC->WatchedNpc=Id;
	auto Notify=[this,Caller=User.Instance(),Name=NPC.DisplayName()](bool OK,const FString& Text) {
		if (auto* Viewer=R.Characters.FindPublic(Caller))
			R.Publish.GM(*Viewer,Name+TEXT(" · ")+Text);
	};
	auto Reply=[&](const FString& Text){ Notify(true,Text); return true; };
	const FString Arg=Args.Num()>3 ? Args[3] : FString();
	const FString Extra=Args.Num()>4 ? Args[4] : FString();
	if (Op==TEXT("meal") && Args.Num()==3)
	{
		const auto W=R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
		const auto& M=NPC.Stats().Meals;
		return Reply(FString::Printf(TEXT("结算%s · %s%s · 连漏 %d 餐 · %s"),
			R.Survival.Enabled(NPC) ? TEXT("开") : TEXT("关"),W.Name(),
			!W.Id ? TEXT("") : M.Fed==W.Id ? TEXT("已完成") : TEXT("未进食"),M.Missed,*R.Actions.Describe(Id)));
	}
	if (Op==TEXT("buy") || Op==TEXT("eat"))
	{
		const uint8 Item=Arg==TEXT("bread") ? TownMeals::Bread : Arg==TEXT("brioche") ? TownMeals::Brioche : 0;
		int64 Task=0;
		if (Op==TEXT("buy"))
		{
			int32 Qty=0;
			if (!Item || Args.Num()!=5 || Extra.Len()>6 || !Algo::AllOf(Extra,[](TCHAR C){return C>='0' && C<='9';}) ||
				!LexTryParseString(Qty,*Extra) || Qty<1) return Reply(TEXT("示例  npc buy @ bread 1"));
			Task=R.Actions.BuyFood(NPC,Item,Qty);
		}
		else
		{
			const uint8 Choice=Extra==TEXT("power") ? 1 : Extra==TEXT("skill") ? 2 : 0;
			if (!((Item==TownMeals::Bread && Args.Num()==4) || (Item==TownMeals::Brioche && Args.Num()==5 && Choice)))
				return Reply(TEXT("示例  npc eat @ bread 或 npc eat @ brioche skill"));
			Task=R.Actions.Eat(NPC,Item,Choice);
		}
		if (Task) R.Agents.TakeOver(Id);
		if (!Task && R.Actions.Active(Id)) return Reply(TEXT("新行为未接取，原任务继续"));
		return Reply(Task ? FString(TEXT("已接取，请查看行为结果")) : R.Actions.Describe(Id));
	}
	if (R.Writes.Busy(Id) || R.Survival.NeedsSettlement(NPC) || (Id==R.NPCs.AfuId && R.Combat.Busy(R.NPCs.AfuId)))
		return Reply(TEXT("结算中，请稍后再试"));
	if (Op==TEXT("survival") && Args.Num()==4 && (Arg==TEXT("on") || Arg==TEXT("off")))
	{
		R.Survival.SetEnabled(NPC,Arg==TEXT("on"),Notify);
		return true;
	}
	const bool Revive=Op==TEXT("revive") && Args.Num()==3;
	if (!Revive && !(Op==TEXT("hunger") && Args.Num()==4 && Arg.Len()==1 && Arg[0]>='0' && Arg[0]<='3'))
		return Reply(TEXT("请检查参数，结算 on/off，漏餐 0–3"));
	if (NPC.IsDead() && !Revive) return Reply(TEXT("居民已死亡，请先复活"));
	if (Revive && !NPC.IsDead()) return Reply(TEXT("居民仍然存活"));
	auto Next=NPC.Snapshot();
	if (Revive) Next.Profile.bArrested=false;
	auto& M=Next.Profile.Meals;
	M=FTownMeals{};
	M.Through=R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes).Closed;
	M.Missed=Revive ? 0 : Arg[0]-'0';
	R.Calendar.SaveClock();
	R.Writes.Save(NPC,MoveTemp(Next),[Notify,Revive](FTownServerRuntime& S,ATownCharacter* A,bool OK) {
		if (!A || !OK) return Notify(false,TEXT("修改失败"));
		if (A->IsDead()) S.Survival.OnDeath(*A);
		Notify(true,Revive ? TEXT("已复活") : TEXT("已设置漏餐并重置本餐及加成"));
	});
	return true;
}
