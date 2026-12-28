namespace TownPlay
{
	TSharedRef<SWidget> STownPlayUI::BarterPanel()
	{
		static const FSlateVectorImageBrush Face(FPaths::ProjectContentDir()/TEXT("Slate/TownMerchant.svg"),FVector2f(62,62));
		auto Ready=[this]{return Player.IsValid() && Player->Bartering() && !Player->BidPending();};
		auto Sellable=[this,Ready]{
			if(!Ready()) return false;
			const auto& Q=Player->Bid();
			return Q.Token && !Q.bRefused && Q.Limit(Player->GetProfile())>=Player->SaleQty() && Q.Offer>0;
		};
		auto Flexible=[this,Sellable]{return Sellable() && !Player->Bid().Fixed();};
		auto Label=[this](int Size,FLinearColor Color,TFunction<FString(ATownPlayerController&)> Get){
			return SNew(STextBlock).Font(Font(Size)).ColorAndOpacity(Color).Text_Lambda([this,Get]{
				return Player.IsValid()?FText::FromString(Get(*Player)):FText::GetEmpty();
			});
		};
		auto Body=SNew(SVerticalBox);
		Body->AddSlot().AutoHeight()
		[SNew(SHorizontalBox)
			+SHorizontalBox::Slot().AutoWidth()[SNew(SImage).Image(&Face)]
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(11,0)
			[SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()[Text(TEXT("商人 · 阿福"),18)]
				+SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
				[Label(11,Umber,[](auto& P){
					const auto Id=P.Bid().Item;
					return FString::Printf(TEXT("商店散货价  %d 金 / 份"),P.DirectPrice(Id));
				})]]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBorder).BorderImage(&Selected).Padding(9,4)
				[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().AutoWidth()[Icon(Coin,25)]
					+SHorizontalBox::Slot().AutoWidth().Padding(5,0).VAlign(VAlign_Center)
					[Label(14,Pine,[](auto& P){return FString::FromInt(P.GetProfile().Coins);})]]]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10,0,0,0)
			[SNew(SBox).WidthOverride(33).HeightOverride(33)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.OnClicked_Lambda([this]{if(Player.IsValid())Player->CloseBarter();return FReply::Handled();})
					[Text(TEXT("×"),16)]]]];
		Body->AddSlot().AutoHeight().Padding(0,9)
		[SNew(SBox).MinDesiredHeight(55)
			[SNew(SBorder).BorderImage(&Product).Padding(14,9).VAlign(VAlign_Center)
				[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).WrapTextAt(404).Text_Lambda([this]{
					if(!Player.IsValid()) return FText::GetEmpty();
					if(Player->BidPending())return FText::FromString(TEXT("正在确认交易…"));
					return FText::FromString(Player->SaleText().IsEmpty()?Player->Bid().Speech:Player->SaleText());
				})]]];
		auto Choices=SNew(SHorizontalBox);
		for(uint8 Id:{2,1})
		{
			Choices->AddSlot().FillWidth(1).Padding(Id==1?5:0,0,Id==2?5:0,0)
			[SNew(SButton).ButtonStyle(FCoreStyle::Get(),"NoBorder").ContentPadding(0).IsFocusable(false).IsEnabled_Lambda(Ready)
				.OnClicked_Lambda([this,Id]{if(Player.IsValid() && (Player->Bid().Item!=Id || Player->Bid().bRefused))Player->SelectSale(Id);return FReply::Handled();})
				[SNew(SBorder).Padding(10,5).BorderImage_Lambda([this,Id]{return Player.IsValid() && Player->Bid().Item==Id?&Selected:&Product;})
					[SNew(SHorizontalBox)
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[SNew(SBox).WidthOverride(55).HeightOverride(55)[SNew(SImage).Image(&Goods[Id])]]
						+SHorizontalBox::Slot().FillWidth(1).Padding(9,0,0,0).VAlign(VAlign_Center)
						[SNew(SVerticalBox)
							+SVerticalBox::Slot().AutoHeight()[Text(FTownProfile::ItemName(Id),14)]
							+SVerticalBox::Slot().AutoHeight().Padding(0,3,0,0)
							[Label(11,Umber,[Id](auto& P){
								return FString::Printf(TEXT("持有 %d  ·  订单 %d"),P.GetProfile().CountItem(Id),P.ShopLeft(Id));
							})]]]]];
		}
		Body->AddSlot().AutoHeight()[Choices];
		auto Step=[this,Flexible](bool Price,int32 D){
			return SNew(SBox).WidthOverride(D==0?63:35).HeightOverride(35)
			[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center).IsFocusable(false)
				.IsEnabled_Lambda([this,Flexible,Price,D]{
					return Flexible() && (Price || (D<0?Player->SaleQty()>1:Player->SaleQty()<Player->Bid().Limit(Player->GetProfile())));
				})
				.OnClicked_Lambda([this,Price,D]{
					if (Player.IsValid()){
						if(Price) Player->DesiredPrice=FString::FromInt(FMath::Clamp(FCString::Atoi(*Player->DesiredPrice)+D,Player->Bid().Offer+1,9999));
						else Player->ChangeSaleQty(D);
					}
					return FReply::Handled();
				})[Text(D==0?TEXT("最大"):D>0?TEXT("+"):TEXT("−"),D?16:12)]];
		};
		Body->AddSlot().AutoHeight().Padding(3,10)
		[SNew(SHorizontalBox)
			+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("出售数量"),13)]
			+SHorizontalBox::Slot().AutoWidth()[Step(false,-1)]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[SNew(SBox).WidthOverride(64).HAlign(HAlign_Center)[Label(15,Pine,[](auto& P){return FString::FromInt(P.SaleQty());})]]
			+SHorizontalBox::Slot().AutoWidth()[Step(false,1)]
			+SHorizontalBox::Slot().AutoWidth().Padding(10,0,0,0)[Step(false,0)]];
		auto EnterPrice=[this]{
			if(!Player.IsValid())return FReply::Handled();
			const auto& S=Player->DesiredPrice;
			const bool Valid=!S.IsEmpty() && S.Len()<=4 && Algo::AllOf(S,[](TCHAR C){return C>='0' && C<='9';});
			Player->MakeBid(Valid && FCString::Atoi(*S)>0?FCString::Atoi(*S):-1);
			return FReply::Handled();
		};
		Body->AddSlot().AutoHeight()
		[SNew(SBorder).BorderImage(&Product).Padding(14,11)
			[SNew(SVerticalBox)
				+SVerticalBox::Slot().AutoHeight()
				[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[Label(15,Pine,[](auto& P){return FString::Printf(TEXT("阿福出价   %d 金 / 份"),P.Bid().Offer);})]
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[Label(11,Umber,[](auto& P){
						const auto& Q=P.Bid();
						if(Q.bRefused)return FString(TEXT("暂不交易"));
						if(Q.Fixed())return FString(TEXT("已谈妥"));
						if(!Q.Available)return FString(TEXT("暂不收购"));
						if(!P.GetProfile().CountItem(Q.Item))return FString(TEXT("背包无货"));
						return FString::Printf(TEXT("还可还价 %d 次"),2-Q.Rounds);
					})]]
				+SVerticalBox::Slot().AutoHeight().Padding(0,7)
				[Label(11,Umber,[](auto& P){return P.Bid().History.IsEmpty()?FString(TEXT("暂无报价")):P.Bid().History;})]
				+SVerticalBox::Slot().AutoHeight()
				[SNew(SHorizontalBox)
					+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(TEXT("我的要价"),13)]
					+SHorizontalBox::Slot().AutoWidth()[Step(true,-1)]
					+SHorizontalBox::Slot().AutoWidth().Padding(7,0)
					[SNew(SBox).WidthOverride(78)
						[SNew(SBorder).BorderImage(&Sand).VAlign(VAlign_Center).Padding(4,2)
							[SNew(SEditableText).Font(Font(15)).ColorAndOpacity(Pine).Justification(ETextJustify::Center)
								.IsEnabled_Lambda(Flexible).SelectAllTextWhenFocused(true)
								.Text_Lambda([this]{
									if(!Player.IsValid())return FText::GetEmpty();
									return FText::FromString(Player->Bid().Fixed()?FString::FromInt(Player->Bid().Offer):Player->DesiredPrice);
								})
								.OnTextChanged_Lambda([this](const FText& V){if(Player.IsValid())Player->DesiredPrice=V.ToString();})
								.OnTextCommitted_Lambda([EnterPrice](const FText&,ETextCommit::Type How){if(How==ETextCommit::OnEnter)EnterPrice();})]]]
					+SHorizontalBox::Slot().AutoWidth()[Step(true,1)]
					+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8,0)[Text(TEXT("金 / 份"),12,Umber)]]]];
		Body->AddSlot().AutoHeight().Padding(3,11)
		[SNew(SHorizontalBox)
			+SHorizontalBox::Slot().FillWidth(1)
			[Label(14,Pine,[Sellable](auto& P){return FString::Printf(TEXT("按现价获得  %d 金币"),Sellable()?P.Bid().Offer*P.SaleQty():0);})]
			+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[Label(11,Umber,[Sellable](auto& P){return FString::Printf(TEXT("交易后余额 %lld 金币"),int64(P.GetProfile().Coins)+(Sellable()?P.Bid().Offer*P.SaleQty():0));})]];
		Body->AddSlot().AutoHeight()
		[SNew(SBox).HeightOverride(45)
			[SNew(SHorizontalBox)
				+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,5,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.IsEnabled_Lambda([this,Ready,Flexible]{return Ready() && (Player->Bid().Fixed() || Player->Bid().bRefused || Flexible());})
					.OnClicked_Lambda([this,EnterPrice]{
						if(Player.IsValid() && Player->Bid().Fixed())Player->CloseBarter();
						else if(Player.IsValid() && Player->Bid().bRefused)Player->SelectSale(Player->Bid().Item);
						else return EnterPrice();
						return FReply::Handled();
					})[Label(14,Pine,[](auto& P){return FString(P.Bid().Fixed()?TEXT("暂不出售"):P.Bid().bRefused?TEXT("重新询价"):TEXT("提交还价"));})]]
				+SHorizontalBox::Slot().FillWidth(1).Padding(5,0,0,0)
				[SNew(SButton).ButtonStyle(&Pay).ContentPadding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
					.IsEnabled_Lambda(Sellable)
					.OnClicked_Lambda([this]{if(Player.IsValid())Player->MakeBid(0);return FReply::Handled();})
					[Label(14,Ivory,[](auto& P){return FString(P.Bid().Fixed()?TEXT("确认出售"):TEXT("按现价出售"));})]]]];
		return SNew(SBorder).BorderImage(&Shade).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
			.Visibility_Lambda([this]{return Player.IsValid() && Player->Bartering()?EVisibility::Visible:EVisibility::Collapsed;})
			.OnMouseButtonDown_Lambda([](const FGeometry&,const FPointerEvent&){return FReply::Handled();})
			[SNew(SBox).WidthOverride(478)[SNew(SBorder).BorderImage(&Base).Padding(0,0,0,5)
				[SNew(SBorder).BorderImage(&Plate).Padding(19,15,19,18)[Body]]]];
	}
}
