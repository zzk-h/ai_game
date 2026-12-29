#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/Network/TownGameState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

// Isolated MySQL only. Destroy the seller on the submission frame, before a game-thread reply is possible.
namespace TownDisconnectTest
{
	class FCheck : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime, ESPMode::ThreadSafe> Weak;
		const double Deadline = FPlatformTime::Seconds() + 25;
		const FString Name = TEXT("QA") + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(9);
		const FString Code = FString::FromInt(FMath::RandRange(1000, 9999));
		TFuture<FTownResident> Initial;
		TFuture<bool> Persisted;
		FTownWrite Copy;
		bool Submitted = false;

	  public:
		FCheck(FAutomationTestBase& InTest, FTownServerRuntime& R) : Test(InTest), Weak(R.Weak()) {}
		virtual bool Update() override
		{
			auto S = Weak.Pin();
			if (!S || FPlatformTime::Seconds() > Deadline)
			{
				Test.AddError(TEXT("World ended or write timed out"));
				return true;
			}
			auto* NPC = S->NPCs.Afu();
			if (!NPC || S->Writes.MerchantBusy() || S->Survival.bRefillDue)
				return false;
			if (!Submitted && !Initial.IsValid())
			{
				Initial =
				    Async(EAsyncExecution::ThreadPool,
				          [DB = S->Writes.Store, Nick = Name, Pin = Code]()
				          {
					          FTownResident P;
					          if (!DB.Enter(Nick, Pin, true, P).IsEmpty() || !DB.Enter(Nick, Pin, false, P).IsEmpty())
						          return FTownResident{};
					          P.Profile.ChangeItem(2, 2);
					          FTownWrite Seed;
					          Seed.Characters.Add(P);
					          if (DB.Commit(Seed) != ETownCommit::Applied)
						          return FTownResident{};
					          ++P.Revision;
					          return P;
				          });
				return false;
			}
			if (!Submitted)
			{
				if (!Initial.IsReady())
					return false;
				auto Player = Initial.Get();
				if (!Test.TestTrue(TEXT("isolated fixture"), Player.Revision > 0 && NPC->Stats().Coins >= 12))
					return true;
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				auto* Pawn =
				    S->World()->SpawnActor<ATownPlayerPawn>(FVector(120, 208, 33), FRotator::ZeroRotator, Params);
				if (!Test.TestNotNull(TEXT("temporary player"), Pawn))
					return true;
				const auto Id = Player.Id;
				if (!S->Characters.Register(*Pawn, Id, Player))
				{
					Pawn->Destroy();
					Test.AddError(TEXT("registration failed"));
					return true;
				}
				auto Next = S->Trade.Snapshot();
				Player.Profile.ChangeCoins(12);
				Player.Profile.ChangeItem(2, -2);
				Next.Data.ChangeCoins(-12);
				Next.Data.ChangeItem(2, 2);
				Copy.Characters.Add(Player);
				Copy.SetMerchant(*NPC,Next);
				S->Trade.CommitSale(*Pawn, MoveTemp(Player), MoveTemp(Next), 1, TEXT("Disconnect QA"), true);
				Pawn->Destroy();
				Test.TestTrue(TEXT("in-flight guard remains"), S->Writes.Busy(Id));
				Test.TestNull(TEXT("seller no longer indexed"), S->Characters.Find(Id));
				Submitted = true;
				return false;
			}
			if (!Persisted.IsValid())
			{
				Test.TestEqual(TEXT("surviving buyer balance"), NPC->Stats().Coins, Copy.Characters[1].Profile.Coins);
				Test.TestEqual(TEXT("surviving buyer fish"), NPC->Stats().CountItem(2),
				               Copy.Characters[1].Profile.CountItem(2));
				Persisted =
				    Async(EAsyncExecution::ThreadPool,
				          [DB = S->Writes.Store, Nick = Name, Pin = Code, Expected = Copy]() mutable
				          {
					          FTownResident P;
					          if (!DB.Enter(Nick, Pin, false, P).IsEmpty() || P.Profile.Coins != 32 ||
					              P.Profile.CountItem(2) != 0)
						          return false;
					          // A stale second submit must roll back. Read back the first commit without replaying it.
					          auto Stale = Expected;
					          Stale.Characters[0] = P;
					          Stale.Characters[0].Profile.ChangeCoins(12);
					          if (DB.Commit(Stale) != ETownCommit::Conflict)
						          return false;
					          bool Matches = false;
					          return DB.Reconcile(Expected, Matches) && Matches && Expected.Characters[0].Profile.Coins == 32;
				          });
				return false;
			}
			if (!Persisted.IsReady())
				return false;
			Test.TestTrue(TEXT("reload, second-row conflict rollback and readback"), Persisted.Get());
			return true;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDisconnectTest, "AITown.Integration.SaleAfterDespawn",
                                 EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownDisconnectTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("TownMarketTestDB")) ||
	    !FParse::Param(FCommandLine::Get(), TEXT("TownDisconnectQA")))
	{
		AddWarning(TEXT("Requires isolated MySQL and TownDisconnectQA"));
		return true;
	}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode() == NM_DedicatedServer)
			if (auto* S = FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownDisconnectTest::FCheck(*this, *S));
				return true;
			}
	AddError(TEXT("No dedicated world"));
	return false;
}
#endif
