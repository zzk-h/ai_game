#pragma once

#include "Server/AI/Model/AgentModelProvider.h"

namespace AgentCore
{
	// Deterministic simulated latency, no worker, Sleep or network. The caller supplies the scenario.
	class FMockProvider final : public IAgentModelProvider
	{
	public:
		using FGenerate=TFunction<FString(const FModelRequest&)>;
		explicit FMockProvider(FGenerate InGenerate, double InLatency=.25)
			: Generate(MoveTemp(InGenerate)), Latency(InLatency) {}
		void Request(FModelRequest Input, double Now) override
		{
			Jobs.Add({Now+Latency,MoveTemp(Input)});
		}
		void Tick(double Now, TArray<FModelReply>& Replies) override
		{
			while (!Jobs.IsEmpty() && Jobs[0].Due<=Now)
			{
				const auto& Input=Jobs[0].Input;
				Replies.Add({Input.Id,Generate(Input)});
				Jobs.RemoveAt(0);
			}
		}
		void Cancel(uint64 Id) override
		{
			Jobs.RemoveAll([Id](const FJob& Job){ return Job.Input.Id==Id; });
		}
	private:
		struct FJob { double Due; FModelRequest Input; };
		FGenerate Generate;
		double Latency;
		TArray<FJob> Jobs;
	};
}
