#pragma once
#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/HUD.h"
#include "Shared/Data/TownProfile.h"
#include "Shared/Rules/TownShop.h"
#include "Shared/Network/TownAgentView.h"
#include "Shared/Network/TownDialogueTypes.h"
#include "TownPlayerController.generated.h"

class ATownCharacter;

USTRUCT()
struct FTownRouteView
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<ATownCharacter> Subject = nullptr;
	UPROPERTY() TArray<FVector> Points;
	UPROPERTY() FString Status;
};

USTRUCT()
struct FTownProductionView
{
	GENERATED_BODY()
	UPROPERTY() int64 Id = 0;
	UPROPERTY() int32 Stamina = 0;
	UPROPERTY() int32 Site = INDEX_NONE;
	UPROPERTY() FString Summary;
	UPROPERTY() FString Meal;
	UPROPERTY() FString Assets;
	UPROPERTY() FString RaidStats;
	UPROPERTY() FString RaidLast;
	UPROPERTY() TArray<FString> RaidTargets;
	UPROPERTY() FString TradeGoods;
	UPROPERTY() FString TradeStatus;
	UPROPERTY() FString TradeHistory;
	UPROPERTY() FString TradeDemand;
	UPROPERTY() FString TradeMarket;
	UPROPERTY() int64 TradeToken = 0;
	UPROPERTY() int64 TradeTarget = 0;
	UPROPERTY() uint8 TradeItem = 0;
	UPROPERTY() FString Attributes;
	UPROPERTY() bool bFoodJob = false;
	UPROPERTY() int32 Hearts = 0;
	UPROPERTY() bool bSurvival = false;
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

	const TArray<FVector>& GetRoute() const;
	void ClearRoute();
	FString RouteSummary() const;
	UPROPERTY(Replicated) FTownRouteView GmRoute;
	UPROPERTY(Replicated) FTownProductionView GmProduction;
	int64 WatchedNpc = 0; // Authority only
	UPROPERTY(Replicated) FTownAgentView GmAgent;
	int64 WatchedAgent = 0; // Authority only
	UFUNCTION(Server, Reliable)
	void ServerWatchAgent(int64 Id);
	UFUNCTION(Server, Reliable)
	void ServerLeaveBarter();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	const FTownProfile& GetProfile() const { return Profile; }
	bool JustRefilled() const { return FPlatformTime::Seconds() < RefillNoticeUntil; }
	bool IsBagOpen() const { return bBagOpen; }
	void ToggleBag();
	bool IsMapOpen() const { return bMapOpen; }
	void ToggleTownMap();
	void WalkToShop();
	const FString& MapFeedback() const { return MapMessage; }
	const FTownMealRules& FoodRules() const { return MealRules; }
	FTownMealWindow Meal() const;
	int32 Stat(uint8 Attribute) const;
	uint8 SelectedFood() const { return BagItem; }
	uint8 FoodChoice() const { return BonusChoice; }
	void SelectFood(uint8 Item);
	void ChooseBonus(uint8 Choice);
	void OpenFood();
	void EatSelected();
	FString EatProblem() const;
	double FoodFlash() const { return FoodFlashUntil-FPlatformTime::Seconds(); }
	uint8 EatenItem() const { return LastFood; }
	bool Dead() const { return Profile.Dead(); }
	bool NearMerchant() const;
	void PickNPC(int32 Option);
	void ConfirmRobbery();
	void DismissRobbery();
	bool IsDueling() const;
	bool RobModal() const { return bWaitingRob || bConfirmRob || !RobReceipt.IsEmpty(); }
	bool RobLocked() const { return RobModal() || IsDueling() || bBarter || WaitingBid || bTalkOpen; }
	UFUNCTION(Server,Reliable)
	void ServerSayToNpc(int64 Target,int64 Seq,const FTownDialogueText& Text);
	UFUNCTION(Client,Reliable)
	void ClientTalkEvent(int64 Target,int64 Seq,int64 Message,ETownTalkStatus Status,const FString& Text);
	bool OpenDialogue(class ATownNpcPawn* NPC);
	void CloseDialogue();
	bool DialogueOpen() const { return bTalkOpen; }
	bool DialogueInRange() const;
	bool SendDialogue(const FString& Text);
	bool TalkPending() const { return PendingSpeech!=0; }
	FString DialogueStatus() const;
	bool RemoteDialogue() const { return bRemoteTalk; }
	struct FChatLine { FString PlayerText, Reply, Notice; };
	TArray<FChatLine> Chat;
	uint32 ChatRevision=0;
	bool Bartering() const {return bBarter;}
	bool BidPending() const {return WaitingBid!=0;}
	const FTownBid& Bid() const {return ActiveBid;}
	int32 SaleQty() const {return OfferCount;}
	const FString& SaleText() const {return OfferText;}
	FString DesiredPrice;
	int32 ShopLeft(uint8 Item) const {return ShopPrices.Board.Left(Item);}
	int32 DirectPrice(uint8 Item) const {return ShopPrices.Price(false,Item);}
	int32 ShopBonus() const {return ShopPrices.Role==2?ShopPrices.Board.Bonus:0;}
	void SelectSale(uint8 Item);
	void ChangeSaleQty(int32 Delta);
	void MakeBid(int32 Ask);
	void CloseBarter();
	bool ShowingOdds() const { return bConfirmRob; }
	const FString& RaidResult() const { return RobReceipt; }
	int32 QuotedPower=0, QuotedDefense=0;
	void Interact();
	bool ShopPrompt() const;
	bool ShopOpen() const { return bShopOpen; }
	void CloseShop();
	void ChooseTab(bool bBuy,bool bOrder=false);
	bool Bulk() const {return bBulk;}
	int32 TradeMin() const {return bBulk?ShopPrices.Board.BulkMinimum:1;}
	void SelectGoods(int32 Row);
	void AdjustQuantity(int32 Delta);
	void ConfirmTrade();
	bool Buying() const { return bBuying; }
	int32 SelectedRow() const { return ShopRow; }
	uint8 ShopItem() const { return TownShop::Item(bBuying,ShopRow); }
	int32 ShopPrice(uint8 Item) const { return ShopPrices.Price(bBuying,Item,bBulk); }
	int32 TradeLimit() const { return ShopPrices.Limit(Profile,bBuying,ShopItem(),bBulk); }
	int32 Quantity() const { return FMath::Clamp(ShopCount,TradeMin(),FMath::Max(TradeMin(),TradeLimit())); }
	bool TradePending() const { return PendingTrade!=0; }
	FString TradeProblem() const;
	void InteractFarm();
	int32 NearbyBed() const { return FarmIndex; }
	bool OwnsSite(int64 OwnerId) const;
	UPROPERTY(Replicated) int64 ResidentId = 0;
	UPROPERTY(Replicated) TArray<int64> GmNpcIds;
	UPROPERTY(Replicated) TArray<FString> GmNpcNames;
	const FString& FarmNotice() const { return FarmText; }
	bool ShowFarmNotice() const { return FPlatformTime::Seconds() < FarmNoticeUntil; }
	bool CanUseGM() const { return bGMAllowed; }
	bool IsGMOpen() const { return bGMOpen; }
	void ToggleGM();
	void SendGM(const FString& Command);
	const FString& GetGMReply() const { return GMReply; }

private:
	bool bTalkOpen=false, bRemoteTalk=false;
	TWeakObjectPtr<class ATownNpcPawn> TalkTarget;
	int64 TalkInstance=0, TalkSeq=0, PendingSpeech=0, TalkMessage=0;
	double TalkSentAt=0.;
	FString TalkNotice;
	UFUNCTION(Server,Reliable)
	void ServerBid(int64 Request,uint8 Item,int32 Count,int32 Ask,int64 Token);
	UFUNCTION(Client,Reliable)
	void ClientBid(int64 Request,const FTownBid& State,const FString& Message);
	int64 BidSeq=0,WaitingBid=0,LastBidRequest=0;
	double BidDelay=0;
	bool bBarter=false;
	FTownBid ActiveBid;
	int32 OfferCount=1;
	FString OfferText;
	UFUNCTION(Server,Reliable)
	void ServerRob(int64 Target,int32 Power,int32 Defense);
public:
	UFUNCTION(Client,Reliable)
	void ClientRobPreview(int64 Target,int32 Power,int32 Defense);
	UFUNCTION(Client,Reliable)
	void ClientAmbush(const FString& Name,int32 Chance);
	UFUNCTION(Client,Reliable)
	void ClientDefense(bool Won,const FString& Text);
	TWeakObjectPtr<class ATownNpcPawn> Nearby;
	void RefreshTarget();
	FString RaidName, DefenseTitle, AmbushText;
	int64 SelectedInstance=0;

private:
	UFUNCTION(Client,Reliable)
	void ClientRob(bool bSuccess,const FString& Message);
	bool bConfirmRob=false, bWaitingRob=false;
	FString RobReceipt;

	bool bMapOpen = false;
	FString MapMessage;
	TWeakObjectPtr<class ACameraActor> TownOverview;
	void CloseTownMap();
	void FitTownOverview();
	FIntPoint OverviewSize=FIntPoint::ZeroValue;
	UPROPERTY(Replicated)
	FTownMealRules MealRules;
	UFUNCTION(Server,Reliable)
	void ServerEat(uint8 Item,uint8 Choice,int64 Expected);
	UFUNCTION(Client,Reliable)
	void ClientEatResult(const FString& Message,uint8 Item);
	bool bEating=false;
	uint8 BagItem=0, BonusChoice=1, LastFood=0;
	double FoodFlashUntil=0, NextEatTime=0;
	int64 WarnedMeal=0;
	int64 FoodWindow=0;
	void UpdateMealNotice();
	void CloseBag();
	UPROPERTY(Replicated)
	FTownShopPrices ShopPrices;
	UFUNCTION(Server, Reliable)
	void ServerTrade(int64 Request, bool bBuy, uint8 Item, int32 Count, int32 Quote,bool bOrder);
	UFUNCTION(Client, Reliable)
	void ClientTradeResult(int64 Request, const FString& Message, int32 Balance);
	bool bShopOpen = false;
	bool bBuying = true;
	bool bBulk=false;
	int32 ShopRow = 0;
	int32 ShopCount = 1;
	int64 TradeSequence = 0;
	int64 PendingTrade = 0;
	int64 LastTradeRequest = 0;
	double NextTradeTime = 0;
	double SubmitAfter = 0;
	int32 AwaitBalance = INDEX_NONE;
	UPROPERTY()
	TObjectPtr<class UTexture2D> GoodsSheet;
	UFUNCTION(Server, Reliable)
	void ServerFarm(int32 Index, bool bHarvest);
	UFUNCTION(Client, Reliable)
	void ClientFarmMessage(const FString& Message);
	int32 FarmIndex = INDEX_NONE;
	double NextFarmRequest = 0;
	FString FarmText;
	double FarmNoticeUntil = 0;
	friend struct FTownPublisher;

	friend class ATownNetView;
	void PublishProfile(const FTownProfile& Value);
	UFUNCTION(Server, Reliable)
	void ServerGM(const FString& Command);
	UFUNCTION(Client, Reliable)
	void ClientGMReply(const FString& Message);
	UPROPERTY(Replicated)
	bool bGMAllowed = false;
	bool bGMOpen = false;
	double NextGMRequest = 0;
	FString GMReply;
	TSharedPtr<class FTownDaylight> Daylight;

	UFUNCTION(Server, Reliable)
	void ServerEntry(const FString& Name, const FString& Code, bool bRegister);

	void ShowEntry();
	void RemovePanel();
	void ShowGame();
	void GroundClick();
	void SetStreetView(float ArmLength);
	void ZoomIn();
	void ZoomOut();
	float StreetArm = 2170.f;
	void RouteFromScreen(float X, float Y);
	friend struct FTownEntryTest;
	friend struct FTownWeatherTest;
	TSharedPtr<class FTownBreeze> Breeze;
	TSharedPtr<struct FTownWeatherTest> WeatherTest;
	void CycleLakeView();
	int32 LakeView = 0;
	TWeakObjectPtr<class ACameraActor> LakeCamera;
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
	double RefillNoticeUntil = 0;
	UFUNCTION()
	void OnRep_Profile(const FTownProfile& Previous);
	UPROPERTY(ReplicatedUsing=OnRep_Profile)
	FTownProfile Profile;

	UPROPERTY()
	TObjectPtr<class UTexture2D> IconSheet;
	double NextRequest = 0;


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
