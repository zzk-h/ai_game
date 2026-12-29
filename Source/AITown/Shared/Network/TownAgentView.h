#pragma once

#include "CoreMinimal.h"
#include "TownAgentView.generated.h"

// Owner-only GM projection. No account, HTTP, raw model output or trade internals.
USTRUCT()
struct FTownAgentView
{
	GENERATED_BODY()
	UPROPERTY() int64 Id=0;
	UPROPERTY() FString Model;
	UPROPERTY() FString State;
	UPROPERTY() FString Rules;
	UPROPERTY() FString Persona;
	UPROPERTY() FString Environment;
	UPROPERTY() FString History;
	UPROPERTY() FString Plan;
	UPROPERTY() FString Goal;
	UPROPERTY() FString Summary;
	UPROPERTY() TArray<FString> Steps;
	UPROPERTY() int32 ActiveStep=INDEX_NONE;
	UPROPERTY() FString Candidate;
	UPROPERTY() FString Instant;
	UPROPERTY() FString Feedback;
	UPROPERTY() FString Timing;
	UPROPERTY() FString Calls;
	UPROPERTY() int32 Requests=0;
	UPROPERTY() bool bEnabled=false;
	UPROPERTY() bool bResponding=false;
	UPROPERTY() bool bCompleted=false;
};
