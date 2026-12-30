#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

namespace AgentCore
{
	// A parameter is either a string from a finite set or an integer in [Min,Max].
	struct FParameter
	{
		FString Name;
		TArray<FString> Choices;
		int32 Min = 0, Max = 0;
	};

	struct FActionDefinition
	{
		FString Name;
		FString Description;
		TArray<FParameter> Parameters;
	};

	struct FStep
	{
		FString Action;
		TSharedPtr<FJsonObject> Params;
		bool bReconsiderAfter = false;
		TSharedRef<FJsonObject> ToJson() const;
	};

	struct FAgentPlan
	{
		FString Goal, Summary;
		TArray<FStep> Steps;
		static constexpr int32 MaxSteps = 8;
		static bool ParseImmediate(const FString& Json,const TArray<FActionDefinition>& Catalog,FStep& Out,
		                           FString* PublicReason=nullptr);
		static bool Parse(const FString& Json, const TArray<FActionDefinition>& Catalog, FAgentPlan& Out);
	};

	struct FAgentMemory
	{
		FString Rules, Persona;
		TSharedPtr<FJsonObject> Environment;
		// Single-use observation for a replacement plan. Never part of the executable queue.
		TSharedPtr<FJsonObject> Failure;
		struct FEvent { int64 Minute; FString Detail; };
		TArray<FEvent> History;

		void Remember(int64 Minute, const FString& Detail);
		FString Context(const TArray<FActionDefinition>& Catalog, const FAgentPlan& Current, int32 Cursor,
		                const FString& Trigger, const FString& Feedback, bool bImmediate=false) const;
	};
}
