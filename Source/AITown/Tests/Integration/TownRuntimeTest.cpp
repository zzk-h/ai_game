#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownNpcWorkTest, "AITown.Integration.NpcWork",
                                 EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FTownNpcWorkTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("TownMarketTestDB")))
	{
		AddWarning(TEXT("Requires isolated market QA server"));
		return true;
	}
	FTownServerRuntime* S = nullptr;
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode() == NM_DedicatedServer)
			if (auto* Candidate = FTownServerRuntime::From(C.World()))
			{
				S = Candidate;
				break;
			}
	if (!TestNotNull(TEXT("authority world"), S))
		return false;
	const auto& Beds = S->State().GetBeds();
	const int32 I = Beds.IndexOfByPredicate([](const FTownBed& B) { return B.bFishing && !B.Roots.IsEmpty(); });
	if (!TestTrue(TEXT("shore available"), I != INDEX_NONE && S->Production.Sites.IsValidIndex(I)))
		return false;
	const FVector Spot = Beds[I].Roots[0] + FVector(0, 0, 31);
	auto Spawn = [&](int64 Id, FTownResident Data)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* A = S->World()->SpawnActor<ATownNpcPawn>(Spot, FRotator::ZeroRotator, P);
		Data.Id = Id;
		Data.bNPC = true;
		if (A && !S->Characters.Register(*A, Id, Data))
		{
			A->Destroy();
			return static_cast<ATownNpcPawn*>(nullptr);
		}
		return A;
	};
	const int64 Key = -1;
	auto* A = Spawn(Key, {TEXT("SharedName"), 1, FTownProfile::Create()});
	auto* B = Spawn(-2, {TEXT("SharedName"), 1, FTownProfile::Create()});
	if (!A || !B)
	{
		AddError(TEXT("register NPC"));
		if (A)
			A->Destroy();
		if (B)
			B->Destroy();
		return false;
	}
	TestNull(TEXT("no player connection"), A->GetController());
	TestNull(TEXT("no player camera"), A->FindComponentByClass<UCameraComponent>());
	auto& Farm = S->Production;
	auto& Site = Farm.Sites[I];
	Farm.UsePlot(*A, I, false);
	TestTrue(TEXT("busy plot refuses second user"),Farm.UsePlot(*B,I,false)==ETownProductionResult::SiteOccupied);
	TestTrue(TEXT("exactly one worker"), S->State().Worker(I) == A && B->CanStartAction());
	Farm.TickPlots(Site.End + 0.1);
	TestTrue(TEXT("committed once"),
	         A->Stats().Stamina == 4 && A->Version() == 2 && Site.State.Stage == ETownSiteStage::Waiting);
	const auto Saved = A->Snapshot();
	const auto Old = A->Instance();
	A->Destroy();
	TestNull(TEXT("removed old index"), S->Characters.FindPublic(Old));
	Site.State.ReadyMinute = S->Calendar.Clock.Now().TotalMinutes;
	Farm.TickPlots(S->World()->GetTimeSeconds());
	Farm.UsePlot(*B, I, true);
	TestTrue(TEXT("same display name cannot steal"),
	         B->Stats().CountItem(TownFarm::Fish) == 0 && Site.State.Stage == ETownSiteStage::Ready);
	auto Full=Saved;
	Full.Profile.ChangeItem(TownFarm::Wheat,FTownProfile::Capacity*FTownProfile::StackLimit);
	if (auto* C=Spawn(Key,Full))
	{
		TestTrue(TEXT("full bag preserves catch"),Farm.UsePlot(*C,I,true)==ETownProductionResult::InventoryFull &&
			Site.State.Stage==ETownSiteStage::Ready);
		C->Destroy();
	}
	else AddError(TEXT("full inventory spawn"));
	A = Spawn(Key, Saved);
	if (TestNotNull(TEXT("respawned"), A))
	{
		TestNull(TEXT("old instance rejected"), S->Characters.Find(Key, Old));
		Farm.UsePlot(*A, I, true);
		TestTrue(TEXT("owner can harvest after respawn"), A->Stats().CountItem(TownFarm::Fish) == 1 &&
		                                                      A->Stats().Stamina == 4 &&
		                                                      Site.State.Stage == ETownSiteStage::Empty);
		Farm.UsePlot(*A, I, false);
		A->Destroy();
		TestTrue(TEXT("cancel interrupted work"), Site.State.Stage == ETownSiteStage::Empty);
	}
	B->Destroy();
	auto Empty=Saved;
	Empty.Profile.Stamina=0;
	if (auto* Tired=Spawn(Key,Empty))
	{
		TestTrue(TEXT("no stamina leaves site empty"),Farm.UsePlot(*Tired,I,false)==ETownProductionResult::NoStamina &&
			Site.State.Stage==ETownSiteStage::Empty);
		Tired->Destroy();
	}
	else AddError(TEXT("exhausted NPC spawn"));
	return true;
}
#endif
