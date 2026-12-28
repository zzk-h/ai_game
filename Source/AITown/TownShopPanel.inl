// Part of STownPlayUI. Bag and shop share the same brushes and owner-only profile.
namespace TownPlay
{
	const FSlateRoundedBoxBrush Shade(FLinearColor(.018f,.025f,.01f,.49f),0.f);
	const FSlateRoundedBoxBrush Forest(FLinearColor(FColor::FromHex(TEXT("105B47"))),12.f);
	const FSlateRoundedBoxBrush Sand(FLinearColor(FColor::FromHex(TEXT("F0D7A5"))),13.f);
	const FSlateRoundedBoxBrush Selected(FLinearColor(FColor::FromHex(TEXT("FFE8A3"))),14.f,Gold,2.f);
	const FSlateRoundedBoxBrush Product(FLinearColor(FColor::FromHex(TEXT("FFFAE9"))),14.f,
		FLinearColor(FColor::FromHex(TEXT("EAC88A"))),1.5f);
	const FSlateRoundedBoxBrush Canopy(FLinearColor(FColor::FromHex(TEXT("76A744"))),FVector4(5,5,17,17),
		FLinearColor(FColor::FromHex(TEXT("477035"))),1.5f);
	const FSlateRoundedBoxBrush Linen(Ivory,FVector4(5,5,17,17),Gold,1.5f);
	const FSlateRoundedBoxBrush Base(FLinearColor(FColor::FromHex(TEXT("86461D"))),22.f);
	const FButtonStyle Pay=FButtonStyle()
		.SetNormal(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("105B47"))),14.f,Gold,2.f))
		.SetHovered(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("197859"))),14.f,Gold,2.f))
		.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(FColor::FromHex(TEXT("736E53"))),14.f,Toast,2.f))
		.SetPressed(Hint);
	const FLinearColor Umber(FColor::FromHex(TEXT("765127")));

	TSharedRef<SWidget> STownPlayUI::ShopTab(bool bBuy,bool bBulk)
	{
		static const FSlateVectorImageBrush Basket(FPaths::ProjectContentDir()/TEXT("Slate/TownBuy.svg"),FVector2f(20,20));
		static const FSlateVectorImageBrush Box(FPaths::ProjectContentDir()/TEXT("Slate/TownSell.svg"),FVector2f(20,20));
		auto Active=[this,bBuy,bBulk] { return Player.IsValid() && Player->Buying()==bBuy && Player->Bulk()==bBulk; };
		auto Color=[Active]{return FSlateColor(Active()?Ivory:Umber);};
		return SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).IsFocusable(false)
		.OnClicked_Lambda([this,bBuy,bBulk] {
			if (Player.IsValid()) Player->ChooseTab(bBuy,bBulk);
			return FReply::Handled();
		})
		[
			SNew(SBorder).BorderImage_Lambda([Active]{ return Active()?&Forest:&Sand; })
			.HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0)
			[SNew(SHorizontalBox)
				+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,7,0)
				[SNew(SImage).Image(bBuy?&Basket:&Box).ColorAndOpacity_Lambda(Color)]
				+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(13)).ColorAndOpacity_Lambda(Color)
					.Text(FText::FromString(bBuy?TEXT("购买"):bBulk?TEXT("批量交货"):TEXT("普通出售")))]] 
		];
	}

	TSharedRef<SWidget> STownPlayUI::ShopProduct(int32 Row)
	{
		static const FSlateVectorImageBrush CheckMark(FPaths::ProjectContentDir()/TEXT("Slate/TownSelected.svg"),FVector2f(22,22));
		auto Active=[this,Row]{return Player.IsValid() && Player->SelectedRow()==Row;};
		auto Id=[this,Row]{return TownShop::Item(Player.IsValid() && Player->Buying(),Row);};
		return SNew(SBox).HeightOverride(83)
		[
			SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).IsFocusable(false)
			.OnClicked_Lambda([this,Row] {
				if (Player.IsValid()) Player->SelectGoods(Row);
				return FReply::Handled();
			})
			[
				SNew(SOverlay)
				+SOverlay::Slot()
				[
					SNew(SBorder).Padding(9,3,16,3).BorderImage_Lambda([Active]{return Active()?&Selected:&Product;})
					[
						SNew(SHorizontalBox)
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[SNew(SBox).WidthOverride(74).HeightOverride(74)
							[SNew(SImage).Image_Lambda([this,Id]{return &Goods[Id()];})]]
						+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(12,0,0,0)
						[
							SNew(SVerticalBox)
							+SVerticalBox::Slot().AutoHeight()
							[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Pine).Text_Lambda([Id]{
								return FText::FromString(FTownProfile::ItemName(Id()));
							})]
							+SVerticalBox::Slot().AutoHeight().Padding(0,5,0,0)
							[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Umber).Text_Lambda([this,Id]{
								if(Player.IsValid() && Player->Bulk())
								{
									const int32 Left=Player->ShopLeft(Id());
									return FText::FromString(FString::Printf(TEXT("持有 %d · %s"),Player->GetProfile().CountItem(Id()),
										Left>=Player->TradeMin()?*FString::Printf(TEXT("还收 %d"),Left):TEXT("今日停收")));
								}
								return FText::FromString(FString::Printf(TEXT("持有 %d 份"),
									Player.IsValid()?Player->GetProfile().CountItem(Id()):0));
							})]
						]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Icon(Coin,23)]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5,0)
						[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Pine).Text_Lambda([this,Id]{
							return Player.IsValid() && Player->ShopPrice(Id())?FText::AsNumber(Player->ShopPrice(Id())):FText::FromString(TEXT("—"));
						})]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("/ 份"),11,Umber)]
					]
				]
				+SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(-3,-3,0,0)
				[SNew(SBox).WidthOverride(22).HeightOverride(22)
					.Visibility_Lambda([Active]{return Active()?EVisibility::HitTestInvisible:EVisibility::Collapsed;})
					[SNew(SImage).Image(&CheckMark)]]
			]
		];
	}

	TSharedRef<SWidget> STownPlayUI::ShopStep(int32 Delta)
	{
		return SNew(SBox).WidthOverride(Delta==0?64:36).HeightOverride(36)
		[
			SNew(SButton).ButtonStyle(&Action).ContentPadding(0).IsFocusable(false)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.IsEnabled_Lambda([this,Delta] {
				return Player.IsValid() && (Delta<0 ? Player->Quantity()>Player->TradeMin() : Player->Quantity()<Player->TradeLimit());
			})
			.OnClicked_Lambda([this,Delta] {
				if (Player.IsValid()) Player->AdjustQuantity(Delta==0?Player->TradeLimit():Delta);
				return FReply::Handled();
			})[Text(Delta==0?TEXT("最大"):Delta>0?TEXT("+"):TEXT("−"),Delta==0?12:16)]
		];
	}

	TSharedRef<SWidget> STownPlayUI::ShopPanel()
	{
		auto Stripes=SNew(SHorizontalBox);
		for(int32 I=0; I<13; ++I)
			Stripes->AddSlot().FillWidth(1)[SNew(SImage).Image(I%2?&Linen:&Canopy)];
		auto Total=[this]() -> int64 {return Player.IsValid() && Player->TradeLimit()?int64(Player->Quantity())*Player->ShopPrice(Player->ShopItem()):0;};
		auto Body=SNew(SVerticalBox);
		Body->AddSlot().AutoHeight().Padding(-24,-3,-24,0)[SNew(SBox).HeightOverride(27)[Stripes]];
		Body->AddSlot().AutoHeight().Padding(0,13,0,11)
		[
			SNew(SHorizontalBox)
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Pine).Text_Lambda([this]{
				if(Player.IsValid() && Player->Bulk() && Player->ShopBonus())
					return FText::FromString(FString::Printf(TEXT("小镇商店 · 商人 +%d%%"),Player->ShopBonus()));
				return FText::FromString(TEXT("小镇商店"));
			})]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBorder).BorderImage(&Selected).Padding(8,3,12,3)
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth()[Icon(Coin,25)]
					+SHorizontalBox::Slot().AutoWidth().Padding(6,0,0,0).VAlign(VAlign_Center)
					[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Pine).Text_Lambda([this]{
						return Player.IsValid()?FText::AsNumber(Player->GetProfile().Coins):FText::GetEmpty();
					})]
				]
			]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)
			[SNew(SBox).WidthOverride(32).HeightOverride(32)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).IsFocusable(false)
					.OnClicked_Lambda([this]{if (Player.IsValid()) Player->CloseShop(); return FReply::Handled();})
					[Text(TEXT("×"),16)]]]
		];
		const auto Available=[this]{return Player.IsValid() && !Player->TradePending();};
		Body->AddSlot().AutoHeight().Padding(0,0,0,12)
		[SNew(SBox).HeightOverride(42).IsEnabled_Lambda(Available)
			[SNew(SBorder).BorderImage(&Sand).Padding(3)
				[SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(1)[ShopTab(true)]
				+SHorizontalBox::Slot().FillWidth(1)[ShopTab(false)]
				+SHorizontalBox::Slot().FillWidth(1)[ShopTab(false,true)]]]];
		Body->AddSlot().AutoHeight().Padding(4,0,0,9)
		[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Umber)
			.Visibility_Lambda([this]{return Player.IsValid() && !Player->Buying()?EVisibility::Visible:EVisibility::Collapsed;})
			.Text_Lambda([this]{
				if (!Player.IsValid()) return FText::GetEmpty();
				return Player->Bulk()?FText::FromString(FString::Printf(TEXT("同类物资 %d 份起交  ·  每日 0 点更新订单"),Player->TradeMin())):
					FText::FromString(TEXT("1 份起售  ·  不占订单额度  ·  散货也可以找阿福议价"));
			})];
		for(int32 I=0; I<2; ++I)
			Body->AddSlot().AutoHeight().Padding(0,0,0,10)[SNew(SBox).IsEnabled_Lambda(Available)[ShopProduct(I)]];
		Body->AddSlot().AutoHeight().Padding(0,3,0,13)
		[
			SNew(SHorizontalBox).IsEnabled_Lambda(Available)
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("数量"),13)]
			+SHorizontalBox::Slot().AutoWidth()[ShopStep(-1)]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(54).HAlign(HAlign_Center)[SNew(STextBlock).Font(Font(15)).ColorAndOpacity(Pine)
				.Text_Lambda([this]{return Player.IsValid()?FText::AsNumber(Player->Quantity()):FText::GetEmpty();})]]
			+SHorizontalBox::Slot().AutoWidth()[ShopStep(1)]
			+SHorizontalBox::Slot().AutoWidth().Padding(10,0,0,0)[ShopStep(0)]
		];
		Body->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(1)[SNew(SImage).Image(&Rule)]];
		Body->AddSlot().AutoHeight().Padding(0,13,0,0)
		[
			SNew(SHorizontalBox)
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this]{
						return FText::FromString(Player.IsValid() && Player->Buying()?TEXT("支付"):TEXT("获得"));
					})]
					+SHorizontalBox::Slot().AutoWidth().Padding(6,0).VAlign(VAlign_Center)[Icon(Coin,25)]
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[SNew(STextBlock).Font(Font(16)).ColorAndOpacity(Pine).Text_Lambda([Total]{return FText::AsNumber(Total());})]
				]
				+SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
				[SNew(STextBlock).Font(Font(10)).ColorAndOpacity(Umber).Text_Lambda([this,Total]{
					if (!Player.IsValid()) return FText::GetEmpty();
					const int64 Money=Player->GetProfile().Coins;
					if (Player->TradePending()) return FText::FromString(TEXT("正在确认交易结果"));
					if (!Player->TradeLimit()) return FText::FromString(FString::Printf(TEXT("当前余额 %lld 金币"),Money));
					return FText::FromString(FString::Printf(TEXT("交易后余额 %lld 金币"),Money+(Player->Buying()?-Total():Total())));
				})]
			]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(162).HeightOverride(49)
				[SNew(SButton).ButtonStyle(&Pay).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).IsFocusable(false)
					.IsEnabled_Lambda([this]{return Player.IsValid() && Player->TradeProblem().IsEmpty();})
					.OnClicked_Lambda([this]{ if (Player.IsValid()) Player->ConfirmTrade(); return FReply::Handled(); })
					[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Ivory).Text_Lambda([this]{
						if (!Player.IsValid()) return FText::GetEmpty();
						const FString Problem=Player->TradeProblem();
						if (!Problem.IsEmpty()) return FText::FromString(Problem);
						return FText::FromString(Player->Buying()?TEXT("确认购买"):Player->Bulk()?TEXT("确认交货"):TEXT("确认出售"));
					})]]]
		];
		return SNew(SBorder).BorderImage(&Shade).Padding(0)
		.Visibility_Lambda([this]{return Player.IsValid() && Player->ShopOpen()?EVisibility::Visible:EVisibility::Collapsed;})
		.OnMouseButtonDown_Lambda([](const FGeometry&,const FPointerEvent&){return FReply::Handled();})
		[
			SNew(SOverlay)
			+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(420)
				[SNew(SBorder).BorderImage(&Base).Padding(0,0,0,5)
					[SNew(SBorder).BorderImage(&Plate).Padding(21,0,21,18)[Body]]]]
			+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,20)
			[SNew(SBorder).BorderImage(&Hint).Padding(19,8).Visibility_Lambda([this]{
				return Player.IsValid() && Player->ShowFarmNotice()?EVisibility::HitTestInvisible:EVisibility::Collapsed;
			})[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Ivory).Text_Lambda([this]{
				return Player.IsValid()?FText::FromString(Player->FarmNotice()):FText::GetEmpty();
			})]]
		];
	}
}
