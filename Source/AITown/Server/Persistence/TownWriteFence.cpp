#include "Server/Persistence/TownWriteFence.h"

uint64 FTownWriteFence::Reserve(const TArray<int64>& Ids)
{
	if (Ids.IsEmpty()) return 0;
	TSet<int64> Seen;
	for (int64 Id : Ids)
	{
		if (!Id || Pending.Contains(Id) || Seen.Contains(Id)) return 0;
		Seen.Add(Id);
	}
	const uint64 Token = ++Sequence;
	for (int64 Id : Ids) Pending.Add(Id,Token);
	return Token;
}

bool FTownWriteFence::Owns(uint64 Token, const TArray<int64>& Ids) const
{
	for (int64 Id : Ids)
		if (Pending.FindRef(Id) != Token) return false;
	return Token && !Ids.IsEmpty();
}

void FTownWriteFence::Release(uint64 Token, const TArray<int64>& Ids)
{
	if (Owns(Token, Ids))
		for (int64 Id : Ids) Pending.Remove(Id);
}
