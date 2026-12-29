#include "Shared/Character/TownCharacter.h"
#include "Shared/World/TownFarm.h"
#include "Shared/Network/TownGameState.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

void ATownCharacter::ApplyLook()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UpdateClip();
}

void ATownCharacter::UpdateClip()
{
	if (GetNetMode()==NM_DedicatedServer) return;
	const auto& Looks = WorkEnd>0 ? WorkMeshes : ResidentMeshes;
	auto* Look = Looks.IsValidIndex(LookIndex) ? Looks[LookIndex].Get() : nullptr;
	if (!Look) Look = (LookIndex & 1) ? Traveler.Get() : Farmer.Get();
	if (Look!=GetMesh()->GetSkeletalMeshAsset())
	{
		GetMesh()->SetSkeletalMeshAsset(Look);
		UE_LOG(LogTemp, Display, TEXT("[Town] Look pawn=%s index=%d mesh=%s"), *GetName(), LookIndex, *GetNameSafe(Look));
	}
	auto* Clip = bFishing ? CastNet.Get() : Sow.Get();
	if (WorkEnd > 0 && Clip && GetMesh()->GetSkeletalMeshAsset())
	{
		auto* Rig = GetMesh()->GetSkeletalMeshAsset()->GetSkeleton();
		if (!Rig->IsCompatibleForRuntime(Clip->GetSkeleton())) Rig->AddCompatibleSkeleton(Clip->GetSkeleton());
		GetMesh()->PlayAnimation(Clip,!bFishing);
		const double Duration = bFishing ? TownFarm::CastSeconds : TownFarm::PlantSeconds;
		const auto* State = GetWorld()->GetGameState();
		const double Age = State ? FMath::Clamp(Duration+State->GetServerWorldTimeSeconds()-WorkEnd,0.,Duration) : 0.;
		const double Rate = bFishing ? Clip->GetPlayLength()/Duration : 1.;
		GetMesh()->SetPlayRate(Rate);
		GetMesh()->SetPosition(bFishing ? Age*Rate : FMath::Fmod(Age,double(Clip->GetPlayLength())),false);
		UE_LOG(LogTemp,Verbose,TEXT("[Work] look=%d clip=%s"),LookIndex,*Clip->GetName());
	}
	else
	{
		GetMesh()->PlayAnimation(bWalking ? Walk : Idle,true);
		GetMesh()->SetPlayRate(1.f);
	}
}

// One timeline for both meshes, including observers joining mid-action. Only the render
// component lunges. Collision capsules remain at the positions checked by the server.
bool ATownCharacter::TickFight()
{
	const auto* GS=GetWorld()->GetGameState<ATownGameState>();
	if (!GS) return false;
	const auto* Battle=GS->Duel().Find(this);
	const FTownPublicBattle IdleBattle;
	const auto& E=Battle?*Battle:IdleBattle;
	const bool bAttacker=E.Attacker.Get()==this;
	const bool bFight=!E.FallAt && E.Attacker && E.Defender && (bAttacker || E.Defender.Get()==this);
	const double Now=GS->GetServerWorldTimeSeconds();
	const bool bFallen=!bFight && (HungerLevel()>=3 || (E.Fallen(this) && Now<E.FallAt+1.45));
	auto* Body=GetMesh();
	if (!bFight && !bFallen)
	{
		if (FightClip!=INDEX_NONE)
		{
			Body->SetRelativeLocationAndRotation(FVector(0,0,-29),FRotator(0,-90,0));
			FightClip=INDEX_NONE;
			UpdateClip();
		}
		return false;
	}
	int32 Index=2;
	float Phase=HungerLevel()>=3 ? 1.f : FMath::Clamp(float(Now-E.FallAt)/.7f,0.f,1.f);
	float Reach=0;
	FVector Dir=GetActorForwardVector();
	// An autonomous pawn may keep the yaw from its last movement input.
	// Keep the visual facing of the final exchange when it falls.
	if (bFallen && FightClip!=INDEX_NONE)
		Dir=Body->GetComponentQuat().GetRightVector().GetSafeNormal2D();
	if (bFight)
	{
		const auto* Other=bAttacker?E.Defender.Get():E.Attacker.Get();
		const FVector Gap=Other->GetActorLocation()-GetActorLocation();
		if (Gap.SizeSquared2D()>1) Dir=Gap.GetSafeNormal2D();
		const float Time=FMath::Clamp(float((Now-E.Start)/GS->Duel().Rules.Duration),0.f,1.f);
		const float Cycle=FMath::Clamp((Time-.055f)*3.35f,0.f,2.999f);
		const bool Clash=Cycle>=2.f;
		const bool Punch=Clash || (Cycle<1.f)==bAttacker;
		const float Beat=FMath::Frac(Cycle);
		Index=Punch?(bAttacker?0:3):1;
		// Wrist extension peaks at 34% in TownPunch and 32% in TownCounter.
		Phase=FMath::Clamp((Beat-(Punch?(bAttacker?.08f:.10f):.38f))/(Punch?.90f:.61f),0.f,1.f);
		const float Pulse=FMath::SmoothStep(.09f,.38f,Beat)*(1-FMath::SmoothStep(.40f,.76f,Beat));
		const float Recoil=FMath::SmoothStep(.38f,.54f,Beat)*(1-FMath::SmoothStep(.54f,.91f,Beat));
		const float Step=FMath::Clamp(float(Gap.Size2D()-35),-35.f,120.f);
		Reach=Step*.5f*FMath::SmoothStep(0.f,.17f,Time)*(1-FMath::SmoothStep(.83f,1.f,Time))
			+(Punch?(Clash?2.5f:bAttacker?5.f:6.f)*Pulse:-5.f*Recoil);
	}
	if (FightClip!=Index)
	{
		FightClip=Index;
		if (WorkMeshes.IsValidIndex(LookIndex) && WorkMeshes[LookIndex]) Body->SetSkeletalMeshAsset(WorkMeshes[LookIndex]);
		auto* Clip=FightClips[Index].Get();
		if (Clip && Body->GetSkeletalMeshAsset())
		{
			auto* Rig=Body->GetSkeletalMeshAsset()->GetSkeleton();
			if (!Rig->IsCompatibleForRuntime(Clip->GetSkeleton())) Rig->AddCompatibleSkeleton(Clip->GetSkeleton());
			Body->PlayAnimation(Clip,false);
			Body->SetPlayRate(0.f);
		}
	}
	const FVector Local=GetActorRotation().UnrotateVector(Dir);
	Body->SetRelativeLocationAndRotation(FVector(0,0,-29)+Local*Reach,FRotator(0,Local.Rotation().Yaw-90,0));
	if (auto* Clip=FightClips[Index].Get()) Body->SetPosition(Phase*Clip->GetPlayLength(),false);
	return true;
}
