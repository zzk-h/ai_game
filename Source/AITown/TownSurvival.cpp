#include "TownServer.h"
#include "Async/Async.h"
#include "Engine/World.h"

bool FTownSurvival::NeedsSettlement(const ATownCharacter& A) const
{
	return A.IsA<ATownPlayerPawn>() &&
	       (DirtyMeals.Contains(A.Id()) || A.Stats().Meals.Due(MealRules.At(R.Calendar.Clock.Now().TotalMinutes)));
}
void FTownSurvival::SettleMeals()
{
	if (bRefillRunning || R.World()->GetTimeSeconds() < RetryMealsAt)
		return;
	const auto Window = MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
	for (auto* A : R.Characters.OnlinePlayers())
	{
		if (!NeedsSettlement(*A) || R.Writes.Busy(A->Id()))
			continue;
		auto Next = A->Snapshot();
		Next.Profile.Meals.Settle(Window);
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
				              S.Production.Cancel(*Player);
		              });
	}
}

void FTownSurvival::Eat(ATownCharacter& Actor, uint8 Item, uint8 Choice, int64 Expected)
{
	R.Calendar.AdvanceClock(R.World()->GetTimeSeconds());
	if (R.Blocked(Actor))
		return R.Publish.Meal(Actor, TEXT("操作进行中，请稍后重试"), 0);
	const auto W = MealRules.At(R.Calendar.Clock.Now().TotalMinutes);
	auto Next = Actor.Snapshot();
	const FString Error = TownMeals::Eat(Next.Profile, W, Item, Choice, Expected);
	if (!Error.IsEmpty())
		return R.Publish.Meal(Actor, Error, 0);
	R.Calendar.SaveClock();
	const FString Receipt = FString::Printf(TEXT("%s已完成  ·  %s −1%s"), W.Name(), FTownProfile::ItemName(Item),
	                                        Actor.Stats().Meals.Missed ? TEXT("  ·  饥饿解除") : TEXT(""));
	R.Writes.Save(Actor, MoveTemp(Next),
	              [Receipt, Item](FTownServerRuntime& S, ATownCharacter* A, bool OK)
	              {
		              if (A)
			              S.Publish.Meal(*A, OK ? Receipt : FString(TEXT("进食保存失败")), OK ? Item : 0);
	              });
}

void FTownSurvival::TryDailyRefill(double Now)
{
	if (bRefillRunning || R.Sessions.PendingCount || !R.Writes.Fence.Pending.IsEmpty() || Now < RetryRefillAt)
		return;
	for (auto* A : R.Characters.OnlinePlayers())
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
			                for (auto* A : S->Characters.OnlinePlayers())
			                {
				                if (A->Profile.Stamina == FTownProfile::MaxStamina)
					                continue;
				                A->Profile.Stamina = FTownProfile::MaxStamina;
				                ++A->Revision;
				                S->Publish.Owner(*A);
			                }
			                UE_LOG(LogTemp, Display, TEXT("[Stamina] Daily refill committed day=%lld"),
			                       S->Calendar.Clock.Now().Day());
		                });
	      });
}
