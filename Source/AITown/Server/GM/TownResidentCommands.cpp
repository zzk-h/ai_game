#include "Server/GM/TownDebug.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Algo/AllOf.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	bool UnsignedNumber(const FString& S,int64& Out)
	{
		return !S.IsEmpty() && S.Len()<=18 &&
			Algo::AllOf(S,[](TCHAR C){return C>='0' && C<='9';}) && LexTryParseString(Out,*S);
	}

	FString DescribeNpc(const ATownCharacter& Actor)
	{
		const auto& P=Actor.Stats();
		return FString::Printf(TEXT("%s #%lld · %s   力 %d  技 %d  心 %d  体力 %d/5  金币 %d\n小麦 %d   鲜鱼 %d   普通面包 %d   高级面包 %d"),
			*Actor.DisplayName(),Actor.Id(),P.ProfessionName(),Actor.GetEffectivePower(),Actor.GetEffectiveSkill(),FMath::Min(P.Hearts,FTownProfile::MaxHearts-P.Meals.Missed),P.Stamina,P.Coins,
			P.CountItem(1),P.CountItem(2),P.CountItem(3),P.CountItem(4));
	}
}

void FTownDebug::Resident(ATownCharacter& User,const FString& Arg)
{
	auto Reply=[&](const FString& Text){R.Publish.GM(User,Text);};
	if(Arg==TEXT("npc list"))
	{
		TArray<FString> Entries;
		for (int64 Id:R.NPCs.Ids)
			if(auto* A=R.NPCs.Find(Id)) Entries.Add(FString::Printf(TEXT("%s #%lld"),*A->DisplayName(),Id));
		return Reply(Entries.IsEmpty()?FString(TEXT("居民尚未就绪")):FString::Join(Entries,TEXT("   ")));
	}
	TArray<FString> Args;
	Arg.ParseIntoArrayWS(Args);
	if (ProductionCommand(User,Args) || MoveCommand(User,Args)) return;
	int64 Id=0;
	if(Args.Num()<3 || !UnsignedNumber(Args[2],Id)) return Reply(TEXT("请输入 npc list 或 npc info 角色ID"));
	auto* A=R.NPCs.Find(Id);
	if(!A) return Reply(TEXT("没有找到该 NPC，请用 npc list 查询"));
	const auto& Op=Args[1];
	if (Op==TEXT("ai"))
		return Reply(A->DisplayName()+TEXT(" · ")+R.Agents.Command(Id,Args.Num()==4 ? Args[3] : FString(TEXT("info"))));
	if (Op==TEXT("rob") || Op==TEXT("robinfo") || Op==TEXT("robmode") || Op==TEXT("robpreview"))
	{
		auto* PC=R.Sessions.Receiver(User);
		if (!PC || !PC->CanUseGM()) return;
		PC->WatchedNpc=Id;
		if (Op==TEXT("robinfo")) return Reply(A->DisplayName()+TEXT(" · ")+R.Combat.Describe(*A)+TEXT("  ")+R.Combat.Last.FindRef(Id));
		if (Args.Num()!=4) return Reply(TEXT("示例 npc rob @ me 或 npc rob @ 角色ID"));
		if (Op==TEXT("robmode"))
		{
			const auto& Mode=Args[3];
			if (Mode!=TEXT("win") && Mode!=TEXT("lose") && Mode!=TEXT("auto")) return Reply(TEXT("请指定 win / lose / auto"));
			R.Combat.Force(*A,Mode==TEXT("win")?1:Mode==TEXT("lose")?0:-1);
			return Reply(A->DisplayName()+(Mode==TEXT("win")?TEXT(" · 下次必胜"):Mode==TEXT("lose")?TEXT(" · 下次必败"):TEXT(" · 随机胜负")));
		}
		int64 OtherId=0;
		auto* B=Args[3]==TEXT("me")?&User:UnsignedNumber(Args[3],OtherId)?R.Characters.Find(OtherId):nullptr;
		if (!B || B==A) return Reply(TEXT("请选择其他在线角色"));
		if (Op==TEXT("robpreview")) return Reply(R.Combat.Preview(*A,*B));
		const auto Why=R.Actions.Pursue(*A,*B);
		if (Why.IsEmpty()) R.Agents.TakeOver(Id);
		return Reply(Why.IsEmpty()?A->DisplayName()+TEXT(" 正在接近 ")+B->DisplayName():Why);
	}
	if (TradeCommand(User,*A,Args) || FoodCommand(User,*A,Args)) return;
	if(Op==TEXT("info") && Args.Num()==3) return Reply(DescribeNpc(*A));
	if(Op==TEXT("goto") && Args.Num()==3)
	{
		if(!User.CanMove()) return Reply(TEXT("当前无法移动"));
		FVector Dest=A->GetActorLocation();
		if (!R.NPCs.ChooseSpot(Dest,User.Id()) || !User.TeleportTo(Dest,User.GetActorRotation()))
			return Reply(TEXT("附近没有可通行的位置"));
		User.GetCharacterMovement()->StopMovementImmediately();
		return Reply(FString::Printf(TEXT("已到达 %s 附近"),*A->DisplayName()));
	}
	if(R.Writes.Busy(Id) || R.Survival.NeedsSettlement(*A) || (!A->CanStartAction() && !(A->IsDead() && Op==TEXT("reload")) ) || (Id==R.NPCs.AfuId && R.Combat.Busy(R.NPCs.AfuId)))
		return Reply(TEXT("居民忙碌，请稍后再试"));
	if(Op==TEXT("reload") && Args.Num()==3)
	{
		R.NPCs.Reload(Id,User.Instance());
		return;
	}
	FTownResident Next=A->Snapshot();
	int64 Value=0,Item=0;
	if (Args.Num()==4 && Op==TEXT("protection") && Args[3]==TEXT("clear")) Next.SafeUntil=0;
	else if (Args.Num()==4 && Op==TEXT("crime") && Args[3]==TEXT("clear")) Next.Profile.Crimes=0;
	else if (Args.Num()==4 && UnsignedNumber(Args[3],Value) && Value<=MAX_int32)
	{
		if(Op==TEXT("coins")) Next.Profile.Coins=int32(Value);
		else if(Op==TEXT("stamina") && Value<=FTownProfile::MaxStamina) Next.Profile.Stamina=int32(Value);
		else return Reply(TEXT("金币不能为负，体力范围 0–5"));
	}
	else if (Op==TEXT("additem") && Args.Num()==5 && UnsignedNumber(Args[3],Item) && Item>=1 && Item<=4 &&
		UnsignedNumber(Args[4],Value) && Value>0 && Value<=FTownProfile::Capacity*FTownProfile::StackLimit)
	{
		if(!Next.Profile.ChangeItem(uint8(Item),int32(Value))) return Reply(TEXT("背包空间不足"));
	}
	else return Reply(TEXT("请检查指令和数量，物品编号为 1–4"));
	R.Writes.Save(*A,MoveTemp(Next),[Sender=User.Instance()](FTownServerRuntime& S,ATownCharacter* NPC,bool OK) {
		if(auto* P=S.Characters.FindPublic(Sender))
			S.Publish.GM(*P,OK && NPC ? TEXT("已保存  ")+DescribeNpc(*NPC) : FString(TEXT("未保存，请重新查询")));
	});
}
