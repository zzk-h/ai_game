#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "TownPlayerController.generated.h"

USTRUCT()
struct FTownVitals
{
	GENERATED_BODY()

	UPROPERTY() int32 Skill = 0;
	UPROPERTY() int32 Power = 0;
	UPROPERTY() int32 MaxAttribute = 0;
	UPROPERTY() int32 Hearts = 0;
	UPROPERTY() int32 Coins = 0;
};

UCLASS()
class AITOWN_API ATownPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void SetupInputComponent() override;
	virtual void PlayerTick(float DeltaTime) override;

	UFUNCTION(Client, Reliable)
	void ClientEntryReply(const FString& Message, bool bRegistered);

	const TArray<FVector>& GetRoute() const { return Route; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	const FTownVitals& GetVitals() const { return Vitals; }
	bool IsBagOpen() const { return bBagOpen; }
	void ToggleBag();
	void InitTestVitals();

private:
	UFUNCTION(Server, Reliable)
	void ServerEntry(const FString& Name, const FString& Code, bool bRegister);

	void ShowEntry();
	void RemovePanel();
	void ShowGame();
	void GroundClick();
	void RouteFromScreen(float X, float Y);
	friend struct FTownEntryTest;
	void Submit();

	TSharedPtr<SWidget> Panel;
	TSharedPtr<class SEditableText> Nick;
	TSharedPtr<class SEditableText> Pin;
	TWeakObjectPtr<class ACameraActor> LobbyCamera;
	FString Notice;
	bool bRegistration = false;
	bool bPending = false;
	bool bInTown = false;
	bool bBagOpen = false;
	UPROPERTY(Replicated)
	FTownVitals Vitals;

	UPROPERTY()
	TObjectPtr<class UTexture2D> IconSheet;
	double NextRequest = 0;
	TArray<FVector> Route;
	float Stalled = 0;
	FVector LastPoint = FVector::ZeroVector;

	UPROPERTY()
	TObjectPtr<class UTexture2D> Logo;
	TSharedPtr<struct FSlateBrush> LogoBrush;
};

UCLASS()
class AITOWN_API ATownHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
};
