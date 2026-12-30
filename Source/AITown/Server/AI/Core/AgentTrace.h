#pragma once

#include "Server/AI/Core/AgentBase.h"
#include "Misc/CommandLine.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"

// The normal trace contains only game observations and validated results.
// Prompt capture is a separate opt-in at the HTTP submission boundary.
namespace AgentCore::Audit
{
	inline bool Enabled()
	{
#if UE_BUILD_SHIPPING || UE_BUILD_TEST
		return false;
#else
		static const bool Active=IsRunningDedicatedServer() && FParse::Param(FCommandLine::Get(),TEXT("TownAgentTrace"));
		return Active;
#endif
	}

	inline void Emit(const FString& Label,uint64 Ticket,const TCHAR* Event,const TSharedRef<FJsonObject>& Row)
	{
		Row->SetStringField(TEXT("agent"),Label);
		Row->SetNumberField(TEXT("ticket"),Ticket);
		Row->SetStringField(TEXT("event"),Event);
		FString Json;
		FJsonSerializer::Serialize(Row,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
		UE_LOG(LogTemp,Display,TEXT("[AgentDecision] %s"),*Json);
	}

	inline void Request(const FString& Label,const FDecisionTrace& C,const FAgentMemory& Memory,const FString& Feedback)
	{
		if (!Enabled()) return;
		auto Row=MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("model"),C.Model);
		Row->SetStringField(TEXT("trigger"),C.Trigger);
		Row->SetNumberField(TEXT("parentPlan"),C.Parent);
		Row->SetNumberField(TEXT("historyCount"),Memory.History.Num());
		Row->SetStringField(TEXT("previousResult"),Feedback.Left(256));
		if (Memory.Environment) Row->SetObjectField(TEXT("environment"),Memory.Environment);
		if (Memory.Failure) Row->SetObjectField(TEXT("failure"),Memory.Failure);
		Emit(Label,C.Id,TEXT("request"),Row);
	}

	inline TSharedPtr<FJsonValue> Step(const FStep& S)
	{
		return MakeShared<FJsonValueObject>(S.ToJson());
	}

	inline void Decision(const FString& Label,const FDecisionTrace& C,const FAgentPlan* Accepted=nullptr,
	                     const FString& PublicReason={})
	{
		if (!Enabled()) return;
		using E=FDecisionTrace::EState;
		auto Row=MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("parentPlan"),C.Parent);
		Row->SetNumberField(TEXT("totalMs"),FMath::RoundToInt(C.TotalMs));
		Row->SetStringField(TEXT("status"),C.State==E::Valid?TEXT("valid"):C.State==E::Invalid?TEXT("invalid"):
			C.State==E::TimedOut?TEXT("timeout"):TEXT("cancelled"));
		if (!C.Source.IsEmpty())
		{
			Row->SetStringField(TEXT("source"),C.Source);
			Row->SetNumberField(TEXT("serviceMs"),FMath::RoundToInt(C.ServiceMs));
		}
		if (Accepted)
		{
			Row->SetStringField(TEXT("goal"),Accepted->Goal);
			Row->SetStringField(TEXT("summary"),Accepted->Summary);
			TArray<TSharedPtr<FJsonValue>> Steps;
			for (const auto& S : Accepted->Steps) Steps.Add(Step(S));
			Row->SetArrayField(TEXT("actions"),Steps);
		}
		if (C.Answer) Row->SetField(TEXT("answer"),Step(C.Answer.GetValue()));
		if (C.Answer && !PublicReason.IsEmpty()) Row->SetStringField(TEXT("reason"),PublicReason);
		Emit(Label,C.Id,TEXT("decision"),Row);
	}

	inline void Result(const FString& Label,uint64 PlanId,uint64 ReplyId,int64 Task,int64 Minute,int32 Cursor,
	                   EResult Status,const FString& Feedback,const TCHAR* Phase)
	{
		if (!Enabled()) return;
		auto Row=MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("planId"),PlanId);
		Row->SetNumberField(TEXT("task"),Task);
		Row->SetNumberField(TEXT("step"),Cursor+1);
		Row->SetNumberField(TEXT("minute"),Minute);
		Row->SetNumberField(TEXT("status"),int32(Status));
		Row->SetStringField(TEXT("phase"),Phase);
		Row->SetStringField(TEXT("result"),Feedback.Left(256));
		Emit(Label,ReplyId?ReplyId:PlanId,Task ? TEXT("receipt") : TEXT("rejection"),Row);
	}
}
