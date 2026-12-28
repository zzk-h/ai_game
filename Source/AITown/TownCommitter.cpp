#include "TownServer.h"
#include "Async/Async.h"

uint64 FTownWriteFence::Reserve(const FString& Id, bool Merchant)
{
	const auto Key = FTownCharacterManager::MerchantId();
	if ((Id.IsEmpty() && !Merchant) || (!Id.IsEmpty() && Pending.Contains(Id)) || (Merchant && Pending.Contains(Key)))
		return 0;
	const uint64 Op = ++Sequence;
	if (!Id.IsEmpty())
		Pending.Add(Id, Op);
	if (Merchant)
		Pending.Add(Key, Op);
	return Op;
}
bool FTownWriteFence::Owns(uint64 Token, const FString& Id, bool Merchant) const
{
	return Token && (!Id.IsEmpty() || Merchant) && (Id.IsEmpty() || Pending.FindRef(Id) == Token) &&
	       (!Merchant || Pending.FindRef(FTownCharacterManager::MerchantId()) == Token);
}
void FTownWriteFence::Release(uint64 Token, const FString& Id, bool Merchant)
{
	if (!Owns(Token, Id, Merchant))
		return;
	if (!Id.IsEmpty())
		Pending.Remove(Id);
	if (Merchant)
		Pending.Remove(FTownCharacterManager::MerchantId());
}

void FTownCommitter::Save(ATownCharacter& A, FTownResident Next, FDone Done)
{
	FTownWrite Write;
	Write.Player = MoveTemp(Next);
	Submit(&A, MoveTemp(Write), MoveTemp(Done));
}

void FTownCommitter::Submit(ATownCharacter* A, FTownWrite Write, FDone Done, uint64 Reservation)
{
	check(IsInGameThread());
	FJob J;
	const bool HasMerchant = Write.Merchant.IsSet();
	if (Write.Player)
	{
		// A raid can outlive the connection. Its reservation already owns the original ID.
		J.Id = Reservation ? FTownCharacterManager::PlayerId(Write.Player->Nickname) : (A ? A->Id() : FString());
		if (!Reservation && (!A || A->DisplayName() != Write.Player->Nickname ||
		                     A->Version() != Write.Player->Revision || R.Characters.Find(J.Id) != A))
		{
			Done(R, A, false);
			return;
		}
		J.Instance = A ? A->Instance() : 0;
	}
	if (Write.Player && J.Id != FTownCharacterManager::PlayerId(Write.Player->Nickname))
	{
#if WITH_DEV_AUTOMATION_TESTS
		if (!J.Id.StartsWith(TEXT("test:")) || HasMerchant)
#endif
		{
			Done(R, A, false);
			return;
		}
	}
	if (HasMerchant)
	{
		auto* NPC = R.NPCs.Afu();
		if (!NPC || NPC->Version() != Write.Merchant->Revision)
		{
			Fence.Release(Reservation, J.Id, true);
			Done(R, A, false);
			return;
		}
		J.MerchantInstance = NPC->Instance();
	}
	J.Token = Reservation ? Reservation : Fence.Reserve(J.Id, HasMerchant);
	if (!Fence.Owns(J.Token, J.Id, HasMerchant))
	{
		Done(R, A, false);
		return;
	}
	J.Done = MoveTemp(Done);
	J.Write = MoveTemp(Write);
	if (HasMerchant)
		R.Publish.Merchant();
#if WITH_DEV_AUTOMATION_TESTS
	// Test agents use a distinct ID namespace. Never write these identities into players.
	if (A && A->Id().StartsWith(TEXT("test:")) && !HasMerchant)
	{
		const bool Ok = J.Write.Player->Profile.IsValid();
		Complete(MoveTemp(J), Ok, false);
		return;
	}
#endif
	Execute(MoveTemp(J), false);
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
	const bool HasMerchant = J.Write.Merchant.IsSet();
	if (!Fence.Owns(J.Token, J.Id, HasMerchant))
		return;
	ATownCharacter* A = J.Instance ? R.Characters.Find(J.Id, J.Instance) : nullptr;
	// Update each surviving participant independently. A dead connection must not undo the other side.
	if (Applied || Reloaded)
	{
		if (HasMerchant)
		{
			auto* NPC = R.NPCs.Afu();
			const auto& Data = *J.Write.Merchant;
			if (NPC && NPC->Instance() == J.MerchantInstance && (Reloaded || NPC->Version() == Data.Revision))
			{
				NPC->Profile = Data.Data;
				NPC->Revision = Data.Revision + (Reloaded ? 0 : 1);
				NPC->SafeUntil = Data.SafeUntil;
				R.Trade.ApplyMarket(Data.Market);
			}
		}
		if (A && J.Write.Player)
		{
			const auto& Record = *J.Write.Player;
			if (Reloaded || A->Version() == Record.Revision)
			{
				A->Profile = Record.Profile;
				A->Revision = Record.Revision + (Reloaded ? 0 : 1);
				A->RefreshMovement();
				R.Publish.Owner(*A);
			}
		}
	}
	Fence.Release(J.Token, J.Id, HasMerchant);
	if (HasMerchant)
		R.Publish.Merchant();
	J.Done(R, A, Applied);
}
