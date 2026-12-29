#pragma once
#include "CoreMinimal.h"

struct FTownWriteFence
{
	TMap<int64, uint64> Pending;
	uint64 Sequence = 0;
	uint64 Reserve(const TArray<int64>& Ids);
	bool Owns(uint64 Token, const TArray<int64>& Ids) const;
	void Release(uint64 Token, const TArray<int64>& Ids);
};
