#pragma once

#include "CoreMinimal.h"
#include "TownDialogueTypes.generated.h"

// The wire payload is bounded before allocating or decoding a client string.
USTRUCT()
struct FTownDialogueText
{
	GENERATED_BODY()
	UPROPERTY() FString Value;
	bool NetSerialize(FArchive& Ar,UPackageMap*,bool& Success)
	{
		uint8 N=0;
		if (Ar.IsSaving())
		{
			if (Value.Len()>240) { Ar.SetError(); Success=false; return false; }
			N=uint8(Value.Len());
		}
		Ar << N;
		if (N>240) { Ar.SetError(); Success=false; return false; }
		if (Ar.IsLoading()) Value.Reset(N);
		for (int32 I=0;I<N;++I)
		{
			uint16 Unit=Ar.IsSaving() ? uint16(Value[I]) : 0;
			Ar << Unit;
			if (Ar.IsLoading()) Value.AppendChar(TCHAR(Unit));
		}
		Success=!Ar.IsError();
		return true;
	}

	static int32 Count(const FString& S)
	{
		int32 Total=0;
		for (int32 I=0;I<S.Len();++I)
		{
			const uint32 C=S[I];
			if (C<32 || (C>=127 && C<=159) || (C>=0x200B && C<=0x200F) ||
				(C>=0x2028 && C<=0x202E) || (C>=0x2060 && C<=0x206F) || C==0xFEFF) return INDEX_NONE;
			if (C>=0xD800 && C<=0xDFFF)
			{
				if (C>0xDBFF || ++I>=S.Len() || S[I]<0xDC00 || S[I]>0xDFFF) return INDEX_NONE;
			}
			++Total;
		}
		return Total;
	}
	static bool Valid(const FString& S,int32 Limit=120)
	{
		const int32 N=Count(S);
		return N>0 && N<=Limit && !S.TrimStartAndEnd().IsEmpty();
	}
};

template<> struct TStructOpsTypeTraits<FTownDialogueText> : TStructOpsTypeTraitsBase2<FTownDialogueText>
{
	enum { WithNetSerializer=true };
};

UENUM()
enum class ETownTalkStatus : uint8 { Heard, Answered, Rejected, Unanswered };
