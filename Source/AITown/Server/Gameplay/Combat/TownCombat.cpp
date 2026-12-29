#include "Server/Gameplay/Combat/TownCombat.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Engine/World.h"
#include "Shared/Network/TownPlayerController.h"

bool FTownCombat::RobGM(ATownCharacter& Actor, const FString& Arg)
{
	if (Arg == TEXT("rob win") || Arg == TEXT("rob lose") || Arg == TEXT("rob auto"))
	{
		Actor.ForceRaid = Arg == TEXT("rob win") ? 1 : Arg == TEXT("rob lose") ? 0 : -1;
		R.Publish.GM(Actor, Actor.ForceRaid == 1   ? TEXT("下次抢劫必胜")
		                    : Actor.ForceRaid == 0 ? TEXT("下次抢劫必败")
		                                           : TEXT("已恢复随机判定"));
		return true;
	}
	if (Arg == TEXT("revive") || Arg == TEXT("crime clear"))
	{
		auto Next = Actor.Snapshot();
		if (Arg == TEXT("revive"))
		{
			Next.Profile.bArrested = false;
			if (Next.Profile.Meals.Dead())
				Next.Profile.Meals.Missed = 0;
		}
		else
			Next.Profile.Crimes = 0;
		R.Debug.Save(Actor, MoveTemp(Next));
		return true;
	}
	if (!Arg.StartsWith(TEXT("npc ")))
		return false;
	const auto& E = R.State().Duel();
	if (!E.Merchant || Busy(R.NPCs.AfuId) || R.Writes.MerchantBusy())
	{
		R.Publish.GM(Actor, TEXT("阿福忙碌中"));
		return true;
	}
	const auto Merchant = R.Trade.Snapshot();
	auto Next = Merchant;
	int32 Strength = 0;
	if (Arg == TEXT("npc reset"))
	{
		Next = FTownMerchant::Initial();
		Next.Revision = Merchant.Revision;
		Next.Market.Board = Merchant.Market.Board;
	}
	else if (Arg == TEXT("npc clear"))
		Next.SafeUntil = 0;
	else if (Arg.StartsWith(TEXT("npc power ")) && LexTryParseString(Strength, *Arg.Mid(10)) && Strength > 0 &&
	         Strength < 20)
	{
		Next.Data.Power = Strength;
		Next.Data.Skill = 20 - Strength;
	}
	else
	{
		R.Publish.GM(Actor, TEXT("npc power 1 到 19"));
		return true;
	}

	R.Trade.WriteMarket(Next, &Actor);
	return true;
}


void FTownCombat::Force(ATownCharacter& A,int32 Mode)
{
	A.ForceRaid=Mode;
}

FString FTownCombat::Describe(const ATownCharacter& A) const
{
	const auto* View=R.State().Duel().Find(&A);
	if (View && !View->FallAt)
		return FString::Printf(TEXT("%s 对 %s · %s"),*View->RaiderName,*View->TargetName,
			R.World()->GetTimeSeconds()>=View->Start+R.State().Duel().Rules.Duration?TEXT("结算中"):TEXT("交锋中"));
	if (R.Actions.Active(A.Id())) return R.Actions.Describe(A.Id());
	if (A.Stats().bArrested) return TEXT("已被捕，生存结束");
	if (A.IsDead()) return TEXT("已死亡");
	if (View && View->FallAt) return TEXT("战后恢复");
	const int64 Left=A.SafeUntil-FDateTime::UtcNow().ToUnixTimestamp();
	if (Left>0) return FString::Printf(TEXT("受保护 · 剩 %lld 秒"),Left);
	return TEXT("空闲");
}

FString FTownCombat::Preview(const ATownCharacter& A,const ATownCharacter& B) const
{
	const auto& Rule=R.State().Duel().Rules;
	const auto& P=B.Stats();
	auto Loot=[&](int32 N){return int32(int64(N)*Rule.LootPercent/100);};
	return FString::Printf(TEXT("力 %d  ·  胜率 %d%%  ·  %s\n可抢  金币 %d    小麦 %d    鲜鱼 %d"),B.GetEffectivePower(),
		Rule.Odds(A.GetEffectivePower(),B.GetEffectivePower(),A.Stats().Profession),*Describe(B),
		Loot(P.Coins),Loot(P.CountItem(1)),Loot(P.CountItem(2)));
}

FString FTownCombat::Check(const ATownCharacter& A,const ATownCharacter& B,bool RequireRange) const
{
	const auto& Rule=R.State().Duel().Rules;
	if (&A==&B || !A.Id() || !B.Id() || (!A.bNPC && !B.bNPC) || A.IsDead() || B.IsDead()) return TEXT("无效目标或角色已死亡");
	if (Busy(A.Id()) || Busy(B.Id())) return TEXT("已有战斗或正在恢复");
	if (!A.CanStartAction() || R.Survival.bRefillDue || R.Survival.NeedsSettlement(A) || R.Survival.NeedsSettlement(B) ||
		R.Writes.Busy(A.Id()) || R.Writes.Busy(B.Id())) return TEXT("角色忙碌或正在结算");
	if (RequireRange && FVector::DistSquared(A.GetActorLocation(),B.GetActorLocation())>FMath::Square(double(Rule.Radius)))
		return TEXT("目标已离开抢劫范围");
	const auto Remaining=B.SafeUntil-FDateTime::UtcNow().ToUnixTimestamp();
	if (Remaining>0) return FString::Printf(TEXT("目标受保护，还剩 %lld 秒"),Remaining);
	if (A.Stats().Stamina<Rule.StaminaCost) return TEXT("体力不足");
	return {};
}

void FTownCombat::Rob(ATownCharacter& A,int64 Target,int32 Power,int32 Defense)
{
	const double Now=R.World()->GetTimeSeconds();
	R.Calendar.AdvanceClock(Now);
	auto Reject=[&](const FString& Msg){ R.Publish.Rob(A,false,Msg); };
	auto* B=Cast<ATownNpcPawn>(R.Characters.FindPublic(Target));
	if (!B || A.bNPC) return Reject(TEXT("目标已离开"));
	const auto Error=Check(A,*B,true);
	if (!Error.IsEmpty()) return Reject(Error);
	if (Power==-1 && Defense==-1)
	{
		if (auto* PC=R.Sessions.Receiver(A))
			PC->ClientRobPreview(Target,A.GetEffectivePower(),B->GetEffectivePower());
		return;
	}
	if (Power!=A.GetEffectivePower() || Defense!=B->GetEffectivePower()) return Reject(TEXT("力量发生变化，请重新确认"));
	const auto Msg=TryStart(A,*B);
	if (!Msg.IsEmpty()) Reject(Msg);
}

FString FTownCombat::TryStart(ATownCharacter& A,ATownCharacter& B)
{
	auto& GS=R.State();
	const double Now=R.World()->GetTimeSeconds();
	const auto Error=Check(A,B,true);
	if (!Error.IsEmpty()) return Error;
	if (Now<A.NextRaid) return TEXT("操作太快");
	A.NextRaid=Now+.4;
	const auto& Rule=GS.Duel().Rules;
	const int32 Odds=Rule.Odds(A.GetEffectivePower(),B.GetEffectivePower(),A.Stats().Profession);
	FTownBattle Job;
	Job.AttackerInstance=A.Instance();
	Job.DefenderInstance=B.Instance();
	Job.Due=Now+Rule.Duration;
	Job.Plan.Attacker=A.Snapshot();
	Job.Plan.Defender=B.Snapshot();
	const auto Reason=Job.Plan.Prepare(Rule,A.ForceRaid<0?FMath::RandHelper(100)<Odds:A.ForceRaid==1);
	if (!Reason.IsEmpty()) return Reason;
	Job.Reservation=R.Writes.Fence.Reserve({A.Id(),B.Id()});
	if (!Job.Reservation) return TEXT("角色正在结算");
	const auto Id=Job.Plan.Id;
	CharacterBattles.Add(A.Id(),Id);
	CharacterBattles.Add(B.Id(),Id);
	Battles.Add(Id,MoveTemp(Job));
	A.ForceRaid=-1;
	// Never interrupt a pending job until this fight owns both residents.
	if (auto* Target=Cast<ATownNpcPawn>(&B)) R.Actions.Cancel(*Target);
	R.Production.Cancel(B);
	for (auto* C:{&A,&B})
	{
		R.Trade.Interrupt(C->Instance());
		if (auto* NPC=Cast<ATownNpcPawn>(C))
		{
			R.Movement.Stop(C->Id(),ETownMoveResult::Interrupted);
			NPC->TradingUntil=NPC->FoodUntil=0;
		}
		C->SetFighting(true);
	}
	const auto Dir=(B.GetActorLocation()-A.GetActorLocation()).GetSafeNormal2D();
	A.SetActorRotation(Dir.Rotation());
	B.SetActorRotation((-Dir).Rotation());
	auto& V=GS.Encounter.Battles.AddDefaulted_GetRef();
	V.Id=Id;
	V.Attacker=&A;
	V.Defender=&B;
	V.RaiderName=A.DisplayName();
	V.TargetName=B.DisplayName();
	V.Start=GS.GetServerWorldTimeSeconds();
	if (auto* PC=R.Sessions.Receiver(B)) PC->ClientAmbush(V.RaiderName,100-Odds);
	if (Busy(R.NPCs.AfuId)) R.Publish.Merchant();
	GS.ForceNetUpdate();
	UE_LOG(LogTemp,Display,TEXT("[Raid] begin id=%s attacker=%lld defender=%lld odds=%d simultaneous=%d"),*Id.ToString(),A.Id(),B.Id(),Odds,Battles.Num());
	return {};
}

void FTownCombat::TickDuel(double Now)
{
	auto& GS=R.State();
	for (int32 I=GS.Encounter.Battles.Num()-1; I>=0; --I)
	{
		const auto& V=GS.Encounter.Battles[I];
		if (!V.FallAt || Now<V.FallAt+1.45) continue;
		const auto* Job=Battles.Find(V.Id);
		if (Job)
		{
			for (auto Instance:{Job->AttackerInstance,Job->DefenderInstance})
				if (auto* C=R.Characters.FindPublic(Instance)) C->SetFighting(false);
			CharacterBattles.Remove(Job->Plan.Attacker.Id);
			CharacterBattles.Remove(Job->Plan.Defender.Id);
			Battles.Remove(V.Id);
		}
		GS.Encounter.Battles.RemoveAt(I);
		R.Publish.Merchant();
		GS.ForceNetUpdate();
	}
	for (auto& Pair:Battles)
	{
		auto& Job=Pair.Value;
		if (Job.Submitting || Now<Job.Due) continue;
		Job.Submitting=true;
		auto& Plan=Job.Plan;
		if (Plan.bWon) Plan.Defender.SafeUntil=FDateTime::UtcNow().ToUnixTimestamp()+GS.Duel().Rules.ProtectionSeconds;
		FTownWrite W;
		W.Characters={Plan.Attacker,Plan.Defender};
		if (Plan.bWon && Plan.Defender.Id==R.NPCs.AfuId)
		{
			W.MarketOwner=Plan.Defender.Id;
			W.Market=R.Trade.Market;
			for (int I=0;I<2;++I)
				W.Market->Cargo[I]=FMath::Min(W.Market->Cargo[I],Plan.Defender.Profile.CountItem(I+1));
		}
		W.Raid=FTownWrite::FLoot{Plan.Id,Plan.bWon,Plan.Coins,Plan.Wheat,Plan.Fish};
		R.Writes.Submit(R.Characters.FindPublic(Job.AttackerInstance),MoveTemp(W),
			[Id=Plan.Id](FTownServerRuntime& S,ATownCharacter*,bool OK){S.Combat.Finish(Id,OK);},Job.Reservation);
	}
}

void FTownCombat::Finish(FGuid Id,bool Saved)
{
	auto* Job=Battles.Find(Id);
	if (!Job) return;
	auto& GS=R.State();
	auto* V=GS.Encounter.Battles.FindByPredicate([Id](const FTownPublicBattle& Entry){return Entry.Id==Id;});
	check(V);
	const auto& P=Job->Plan;
	V->FallAt=GS.GetServerWorldTimeSeconds();
	V->bWon=P.bWon;
	V->bFailed=!Saved;
	auto* A=R.Characters.FindPublic(Job->AttackerInstance);
	auto* B=R.Characters.FindPublic(Job->DefenderInstance);
	const auto Loot=FString::Printf(TEXT("金币 %d  ·  小麦 %d  ·  鲜鱼 %d"),P.Coins,P.Wheat,P.Fish);
	const FString Error=TEXT("结算未成功，请检查存档");
	const FString Attack=!Saved?Error:P.bWon?TEXT("获得  ")+Loot:FString(TEXT("抢劫失败，已被捕"));
	const FString Defend=!Saved?Error:P.bWon?TEXT("损失  ")+Loot:FString(TEXT("防守成功，未损失物资"));
	if (A)
	{
		if (A->bNPC)
		{
			Last.Add(A->Id(),Attack);
			R.Actions.FinishRaid(*A,Attack,Saved && P.bWon);
		}
		else R.Publish.Rob(*A,Saved && P.bWon,Attack);
	}
	if (B)
	{
		if (B->bNPC) Last.Add(B->Id(),Defend);
		else if (auto* PC=R.Sessions.Receiver(*B)) PC->ClientDefense(Saved && !P.bWon,Defend);
	}
	GS.ForceNetUpdate();
	UE_LOG(LogTemp,Display,TEXT("[Raid] saved=%d won=%d id=%s online=%d/%d"),Saved,P.bWon,*Id.ToString(),A!=nullptr,B!=nullptr);
}
