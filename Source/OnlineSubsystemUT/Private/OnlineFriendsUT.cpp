// UT4 UE5.9 port: IOnlineFriends against the UT master server's friends API.
#include "OnlineFriendsUT.h"
#include "OnlineUserUT.h"
#include "OnlineSubsystemUT.h"
#include "OnlineIdentityUT.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Containers/Ticker.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace
{
	const float PollSeconds = 20.f;

	FString MyId(FOnlineSubsystemUT* Subsystem)
	{
		FUniqueNetIdPtr Id = Subsystem->GetIdentityInterface()->GetUniquePlayerId(0);
		return Id.IsValid() ? Id->ToString() : FString();
	}

	/** Account ids are 32 hex characters; refuse anything else before it goes into a URL path. */
	bool IsPlainId(const FString& Id)
	{
		if (Id.IsEmpty() || Id.Len() > 64) { return false; }
		for (TCHAR C : Id) { if (!FChar::IsAlnum(C)) { return false; } }
		return true;
	}
}

FOnlineFriendsUT::FOnlineFriendsUT(FOnlineSubsystemUT* InSubsystem, TSharedRef<FOnlineUserUT, ESPMode::ThreadSafe> InUsers)
	: Subsystem(InSubsystem), Users(InUsers)
{
}

FOnlineFriendsUT::~FOnlineFriendsUT()
{
	StopPolling();
}

void FOnlineFriendsUT::StartPolling()
{
	if (PollHandle.IsValid()) { return; }
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	PollHandle = FTSTicker::GetCoreTicker().AddTicker(TEXT("UTFriendsPoll"), PollSeconds, [Weak](float)
	{
		if (TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin())
		{
			Self->ReadFriendsList(0, TEXT("default"));
			return true;
		}
		return false;
	});
}

void FOnlineFriendsUT::StopPolling()
{
	if (PollHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(PollHandle);
		PollHandle.Reset();
	}
}

void FOnlineFriendsUT::Changed()
{
	TriggerOnFriendsChangeDelegates(0);
}

void FOnlineFriendsUT::Call(const TCHAR* Verb, const FString& Path, TFunction<void(bool, const FString&)> Done)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Req = FHttpModule::Get().CreateRequest();
	Req->SetURL(Subsystem->GetServiceBaseUrl(TEXT("friends")) + Path);
	Req->SetVerb(Verb);
	Req->SetTimeout(15.f);
	Req->SetHeader(TEXT("Authorization"), TEXT("bearer ") + Subsystem->GetIdentityInterface()->GetAuthToken(0));
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	Req->OnProcessRequestComplete().BindLambda([Weak, Done](FHttpRequestPtr, FHttpResponsePtr Resp, bool bConnected)
	{
		if (!Weak.IsValid()) { return; }
		const bool bOk = bConnected && Resp.IsValid() && Resp->GetResponseCode() >= 200 && Resp->GetResponseCode() < 300;
		Done(bOk, bOk ? Resp->GetContentAsString() : FString());
	});
	Req->ProcessRequest();
}

bool FOnlineFriendsUT::ReadFriendsList(int32 LocalUserNum, const FString& ListName, const FOnReadFriendsListComplete& Delegate)
{
	const FString Me = MyId(Subsystem);
	if (LocalUserNum != 0 || !IsPlainId(Me))
	{
		Delegate.ExecuteIfBound(LocalUserNum, false, ListName, TEXT("not logged in"));
		return false;
	}
	if (bReadInFlight) // a read is already running; its result serves this caller too
	{
		Delegate.ExecuteIfBound(LocalUserNum, true, ListName, FString());
		return true;
	}
	bReadInFlight = true;
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	Call(TEXT("GET"), FString::Printf(TEXT("/friends/api/public/friends/%s?includePending=true"), *Me),
		[Weak, ListName, Delegate](bool bOk, const FString& Body)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		if (!bOk)
		{
			Self->bReadInFlight = false;
			Delegate.ExecuteIfBound(0, false, ListName, TEXT("master server request failed"));
			return;
		}
		struct FRow { FString Id; EInviteStatus::Type Status; };
		TArray<FRow> Rows;
		TArray<TSharedPtr<FJsonValue>> Arr;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (FJsonSerializer::Deserialize(Reader, Arr))
		{
			for (const TSharedPtr<FJsonValue>& V : Arr)
			{
				const TSharedPtr<FJsonObject>* Obj = nullptr;
				FString Id, Status, Direction;
				if (V->TryGetObject(Obj) && (*Obj)->TryGetStringField(TEXT("accountId"), Id) && IsPlainId(Id))
				{
					(*Obj)->TryGetStringField(TEXT("status"), Status);
					(*Obj)->TryGetStringField(TEXT("direction"), Direction);
					EInviteStatus::Type S = EInviteStatus::Unknown;
					if (Status == TEXT("ACCEPTED")) { S = EInviteStatus::Accepted; }
					else if (Status == TEXT("PENDING")) { S = (Direction == TEXT("INBOUND")) ? EInviteStatus::PendingInbound : EInviteStatus::PendingOutbound; }
					if (S != EInviteStatus::Unknown) { Rows.Add({ Id, S }); }
				}
			}
		}
		TArray<FString> Ids;
		for (const FRow& R : Rows) { Ids.Add(R.Id); }
		Self->Users->EnsureNames(0, Ids, [Weak, Rows, ListName, Delegate](bool)
		{
			TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self2 = Weak.Pin();
			if (!Self2.IsValid()) { return; }
			TArray<TSharedRef<FOnlineFriendUT>> NewList;
			for (const FRow& R : Rows)
			{
				FUniqueNetIdRef Id = FUniqueNetIdUT::Create(R.Id);
				FString Name = Self2->Users->GetCachedName(*Id);
				if (Name.IsEmpty()) { Name = R.Id.Left(8); }
				NewList.Add(MakeShared<FOnlineFriendUT>(Id, Name, R.Status));
			}
			bool bDiffers = NewList.Num() != Self2->Friends.Num();
			for (int32 i = 0; !bDiffers && i < NewList.Num(); ++i)
			{
				bDiffers = NewList[i]->Id->ToString() != Self2->Friends[i]->Id->ToString() || NewList[i]->Status != Self2->Friends[i]->Status;
			}
			Self2->Friends = MoveTemp(NewList);
			Self2->bReadInFlight = false;
			Delegate.ExecuteIfBound(0, true, ListName, FString());
			if (bDiffers) { Self2->Changed(); }
		});
	});
	return true;
}

bool FOnlineFriendsUT::DeleteFriendsList(int32 LocalUserNum, const FString& ListName, const FOnDeleteFriendsListComplete& Delegate)
{
	Delegate.ExecuteIfBound(LocalUserNum, false, ListName, TEXT("not supported"));
	return false;
}

bool FOnlineFriendsUT::SendInvite(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FOnSendInviteComplete& Delegate)
{
	const FString Me = MyId(Subsystem), Other = FriendId.ToString();
	if (LocalUserNum != 0 || !IsPlainId(Me) || !IsPlainId(Other) || Me == Other)
	{
		Delegate.ExecuteIfBound(LocalUserNum, false, FriendId, ListName, TEXT("invalid request"));
		return false;
	}
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef OtherRef = FriendId.AsShared();
	Call(TEXT("POST"), FString::Printf(TEXT("/friends/api/public/friends/%s/%s"), *Me, *Other), [Weak, OtherRef, ListName, Delegate](bool bOk, const FString&)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		Delegate.ExecuteIfBound(0, bOk, *OtherRef, ListName, bOk ? FString() : TEXT("master server request failed"));
		if (bOk) { Self->TriggerOnOutgoingInviteSentDelegates(0); Self->ReadFriendsList(0, TEXT("default")); }
	});
	return true;
}

bool FOnlineFriendsUT::AcceptInvite(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FOnAcceptInviteComplete& Delegate)
{
	// The master accepts by the same call as inviting: a pending inbound request is accepted.
	const FString Me = MyId(Subsystem), Other = FriendId.ToString();
	if (LocalUserNum != 0 || !IsPlainId(Me) || !IsPlainId(Other))
	{
		Delegate.ExecuteIfBound(LocalUserNum, false, FriendId, ListName, TEXT("invalid request"));
		return false;
	}
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef OtherRef = FriendId.AsShared();
	Call(TEXT("POST"), FString::Printf(TEXT("/friends/api/public/friends/%s/%s"), *Me, *Other), [Weak, OtherRef, ListName, Delegate](bool bOk, const FString&)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		Delegate.ExecuteIfBound(0, bOk, *OtherRef, ListName, bOk ? FString() : TEXT("master server request failed"));
		if (bOk) { Self->ReadFriendsList(0, TEXT("default")); }
	});
	return true;
}

bool FOnlineFriendsUT::RejectInvite(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName)
{
	return DeleteFriend(LocalUserNum, FriendId, ListName);
}

void FOnlineFriendsUT::SetFriendAlias(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FString& Alias, const FOnSetFriendAliasComplete& Delegate)
{
	Delegate.ExecuteIfBound(LocalUserNum, FriendId, ListName, FOnlineError(false));
}

void FOnlineFriendsUT::DeleteFriendAlias(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName, const FOnDeleteFriendAliasComplete& Delegate)
{
	Delegate.ExecuteIfBound(LocalUserNum, FriendId, ListName, FOnlineError(false));
}

bool FOnlineFriendsUT::DeleteFriend(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName)
{
	const FString Me = MyId(Subsystem), Other = FriendId.ToString();
	if (LocalUserNum != 0 || !IsPlainId(Me) || !IsPlainId(Other)) { return false; }
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef OtherRef = FriendId.AsShared();
	Call(TEXT("DELETE"), FString::Printf(TEXT("/friends/api/public/friends/%s/%s"), *Me, *Other), [Weak, OtherRef, ListName](bool bOk, const FString&)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		Self->TriggerOnDeleteFriendCompleteDelegates(0, bOk, *OtherRef, ListName, bOk ? FString() : TEXT("master server request failed"));
		if (bOk) { Self->TriggerOnFriendRemovedDelegates(*FUniqueNetIdUT::Create(MyId(Self->Subsystem)), *OtherRef); Self->ReadFriendsList(0, TEXT("default")); }
	});
	return true;
}

bool FOnlineFriendsUT::GetFriendsList(int32 LocalUserNum, const FString& ListName, TArray<TSharedRef<FOnlineFriend>>& OutFriends)
{
	if (LocalUserNum != 0) { return false; }
	for (const TSharedRef<FOnlineFriendUT>& F : Friends) { OutFriends.Add(F); }
	return true;
}

TSharedPtr<FOnlineFriend> FOnlineFriendsUT::GetFriend(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName)
{
	for (const TSharedRef<FOnlineFriendUT>& F : Friends)
	{
		if (*F->Id == FriendId) { return F; }
	}
	return nullptr;
}

bool FOnlineFriendsUT::IsFriend(int32 LocalUserNum, const FUniqueNetId& FriendId, const FString& ListName)
{
	for (const TSharedRef<FOnlineFriendUT>& F : Friends)
	{
		if (F->Status == EInviteStatus::Accepted && *F->Id == FriendId) { return true; }
	}
	return false;
}

bool FOnlineFriendsUT::BlockPlayer(int32 LocalUserNum, const FUniqueNetId& PlayerId)
{
	const FString Me = MyId(Subsystem), Other = PlayerId.ToString();
	if (LocalUserNum != 0 || !IsPlainId(Me) || !IsPlainId(Other) || Me == Other) { return false; }
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef OtherRef = PlayerId.AsShared();
	Call(TEXT("POST"), FString::Printf(TEXT("/friends/api/public/blocklist/%s/%s"), *Me, *Other), [Weak, OtherRef](bool bOk, const FString&)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		Self->TriggerOnBlockedPlayerCompleteDelegates(0, bOk, *OtherRef, TEXT("default"), bOk ? FString() : TEXT("master server request failed"));
		if (bOk) { Self->ReadBlocked([](bool) {}); Self->ReadFriendsList(0, TEXT("default")); }
	});
	return true;
}

bool FOnlineFriendsUT::UnblockPlayer(int32 LocalUserNum, const FUniqueNetId& PlayerId)
{
	const FString Me = MyId(Subsystem), Other = PlayerId.ToString();
	if (LocalUserNum != 0 || !IsPlainId(Me) || !IsPlainId(Other)) { return false; }
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef OtherRef = PlayerId.AsShared();
	Call(TEXT("DELETE"), FString::Printf(TEXT("/friends/api/public/blocklist/%s/%s"), *Me, *Other), [Weak, OtherRef](bool bOk, const FString&)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		Self->TriggerOnUnblockedPlayerCompleteDelegates(0, bOk, *OtherRef, TEXT("default"), bOk ? FString() : TEXT("master server request failed"));
		if (bOk) { Self->ReadBlocked([](bool) {}); }
	});
	return true;
}

void FOnlineFriendsUT::ReadBlocked(TFunction<void(bool)> Done)
{
	const FString Me = MyId(Subsystem);
	if (!IsPlainId(Me)) { Done(false); return; }
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	Call(TEXT("GET"), FString::Printf(TEXT("/friends/api/public/blocklist/%s"), *Me), [Weak, Done](bool bOk, const FString& Body)
	{
		TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin();
		if (!Self.IsValid()) { return; }
		TArray<FString> Ids;
		TSharedPtr<FJsonObject> Root;
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		// The master answers {"blockedUsers":["<id>", ...]}.
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (bOk && FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid() && Root->TryGetArrayField(TEXT("blockedUsers"), Arr))
		{
			for (const TSharedPtr<FJsonValue>& V : *Arr)
			{
				FString Id;
				if (V->TryGetString(Id) && IsPlainId(Id)) { Ids.Add(Id); }
			}
		}
		else { bOk = false; }
		if (!bOk) { Done(false); return; }
		Self->Users->EnsureNames(0, Ids, [Weak, Ids, Done](bool)
		{
			TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> S = Weak.Pin();
			if (!S.IsValid()) { return; }
			S->Blocked.Reset();
			for (const FString& Id : Ids)
			{
				FUniqueNetIdRef Ref = FUniqueNetIdUT::Create(Id);
				S->Blocked.Add(MakeShared<FOnlineBlockedPlayerUT>(Ref, S->Users->GetCachedName(*Ref)));
			}
			Done(true);
		});
	});
}

bool FOnlineFriendsUT::QueryBlockedPlayers(const FUniqueNetId& UserId)
{
	TWeakPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Weak = AsShared();
	FUniqueNetIdRef Ref = UserId.AsShared();
	ReadBlocked([Weak, Ref](bool bOk)
	{
		if (TSharedPtr<FOnlineFriendsUT, ESPMode::ThreadSafe> Self = Weak.Pin())
		{
			Self->TriggerOnQueryBlockedPlayersCompleteDelegates(*Ref, bOk, bOk ? FString() : TEXT("master server request failed"));
		}
	});
	return true;
}

bool FOnlineFriendsUT::GetBlockedPlayers(const FUniqueNetId& UserId, TArray<TSharedRef<FOnlineBlockedPlayer>>& OutBlockedPlayers)
{
	for (const TSharedRef<FOnlineBlockedPlayerUT>& B : Blocked) { OutBlockedPlayers.Add(B); }
	return true;
}
