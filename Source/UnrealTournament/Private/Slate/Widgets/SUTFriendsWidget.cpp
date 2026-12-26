// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#include "SUTFriendsWidget.h"
#include "UnrealTournament.h"
#include "../SUWindowsStyle.h"

#if WITH_SOCIAL
#include "Social.h"
#else
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineFriendsInterface.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "Interfaces/OnlineUserInterface.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "UTSocialApi.h"
#endif

#if !UE_SERVER

void SUTFriendsWidget::Construct(const FArguments& InArgs)
{
	//grab the OnClose del
	OnCloseDelegate = InArgs._OnClose;

	ChildSlot
		.HAlign(HAlign_Right)
		[
			SNew(SBox)
			.WidthOverride(380)
			.HeightOverride(1000)
			[
				SAssignNew(ContentWidget, SWeakWidget)
			]
		];
#if WITH_SOCIAL
	ContentWidget->SetContent(ISocialModule::Get().GetFriendsAndChatManager(TEXT(""), true)->GenerateFriendsListWidget().ToSharedRef());
#else
	// Parties and invites to a party are not offered: there is no party service behind this panel.
	ContentWidget->SetContent(
		SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("ToolPanel.GroupBorder"))
		.Padding(8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(NSLOCTEXT("UTFriends", "Title", "Friends")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f)
				[
					SAssignNew(NameBox, SEditableTextBox)
					.HintText(NSLOCTEXT("UTFriends", "AddHint", "Add a friend by name"))
					.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type) { if (Type == ETextCommit::OnEnter) { OnAddClicked(); } })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					SNew(SButton).Text(NSLOCTEXT("UTFriends", "Add", "Add")).OnClicked(this, &SUTFriendsWidget::OnAddClicked)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(StatusText, STextBlock).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(ListBox, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
			[
				SAssignNew(ChatTitle, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
			]
			+ SVerticalBox::Slot().FillHeight(1.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(ChatLines, SVerticalBox)
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(ChatInput, SEditableTextBox)
				.HintText(NSLOCTEXT("UTFriends", "ChatHint", "Type a message and press Enter"))
				.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type Type) { if (Type == ETextCommit::OnEnter) { SendChatFromInput(); } })
			]
		]);

	if (TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get())
	{
		SocialChatHandle = Social->OnChatReceived().AddSP(this, &SUTFriendsWidget::OnChatArrived);
		SocialStateHandle = Social->OnSocialStateChanged().AddSP(this, &SUTFriendsWidget::Rebuild);
	}

	if (IOnlineSubsystem* OSS = IOnlineSubsystem::Get())
	{
		IOnlineFriendsPtr Friends = OSS->GetFriendsInterface();
		if (Friends.IsValid())
		{
			FriendsChangeHandle = Friends->AddOnFriendsChangeDelegate_Handle(0, FOnFriendsChangeDelegate::CreateSP(this, &SUTFriendsWidget::Rebuild));
			BlockedHandle = Friends->AddOnQueryBlockedPlayersCompleteDelegate_Handle(FOnQueryBlockedPlayersCompleteDelegate::CreateLambda([this](const FUniqueNetId&, bool, const FString&) { Rebuild(); }));
			Friends->ReadFriendsList(0, TEXT("default"));
			if (OSS->GetIdentityInterface().IsValid() && OSS->GetIdentityInterface()->GetUniquePlayerId(0).IsValid())
			{
				Friends->QueryBlockedPlayers(*OSS->GetIdentityInterface()->GetUniquePlayerId(0));
			}
		}
	}
	Rebuild();
#endif
}

SUTFriendsWidget::~SUTFriendsWidget()
{
#if !WITH_SOCIAL
	if (TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get())
	{
		Social->OnChatReceived().Remove(SocialChatHandle);
		Social->OnSocialStateChanged().Remove(SocialStateHandle);
	}
	if (IOnlineSubsystem* OSS = IOnlineSubsystem::Get())
	{
		IOnlineFriendsPtr Friends = OSS->GetFriendsInterface();
		if (Friends.IsValid())
		{
			Friends->ClearOnFriendsChangeDelegate_Handle(0, FriendsChangeHandle);
			Friends->ClearOnQueryBlockedPlayersCompleteDelegate_Handle(BlockedHandle);
		}
	}
#endif
}

#if !WITH_SOCIAL
void SUTFriendsWidget::SetStatus(const FString& Text)
{
	if (StatusText.IsValid()) { StatusText->SetText(FText::FromString(Text)); }
}

// Action: 0 remove/decline/cancel, 1 accept, 2 block, 3 unblock
FReply SUTFriendsWidget::Act(const FUniqueNetIdRef& Id, int32 Action)
{
	if (Action == 5)
	{
		TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
		FString Address;
		ULocalPlayer* LP = GEngine ? GEngine->GetFirstGamePlayer(GWorld) : nullptr;
		if (Social.IsValid() && Social->GetFriendJoinAddress(Id->ToString(), Address) && LP && LP->PlayerController)
		{
			LP->PlayerController->ClientTravel(Address, TRAVEL_Absolute);
		}
		return FReply::Handled();
	}
	if (Action == 4)
	{
		ChatFriendId = Id->ToString();
		IOnlineSubsystem* S = IOnlineSubsystem::Get();
		IOnlineFriendsPtr F = S ? S->GetFriendsInterface() : nullptr;
		TSharedPtr<FOnlineFriend> Fr = F.IsValid() ? F->GetFriend(0, *Id, TEXT("default")) : nullptr;
		ChatFriendName = Fr.IsValid() ? Fr->GetDisplayName() : ChatFriendId.Left(8);
		if (TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get()) { Social->ClearUnread(ChatFriendId); }
		Rebuild();
		RebuildChat();
		return FReply::Handled();
	}
	IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
	IOnlineFriendsPtr Friends = OSS ? OSS->GetFriendsInterface() : nullptr;
	if (!Friends.IsValid()) { return FReply::Handled(); }
	switch (Action)
	{
	case 0: Friends->DeleteFriend(0, *Id, TEXT("default")); break;
	case 1: Friends->AcceptInvite(0, *Id, TEXT("default")); break;
	case 2: Friends->BlockPlayer(0, *Id); break;
	case 3: Friends->UnblockPlayer(0, *Id); break;
	}
	return FReply::Handled();
}

FReply SUTFriendsWidget::OnAddClicked()
{
	IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
	if (!OSS || !OSS->GetUserInterface().IsValid() || !OSS->GetFriendsInterface().IsValid() || !OSS->GetIdentityInterface().IsValid() || !OSS->GetIdentityInterface()->GetUniquePlayerId(0).IsValid())
	{
		SetStatus(TEXT("Log in to use friends."));
		return FReply::Handled();
	}
	const FString Name = NameBox.IsValid() ? NameBox->GetText().ToString().TrimStartAndEnd() : FString();
	if (Name.IsEmpty()) { return FReply::Handled(); }
	SetStatus(TEXT("Looking up the player..."));
	TWeakPtr<SUTFriendsWidget> Weak = SharedThis(this);
	OSS->GetUserInterface()->QueryUserIdMapping(*OSS->GetIdentityInterface()->GetUniquePlayerId(0), Name,
		IOnlineUser::FOnQueryUserMappingComplete::CreateLambda([Weak](bool bOk, const FUniqueNetId&, const FString& Query, const FUniqueNetId& Found, const FString&)
		{
			TSharedPtr<SUTFriendsWidget> Self = Weak.Pin();
			if (!Self.IsValid()) { return; }
			IOnlineSubsystem* Sub = IOnlineSubsystem::Get();
			if (!bOk || !Sub || !Sub->GetFriendsInterface().IsValid())
			{
				Self->SetStatus(TEXT("No player with that name was found."));
				return;
			}
			TWeakPtr<SUTFriendsWidget> W2 = Weak;
			Sub->GetFriendsInterface()->SendInvite(0, Found, TEXT("default"), FOnSendInviteComplete::CreateLambda([W2, Query](int32, bool bSent, const FUniqueNetId&, const FString&, const FString&)
			{
				if (TSharedPtr<SUTFriendsWidget> S = W2.Pin())
				{
					S->SetStatus(bSent ? TEXT("Friend request sent.") : TEXT("The request could not be sent."));
					if (bSent && S->NameBox.IsValid()) { S->NameBox->SetText(FText::GetEmpty()); }
				}
			}));
		}));
	return FReply::Handled();
}

void SUTFriendsWidget::OnChatArrived(const FString& FriendId)
{
	TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
	if (Social.IsValid() && FriendId == ChatFriendId) { Social->ClearUnread(FriendId); RebuildChat(); }
	Rebuild();
}

void SUTFriendsWidget::SendChatFromInput()
{
	TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
	if (!Social.IsValid() || ChatFriendId.IsEmpty() || !ChatInput.IsValid()) { return; }
	FString Err;
	const FString Text = ChatInput->GetText().ToString();
	if (Social->SendChat(ChatFriendId, Text, Err)) { ChatInput->SetText(FText::GetEmpty()); SetStatus(FString()); }
	else if (!Err.IsEmpty()) { SetStatus(Err); }
	RebuildChat();
}

void SUTFriendsWidget::RebuildChat()
{
	if (!ChatLines.IsValid() || !ChatTitle.IsValid()) { return; }
	ChatLines->ClearChildren();
	TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
	if (ChatFriendId.IsEmpty())
	{
		ChatTitle->SetText(FText::GetEmpty());
		return;
	}
	ChatTitle->SetText(FText::FromString(FString::Printf(TEXT("Chat with %s%s"), *ChatFriendName, (Social.IsValid() && Social->IsConnected()) ? TEXT("") : TEXT("  (chat offline)"))));
	if (!Social.IsValid()) { return; }
	for (const IUTSocial::FChatLine& L : Social->GetHistory(ChatFriendId))
	{
		// plain text only; never interpreted as markup
		ChatLines->AddSlot().AutoHeight()
		[
			SNew(STextBlock).AutoWrapText(true).Text(FText::FromString((L.bFromMe ? FString(TEXT("me: ")) : (ChatFriendName + TEXT(": "))) + L.Text))
		];
	}
}

void SUTFriendsWidget::Rebuild()
{
	if (!ListBox.IsValid()) { return; }
	ListBox->ClearChildren();
	IOnlineSubsystem* OSS = IOnlineSubsystem::Get();
	IOnlineFriendsPtr Friends = OSS ? OSS->GetFriendsInterface() : nullptr;
	if (!Friends.IsValid())
	{
		ListBox->AddSlot().AutoHeight()[ SNew(STextBlock).Text(NSLOCTEXT("UTFriends", "Offline", "Friends are not available.")) ];
		return;
	}
	TWeakPtr<SUTFriendsWidget> Weak = SharedThis(this);
	TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
	auto AddRow = [&](const FString& Name, const FUniqueNetIdRef& Id, const TCHAR* Note, TArray<TPair<FString, int32>> Buttons)
	{
		FString Label = FString(Note) + Name;
		if (Social.IsValid())
		{
			FString Status;
			if (Social->GetFriendStatus(Id->ToString(), Status)) { Label += Status.IsEmpty() ? TEXT("  (online)") : (TEXT("  (") + Status + TEXT(")")); }
			const int32 Unread = Social->GetUnread(Id->ToString());
			if (Unread > 0) { Label += FString::Printf(TEXT("  [%d new]"), Unread); }
		}
		FString JoinAddress;
		if (Social.IsValid() && Social->GetFriendJoinAddress(Id->ToString(), JoinAddress)) { Buttons.Insert({ TEXT("Join"), 5 }, 0); }
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(Label)).AutoWrapText(true)
			];
		for (const TPair<FString, int32>& B : Buttons)
		{
			const int32 Action = B.Value;
			Row->AddSlot().AutoWidth().Padding(2, 0)
			[
				SNew(SButton).Text(FText::FromString(B.Key))
				.OnClicked(FOnClicked::CreateLambda([Weak, Id, Action]() { TSharedPtr<SUTFriendsWidget> S = Weak.Pin(); return S.IsValid() ? S->Act(Id, Action) : FReply::Handled(); }))
			];
		}
		ListBox->AddSlot().AutoHeight().Padding(0, 2)[ Row ];
	};

	TArray<TSharedRef<FOnlineFriend>> All;
	Friends->GetFriendsList(0, TEXT("default"), All);
	auto Section = [&](const TCHAR* Title, EInviteStatus::Type Status, const TCHAR* Note, TArray<TPair<FString, int32>> Buttons)
	{
		bool bHeader = false;
		for (const TSharedRef<FOnlineFriend>& F : All)
		{
			if (F->GetInviteStatus() != Status) { continue; }
			if (!bHeader) { bHeader = true; ListBox->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[ SNew(STextBlock).Text(FText::FromString(Title)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)) ]; }
			AddRow(F->GetDisplayName(), F->GetUserId(), Note, Buttons);
		}
	};
	Section(TEXT("Requests"), EInviteStatus::PendingInbound, TEXT(""), { {TEXT("Accept"), 1}, {TEXT("Decline"), 0}, {TEXT("Block"), 2} });
	Section(TEXT("Friends"), EInviteStatus::Accepted, TEXT(""), { {TEXT("Chat"), 4}, {TEXT("Remove"), 0}, {TEXT("Block"), 2} });
	Section(TEXT("Sent requests"), EInviteStatus::PendingOutbound, TEXT(""), { {TEXT("Cancel"), 0} });

	if (OSS->GetIdentityInterface().IsValid() && OSS->GetIdentityInterface()->GetUniquePlayerId(0).IsValid())
	{
		TArray<TSharedRef<FOnlineBlockedPlayer>> Blocked;
		Friends->GetBlockedPlayers(*OSS->GetIdentityInterface()->GetUniquePlayerId(0), Blocked);
		if (Blocked.Num() > 0)
		{
			ListBox->AddSlot().AutoHeight().Padding(0, 8, 0, 2)[ SNew(STextBlock).Text(NSLOCTEXT("UTFriends", "Blocked", "Blocked")).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)) ];
			for (const TSharedRef<FOnlineBlockedPlayer>& B : Blocked)
			{
				AddRow(B->GetDisplayName(), B->GetUserId(), TEXT(""), { {TEXT("Unblock"), 3} });
			}
		}
	}
}
#endif

FReply SUTFriendsWidget::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	//if (InKeyEvent.GetKey() == EKeys::Escape)
	//{
	//	OnClose();
	//}

	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}

FReply SUTFriendsWidget::OnClose()
{
	if (OnCloseDelegate.IsBound())
	{
		OnCloseDelegate.Execute();
	}

	return FReply::Handled();
}

#endif