#include "Server/Persistence/TownCommitter.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Engine/World.h"
#include "Async/Async.h"

void FTownWrite::SetMerchant(const ATownCharacter& NPC, const FTownMerchant& Next)
{
	auto Data = NPC.Snapshot();
	Data.Profile = Next.Data;
	Data.Revision = Next.Revision;
	Data.SafeUntil = Next.SafeUntil;
	Characters.Add(MoveTemp(Data));
	Market = Next.Market;
	MarketOwner = NPC.Id();
}

bool FTownCommitter::MerchantBusy() const
{
	return Busy(R.NPCs.AfuId);
}

void FTownCommitter::SavePosition(ATownCharacter& Actor, FDone Done)
{
	const int64 Id=Actor.Id();
	const uint64 Token=Fence.Reserve({Id});
	if (!Token) return Done(R,&Actor,false);
	Async(EAsyncExecution::ThreadPool,[Weak=R.Weak(),DB=Store,Row=Actor.Snapshot(),Token,
		Instance=Actor.Instance(),Done=MoveTemp(Done)]() mutable {
		const bool OK=DB.SavePosition(Row);
		AsyncTask(ENamedThreads::GameThread,[Weak,Id=Row.Id,Instance,Token,OK,Done=MoveTemp(Done)] {
			auto S=Weak.Pin();
			if (!S || !S->Writes.Fence.Owns(Token,{Id})) return;
			S->Writes.Fence.Release(Token,{Id});
			Done(*S,S->Characters.Find(Id,Instance),OK);
		});
	});
}

void FTownCommitter::Save(ATownCharacter& A, FTownResident Next, FDone Done)
{
	FTownWrite Write;
	Write.Characters.Add(MoveTemp(Next));
	Submit(&A, MoveTemp(Write), MoveTemp(Done));
}

void FTownCommitter::Submit(ATownCharacter* A, FTownWrite Write, FDone Done, uint64 Reservation)
{
	check(IsInGameThread());
	FJob J;
	J.Sender = A ? A->Id() : 0;
	for (const auto& Row : Write.Characters)
		J.Ids.Add(Row.Id);
	J.Ids.Sort();
	auto Reject = [&] {
		if (Reservation) Fence.Release(Reservation,J.Ids);
		Done(R,A,false);
	};
	if (J.Ids.IsEmpty() || (A && (!J.Ids.Contains(A->Id()) || R.Characters.Find(A->Id()) != A)))
		return Reject();
	for (const auto& Row : Write.Characters)
	{
		auto* Actor = R.Characters.Find(Row.Id);
		// An already reserved raid must settle even after either player disconnected.
		if (!Actor && Reservation && Write.Raid && !Row.bNPC) continue;
		if (!Actor || Actor->Version()!=Row.Revision || Actor->DisplayName()!=Row.Nickname ||
			Actor->bNPC!=Row.bNPC || !Row.Profile.IsValid()) return Reject();
		J.Instances.Add(Row.Id, Actor->Instance());
	}
	J.Token = Reservation ? Reservation : Fence.Reserve(J.Ids);
	if (!Fence.Owns(J.Token,J.Ids)) return Reject();
	J.Done = MoveTemp(Done);
	J.Write = MoveTemp(Write);
	if (J.Ids.Contains(R.NPCs.AfuId)) R.Publish.Merchant();
#if WITH_DEV_AUTOMATION_TESTS
	if (J.Ids.Num()==1 && J.Ids[0]<0)
		return Complete(MoveTemp(J),true,false);
#endif
	Execute(MoveTemp(J),false);
}

void FTownCommitter::Execute(FJob Job, bool ReadOnly)
{
	Async(EAsyncExecution::ThreadPool,
	      [Weak = R.Weak(), DB = Store, J = MoveTemp(Job), ReadOnly]() mutable
	      {
		      const auto Status = ReadOnly ? ETownCommit::Unknown : DB.Commit(J.Write);
		      bool Applied = Status == ETownCommit::Applied;
		      const bool Reload = Status == ETownCommit::Unknown || Status == ETownCommit::Conflict;
		      bool Resolved = true;
		      if (Reload)
		      {
			      bool Matches = false;
			      Resolved = DB.Reconcile(J.Write, Matches);
			      Applied = Matches && Status == ETownCommit::Unknown;
		      }
		      AsyncTask(ENamedThreads::GameThread,
		                [Weak, J = MoveTemp(J), Resolved, Applied, Reload]() mutable
		                {
			                auto S = Weak.Pin();
			                if (!S)
				                return;
			                if (!Resolved)
			                {
				                UE_LOG(LogTemp, Warning, TEXT("[TownStore] op=%llu pending reconciliation"), J.Token);
				                S->Writes.Unresolved.Add(MoveTemp(J));
				                return;
			                }
			                S->Writes.Complete(MoveTemp(J), Applied, Reload);
		                });
	      });
}

void FTownCommitter::Tick(double Now)
{
	if (Unresolved.IsEmpty() || Now < RetryAt)
		return;
	RetryAt = Now + 3;
	auto Jobs = MoveTemp(Unresolved);
	for (auto& J : Jobs)
		Execute(MoveTemp(J), true);
}

void FTownCommitter::Complete(FJob J, bool Applied, bool Reloaded)
{
	check(IsInGameThread());
	if (!Fence.Owns(J.Token,J.Ids)) return;
	if (Applied || Reloaded)
	{
		for (const auto& Row : J.Write.Characters)
		{
			const int64 Instance = J.Instances.FindRef(Row.Id);
			auto* Actor = Instance ? R.Characters.Find(Row.Id,Instance) : nullptr;
			if (!Actor || (!Reloaded && Actor->Version()!=Row.Revision)) continue;
			Actor->Profile = Row.Profile;
			Actor->SafeUntil = Row.SafeUntil;
			Actor->Revision = Row.Revision + (Reloaded ? 0 : 1);
			Actor->RefreshMovement();
			R.Publish.Owner(*Actor);
		}
		if (J.Write.Market) R.Trade.ApplyMarket(*J.Write.Market);
	}
	Fence.Release(J.Token,J.Ids);
	if (J.Ids.Contains(R.NPCs.AfuId)) R.Publish.Merchant();
	J.Done(R,J.Sender ? R.Characters.Find(J.Sender,J.Instances.FindRef(J.Sender)) : nullptr,Applied);
}
