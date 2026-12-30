#pragma once

#include "Server/AI/Core/AgentScheduler.h"
#include "Server/AI/Town/TownNpcAgent.h"
#include "Server/AI/Town/TownDialogue.h"
#include "Server/Core/TownModule.h"

struct FTownAgentManager : FTownModule
{
	explicit FTownAgentManager(FTownServerRuntime& Owner);
	void Start();
	void Attach(const FString& Key, ATownNpcPawn& NPC);
	void Say(ATownPlayerController& PC,int64 Target,int64 Seq,const FString& Text)
	{
		Dialogue.Receive(R,Scheduler,PC,Target,Seq,Text);
	}
	void Tick();
	void Stop();
	void TakeOver(int64 Id);
	FTownNpcAgent* Find(int64 Id) const;
	FString Command(int64 Id, const FString& Op);

private:
	double NextRefresh=0.;
	AgentCore::FAgentScheduler Scheduler;
	FTownDialogue Dialogue;
	TMap<FString,FTownAgentConfig> Profiles;
	TMap<int64,TUniquePtr<FTownNpcAgent>> Agents;
	void Finished(const FTownWorkReceipt& Work);
};
