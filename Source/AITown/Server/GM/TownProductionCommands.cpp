#include "Server/GM/TownDebug.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Network/TownPlayerController.h"
#include "Algo/AllOf.h"

bool FTownDebug::ProductionCommand(ATownCharacter& User,const TArray<FString>& Args)
{
	if (Args.Num()<2) return false;
	const auto& Op=Args[1];
	const bool Group=Op==TEXT("plantall") || Op==TEXT("fishall");
	if (!Group && Op!=TEXT("plant") && Op!=TEXT("fish") && Op!=TEXT("harvest") &&
		Op!=TEXT("action") && Op!=TEXT("cancel") && Op!=TEXT("sites")) return false;
	auto* PC=R.Sessions.Receiver(User);
	if (!PC || !PC->CanUseGM()) return true;
	auto Reply=[&](const FString& Text){ R.Publish.GM(User,Text); return true; };
	if (Group && Args.Num()==2)
	{
		int Accepted=0;
		const bool Fish=Op==TEXT("fishall");
		for (int64 Id:R.NPCs.Ids)
			if (auto* A=R.NPCs.Find(Id))
				if (R.Actions.Request(*A,Fish ? ETownWork::Fish : ETownWork::Plant))
				{
					R.Agents.TakeOver(Id);
					++Accepted;
				}
		return Reply(FString::Printf(TEXT("全员%s · 已接取 %d/%d，选择居民查看进度"),
			Fish ? TEXT("捕鱼") : TEXT("种植"),Accepted,R.NPCs.Ids.Num()));
	}
	auto Parse=[](const FString& Value,int64& Out) {
		return !Value.IsEmpty() && Value.Len()<=18 &&
			Algo::AllOf(Value,[](TCHAR C){return C>='0' && C<='9';}) && LexTryParseString(Out,*Value);
	};
	int64 Id=0;
	if (Group || Args.Num()<3 || Args.Num()>4 || !Parse(Args[2],Id)) return Reply(TEXT("示例  npc plant @ 12"));
	auto* A=R.NPCs.Find(Id);
	if (!A) return Reply(TEXT("居民不存在"));
	PC->WatchedNpc=Id;
	auto Describe=[&]{
		return FString::Printf(TEXT("%s · 体力 %d/%d · %s"),*A->DisplayName(),A->Stats().Stamina,
			FTownProfile::MaxStamina,*R.Actions.Describe(Id));
	};
	if (Op==TEXT("action") && Args.Num()==3) return Reply(Describe());
	if (Op==TEXT("cancel") && Args.Num()==3)
	{
		if (auto* Agent=R.Agents.Find(Id); Agent && Agent->Enabled())
			return Reply(R.Agents.Command(Id,TEXT("cancel")));
		if (!R.Actions.Active(Id)) return Reply(TEXT("没有进行中的行为"));
		if (!R.Actions.Cancel(*A)) return Reply(TEXT("正在保存，不能取消"));
		return Reply(Describe());
	}
	if (Op==TEXT("sites") && Args.Num()==3)
	{
		int32 Count=0,Ready=0;
		for (const auto& Site : R.Production.Sites)
			if (Site.Owner==Id)
			{
				++Count;
				if (Site.State.Stage==ETownSiteStage::Ready) ++Ready;
			}
		return Reply(FString::Printf(TEXT("%s · 持有 %d 处，已成熟 %d 处 · 详见生产行为页"),*A->DisplayName(),Count,Ready));
	}
	ETownWork Type;
	if (Op==TEXT("plant")) Type=ETownWork::Plant;
	else if (Op==TEXT("fish")) Type=ETownWork::Fish;
	else if (Op==TEXT("harvest")) Type=ETownWork::Harvest;
	else return Reply(TEXT("该命令只需要居民编号"));
	int32 Site=INDEX_NONE;
	if (Args.Num()==4)
	{
		int64 Index=0;
		if (Type==ETownWork::Harvest && Args[3]==TEXT("wheat")) Type=ETownWork::HarvestWheat;
		else if (Type==ETownWork::Harvest && Args[3]==TEXT("fish")) Type=ETownWork::HarvestFish;
		else if (Parse(Args[3],Index) && Index<R.Production.Sites.Num()) Site=int32(Index);
		else return Reply(FString::Printf(TEXT("地点编号范围 0–%d"),R.Production.Sites.Num()-1));
	}
	const int64 Action=R.Actions.Request(*A,Type,Site);
	if (Action) R.Agents.TakeOver(Id);
	if (!Action && R.Actions.Active(Id)) return Reply(TEXT("新指令未接取，原任务继续"));
	return Reply(Action ? FString::Printf(TEXT("%s · 已接取任务 %lld，可全图查看"),*A->DisplayName(),Action) : Describe());
}
