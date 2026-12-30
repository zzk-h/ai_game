#pragma once

#include "CoreMinimal.h"

namespace AgentCore
{
	using FValidateReply=TFunction<bool(const FString&)>;

	struct FModelRequest
	{
		uint64 Id;
		FString Model;
		FString Context;
		bool bImmediate=false;
		FValidateReply Validate; // Captures the submitted catalog by value.
		bool bDialogue=false; // Private text. Never capture or route to the action generator.
	};

	struct FModelReply
	{
		uint64 Id;
		FString Json;
		FString Source=TEXT("Mock");
		double ServiceMs=0.; // Filled by the scheduler, excludes waiting for a slot.
	};

	// Polled on the game thread. Providers never receive an actor, agent or runtime reference.
	class IAgentModelProvider
	{
	public:
		virtual ~IAgentModelProvider() = default;
		virtual void Request(FModelRequest Request, double Now) = 0;
		virtual void Tick(double Now, TArray<FModelReply>& Replies) = 0;
		virtual void Cancel(uint64 Id) = 0;
	};
}
