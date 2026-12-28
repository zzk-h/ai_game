#include "TownServer.h"
#include "TownWalkMap.h"
#include "Async/Async.h"
#include "Engine/World.h"

ATownNpcPawn* FTownNpcManager::Afu() const
{
	return Cast<ATownNpcPawn>(R.Characters.Find(FTownCharacterManager::MerchantId()));
}

void FTownNpcManager::SpawnMerchant()
{
	R.State().Encounter.Rules.Load();
	Async(EAsyncExecution::ThreadPool,
	      [Weak = R.Weak(), DB = R.Writes.Store]()
	      {
		      FTownMerchant M;
		      const bool OK = DB.LoadMerchant(M);
		      AsyncTask(ENamedThreads::GameThread,
		                [Weak, M, OK]()
		                {
			                auto S = Weak.Pin();
			                if (!S || S->NPCs.Afu())
				                return;
			                if (!OK)
			                {
				                UE_LOG(LogTemp, Error, TEXT("[Raid] Merchant unavailable"));
				                return;
			                }
			                auto* World = S->World();
			                const auto* Grid = World->GetSubsystem<UTownWalkMap>();
			                if (!Grid || !Grid->ShopStep.IsSet())
				                return;
			                const FVector Spot = Grid->ShopStep.GetValue() + FVector(-157, 135, 31);
			                auto* NPC = World->SpawnActor<ATownNpcPawn>(Spot, FRotator(0, 54, 0));
			                if (!NPC)
				                return;
			                NPC->bAlwaysRelevant = true;
			                NPC->bStationary = true;
			                NPC->SafeUntil = M.SafeUntil;
			                if (!S->Characters.Register(*NPC, FTownCharacterManager::MerchantId(),
			                                            {TEXT("阿福"), M.Revision, M.Data}))
			                {
				                NPC->Destroy();
				                return;
			                }
			                S->Trade.ApplyMarket(M.Market);
			                S->Publish.Merchant();
			                UE_LOG(LogTemp, Display, TEXT("[Raid] Merchant ready: %s revision=%lld class=%s"),
			                       *Spot.ToString(), M.Revision, *NPC->GetClass()->GetName());
		                });
	      });
}
void FTownNpcManager::Despawn()
{
	if (auto* NPC = Afu())
	{
		R.Characters.Unregister(*NPC);
		NPC->Destroy();
	}
}
void FTownNpcManager::UpdateFacing(double Now)
{
	auto* NPC = Afu();
	if (!NPC || R.Combat.Battle.IsSet() || Now < NextTurn)
		return;
	NextTurn = Now + .45;
	float Best = FMath::Square(R.State().Duel().Rules.Radius + 15);
	FRotator Face(0, 54, 0);
	for (auto* A : R.Characters.OnlinePlayers())
	{
		if (A->IsDead())
			continue;
		const FVector D = A->GetActorLocation() - NPC->GetActorLocation();
		if (D.SizeSquared2D() < Best && D.SizeSquared2D() > 1)
		{
			Face = D.GetSafeNormal2D().Rotation();
			Best = D.SizeSquared2D();
		}
	}
	NPC->SetActorRotation(Face);
}
