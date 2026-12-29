#pragma once

#include "Server/AI/Core/AgentScheduler.h"
#include "Server/AI/Town/TownNpcAgent.h"
#include "Server/Core/TownModule.h"

struct FTownAgentManager : FTownModule
{
	explicit FTownAgentManager(FTownServerRuntime& Owner);
	void Start();
	void Attach(const FString& Key, const ATownNpcPawn& NPC);
	void Tick();
	void Stop();
	void TakeOver(int64 Id);
	FTownNpcAgent* Find(int64 Id) const;
	FString Command(int64 Id, const FString& Op);

private:
	double NextRefresh=0.;
	AgentCore::FAgentScheduler Scheduler;
	TMap<FString,FTownAgentConfig> Profiles;
	TMap<int64,TUniquePtr<FTownNpcAgent>> Agents;
	void Finished(const FTownWorkReceipt& Work);
};
