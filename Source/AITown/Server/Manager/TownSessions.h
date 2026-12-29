#pragma once

#include "Server/Core/TownModule.h"

class ATownCharacter;
class ATownPlayerController;
struct FTownResident;

struct FTownSessions : FTownModule
{
	using FTownModule::FTownModule;
	struct FBinding
	{
		uint64 Epoch = 0;
		int64 Id = 0;
		bool Pending = false;
	};
	TMap<ATownPlayerController*, FBinding> Connections;
	uint64 Epoch = 0;
	void Attach(ATownPlayerController* PC);
	void Detach(ATownPlayerController* PC);
	void EnterTown(ATownPlayerController* PC, FString Name, const FString& Code, bool bRegister);
	void FinishEntry(ATownPlayerController* PC, FTownResident Record);
	int32 PendingCount = 0;
	bool Bound(ATownPlayerController* PC) const;
	ATownCharacter* Resolve(ATownPlayerController* PC) const;
	ATownPlayerController* Receiver(const ATownCharacter& A) const;
};
