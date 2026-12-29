#pragma once

#include "Server/Manager/TownCharacterManager.h"
#include "Server/Manager/TownSessions.h"
#include "Server/Persistence/TownCommitter.h"
#include "Server/Network/TownPublisher.h"
#include "Server/Manager/TownNpcManager.h"
#include "Server/Core/TownCalendar.h"
#include "Server/Gameplay/Survival/TownSurvival.h"
#include "Server/Gameplay/Production/TownProduction.h"
#include "Server/Gameplay/Trade/TownTrade.h"
#include "Server/Gameplay/Combat/TownCombat.h"
#include "Server/GM/TownDebug.h"
#include "Server/Gameplay/Action/TownNpcAction.h"
#include "Server/Gameplay/Movement/TownMovement.h"
#include "Server/AI/Town/TownAgentManager.h"

class ATownGameModeBase;
class ATownGameState;
class UWorld;

// Exactly one instance per authority world. Background jobs only pin it on GameThread.
struct FTownServerRuntime : TSharedFromThis<FTownServerRuntime, ESPMode::ThreadSafe>
{
	explicit FTownServerRuntime(ATownGameModeBase& InMode) : Mode(InMode) {}
	ATownGameModeBase& Mode;
	FTownCharacterManager Characters;
	FTownSessions Sessions{*this};
	FTownNpcManager NPCs{*this};
	FTownCommitter Writes{*this};
	FTownPublisher Publish{*this};
	FTownCalendar Calendar{*this};
	FTownSurvival Survival{*this};
	FTownProduction Production{*this};
	FTownCombat Combat{*this};
	FTownTrade Trade{*this};
	FTownMovement Movement{*this};
	FTownNpcAction Actions{*this};
	FTownAgentManager Agents{*this};
	FTownDebug Debug{*this};
	UWorld* World() const;
	ATownGameState& State() const;
	void Init();
	void Start();
	void Tick();
	void Stop();
	bool Blocked(const ATownCharacter& Actor) const;
	TWeakPtr<FTownServerRuntime, ESPMode::ThreadSafe> Weak() { return AsShared(); }
	static FTownServerRuntime* From(UWorld* World);
};
