#if WITH_DEV_AUTOMATION_TESTS
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Network/TownGameState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

namespace TownDialogueQA
{
	class FSession final : public IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TWeakPtr<FTownServerRuntime,ESPMode::ThreadSafe> Weak;
		double End=FPlatformTime::Seconds()+500.;
		bool Placed=false;
		int64 Version=0;
	public:
		FSession(FAutomationTestBase& T,FTownServerRuntime& R):Test(T),Weak(R.Weak()){}
		bool Update() override
		{
			auto S=Weak.Pin();
			if (!S || FPlatformTime::Seconds()>End) { Test.AddError(TEXT("dialogue QA timeout")); return true; }
			auto* NPC=S->NPCs.FindBySpawnKey(TEXT("resident_002"));
			if (!NPC || NPC->DialogueMode!=3 || S->Survival.bRefillDue || !S->Writes.Fence.Pending.IsEmpty()) return false;
			if (!Version)
			{
				S->Calendar.Clock.Start(S->World()->GetTimeSeconds(),720);
				S->Calendar.RunClockCommand(TEXT("speed 0"));
				Version=NPC->Version();
				UE_LOG(LogTemp,Display,TEXT("[TalkQA] waiting for client"));
			}
			if (!Placed)
			{
				for (const auto& Pair : S->Sessions.Connections)
				{
					auto* Player=S->Sessions.Resolve(Pair.Key);
					if (!Player || !Pair.Key->CanUseGM()) continue;
					for (int32 I=0;I<12;++I)
					{
						const FVector D=FVector(65,0,0).RotateAngleAxis(30.*I,FVector::UpVector);
						bool Closest=true;
						for (int32 Other=1;Other<=5;++Other)
						{
							auto* N=S->NPCs.FindBySpawnKey(FString::Printf(TEXT("resident_%03d"),Other));
							if (N && N!=NPC && FVector::Dist(N->GetActorLocation(),NPC->GetActorLocation()+D)<70.) Closest=false;
						}
						if (!Closest) continue;
						if (Player->TeleportTo(NPC->GetActorLocation()+D,FRotator::ZeroRotator))
						{
							Placed=true;
							Player->ForceNetUpdate();
							return false;
						}
					}
					Test.AddError(TEXT("no space near NPC"));
					return true;
				}
				return false;
			}
			if (!S->Sessions.Connections.IsEmpty()) return false;
			auto* Agent=S->Agents.Find(NPC->Id());
			Test.TestTrue(TEXT("chat did not activate or mutate NPC"),Agent && !Agent->Enabled() &&
				Agent->RequestCount()==0 && Agent->GetMemory().History.IsEmpty() && NPC->Version()==Version);
			return true;
		}
	};
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTownDialogueIntegration,"AITown.Integration.Dialogue",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)
bool FTownDialogueIntegration::RunTest(const FString&)
{
	const TCHAR* Cmd=FCommandLine::Get();
	for (const TCHAR* Flag:{TEXT("TownDialogueQA"),TEXT("TownGM"),TEXT("TownMarketTestDB"),TEXT("TownTestClock"),TEXT("TownDeepSeekWire"),TEXT("TownDialogueFlash")})
		if (!FParse::Param(Cmd,Flag)) {AddWarning(TEXT("Skipped isolated dialogue QA"));return true;}
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.World() && C.World()->GetNetMode()==NM_DedicatedServer && C.World()->URL.Port==17893)
			if (auto* S=FTownServerRuntime::From(C.World()))
			{
				AddCommand(new TownDialogueQA::FSession(*this,*S));
				return true;
			}
	AddError(TEXT("Isolated QA world required"));
	return false;
}
#endif
