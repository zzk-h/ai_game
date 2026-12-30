// STownPlayUI. Only the owning controller receives or renders these messages.
		TSharedPtr<SEditableText> TalkInput;
		TSharedPtr<SScrollBox> DialogueScroll;
		uint32 DisplayedChat=0;
		bool ScrollAfterLayout=false;
		bool HadDialogue=false;

		virtual FReply OnPreviewKeyDown(const FGeometry& G,const FKeyEvent& Key) override
		{
			if (Player.IsValid() && Player->DialogueOpen() && Key.GetKey()==EKeys::Escape)
			{
				Player->CloseDialogue();
				return FReply::Handled();
			}
			return SCompoundWidget::OnPreviewKeyDown(G,Key);
		}

		FReply SubmitDialogue()
		{
			if (Player.IsValid() && Player->SendDialogue(TalkInput->GetText().ToString()))
				TalkInput->SetText(FText::GetEmpty());
			return FReply::Handled().SetUserFocus(TalkInput.ToSharedRef(),EFocusCause::SetDirectly);
		}

		void SyncDialogue()
		{
			if (!Player->DialogueOpen())
			{
				if (HadDialogue) TalkInput->SetText(FText::GetEmpty());
				HadDialogue=false;
				return;
			}
			if (!HadDialogue)
			{
				HadDialogue=true;
				FSlateApplication::Get().SetKeyboardFocus(TalkInput,EFocusCause::SetDirectly);
			}
			if (DisplayedChat==Player->ChatRevision)
			{
				// Children added in Tick get their measured height in the next Slate prepass.
				if (ScrollAfterLayout) DialogueScroll->ScrollToEnd();
				ScrollAfterLayout=false;
				return;
			}
			DisplayedChat=Player->ChatRevision;
			DialogueScroll->ClearChildren();
			auto Line=[this](const FString& Words,bool Mine)
			{
				DialogueScroll->AddSlot().Padding(6,2,9,2).HAlign(Mine?HAlign_Right:HAlign_Left)
				[SNew(SVerticalBox)
					+SVerticalBox::Slot().AutoHeight().HAlign(Mine?HAlign_Right:HAlign_Left).Padding(6,0,6,1)
					[Text(Mine?TEXT("我"):TEXT("小满"),12,Pine)]
					+SVerticalBox::Slot().AutoHeight()
					[SNew(SBorder).BorderImage(Mine?&Hint:&Plate).Padding(16,7)
						[SNew(STextBlock).Text(FText::FromString(Words)).WrapTextAt(338).Font(Font(15))
							.ColorAndOpacity(Mine?Ivory:Pine)]]];
			};
			if (Player->Chat.IsEmpty())
				DialogueScroll->AddSlot().HAlign(HAlign_Center).Padding(0,65)
				[Text(TEXT("和小满打个招呼吧"),16)];
			for (const auto& Item : Player->Chat)
			{
				Line(Item.PlayerText,true);
				if (!Item.Reply.IsEmpty()) Line(Item.Reply,false);
				if (!Item.Notice.IsEmpty())
					DialogueScroll->AddSlot().HAlign(HAlign_Right).Padding(4)[Text(*Item.Notice,12,Toast)];
			}
			ScrollAfterLayout=true;
		}

		TSharedRef<SWidget> DialoguePanel()
		{
			static const FSlateRoundedBoxBrush Paper(FLinearColor(FColor::FromHex(TEXT("FFF9E9"))),14.f);
			return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.01f,0.04f,0.02f,.24f))
				.Visibility_Lambda([this]{return Player.IsValid() && Player->DialogueOpen()?EVisibility::Visible:EVisibility::Collapsed;})
				.HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(28)
				[SNew(SBox).WidthOverride(474).HeightOverride(462)
					[SNew(SBorder).BorderImage(&Plate).Padding(17,14)
						[SNew(SVerticalBox)
							+SVerticalBox::Slot().AutoHeight().Padding(5,0,3,10)
							[SNew(SHorizontalBox)
								+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("小满"),21)]
								+SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(12,0)
								[Text(TEXT("农民  ·  私聊"),13)]
								+SHorizontalBox::Slot().AutoWidth()
								[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(12,5))
									.OnClicked_Lambda([this]{if(Player.IsValid()) Player->CloseDialogue();return FReply::Handled();})
									[Text(TEXT("关闭  Esc"),12)]]]
							+SVerticalBox::Slot().FillHeight(1)
							[SNew(SBorder).BorderImage(&Paper).Padding(6)
								[SAssignNew(DialogueScroll,SScrollBox).ScrollBarThickness(FVector2D(5,5))]]
							+SVerticalBox::Slot().AutoHeight().Padding(4,9)
							[SNew(SHorizontalBox)
								+SHorizontalBox::Slot().FillWidth(1)
								[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this]{
									return Player.IsValid()?FText::FromString(Player->DialogueStatus()):FText::GetEmpty();})]
								+SHorizontalBox::Slot().AutoWidth()
								[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([this]{
									const int32 N=TalkInput ? FTownDialogueText::Count(TalkInput->GetText().ToString()) : 0;
									return FText::FromString(FString::Printf(TEXT("%d / 120"),FMath::Max(N,0)));})]]
							+SVerticalBox::Slot().AutoHeight()
							[SNew(SHorizontalBox)
								+SHorizontalBox::Slot().FillWidth(1).Padding(0,0,8,0)
								[SNew(SBorder).BorderImage(&Paper).Padding(12,11).VAlign(VAlign_Center)
									[SAssignNew(TalkInput,SEditableText).Font(Font(15)).ColorAndOpacity(Pine)
										.HintText(FText::FromString(TEXT("想对小满说什么？"))).ClearKeyboardFocusOnCommit(false)
										.OnTextCommitted_Lambda([this](const FText&,ETextCommit::Type Type){
											if (Type==ETextCommit::OnEnter) SubmitDialogue();})]]
								+SHorizontalBox::Slot().AutoWidth()
								[SNew(SButton).ButtonStyle(&HintButton).ContentPadding(FMargin(17,10))
									.IsEnabled_Lambda([this]{return Player.IsValid() && !Player->TalkPending() && Player->DialogueInRange();})
									.OnClicked(this,&STownPlayUI::SubmitDialogue)[Text(TEXT("发送"),15,Ivory)]]]
						]
					]
				];
		}
