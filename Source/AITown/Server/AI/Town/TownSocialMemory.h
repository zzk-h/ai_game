#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class FJsonValue;

namespace TownTalk
{
	struct FSource
	{
		int64 Message=0, Minute=0;
		bool Self=false;
		FString Quote;
	};

	// Only the server knows the mapping from request-local M/R/K references to events.
	struct FMemoryFrame
	{
		struct FTarget { int64 Key; int32 Version; };
		int64 Speaker=0, Message=0, Minute=0;
		uint64 Generation=0;
		TMap<FString,FSource> Sources;
		TMap<FString,FTarget> Targets;
		FString Persona;
		TArray<TSharedPtr<FJsonValue>> VisibleMemories;
	};

	struct FMemoryRepair
	{
		int64 Speaker=0,Message=0;
		uint64 Generation=0;
		FString Input,DeliveredReply;
		TArray<FString> Operations;
	};

	enum class ERepairResult : uint8 { Saved, Abandoned, Rejected, Stale };

	struct FMemoryVersion
	{
		struct FField { FString Value; int64 Message,Minute; };
		int32 Number=1;
		int64 Minute=0;
		FString Summary, Basis;
		TArray<FString> Cues;
		TArray<FSource> Sources;
		TMap<FString,FField> Fields;
		bool Withdrawn=false;
	};
	struct FMemoryItem
	{
		int64 Key=0, Speaker=0, Expires=0, LastMention=0, Edited=0;
		FString Kind, Retain;
		TArray<FMemoryVersion> Versions;
	};

	// One store per conversational resident. No dependency on a client, database or action queue.
	class FSocialMemory
	{
	public:
		void Prepare(FMemoryFrame& Frame,const TSharedRef<FJsonObject>& Data);
		bool Commit(const FMemoryFrame& Frame,int64 Now,const FString& Json,FString& Reply,FMemoryRepair* Repair=nullptr);
		ERepairResult RepairOnce(const FMemoryFrame& Frame,int64 Now,FMemoryRepair& Repair,const FString& Json);
		bool Current(const FMemoryFrame& Frame,int64 Now) const;
		void Expire(int64 Now);
		void Reset();
		static bool ValidEnvelope(const FString& Json);
		static bool ReadAnswer(const FString& Json,FString& Out);
		static bool ValidRepair(const FString& Json);
		static const TCHAR* RepairInstructions();
		static const TCHAR* Instructions();
#if WITH_DEV_AUTOMATION_TESTS
		const TArray<FMemoryItem>& Inspect() const {return Items;}
#endif
	private:
		uint64 Generation=1;
		int64 Sequence=0, LastCommit=0;
		TArray<FMemoryItem> Items;
	};
}
