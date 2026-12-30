#include "Server/AI/Core/AgentPlan.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"

namespace AgentCore
{
	static bool ReadText(const FJsonObject& Obj, const TCHAR* Key, FString& Out)
	{
		return Obj.HasTypedField<EJson::String>(Key) && Obj.TryGetStringField(Key,Out)
			&& !Out.TrimStartAndEnd().IsEmpty() && Out.Len()<=256;
	}

	static bool Matches(const FJsonObject& Args, const FActionDefinition& Def)
	{
		if (Args.Values.Num()!=Def.Parameters.Num()) return false;
		for (const auto& Field : Def.Parameters)
		{
			if (!Field.Choices.IsEmpty())
			{
				FString Value;
				if (!ReadText(Args,*Field.Name,Value) || !Field.Choices.Contains(Value)) return false;
			}
			else
			{
				double N=0;
				if (!Args.HasTypedField<EJson::Number>(Field.Name) || !Args.TryGetNumberField(Field.Name,N)
					|| !FMath::IsFinite(N) || N<Field.Min || N>Field.Max || N!=int32(N)) return false;
			}
		}
		return true;
	}

	bool FAgentPlan::ParseImmediate(const FString& Json,const TArray<FActionDefinition>& Catalog,FStep& Out,
	                                FString* PublicReason)
	{
		if (PublicReason) PublicReason->Reset();
		TSharedPtr<FJsonObject> Obj;
		const TSharedPtr<FJsonObject>* Args=nullptr;
		FString Name,Reason;
		if (Json.IsEmpty() || Json.Len()>1024 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Obj)
			|| !Obj || !ReadText(*Obj,TEXT("action"),Name)
			|| !Obj->TryGetObjectField(TEXT("params"),Args)) return false;
		// Keep explanations out of the action, memory and authoritative parameters.
		if (Obj->Values.Num()!=2 && (Obj->Values.Num()!=3 || !ReadText(*Obj,TEXT("reason"),Reason))) return false;
		const auto* Def=Catalog.FindByPredicate([&](const FActionDefinition& D){return D.Name==Name;});
		if (!Def || !Matches(**Args,*Def)) return false;
		Out={Name,*Args,false};
		if (PublicReason) *PublicReason=MoveTemp(Reason);
		return true;
	}

	bool FAgentPlan::Parse(const FString& Json, const TArray<FActionDefinition>& Catalog, FAgentPlan& Out)
	{
		// Validate the entire response before publishing even its first step.
		FAgentPlan Plan;
		TSharedPtr<FJsonObject> Obj;
		const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
		if (Json.IsEmpty() || Json.Len()>8192 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Obj)
			|| !Obj || Obj->Values.Num()!=3 || !ReadText(*Obj,TEXT("goal"),Plan.Goal)
			|| !ReadText(*Obj,TEXT("summary"),Plan.Summary) || !Obj->TryGetArrayField(TEXT("actions"),Rows)
			|| Rows->Num()>MaxSteps) return false;

		for (const auto& Row : *Rows)
		{
			if (!Row || Row->Type!=EJson::Object) return false;
			const auto Item=Row->AsObject();
			FStep Step;
			const TSharedPtr<FJsonObject>* Args=nullptr;
			if (!ReadText(*Item,TEXT("action"),Step.Action) || !Item->TryGetObjectField(TEXT("params"),Args)) return false;
			const bool Flag=Item->HasField(TEXT("reconsiderAfter"));
			if (Item->Values.Num()!=(Flag ? 3 : 2) || (Flag && (!Item->HasTypedField<EJson::Boolean>(TEXT("reconsiderAfter"))
				|| !Item->TryGetBoolField(TEXT("reconsiderAfter"),Step.bReconsiderAfter)))) return false;
			if (Step.bReconsiderAfter && Plan.Steps.Num()+1!=Rows->Num()) return false;
			const auto* Def=Catalog.FindByPredicate([&](const FActionDefinition& D){return D.Name==Step.Action;});
			if (!Def || !Matches(**Args,*Def)) return false;
			Step.Params=*Args;
			Plan.Steps.Add(MoveTemp(Step));
		}
		Out=MoveTemp(Plan); // Empty actions explicitly mean idle.
		return true;
	}

	TSharedRef<FJsonObject> FStep::ToJson() const
	{
		auto Data=MakeShared<FJsonObject>();
		Data->SetStringField(TEXT("action"),Action);
		Data->SetObjectField(TEXT("params"),Params);
		if (bReconsiderAfter) Data->SetBoolField(TEXT("reconsiderAfter"),true);
		return Data;
	}

	void FAgentMemory::Remember(int64 Minute, const FString& Detail)
	{
		if (History.Num()>=32) History.RemoveAt(0,1,EAllowShrinking::No);
		History.Add({Minute,Detail.Left(256)});
	}

	FString FAgentMemory::Context(const TArray<FActionDefinition>& Catalog, const FAgentPlan& Current,
	                             int32 Cursor, const FString& Trigger, const FString& Feedback, bool bImmediate) const
	{
		auto Root=MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("rules"),Rules);
		Root->SetStringField(TEXT("persona"),Persona);
		Root->SetObjectField(TEXT("environment"),Environment);
		Root->SetStringField(TEXT("trigger"),Trigger);
		Root->SetStringField(TEXT("feedback"),Feedback);
		Root->SetStringField(TEXT("currentGoal"),Failure ? Failure->GetObjectField(TEXT("originalPlan"))->GetStringField(TEXT("goal")) : Current.Goal);
		if (Failure) Root->SetObjectField(TEXT("failure"),Failure);
		TArray<TSharedPtr<FJsonValue>> Past, Remaining;
		for (const auto& E : History)
		{
			auto Event=MakeShared<FJsonObject>();
			Event->SetNumberField(TEXT("minute"),E.Minute);
			Event->SetStringField(TEXT("detail"),E.Detail);
			Past.Add(MakeShared<FJsonValueObject>(Event));
		}
		for (int32 I=Cursor; I<Current.Steps.Num(); ++I)
		{
			auto Step=MakeShared<FJsonObject>();
			Step->SetStringField(TEXT("action"),Current.Steps[I].Action);
			Step->SetObjectField(TEXT("params"),Current.Steps[I].Params);
			Remaining.Add(MakeShared<FJsonValueObject>(Step));
		}
		Root->SetArrayField(TEXT("history"),Past);
		Root->SetArrayField(TEXT("remaining"),Remaining);
		auto Definitions=MakeShared<FJsonObject>();
		for (const auto& Def : Catalog)
		{
			auto Action=MakeShared<FJsonObject>();
			Action->SetStringField(TEXT("description"),Def.Description);
			auto Params=MakeShared<FJsonObject>();
			for (const auto& P : Def.Parameters)
				Params->SetStringField(P.Name,P.Choices.IsEmpty()
					? FString::Printf(TEXT("int[%d,%d]"),P.Min,P.Max) : FString::Join(P.Choices,TEXT("|")));
			Action->SetObjectField(TEXT("params"),Params);
			Definitions->SetObjectField(Def.Name,Action);
		}
		Root->SetObjectField(TEXT("capabilities"),Definitions);
		Root->SetStringField(TEXT("decision"),bImmediate ? TEXT("immediate") : TEXT("plan"));
		Root->SetStringField(TEXT("format"),bImmediate ? TEXT("One JSON object {action:string,params:object,reason?:string}. The plan is suspended.") :
			TEXT("JSON {goal:string,summary:string,actions:[{action:string,params:object,reconsiderAfter?:bool}]}, 0..8 steps. Only last step may request reconsideration. remaining is pending, not history."));
		FString Text;
		FJsonSerializer::Serialize(Root,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
		return Text;
	}
}
