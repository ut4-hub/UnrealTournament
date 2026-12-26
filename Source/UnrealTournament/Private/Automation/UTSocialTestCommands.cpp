// TEST ONLY. Console commands that drive friends, presence and friend chat between real clients.
// Compiled to nothing unless the build sets UT_VOICE_TEST_CAPTURE=1 (never set by any release script).
#include "UnrealTournament.h"

#if UT_VOICE_TEST_CAPTURE && !UE_SERVER

#include "HAL/IConsoleManager.h"
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineFriendsInterface.h"
#include "Interfaces/OnlineIdentityInterface.h"
#include "UTSocialApi.h"

DEFINE_LOG_CATEGORY_STATIC(LogUTSocialTest, Log, All);

namespace
{
	FUniqueNetIdPtr MakeId(const FString& S)
	{
		IOnlineSubsystem* Sub = IOnlineSubsystem::Get();
		IOnlineIdentityPtr Id = Sub ? Sub->GetIdentityInterface() : nullptr;
		return Id.IsValid() ? Id->CreateUniquePlayerId(S) : nullptr;
	}

	IOnlineFriendsPtr Friends()
	{
		IOnlineSubsystem* Sub = IOnlineSubsystem::Get();
		return Sub ? Sub->GetFriendsInterface() : nullptr;
	}

	void Add(const TArray<FString>& Args)
	{
		FUniqueNetIdPtr Id = Args.Num() ? MakeId(Args[0]) : nullptr;
		IOnlineFriendsPtr F = Friends();
		if (!Id.IsValid() || !F.IsValid()) { UE_LOG(LogUTSocialTest, Warning, TEXT("SOCIALTEST add: no id or no friends interface")); return; }
		F->SendInvite(0, *Id, TEXT("default"));
		UE_LOG(LogUTSocialTest, Display, TEXT("SOCIALTEST add requested"));
	}

	void AcceptAll(const TArray<FString>& Args)
	{
		IOnlineFriendsPtr F = Friends();
		TArray<TSharedRef<FOnlineFriend>> List;
		if (!F.IsValid() || !F->GetFriendsList(0, TEXT("default"), List)) { return; }
		for (const TSharedRef<FOnlineFriend>& Fr : List)
		{
			if (Fr->GetInviteStatus() == EInviteStatus::PendingInbound)
			{
				F->AcceptInvite(0, *Fr->GetUserId(), TEXT("default"));
				UE_LOG(LogUTSocialTest, Display, TEXT("SOCIALTEST accepted %s"), *Fr->GetDisplayName());
			}
		}
	}

	void Dump(const TArray<FString>& Args)
	{
		IOnlineFriendsPtr F = Friends();
		TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
		FString Line = FString::Printf(TEXT("SOCIALTEST dump %s chat=%d:"), Args.Num() ? *Args[0] : TEXT(""), Social.IsValid() && Social->IsConnected());
		TArray<TSharedRef<FOnlineFriend>> List;
		if (F.IsValid()) { F->GetFriendsList(0, TEXT("default"), List); }
		for (const TSharedRef<FOnlineFriend>& Fr : List)
		{
			FString Status, JoinAddr; Social.IsValid() && Social->GetFriendJoinAddress(Fr->GetUserId()->ToString(), JoinAddr); const bool bOnline = Social.IsValid() && Social->GetFriendStatus(Fr->GetUserId()->ToString(), Status);
			Line += FString::Printf(TEXT(" [%s %s id=%s online=%d status='%s' join='%s' unread=%d]"), *Fr->GetDisplayName(), EInviteStatus::ToString(Fr->GetInviteStatus()), *Fr->GetUserId()->ToString(), bOnline, *Status, *JoinAddr, Social.IsValid() ? Social->GetUnread(Fr->GetUserId()->ToString()) : 0);
		}
		UE_LOG(LogUTSocialTest, Display, TEXT("%s"), *Line);
		if (Social.IsValid())
		{
			for (const TSharedRef<FOnlineFriend>& Fr : List)
			{
				for (const IUTSocial::FChatLine& L : Social->GetHistory(Fr->GetUserId()->ToString()))
				{
					UE_LOG(LogUTSocialTest, Display, TEXT("SOCIALTEST chat with %s: %s %s"), *Fr->GetDisplayName(), L.bFromMe ? TEXT("me>") : TEXT("them>"), *L.Text);
				}
			}
		}
	}

	void Chat(const TArray<FString>& Args)
	{
		TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
		if (!Social.IsValid() || Args.Num() < 2) { return; }
		FString Text;
		for (int32 i = 1; i < Args.Num(); i++) { Text += (i > 1 ? TEXT(" ") : TEXT("")) + Args[i]; }
		FString Err;
		const bool bOk = Social->SendChat(Args[0], Text, Err);
		UE_LOG(LogUTSocialTest, Display, TEXT("SOCIALTEST chat sent=%d err='%s'"), bOk, *Err);
	}

	void Join(const TArray<FString>& Args)
	{
		TSharedPtr<IUTSocial, ESPMode::ThreadSafe> Social = IUTSocial::Get();
		FString Address;
		ULocalPlayer* LP = GEngine ? GEngine->GetFirstGamePlayer(GWorld) : nullptr;
		const bool bHave = Social.IsValid() && Args.Num() && Social->GetFriendJoinAddress(Args[0], Address);
		UE_LOG(LogUTSocialTest, Display, TEXT("SOCIALTEST join address known=%d %s"), bHave, *Address);
		if (bHave && LP && LP->PlayerController) { LP->PlayerController->ClientTravel(Address, TRAVEL_Absolute); }
	}

	FAutoConsoleCommand CmdJoin(TEXT("ut.SocialTestJoin"), TEXT("<account id>: join the server a friend announced"), FConsoleCommandWithArgsDelegate::CreateStatic(&Join));
	FAutoConsoleCommand CmdAdd(TEXT("ut.SocialTestAdd"), TEXT("<account id>: send a friend request"), FConsoleCommandWithArgsDelegate::CreateStatic(&Add));
	FAutoConsoleCommand CmdAccept(TEXT("ut.SocialTestAcceptAll"), TEXT("accept every incoming friend request"), FConsoleCommandWithArgsDelegate::CreateStatic(&AcceptAll));
	FAutoConsoleCommand CmdDump(TEXT("ut.SocialTestDump"), TEXT("<label>: log friends, presence and chat"), FConsoleCommandWithArgsDelegate::CreateStatic(&Dump));
	FAutoConsoleCommand CmdChat(TEXT("ut.SocialTestChat"), TEXT("<account id> <text>: private message to a friend"), FConsoleCommandWithArgsDelegate::CreateStatic(&Chat));
}

#endif
