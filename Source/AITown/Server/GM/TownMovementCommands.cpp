#include "Server/GM/TownDebug.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"

bool FTownDebug::MoveCommand(ATownCharacter& User, const TArray<FString>& Args)
{
	if (Args.Num()<2) return false;
	auto* PC=R.Sessions.Receiver(User);
	if (!PC || !PC->CanUseGM()) return false;
	const auto& Op=Args[1];
	auto Reply=[&](const FString& Text) { R.Publish.GM(User,Text); return true; };
	if (Op==TEXT("path") && Args.Num()==3 && Args[2]==TEXT("off"))
	{
		PC->WatchedNpc=0;
		PC->GmRoute={};
		return Reply(TEXT("已隐藏居民路径"));
	}
	if (Args.Num()==2 && (Op==TEXT("stopall") || Op==TEXT("comeall") || Op==TEXT("homeall")))
	{
		for (int64 Id : R.NPCs.Ids)
			if (auto* A=R.NPCs.Find(Id))
			{
				R.Agents.TakeOver(Id);
				if (!A->CanMove() || (R.Actions.Active(Id) && R.Writes.Busy(Id))) continue;
				if (R.Actions.Active(Id)) R.Actions.Cancel(*A);
				if (Op==TEXT("stopall")) R.Movement.Stop(Id);
				else if (Op==TEXT("comeall")) R.Movement.MoveTo(*A,{ETownGoal::Actor,{},User.Instance()});
				else R.Movement.MoveTo(*A,{ETownGoal::Home});
			}
		return Reply(Op==TEXT("stopall") ? TEXT("已停止全部居民") : TEXT("已下达全员移动指令，可选中居民查看路径"));
	}
	if (Op!=TEXT("move") && Op!=TEXT("approach") && Op!=TEXT("come") && Op!=TEXT("stop") &&
		Op!=TEXT("moveinfo") && Op!=TEXT("path")) return false;
	auto ParseId=[](const FString& Text) {
		int64 Id=0;
		return Text.Len()<=18 && Text.IsNumeric() && LexTryParseString(Id,*Text) && LexToString(Id)==Text ? Id : int64(0);
	};
	auto* A=Args.Num()>2 ? R.NPCs.Find(ParseId(Args[2])) : nullptr;
	if (!A) return Reply(TEXT("请选中居民，或用 npc list 查 ID"));
	if (Args.Num()==3 && Op==TEXT("stop"))
	{
		R.Agents.TakeOver(A->Id());
		if (A->CanMove() && R.Actions.Active(A->Id()) && !R.Writes.Busy(A->Id())) R.Actions.Cancel(*A);
		R.Movement.Stop(A->Id());
		return Reply(R.Movement.Describe(*A));
	}
	if (Args.Num()==3 && (Op==TEXT("path") || Op==TEXT("moveinfo")))
	{
		PC->WatchedNpc=A->Id();
		return Reply(R.Movement.Describe(*A));
	}
	FTownDestination Goal;
	if (Op==TEXT("move") && Args.Num()==4)
	{
		static const TMap<FString,ETownGoal> Places={
			{TEXT("shop"),ETownGoal::Shop},{TEXT("farm"),ETownGoal::Farm},{TEXT("lake"),ETownGoal::Lake},
			{TEXT("police"),ETownGoal::Police},{TEXT("home"),ETownGoal::Home}};
		const auto* Place=Places.Find(Args[3]);
		if (!Place) return Reply(TEXT("目的地可选 shop / farm / lake / police / home"));
		Goal.Kind=*Place;
	}
	else if (Op==TEXT("move") && Args.Num()==5)
	{
		auto Parse=[](const FString& Text,double& Value) {
			return Text.IsNumeric() && LexTryParseString(Value,*Text) && FMath::IsFinite(Value) && FMath::Abs(Value)<=4200.;
		};
		if (!Parse(Args[3],Goal.Point.X) || !Parse(Args[4],Goal.Point.Y))
			return Reply(TEXT("请输入有效的小镇坐标，单位厘米"));
	}
	else if (Op==TEXT("come") && Args.Num()==3) Goal={ETownGoal::Actor,{},User.Instance()};
	else if (Op==TEXT("approach") && Args.Num()==4)
	{
		auto* Other=R.Characters.Find(ParseId(Args[3]));
		if (!Other || Other==A || Other->IsDead()) return Reply(TEXT("目标必须是另一名存活角色"));
		Goal={ETownGoal::Actor,{},Other->Instance()};
	}
	else return Reply(TEXT("示例  npc move @ 120 208  或  npc come @"));
	if (R.Writes.Busy(A->Id())) return Reply(TEXT("居民正在读写存档，请稍后再试"));
	PC->WatchedNpc=A->Id();
	if (!A->CanMove()) return Reply(TEXT("工作中，请先取消行为"));
	R.Agents.TakeOver(A->Id());
	if (R.Actions.Active(A->Id())) R.Actions.Cancel(*A);
	const auto MoveId=R.Movement.MoveTo(*A,Goal);
	return Reply(FString::Printf(TEXT("%s  ·  移动 #%lld   点击「全图查看」追踪路径"),*A->DisplayName(),MoveId));
}
