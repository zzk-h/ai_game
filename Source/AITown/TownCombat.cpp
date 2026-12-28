#include "TownServer.h"
#include "Engine/World.h"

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
	if (!E.Merchant || Battle.IsSet() || R.Writes.MerchantBusy())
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

void FTownCombat::Rob(ATownCharacter& Actor, int32 Power, int32 Defense)
{
	auto& GS = R.State();
	auto& E = GS.Encounter;
	const double Now = R.World()->GetTimeSeconds();
	R.Calendar.AdvanceClock(Now);
	auto Reject = [&](const TCHAR* Text) { R.Publish.Rob(Actor, false, Text); };
	auto* NPC = R.NPCs.Afu();
	if (!NPC || Actor.IsDead() || &Actor == NPC || Actor.Id() != FTownCharacterManager::PlayerId(Actor.DisplayName()))
		return Reject(TEXT("无法发起抢劫"));
	if (Battle && Raider == Actor.Instance())
		return;
	if (E.bBusy || Now < Actor.NextRaid || R.Blocked(Actor))
		return Reject(TEXT("操作中，请稍后再试"));
	Actor.NextRaid = Now + .4;
	const FVector From = Actor.GetActorLocation(), To = NPC->GetActorLocation();
	if (FVector::DistSquared(From, To) > FMath::Square(double(E.Rules.Radius)))
		return Reject(TEXT("请靠近阿福"));
	if (NPC->SafeUntil > FDateTime::UtcNow().ToUnixTimestamp())
		return Reject(TEXT("阿福还在保护期"));
	const auto& P = Actor.Stats();
	const int32 Actual = P.Meals.Effective(P.Power, 1, R.Survival.MealRules, R.Calendar.Clock.Now().TotalMinutes);
	if (Actual != Power || NPC->Stats().Power != Defense)
		return Reject(TEXT("力量发生变化，请重新确认"));
	const int32 Odds = E.Rules.Odds(Actual, Defense, P.Profession);
	FTownRaid Job;
	Job.Player = Actor.Snapshot();
	Job.NPC = R.Trade.Snapshot();
	const FString Error =
	    Job.Prepare(E.Rules, Actor.ForceRaid >= 0 ? Actor.ForceRaid == 1 : FMath::RandHelper(100) < Odds);
	if (!Error.IsEmpty())
		return Reject(*Error);
	Reservation = R.Writes.Fence.Reserve(Actor.Id(), true);
	if (!Reservation)
		return Reject(TEXT("操作中，请稍后再试"));
	Raider = Actor.Instance();
	Battle = MoveTemp(Job);
	Actor.ForceRaid = -1;
	Actor.SetFighting(true);
	E.Attacker = &Actor;
	E.Start = GS.GetServerWorldTimeSeconds();
	E.Fallen = nullptr;
	Actor.SetActorRotation((To - From).GetSafeNormal2D().Rotation());
	NPC->SetActorRotation((From - To).GetSafeNormal2D().Rotation());
	R.Publish.Merchant();
	UE_LOG(LogTemp, Display, TEXT("[Raid] begin id=%s chance=%d"), *Battle->Id.ToString(), Odds);
}

void FTownCombat::TickDuel(double Now)
{
	auto& E = R.State().Encounter;
	if (E.Fallen && Now > E.FallAt + 1.45)
		E.Fallen = nullptr;
	if (!Battle || Submitting || Now < E.Start + E.Rules.Duration)
		return;
	Submitting = true;
	if (Battle->bWon)
		Battle->NPC.SafeUntil = FDateTime::UtcNow().ToUnixTimestamp() + E.Rules.ProtectionSeconds;
	FTownWrite W;
	W.Player = Battle->Player;
	W.Merchant = Battle->NPC;
	W.Raid = FTownWrite::FLoot{Battle->Id, Battle->bWon, Battle->Coins, Battle->Wheat, Battle->Fish};
	R.Writes.Submit(
	    R.Characters.FindPublic(Raider), MoveTemp(W),
	    [](FTownServerRuntime& S, ATownCharacter* A, bool OK)
	    {
		    auto& Fight = S.Combat;
		    auto& Duel = S.State().Encounter;
		    const auto& Result = *Fight.Battle;
		    if (OK)
		    {
			    Duel.Fallen = Result.bWon ? Duel.Merchant.Get() : A;
			    Duel.FallAt = S.World()->GetTimeSeconds();
			    S.NPCs.NextTurn = Duel.FallAt + 1.5;
		    }
		    if (A)
		    {
			    A->SetFighting(false);
			    const auto Msg =
			        FString::Printf(TEXT("金币 +%d　小麦 +%d　鲜鱼 +%d"), Result.Coins, Result.Wheat, Result.Fish);
			    S.Publish.Rob(*A, OK && Result.bWon,
			                  !OK           ? TEXT("结算失败，请检查存档")
			                  : Result.bWon ? Msg
			                                : FString(TEXT("抢劫失败，已被捕")));
		    }
		    UE_LOG(LogTemp, Display, TEXT("[Raid] saved=%d won=%d online=%d"), OK, Result.bWon, A != nullptr);
		    Duel.Attacker = nullptr;
		    Fight.Battle.Reset();
		    Fight.Raider = 0;
		    Fight.Submitting = false;
		    S.Publish.Merchant();
	    },
	    Reservation);
}
