#include "Server/AI/Town/TownDialogue.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"

namespace TownTalk
{
	// Search at most sixteen accepted turns. Normalize only the search keys, never the quoted text.
	static FString SearchText(const FString& Raw)
	{
		FString Text;
		for (TCHAR C:Raw)
		{
			if (C>=0xff01 && C<=0xff5e) C-=0xfee0;
			if ((C>=0x3400 && C<=0x9fff) || FChar::IsAlnum(C)) Text.AppendChar(FChar::ToLower(C));
			else Text.AppendChar(' ');
		}
		return Text;
	}

	using FTerms=TSet<uint32>;
	static FTerms Terms(const FString& Text)
	{
		FTerms Out;
		for (int32 I=1;I<Text.Len();++I)
			if (Text[I-1]!=' ' && Text[I]!=' ')
				Out.Add((uint32(Text[I-1])<<16) | uint32(Text[I]));
		return Out;
	}

	static int32 Matches(const FTerms& Query,const FTerms& Words)
	{
		int32 Count=0;
		for (uint32 Pair:Query) Count+=Words.Contains(Pair) ? 1 : 0;
		return Count;
	}

	struct FHit
	{
		int32 Index,Score,Part;
		bool Reply;
	};

	static TArray<FHit> FindOlder(const TArray<const FTurn*>& Own,int32 End,const FString& Said,bool& Trimmed)
	{
		// Give distinct clauses a chance before a second hit on the same subject.
		static const FTerms Fillers=Terms(TEXT("小满 你好 刚才 之前 以前 记得 记不 不记 还记 是否 最初 开始 最开 提到 说过 说的 我说 你说 我们 什么 怎么 哪个 哪儿 时候 那个 那枚 一下 还有 请问 麻烦 可以 能否 你还 上次 后来 当时 告诉 过的 的是 我的 你的 那只 这次 明天 今天"));
		TArray<FString> Parts;
		SearchText(Said).ParseIntoArray(Parts,TEXT(" "),true);
		TArray<FTerms> Queries;
		for (const FString& Part:Parts)
		{
			auto Q=Terms(Part);
			for (auto It=Q.CreateIterator();It;++It) if (Fillers.Contains(*It)) It.RemoveCurrent();
			if (!Q.IsEmpty()) Queries.Add(MoveTemp(Q));
		}
		TArray<FHit> Hits;
		for (int32 I=0;I<End && !Queries.IsEmpty();++I)
		{
			const auto Player=Terms(SearchText(Own[I]->Said));
			const auto Reply=Terms(SearchText(Own[I]->Answer));
			for (int32 Part=0;Part<Queries.Num();++Part)
			{
				const auto& Query=Queries[Part];
				const int32 A=Matches(Query,Player),B=Matches(Query,Reply);
				if (A || B) Hits.Add({I,FMath::Max(A,B),Part,B>A});
			}
		}
		const bool Earliest=Said.Contains(TEXT("最初")) || Said.Contains(TEXT("最开始")) || Said.Contains(TEXT("最早"));
		Hits.Sort([Earliest](const FHit& A,const FHit& B){
			if (A.Score!=B.Score) return A.Score>B.Score;
			if (A.Index==B.Index) return A.Part<B.Part;
			return Earliest ? A.Index<B.Index : A.Index>B.Index;
		});
		TArray<FHit> Selected;
		for (int32 Pass=0;Pass<2;++Pass)
		{
			for (const auto& Hit:Hits)
			{
				if (Selected.ContainsByPredicate([&](const FHit& H){return H.Index==Hit.Index;})) continue;
				if (Selected.Num()==2) { Trimmed=true; return Selected; }
				if (!Pass && !Selected.IsEmpty() && Hit.Part==Selected[0].Part) continue;
				Selected.Add(Hit);
			}
		}
		return Selected;
	}

	void FTranscript::Append(FTurn Turn)
	{
		if (Turns.Num()==Window)
		{
			const int64 Owner=Turns[0].Speaker;
			if (int64* Count=Evictions.Find(Owner)) ++*Count;
			else if (Evictions.Num()<MaxCounters) Evictions.Add(Owner,1);
			Turns.RemoveAt(0);
		}
		Turns.Add(MoveTemp(Turn));
	}

	TOptional<int64> FTranscript::EvictedFor(int64 Speaker) const
	{
		if (const int64* Count=Evictions.Find(Speaker)) return *Count;
		// Once full, an absent key no longer establishes that this is the first conversation.
		if (Evictions.Num()==MaxCounters) return {};
		return 0;
	}

	static void AddHistory(const TSharedRef<FJsonObject>& Data,const FTranscript& History,int64 Speaker,
		const FString& Said,FRecall* Recall)
	{
		if (Recall) *Recall={};
		TArray<const FTurn*> Own;
		for (const FTurn& Turn:History.Rows())
			if (Turn.Speaker==Speaker) Own.Add(&Turn);
		const auto Evicted=History.EvictedFor(Speaker);

		// IDs are local to this authorized history. Gaps cannot reveal another player's turns.
		auto Row=[&](int32 I){
			const auto& Turn=*Own[I];
			auto Entry=MakeShared<FJsonObject>();
			Entry->SetNumberField(TEXT("minute"),Turn.Minute);
			Entry->SetStringField(TEXT("player"),Turn.Said);
			if (!Turn.Answer.IsEmpty()) Entry->SetStringField(TEXT("reply"),Turn.Answer);
			if (Recall)
			{
				const auto Id=FString::Printf(TEXT("M%d"),I+1);
				Entry->SetStringField(TEXT("id"),Id);
				if (Evicted.IsSet()) Entry->SetNumberField(TEXT("turnNumber"),Evicted.GetValue()+I+1);
				Recall->Frame.Sources.Add(Id,FSource{Turn.Message,Turn.Minute,false,Turn.Said});
				if (!Turn.Answer.IsEmpty())
				{
					const auto AnswerId=FString::Printf(TEXT("R%d"),I+1);
					Entry->SetStringField(TEXT("replyId"),AnswerId);
					Recall->Frame.Sources.Add(AnswerId,FSource{Turn.Message,Turn.Minute,true,Turn.Answer});
				}
			}
			return Entry;
		};

		const int32 Start=FMath::Max(0,Own.Num()-4);
		TArray<TSharedPtr<FJsonValue>> Recent;
		for (int32 I=Start;I<Own.Num();++I) Recent.Add(MakeShared<FJsonValueObject>(Row(I)));
		Data->SetArrayField(TEXT("conversation"),Recent);
		if (!Recall) return;

		Recall->Recent=Recent.Num();
		TArray<TSharedPtr<FJsonValue>> Older;
		for (const FHit& Hit:FindOlder(Own,Start,Said,Recall->Trimmed))
		{
			auto Entry=Row(Hit.Index);
			Entry->SetStringField(TEXT("matched"),Hit.Reply ? TEXT("reply") : TEXT("player"));
			Older.Add(MakeShared<FJsonValueObject>(Entry));
			Recall->OlderMessages.Add(Own[Hit.Index]->Message);
		}
		Data->SetArrayField(TEXT("olderTurns"),Older);
		auto Coverage=MakeShared<FJsonObject>();
		Coverage->SetStringField(TEXT("scope"),TEXT("ourTalk"));
		Coverage->SetStringField(TEXT("state"),Older.IsEmpty()?TEXT("noMatch"):TEXT("partial"));
		Coverage->SetBoolField(TEXT("trimmed"),Recall->Trimmed);
		Coverage->SetBoolField(TEXT("canLookup"),false);
		auto Transcript=MakeShared<FJsonObject>();
		Transcript->SetNumberField(TEXT("retainedTurns"),Own.Num());
		Transcript->SetNumberField(TEXT("omittedRetainedTurns"),Own.Num()-Recent.Num()-Older.Num());
		if (Evicted.IsSet())
		{
			const int64 Prior=Evicted.GetValue()+Own.Num();
			Transcript->SetNumberField(TEXT("priorTurns"),Prior);
			Transcript->SetNumberField(TEXT("evictedTurns"),Evicted.GetValue());
			if (!Own.IsEmpty())
			{
				Transcript->SetNumberField(TEXT("firstRetainedTurn"),Evicted.GetValue()+1);
				Transcript->SetNumberField(TEXT("lastRetainedTurn"),Prior);
			}
		}
		Coverage->SetObjectField(TEXT("transcript"),Transcript);
		Data->SetObjectField(TEXT("coverage"),Coverage);
	}

	static FString Write(const TSharedRef<FJsonObject>& Data)
	{
		FString Json;
		FJsonSerializer::Serialize(Data,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
		return Json;
	}

	static TSharedRef<FJsonObject> Snapshot(const FMemoryVersion& Version)
	{
		auto Row=MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("version"),Version.Number);
		Row->SetNumberField(TEXT("minute"),Version.Minute);
		if (!Version.Summary.IsEmpty()) Row->SetStringField(TEXT("summary"),Version.Summary);
		if (!Version.Fields.IsEmpty())
		{
			auto Fields=MakeShared<FJsonObject>();
			auto Origins=MakeShared<FJsonObject>();
			for (const auto& Pair:Version.Fields)
			{
				Fields->SetStringField(Pair.Key,Pair.Value.Value);
				Origins->SetNumberField(Pair.Key,Pair.Value.Minute);
			}
			Row->SetObjectField(TEXT("fields"),Fields);
			Row->SetObjectField(TEXT("fieldMinutes"),Origins);
		}
		TArray<TSharedPtr<FJsonValue>> Quotes;
		for (const auto& S:Version.Sources)
		{
			auto Entry=MakeShared<FJsonObject>();
			Entry->SetNumberField(TEXT("minute"),S.Minute);
			Entry->SetStringField(S.Self?TEXT("reply"):TEXT("player"),S.Quote);
			Quotes.Add(MakeShared<FJsonValueObject>(Entry));
		}
		Row->SetArrayField(TEXT("excerpts"),Quotes);
		return Row;
	}

	void FSocialMemory::Prepare(FMemoryFrame& Frame,const TSharedRef<FJsonObject>& Data)
	{
		Expire(Frame.Minute);
		Frame.Generation=Generation;
		Frame.Targets.Reset();
		const auto& Said=Frame.Sources.FindChecked(TEXT("turn")).Quote;
		const auto Query=Terms(SearchText(Said));
		const bool History=Said.Contains(TEXT("最初")) || Said.Contains(TEXT("最早")) || Said.Contains(TEXT("之前")) ||
			Said.Contains(TEXT("原来")) || Said.Contains(TEXT("撤回")) || Said.Contains(TEXT("最开始")) || Said.Contains(TEXT("以前"));
		struct FCandidate {const FMemoryItem* Item;int32 Rank;};
		TArray<FCandidate> Candidates;
		int32 StoredItems=0,StoredVersions=0;
		for (const auto& K:Items)
		{
			if (K.Speaker!=Frame.Speaker) continue;
			++StoredItems;
			StoredVersions+=K.Versions.Num();
			if (K.Versions.Last().Withdrawn && !History) continue;
			int32 Rank=0;
			for (const auto& V:K.Versions)
			{
				FString Text=V.Summary;
				for (const auto& S:V.Sources) {Text+=TEXT(" ");Text+=S.Quote;}
				for (const auto& Pair:V.Fields) {Text+=TEXT(" ");Text+=Pair.Value.Value;}
				int32 Score=Matches(Query,Terms(SearchText(Text)));
				for (const auto& Cue:V.Cues)
					if (Said.Contains(Cue)) ++Score;
				Rank=FMath::Max(Rank,Score);
			}
			Candidates.Add({&K,Rank});
		}
		// Include recent topics for anaphora and edits such as "change that to two".
		Candidates.Sort([](const FCandidate& A,const FCandidate& B){
			if (A.Rank!=B.Rank) return A.Rank>B.Rank;
			if (A.Item->LastMention!=B.Item->LastMention) return A.Item->LastMention>B.Item->LastMention;
			return A.Item->Key>B.Item->Key;
		});
		TArray<TSharedPtr<FJsonValue>> Memories;
		int32 Remaining=3000-2,Versions=0;
		bool Clipped=false;
		for (const auto& Candidate:Candidates)
		{
			if (Versions>=4) {Clipped=true;break;}
			const auto& K=*Candidate.Item;
			const auto& V=K.Versions.Last();
			const FString Id=FString::Printf(TEXT("K%d"),Memories.Num()+1);
			auto Row=Snapshot(V);
			Row->SetStringField(TEXT("id"),Id);
			Row->SetStringField(TEXT("kind"),K.Kind);
			Row->SetStringField(TEXT("state"),V.Withdrawn?TEXT("withdrawn"):TEXT("current"));
			Row->SetStringField(TEXT("retain"),K.Retain);
			Row->SetNumberField(TEXT("expiresMinute"),K.Expires);
			TArray<TSharedPtr<FJsonValue>> Previous;
			if (History)
			{
				for (int32 I=0;I<K.Versions.Num()-1;++I)
				{
					if (Versions+Previous.Num()+2>4) {Clipped=true;break;}
					Previous.Add(MakeShared<FJsonValueObject>(Snapshot(K.Versions[I])));
				}
				Row->SetArrayField(TEXT("previous"),Previous);
			}
			int32 Size=Write(Row).Len()+1;
			if (Size>Remaining && !Previous.IsEmpty())
			{
				Previous.Reset();
				Row->SetArrayField(TEXT("previous"),Previous);
				Size=Write(Row).Len()+1;
				Clipped=true;
			}
			if (Size>Remaining) {Clipped=true;continue;}
			Remaining-=Size;
			Versions+=1+Previous.Num();
			Frame.Targets.Add(Id,FMemoryFrame::FTarget{K.Key,V.Number});
			Memories.Add(MakeShared<FJsonValueObject>(Row));
		}
		Data->SetStringField(TEXT("decision"),TEXT("dialogueMemory.v1"));
		Frame.VisibleMemories=Memories;
		Data->SetArrayField(TEXT("memories"),Memories);
		const auto& Coverage=Data->GetObjectField(TEXT("coverage"));
		Coverage->SetBoolField(TEXT("memoryTrimmed"),Clipped);
		auto Store=MakeShared<FJsonObject>();
		Store->SetNumberField(TEXT("storedItems"),StoredItems);
		Store->SetNumberField(TEXT("includedItems"),Memories.Num());
		Store->SetNumberField(TEXT("storedVersions"),StoredVersions);
		Store->SetNumberField(TEXT("includedVersions"),Versions);
		Coverage->SetObjectField(TEXT("memoryStore"),Store);
	}

	FString Context(const FTranscript& History,int64 Speaker,const FString& Persona,
		const TSharedRef<FJsonObject>& Environment,const FString& Said,FRecall* Recall,
		FSocialMemory* Memory,int64 Message)
	{
		auto Data=MakeShared<FJsonObject>();
		Data->SetStringField(TEXT("decision"),TEXT("dialogue"));
		Data->SetStringField(TEXT("persona"),Persona);
		Data->SetObjectField(TEXT("environment"),Environment);
		AddHistory(Data,History,Speaker,Said,Recall);
		Data->SetStringField(TEXT("message"),Said);
		if (Memory && Recall)
		{
			auto& Frame=Recall->Frame;
			Frame.Speaker=Speaker;
			Frame.Persona=Persona;
			Frame.Message=Message;
			Frame.Minute=Environment->GetIntegerField(TEXT("minute"));
			Frame.Sources.Add(TEXT("turn"),FSource{Message,Frame.Minute,false,Said});
			Memory->Prepare(Frame,Data);
		}
		return Write(Data);
	}

	static FString Excerpt(FString Text,int32 Limit)
	{
		if (Text.Len()<=Limit) return Text;
		Text.LeftInline(Limit);
		if (FTownDialogueText::Count(Text)<0) Text.LeftChopInline(1);
		return Text+TEXT("…");
	}

	static FString LocalBody(const FString& Reply,bool Active)
	{
		auto Body=MakeShared<FJsonObject>();
		Body->SetStringField(TEXT("reply"),Reply);
		if (Active)
		{
			Body->SetStringField(TEXT("kind"),TEXT("answer"));
			const TArray<TSharedPtr<FJsonValue>> Empty;
			Body->SetArrayField(TEXT("changes"),Empty);
			Body->SetArrayField(TEXT("used"),Empty);
		}
		return Write(Body);
	}

	// Deterministic offline demo, labelled separately from the remote model.
	FString Local(const FString& Json)
	{
		TSharedPtr<FJsonObject> Data;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Data) || !Data) return {};
		const auto Message=Data->GetStringField(TEXT("message"));
		const auto& Past=Data->GetArrayField(TEXT("conversation"));
		const TArray<TSharedPtr<FJsonValue>>* Old=nullptr;
		const bool HasMemory=Data->TryGetArrayField(TEXT("olderTurns"),Old);
		const bool Active=Data->HasField(TEXT("memories"));
		const bool AskPast=Message.Contains(TEXT("最开始")) || Message.Contains(TEXT("最早")) ||
			Message.Contains(TEXT("以前")) || Message.Contains(TEXT("之前")) || Message.Contains(TEXT("记得"));
		FString Reply;
		if (HasMemory && !Message.Contains(TEXT("上一句")))
		{
			// The local simulator sees only the same authorized turns as the remote model.
			TArray<FTurn> Rows;
			auto Append=[&](const TArray<TSharedPtr<FJsonValue>>& List){
				for (const auto& Value:List)
				{
					const auto Row=Value->AsObject();
					auto& Turn=Rows.AddDefaulted_GetRef();
					Turn.Said=Row->GetStringField(TEXT("player"));
					Row->TryGetStringField(TEXT("reply"),Turn.Answer);
					Turn.Message=FCString::Atoi(*Row->GetStringField(TEXT("id")).Mid(1));
				}
			};
			Append(*Old);
			Append(Past);
			Rows.Sort([](const FTurn& A,const FTurn& B){return A.Message<B.Message;});
			TArray<const FTurn*> Own;
			for (const auto& Row:Rows) Own.Add(&Row);
			bool Trimmed=false;
			const bool AskEarliest=Message.Contains(TEXT("最初")) || Message.Contains(TEXT("最早")) || Message.Contains(TEXT("最开始"));
			const auto LocalHits=FindOlder(Own,AskEarliest && !Old->IsEmpty() ? Old->Num() : Own.Num(),Message,Trimmed);
			if (!LocalHits.IsEmpty() && (AskPast || !Old->IsEmpty() || Message.Contains(TEXT("刚才"))))
			{
				const auto& Hit=LocalHits[0];
				const auto& Turn=Rows[Hit.Index];
				FString Quote=Excerpt(Hit.Reply ? Turn.Answer : Turn.Said,75);
				Reply=FString(Hit.Reply?TEXT("我之前说过「"):TEXT("你之前说过「"))+Quote+TEXT("」。");
			}
			else if (AskPast && !Message.Contains(TEXT("刚才")))
				Reply=TEXT("这段我记不清了，能再提醒我一下吗？");
		}
		if (!Reply.IsEmpty()) return LocalBody(Reply,Active);
		if (Message.Contains(TEXT("刚才")) || Message.Contains(TEXT("记得")) || Message.Contains(TEXT("上一句")))
		{
			if (Past.IsEmpty()) Reply=HasMemory ? TEXT("这段我记不清了，能再提醒我一下吗？") : TEXT("我们才刚碰面呢，你想告诉我什么？");
			else Reply=TEXT("我记得，你刚才说的是「")+Excerpt(Past.Last()->AsObject()->GetStringField(TEXT("player")),60)+TEXT("」。");
		}
		else if (Message.Contains(TEXT("老周")) || Message.Contains(TEXT("麦")))
			Reply=TEXT("我种的麦子可得好好算算价钱。你说的是一袋的价吗？");
		else if (Message.Contains(TEXT("吃")) || Message.Contains(TEXT("面包")))
			Reply=Data->GetObjectField(TEXT("environment"))->GetBoolField(TEXT("fed")) ?
				TEXT("这顿我已经吃过了。你呢？") : TEXT("我还惦记着面包呢。你喜欢什么口味？");
		else if (Message.Contains(TEXT("你好")) || Message.Contains(TEXT("是谁")))
			Reply=TEXT("你好呀，我是小满，平时在镇上种麦子。你也是来赶集的吗？");
		else if (Message.Contains(TEXT("再见"))) Reply=TEXT("回头见！下次路过麦田，记得来打个招呼。");
		else Reply=TEXT("嗯，我听着呢。你愿意再讲讲吗？");
		return LocalBody(Reply,Active);
	}
}
