// Copyright 1998-2016 Epic Games, Inc. All Rights Reserved.

#pragma once

#include "SlateBasics.h"

#if !UE_SERVER

//class declare
class UNREALTOURNAMENT_API SUTFriendsWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SUTFriendsWidget)
		: _OnClose()
	{}

		/** Called when the button is clicked */
		SLATE_EVENT(FOnClicked, OnClose)

	/** Always at the end */
	SLATE_END_ARGS()

	/** Destructor */
	virtual ~SUTFriendsWidget();

	/** Needed for every widget */
	void Construct(const FArguments& InArgs);

private:
#if !WITH_SOCIAL
	// Own minimal friends panel over the master server's REST friends (IOnlineFriends).
	void Rebuild();
	FReply OnAddClicked();
	void SetStatus(const FString& Text);
	FReply Act(const FUniqueNetIdRef& Id, int32 Action);
	void RebuildChat();
	void OnChatArrived(const FString& FriendId);
	void SendChatFromInput();
	TSharedPtr<class SVerticalBox> ListBox;
	TSharedPtr<class SVerticalBox> ChatLines;
	TSharedPtr<class SEditableTextBox> ChatInput;
	TSharedPtr<class STextBlock> ChatTitle;
	FString ChatFriendId, ChatFriendName;
	FDelegateHandle SocialChatHandle, SocialStateHandle;
	TSharedPtr<class SEditableTextBox> NameBox;
	TSharedPtr<class STextBlock> StatusText;
	FDelegateHandle FriendsChangeHandle, BlockedHandle;
#endif

	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	/** Called when the widget wishes to close */
	FReply OnClose();

	/** Called to close the widget */
	FOnClicked OnCloseDelegate;

	/** Holder of the content */
	TSharedPtr<SWeakWidget> ContentWidget;
};

#endif // !UE_SERVER
