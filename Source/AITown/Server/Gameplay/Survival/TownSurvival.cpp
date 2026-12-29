#include "Server/Gameplay/Survival/TownSurvival.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Async/Async.h"
#include "Engine/World.h"

bool FTownSurvival::Enabled(const ATownCharacter& A) const
{
	return !A.bNPC || EnabledInstances.Contains(A.Instance());
}

void FTownSurvival::SetEnabled(ATownNpcPawn& A, bool Enable, FResult Done)
{
	if (bRefillDue || R.Writes.Busy(A.Id()) || NeedsSettlement(A))
		return Done(false,TEXT("请等待当前结算完成"));
	if (!Enable)
	{
		EnabledInstances.Remove(A.Instance());
		return Done(true,TEXT("已关闭漏餐结算，保留饥饿状态"));
	}
	if (Enabled(A)) return Done(true,TEXT("漏餐结算已开启"));
	auto Next=A.Snapshot();
	Next.Profile.Meals.Join(MealRules.At(R.Calendar.Clock.Now().TotalMinutes),MealRules);
	R.Calendar.SaveClock();
	R.Writes.Save(A,MoveTemp(Next),[Done=MoveTemp(Done)](FTownServerRuntime& S, ATownCharacter* NPC, bool OK) {
		if (!NPC) return;
		if (OK) S.Survival.EnabledInstances.Add(NPC->Instance());
		Done(OK,OK ? TEXT("已开启漏餐结算") : TEXT("开启失败，请重试"));
	});
}

void FTownSurvival::OnDeath(ATownCharacter& A)
{
	if (auto* NPC=Cast<ATownNpcPawn>(&A))
	{
		R.Agents.TakeOver(A.Id());
		R.Actions.Cancel(*NPC);
		R.Movement.Stop(A.Id(),ETownMoveResult::Interrupted);
		R.Trade.Interrupt(A.Instance());
	}
	R.Production.Cancel(A);
}

bool FTownSurvival::NeedsSettlement(const ATownCharacter& A) const
{
	const auto& M=A.Stats().Meals;
	const auto Now=R.Calendar.Clock.Now().TotalMinutes;
	return DirtyMeals.Contains(A.Id()) || (M.Bonus && M.Until<=Now) ||
		(Enabled(A) && (!A.bNPC || !A.IsDead()) && M.Due(MealRules.At(Now)));
}
void FTownSurvival::SettleMeals()
{
	if (bRefillRunning || R.World()->GetTimeSeconds() < RetryMealsAt)
		return;
	const auto Window = MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
	for (auto* A : R.Characters.All())
	{
		if (!NeedsSettlement(*A) || R.Writes.Busy(A->Id()))
			continue;
		auto Next = A->Snapshot();
		if (Enabled(*A)) Next.Profile.Meals.Settle(Window);
		else Next.Profile.Meals.Join(Window,MealRules);
		DirtyMeals.Remove(A->Id());
		R.Writes.Save(*A, MoveTemp(Next),
		              [](FTownServerRuntime& S, ATownCharacter* Player, bool OK)
		              {
			              if (!Player)
				              return;
			              if (!OK)
			              {
				              S.Survival.DirtyMeals.Add(Player->Id());
				              S.Survival.RetryMealsAt = S.World()->GetTimeSeconds() + 2;
			              }
			              else if (Player->IsDead())
				              S.Survival.OnDeath(*Player);
		              });
	}
}

void FTownSurvival::Eat(ATownCharacter& Actor, uint8 Item, uint8 Choice, int64 Expected, FResult Done)
{
	R.Calendar.AdvanceClock(R.World()->GetTimeSeconds());
	auto Reject=[&](const FString& Error) {
		if (Done) return Done(false,Error);
		R.Publish.Meal(Actor,Error,0);
	};
	if (R.Blocked(Actor))
		return Reject(TEXT("操作进行中，请稍后重试"));
	const auto W = MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
	auto Next = Actor.Snapshot();
	if (!Enabled(Actor)) Next.Profile.Meals.Join(W,MealRules);
	const FString Error = TownMeals::Eat(Next.Profile, W, Item, Choice, Expected);
	if (!Error.IsEmpty())
		return Reject(Error);
	R.Calendar.SaveClock();
	const FString Receipt = FString::Printf(TEXT("%s已完成  ·  %s −1%s"), W.Name(), FTownProfile::ItemName(Item),
	                                        Actor.Stats().Meals.Missed ? TEXT("  ·  饥饿解除") : TEXT(""));
	R.Writes.Save(Actor, MoveTemp(Next),
	              [Receipt, Item, Done=MoveTemp(Done)](FTownServerRuntime& S, ATownCharacter* A, bool OK)
	              {
		              if (Done) return Done(OK,OK ? Receipt : FString(TEXT("进食保存失败")));
		              if (A)
			              S.Publish.Meal(*A, OK ? Receipt : FString(TEXT("进食保存失败")), OK ? Item : 0);
	              });
}

void FTownSurvival::TryDailyRefill(double Now)
{
	if (bRefillRunning || R.NPCs.Loading || R.Sessions.PendingCount || !R.Writes.Fence.Pending.IsEmpty() || Now < RetryRefillAt)
		return;
	for (auto* A : R.Characters.All())
		if (NeedsSettlement(*A))
			return;
	bRefillRunning = true;
	Async(EAsyncExecution::ThreadPool,
	      [Weak = R.Weak(), DB = R.Writes.Store]()
	      {
		      const bool Saved = DB.RefillStamina();
		      AsyncTask(ENamedThreads::GameThread,
		                [Weak, Saved]()
		                {
			                auto S = Weak.Pin();
			                if (!S)
				                return;
			                auto& Life = S->Survival;
			                Life.bRefillRunning = false;
			                if (!Saved)
			                {
				                Life.RetryRefillAt = S->World()->GetTimeSeconds() + 3;
				                return;
			                }
			                Life.bRefillDue = false;
			                for (auto* A : S->Characters.All())
			                {
				                if (A->Profile.Stamina == FTownProfile::MaxStamina)
					                continue;
				                A->Profile.Stamina = FTownProfile::MaxStamina;
				                ++A->Revision;
				                S->Publish.Owner(*A);
				                if (A->Id()==S->NPCs.AfuId) S->Publish.Merchant();
			                }
			                UE_LOG(LogTemp, Display, TEXT("[Stamina] Daily refill committed day=%lld"),
			                       S->Calendar.Clock.Now().Day());
		                });
	      });
}
