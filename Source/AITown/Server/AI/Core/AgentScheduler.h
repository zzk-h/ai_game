#pragma once

#include "Server/AI/Model/AgentModelProvider.h"

namespace AgentCore
{
	// World-scoped tickets are never reused. Only the holder of the live ticket can take a reply.
	class FAgentScheduler
	{
	public:
		explicit FAgentScheduler(TUniquePtr<IAgentModelProvider> InProvider, int32 InLimit=2)
			: Provider(MoveTemp(InProvider)), Limit(FMath::Max(1,InLimit)) {}
		uint64 Submit(FString Model, FString Context, bool bImmediate=false, FValidateReply Validate={},bool bDialogue=false);
		void Tick(double Now);
		void Cancel(uint64 Id);
		bool Take(uint64 Id, FString& Json, FString* Source=nullptr, double* ServiceMs=nullptr);
		int32 Running() const { return Active.Num(); }
		int32 Waiting() const { return Pending.Num(); }
	private:
		TUniquePtr<IAgentModelProvider> Provider;
		int32 Limit;
		uint64 Sequence=0;
		TArray<FModelRequest> Pending;
		TMap<uint64,double> Active;
		TMap<uint64,FModelReply> Ready;
	};
}
