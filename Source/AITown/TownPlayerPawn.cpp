#include "TownPlayerPawn.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Camera/CameraComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Created production assets imported by Tools/Unreal/import_created_art.py.
	const TCHAR* const WorkPlantingPath = TEXT("/Game/AITown/Art/Created/WorkAnim/GLB_Planting/Planting/SkeletalMeshes/Planting_Anim.Planting_Anim");
	const TCHAR* const WorkFishingPath = TEXT("/Game/AITown/Art/Created/WorkAnim/GLB_Fishing/Fishing/SkeletalMeshes/Fishing_Anim.Fishing_Anim");
	const TCHAR* const FishingRodPath = TEXT("/Game/AITown/Art/Created/Fishing/Prop_FishingRod_Core/StaticMeshes/SM_Prop_FishingRod_Core.SM_Prop_FishingRod_Core");

	// Grip mount on the posed right hand, computed from the delivered rod's axes (+X tip, +Y crank side, +Z up,
	// origin at the palm grip) and the animation preview's attach rule (Tools/BlenderArt/Animations/render_common.py:
	// rod = hand_r skin matrix * right-palm rest point, tip towards Blender -Y, up +Z). Expressed relative to the
	// hand_r bone (bone rest frame -> UE component space), in mesh centimetres. Inherits the body's 0.26 scale.
	const FVector GRodGripRelativeLocation(0.0, -7.29930, -1.67610);
	const FRotator GRodGripRelativeRotation(0.0, 180.0, 0.0);
	// Rod raw length is 86.08 cm at scale 1. Inherited mesh scale 0.26 would give about 22 cm (39% of body height),
	// which from the 11.2 m follow camera is a ~2 px hairline. 3.2 gives ~72 cm (about 1.25x the in-game figure's
	// height; the preview aid was ~0.72x of the source figure) so the oak grip, reels, brass bands and shaft read
	// as a real rod in the fixed gameplay view, while the grip pivot stays exactly on the posed right palm.
	// Presentation scale only; raw GLB untouched.
	constexpr float GRodRelativeScale = 3.2f;
	// Chibi-thick cross-section: widen the grip/shaft/reel/rings (asset-local Y/Z) without lengthening the rod so the
	// moving thin geometry survives temporal AA / motion blur from the far follow camera. Reel disc ~10 cm, grip ~5 cm.
	constexpr float GRodThicknessScale = 4.6f;

	// Presentational facing while a work clip plays (client-only, mesh rotation only; actor/replication untouched).
	// The follow camera sits at world yaw +54 deg from the pawn, so facing screen-left (~144 deg) gives a readable
	// profile silhouette of the deep planting bend instead of looking straight at the back of the big chibi head.
	// Fishing faces the actual lake (stand -> paired buoy is yaw 120 deg at both spots) so the raised rod sweeps
	// sideways across the screen instead of foreshortening into the camera.
	constexpr float GPlantingFacingYaw = 144.0f;
	constexpr float GFishingFacingYaw = 120.0f;

	/** Simulated-seconds stamps (since clip start) for optional `-TownArtShots` review captures. */
	const float GArtShotTimes[] = {0.08f, 0.45f, 0.95f, 1.45f, 1.95f, 2.45f};
}

ATownPlayerPawn::ATownPlayerPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(12, 29);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = true;
	Move->RotationRate.Yaw = 620;
	Move->MaxWalkSpeed = 128;
	Move->MaxStepHeight = 4;
	Move->BrakingDecelerationWalking = 2400;

	// The boom follows the feet in world space. Turning the pawn never orbits the camera.
	USpringArmComponent* Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	Boom->SetupAttachment(RootComponent);
	Boom->SetUsingAbsoluteRotation(true);
	Boom->SetRelativeRotation(FRotator(-41, -126, 0));
	Boom->TargetOffset = FVector(0, 0, 1);
	Boom->TargetArmLength = 1120;
	Boom->bUsePawnControlRotation = false;
	Boom->bDoCollisionTest = false;

	UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(33);

	USkeletalMeshComponent* Figure = GetMesh();
	Figure->SetRelativeLocation(FVector(0, 0, -29));
	Figure->SetRelativeRotation(FRotator(0, -90, 0));
	Figure->SetRelativeScale3D(FVector(0.26));
	Figure->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Figure->SetCanEverAffectNavigation(false);
	Figure->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> BaseMesh(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer.TownFarmer"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdleClip(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer_Anim.TownFarmer_Anim"));
	Figure->SetSkeletalMeshAsset(BaseMesh.Object);
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> CapeMesh(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler.TownTraveler"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> WalkClip(
		TEXT("/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler_Anim.TownTraveler_Anim"));
	Farmer = BaseMesh.Object;
	Traveler = CapeMesh.Object;
	Walk = WalkClip.Object;
	Idle = IdleClip.Object;

	static ConstructorHelpers::FObjectFinder<UAnimSequence> PlantingClip(WorkPlantingPath);
	static ConstructorHelpers::FObjectFinder<UAnimSequence> FishingClip(WorkFishingPath);
	WorkPlanting = PlantingClip.Object;
	WorkFishing = FishingClip.Object;
	if (!WorkPlanting || !WorkFishing)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Work][Anim] event=CreatedAnimsMissing planting=%d fishing=%d"), WorkPlanting ? 1 : 0, WorkFishing ? 1 : 0);
	}

	// Real wooden rod + reel + line guides (Prop_FishingRod_Core.glb, imported static mesh). Bound to the
	// animated hand bone in BeginPlay; hidden unless the replicated WorkState is Fishing.
	FishingRod = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FishingRod"));
	FishingRod->SetupAttachment(Figure);
	FishingRod->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FishingRod->SetCanEverAffectNavigation(false);
	FishingRod->SetCastShadow(true);
	FishingRod->SetVisibility(false);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RodMesh(FishingRodPath);
	if (RodMesh.Object)
	{
		FishingRod->SetStaticMesh(RodMesh.Object);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Work][Anim] event=FishingRodMeshMissing"));
	}
}

void ATownPlayerPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATownPlayerPawn, bCape);
	DOREPLIFETIME(ATownPlayerPawn, WorkState);
}

void ATownPlayerPawn::RefreshClip()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	UAnimSequence* Desired = nullptr;
	uint8 Clip = 0;
	if (WorkState == ETownPlayerWorkState::Planting && WorkPlanting)
	{
		Desired = WorkPlanting;
		Clip = 3;
	}
	else if (WorkState == ETownPlayerWorkState::Fishing && WorkFishing)
	{
		Desired = WorkFishing;
		Clip = 4;
	}
	else if (bWalking && Walk)
	{
		Desired = Walk;
		Clip = 2;
	}
	else if (Idle)
	{
		Desired = Idle;
		Clip = 1;
	}
	if (!Desired || Clip == ActiveClip) return;
	ActiveClip = Clip;
	ArtClipTime = 0.0f;
	ArtShotIndex = 0;
	// True skeletal playback: single-node looping AnimSequence on the character's Skeleton. The deep bend, squat,
	// rod lift, hip bob and foot planting all come from the imported bone tracks; no whole-body tilt/pump is applied.
	GetMesh()->PlayAnimation(Desired, true);
	static const TCHAR* const ClipNames[] = {TEXT("None"), TEXT("Idle"), TEXT("Walk"), TEXT("Planting"), TEXT("Fishing")};
	UE_LOG(LogTemp, Display, TEXT("[Town][Work][Anim] pawn=%s clip=%s anim=%s length=%.3f loop=1 mesh=%s"),
		*GetName(), ClipNames[Clip], *Desired->GetName(), Desired->GetPlayLength(),
		*GetNameSafe(GetMesh()->GetSkeletalMeshAsset()));
}

void ATownPlayerPawn::ApplyLook()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	GetMesh()->SetSkeletalMeshAsset(bCape ? Traveler : Farmer);
	// A mesh swap drops the single-node animation instance: force RefreshClip to start the right loop again.
	ActiveClip = 0;
	RefreshClip();
}

void ATownPlayerPawn::AuthoritySetWorkState(ETownPlayerWorkState NewState)
{
	if (!HasAuthority() || WorkState == NewState) return;
	WorkState = NewState;
	OnRep_WorkState();
	UE_LOG(LogTemp, Display, TEXT("[Town][Work][Pawn] pawn=%s state=%s"), *GetName(), *UEnum::GetValueAsString(WorkState));
}

void ATownPlayerPawn::OnRep_WorkState()
{
	// Restart the presentation from the top of the clip whenever the replicated state changes. Looping keeps
	// the 3 s Planting/Fishing cycles going for as long as the server keeps the state.
	ApplyLook();
	UE_LOG(LogTemp, Display, TEXT("[Town][Work][Pose] pawn=%s local=%d replicatedState=%s animClip=%d"), *GetName(), IsLocallyControlled() ? 1 : 0, *UEnum::GetValueAsString(WorkState), static_cast<int32>(ActiveClip));
}

void ATownPlayerPawn::AttachFishingRod()
{
	if (GetNetMode() == NM_DedicatedServer || !FishingRod || !GetMesh()->GetSkeletalMeshAsset() || !FishingRod->GetStaticMesh()) return;
	const FName GripBone(TEXT("hand_r"));
	const bool bAttached = FishingRod->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepRelativeTransform, GripBone);
	if (bAttached)
	{
		FishingRod->SetRelativeLocationAndRotation(GRodGripRelativeLocation, GRodGripRelativeRotation);
		FishingRod->SetRelativeScale3D(FVector(GRodRelativeScale, GRodThicknessScale, GRodThicknessScale));
		// Game-lighting tuning for a tiny, sun-drenched far-view silhouette: deepen the oak/walnut/chestnut wood and
		// push the brass/bronze + coral tip so the rod separates from the honey-coloured tiles and brown hair. These
		// are client-only dynamic instances over the imported authored MICs (same BaseColorFactor/RoughnessFactor/
		// MetallicFactor parameters); the raw GLB and the imported material assets themselves are untouched.
		const int32 NumRodSlots = FishingRod->GetNumMaterials();
		for (int32 Slot = 0; Slot < NumRodSlots; ++Slot)
		{
			UMaterialInterface* SourceMat = FishingRod->GetMaterial(Slot);
			if (!SourceMat) continue;
			UMaterialInstanceDynamic* Tuned = UMaterialInstanceDynamic::Create(SourceMat, this);
			if (!Tuned) continue;
			const FString SlotName = SourceMat->GetName();
			if (SlotName.Contains(TEXT("Grip")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.42f, 0.165f, 0.035f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.44f);
			}
			else if (SlotName.Contains(TEXT("Walnut")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.095f, 0.028f, 0.012f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.38f);
			}
			else if (SlotName.Contains(TEXT("Shaft")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.27f, 0.070f, 0.016f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.34f);
			}
			else if (SlotName.Contains(TEXT("Coral")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.86f, 0.085f, 0.030f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.30f);
			}
			else if (SlotName.Contains(TEXT("Line")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.035f, 0.36f, 0.33f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.45f);
			}
			else if (SlotName.Contains(TEXT("Brass")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(1.0f, 0.62f, 0.115f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.22f);
				Tuned->SetScalarParameterValue(TEXT("MetallicFactor"), 0.86f);
			}
			else if (SlotName.Contains(TEXT("Bronze")))
			{
				Tuned->SetVectorParameterValue(TEXT("BaseColorFactor"), FLinearColor(0.56f, 0.23f, 0.050f, 1.0f));
				Tuned->SetScalarParameterValue(TEXT("RoughnessFactor"), 0.30f);
				Tuned->SetScalarParameterValue(TEXT("MetallicFactor"), 0.80f);
			}
			FishingRod->SetMaterial(Slot, Tuned);
		}
		UE_LOG(LogTemp, Display, TEXT("[Town][Work][Anim] event=RodBound bone=hand_r rod=%s lengthScale=%.2f thicknessScale=%.2f"),
			*GetNameSafe(FishingRod->GetStaticMesh()), GRodRelativeScale, GRodThicknessScale);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Town][Work][Anim] event=RodBindFailed bone=hand_r"));
	}
}

void ATownPlayerPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer)
	{
		const bool bMoving = GetVelocity().SizeSquared2D() > 4;
		if (bWalking != bMoving)
		{
			bWalking = bMoving;
			UE_LOG(LogTemp, Display, TEXT("[Town] Motion pawn=%s local=%d moving=%d pos=%s"), *GetName(), IsLocallyControlled(), bMoving, *GetActorLocation().ToString());
		}
		RefreshClip();
		const bool bHoldRod = WorkState == ETownPlayerWorkState::Fishing && ActiveClip == 4;
		if (FishingRod && FishingRod->IsVisible() != bHoldRod) FishingRod->SetVisibility(bHoldRod);
		// Presentation facing only: the mesh is yawed so the work reads from the fixed follow camera (planting in
		// profile, fishing towards the lake); Idle/Walk keep the stock -90 deg mesh yaw. Actor yaw, movement and all
		// replicated state stay untouched. No pitch/roll or translation is animated here.
		const float ActorYaw = GetActorRotation().Yaw;
		if (WorkState == ETownPlayerWorkState::Planting)
			GetMesh()->SetRelativeRotation(FRotator(0.0f, GPlantingFacingYaw - 90.0f - ActorYaw, 0.0f));
		else if (WorkState == ETownPlayerWorkState::Fishing)
			GetMesh()->SetRelativeRotation(FRotator(0.0f, GFishingFacingYaw - 90.0f - ActorYaw, 0.0f));
		else
			GetMesh()->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
		if (bArtShots && (ActiveClip == 3 || ActiveClip == 4))
		{
			// Optional art-review capture: extra frames across the 3 s loop (closer camera with -TownArtReview).
			ArtClipTime += DeltaSeconds;
			while (ArtShotIndex < UE_ARRAY_COUNT(GArtShotTimes) && ArtClipTime >= GArtShotTimes[ArtShotIndex])
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("ArtReview-%s-%02d"),
					ActiveClip == 3 ? TEXT("Planting") : TEXT("Fishing"), ArtShotIndex), true, true);
				++ArtShotIndex;
			}
		}
		if (bArtProbe && WorkState != ETownPlayerWorkState::Idle)
		{
			ArtProbeTimer -= DeltaSeconds;
			if (ArtProbeTimer <= 0.0f)
			{
				ArtProbeTimer = 0.2f;
				const USkeletalMeshComponent* Figure = GetMesh();
				const FVector HandR = Figure->GetBoneLocation(TEXT("hand_r"), EBoneSpaces::WorldSpace);
				const FVector HandL = Figure->GetBoneLocation(TEXT("hand_l"), EBoneSpaces::WorldSpace);
				const FVector Head = Figure->GetBoneLocation(TEXT("head"), EBoneSpaces::WorldSpace);
				const FVector FootL = Figure->GetBoneLocation(TEXT("foot_l"), EBoneSpaces::WorldSpace);
				const FVector RodLoc = FishingRod ? FishingRod->GetComponentLocation() : FVector::ZeroVector;
				UE_LOG(LogTemp, Display, TEXT("[Town][Work][Probe] clip=%d worldTime=%.2f handR=(%.1f,%.1f,%.1f) handL=(%.1f,%.1f,%.1f) head=(%.1f,%.1f,%.1f) footL=(%.1f,%.1f,%.1f) rodVisible=%d rod=(%.1f,%.1f,%.1f)"),
					static_cast<int32>(ActiveClip), GetWorld()->GetTimeSeconds(), HandR.X, HandR.Y, HandR.Z, HandL.X, HandL.Y, HandL.Z, Head.X, Head.Y, Head.Z, FootL.X, FootL.Y, FootL.Z,
					FishingRod && FishingRod->IsVisible() ? 1 : 0, RodLoc.X, RodLoc.Y, RodLoc.Z);
			}
		}
	}
}

void ATownPlayerPawn::BeginPlay()
{
	Super::BeginPlay();
	bArtProbe = FParse::Param(FCommandLine::Get(), TEXT("TownArtProbe"));
	bArtReview = FParse::Param(FCommandLine::Get(), TEXT("TownArtReview"));
	bArtShots = FParse::Param(FCommandLine::Get(), TEXT("TownArtShots"));
	if (bArtReview && GetNetMode() != NM_DedicatedServer)
	{
		// Dev-only inspection camera (closer + lower) so the small player figure, rod grip and paddy bowls can be
		// judged at review resolution. Not active in normal play: gameplay screenshots use the default boom.
		if (USpringArmComponent* Boom = FindComponentByClass<USpringArmComponent>())
		{
			Boom->TargetArmLength = 620.0f;
			Boom->SetRelativeRotation(FRotator(-31.0f, -116.0f, 0.0f));
		}
	}
	if (HasAuthority()) bCape = FMath::RandBool();
	ApplyLook();
	AttachFishingRod();
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnBegin mode=%s pawn=%s authority=%d cape=%d pos=%s gameState=%s"),
		*ToString(GetNetMode()), *GetName(), HasAuthority(), bCape, *GetActorLocation().ToString(),
		*GetNameSafe(GetWorld()->GetGameState()));
	UE_LOG(LogTemp, Display, TEXT("[Town][Work][Anim] event=WorkAnimsReady planting=%s fishing=%s plantingLen=%.3f fishingLen=%.3f"),
		*GetNameSafe(WorkPlanting), *GetNameSafe(WorkFishing),
		WorkPlanting ? WorkPlanting->GetPlayLength() : 0.0f, WorkFishing ? WorkFishing->GetPlayLength() : 0.0f);
}

void ATownPlayerPawn::BecomeViewTarget(APlayerController* PC)
{
	Super::BecomeViewTarget(PC);
	if (PC && PC->IsLocalController())
	{
		UE_LOG(LogTemp, Display, TEXT("[Town] LocalView mode=%s pc=%s target=%s controlled=%d playerState=%s gameState=%s"),
			*ToString(GetNetMode()), *GetNameSafe(PC), *GetName(), PC->GetPawn() == this,
			*GetNameSafe(PC->GetPlayerState<APlayerState>()), *GetNameSafe(GetWorld()->GetGameState()));
	}
}

void ATownPlayerPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogTemp, Display, TEXT("[Town] PawnEnd pawn=%s reason=%s"), *GetName(), *UEnum::GetValueAsString(EndPlayReason));
	Super::EndPlay(EndPlayReason);
}
