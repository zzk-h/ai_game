#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "TownEconomyTypes.h"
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
	bool IsShopOpen() const { return bShopOpen; }
	/** Client-local P13 review flags (-TownTileInspect / -TownTileSurvey). Normal play leaves both false. */
	bool IsTileInspectMode() const { return bTileInspect; }
	bool IsTileSurveyMode() const { return bTileSurvey; }
	/** Read-only status used by the opt-in P13 inspect self-test only. */
	bool IsInspectMoveTracking() const { return bInspectMoveTracking; }
	bool IsInTownForInspectTest() const { return bInTown; }
	bool HasHudPanelForInspectTest() const { return Panel.IsValid(); }
	int32 GetShopPage() const { return ShopPage; }
	void SetShopPage(int32 Page) { ShopPage = FMath::Clamp(Page, 0, 2); }
	int32 GetShopOpenSerial() const { return ShopOpenSerial; }
	void OpenShop();
	bool TryInteractShopAtScreen(float ScreenX, float ScreenY);
	const FTownPlayerEconomyView& GetEconomyView() const { return EconomyView; }
	void ServerApplyEconomyView(const FTownPlayerEconomyView& InView);
	UFUNCTION(Client, Reliable)
	void ClientEconomyFeedback(const FString& Message, bool bSuccess, const FString& Code);
	void ToggleBag();
	void ToggleShop();
	void CancelWork();
	void PrimaryEconomyInteract();
	void BeginEconomyAction(ETownEconomyAction Action, int32 TargetIndex = INDEX_NONE);
	bool IsNearShop() const;
	int32 GetNearestPlot() const;
	int32 GetNearestFishingSpot() const;
	bool IsWorkActive() const { return EconomyView.WorkState != ETownPlayerWorkState::Idle; }
	bool IsEconomyActionPending() const;
	FString GetEconomyNotice() const;
	void InitTestVitals();
	/** P12 Art Studio: F8 collapses/expands the client-local PCG debug overlay (only exists with -TownArtStudio). */
	void ToggleMeadowStudio();

private:
	UFUNCTION(Server, Reliable)
	void ServerEntry(const FString& Name, const FString& Code, bool bRegister);
	UFUNCTION(Server, Reliable)
	void ServerEconomyAction(ETownEconomyAction Action, int32 TargetIndex, FGuid RequestId);
	UFUNCTION()
	void OnRep_EconomyView();

	void ShowEntry();
	void RemovePanel();
	void ShowGame();
	void TryInspectAutoLogin();
	void GroundClick();
	void RouteFromScreen(float X, float Y);
	friend struct FTownEntryTest;
	friend struct FTownProductionTest;
	friend struct FTownShopTest;
	friend struct FTownMeadowTest;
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
	bool bShopOpen = false;
	int32 ShopPage = 0;
	int32 ShopOpenSerial = 0;
	FString EconomyNotice;
	bool bEconomyNoticeSuccess = false;
	double EconomyNoticeUntil = 0.0;
	bool bEconomyActionPending = false;
	double EconomyActionPendingUntil = 0.0;
	UPROPERTY(Replicated)
	FTownVitals Vitals;
	UPROPERTY(ReplicatedUsing = OnRep_EconomyView)
	FTownPlayerEconomyView EconomyView;
	UPROPERTY()
	TObjectPtr<class ATownEconomyVisuals> EconomyVisuals;
	/** P12: client-only decorative meadow layer (never replicated, no collision). */
	UPROPERTY()
	TObjectPtr<class ATownMeadowLayer> MeadowLayer;
	/** Tile-rework slice: client-only, non-destructive tile appearance layer (raw tiles/collision/nav/server untouched). */
	UPROPERTY()
	TObjectPtr<class ATownTileReworkLayer> TileReworkLayer;
	/** P13 clean review: client-only hiding + optional orthographic survey; null in normal play. */
	UPROPERTY()
	TObjectPtr<class ATownTileInspectDirector> InspectDirector;
	FTimerHandle InspectLoginTimer;
	bool bTileInspect = false;
	bool bTileSurvey = false;
	int32 InspectLoginAttempt = 0;
	// P13 inspect-mode movement evidence only: no simulated/teleported positions, just observed pawn + camera samples.
	bool bInspectMoveTracking = false;
	int32 InspectMoveSerial = 0;
	int32 InspectMoveWaypoints = 0;
	FVector InspectMoveStart = FVector::ZeroVector;
	FVector InspectMoveLastPos = FVector::ZeroVector;
	FVector InspectMoveCameraStart = FVector::ZeroVector;
	double InspectMoveStartMono = 0.0;
	double InspectMoveLastLogMono = 0.0;
	double InspectMoveIntegrated2D = 0.0;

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
