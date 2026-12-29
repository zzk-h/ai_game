#include "Server/Gameplay/Action/TownNpcAction.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"

int32 FTownNpcAction::SelectSite(const ATownNpcPawn& NPC, const FJob& Job) const
{
	const auto& Beds=R.State().GetBeds();
	double Best=DBL_MAX;
	int32 Selected=INDEX_NONE;
	for (int32 I=0; I<Beds.Num(); ++I)
	{
		const auto& B=Beds[I];
		if (B.Roots.IsEmpty() || Job.Failed.Contains(I)) continue;
		if (Job.Type!=ETownWork::Harvest && B.bFishing!=(Job.Type==ETownWork::Fish || Job.Type==ETownWork::HarvestFish))
			continue;
		if (R.Production.CheckSite(NPC,I,Job.Harvest())!=ETownProductionResult::Started) continue;
		double Score=B.DistanceSquared(NPC.GetActorLocation());
		// DistanceSquared is an interaction query and returns DBL_MAX outside the bed.
		if (Score==DBL_MAX)
			for (const auto& Root : B.Roots)
				Score=FMath::Min(Score,FVector::DistSquared2D(Root,NPC.GetActorLocation()));
		// Spread simultaneous orders, without reserving a plot for a travelling NPC.
		for (const auto& Pair : Jobs)
			if (Pair.Key!=NPC.Id() && Pair.Value.Site==I) { Score+=1.e9; break; }
		if (Score<Best) { Best=Score; Selected=I; }
	}
	return Selected;
}
