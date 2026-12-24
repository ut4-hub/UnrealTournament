// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "OnlineSubsystemUTTypes.h"
#include "NboSerializerOSS.h"

/**
 * Serializes data in network byte order form into a buffer
 */
class FNboSerializeToBufferUT : public FNboSerializeToBufferOSS
{
public:
	/** Default constructor zeros num bytes*/
	FNboSerializeToBufferUT() :
		FNboSerializeToBufferOSS(512)
	{
	}

	/** Constructor specifying the size to use */
	FNboSerializeToBufferUT(uint32 Size) :
		FNboSerializeToBufferOSS(Size)
	{
	}

	/**
	 * Adds UT session info to the buffer
	 */
 	friend inline FNboSerializeToBufferUT& operator<<(FNboSerializeToBufferUT& Ar, const FOnlineSessionInfoUT& SessionInfo)
 	{
		check(SessionInfo.HostAddr.IsValid());
		// Skip SessionType (assigned at creation)
		Ar << *SessionInfo.SessionId;
		((FNboSerializeToBuffer&)Ar) << *SessionInfo.HostAddr;
		return Ar;
 	}

	/**
	 * Adds UT Unique Id to the buffer
	 */
	friend inline FNboSerializeToBufferUT& operator<<(FNboSerializeToBufferUT& Ar, const FUniqueNetIdUT& UniqueId)
	{
		((FNboSerializeToBuffer&)Ar) << UniqueId.UniqueNetIdStr;
		return Ar;
	}
};

/**
 * Class used to write data into packets for sending via system link
 */
class FNboSerializeFromBufferUT : public FNboSerializeFromBufferOSS
{
public:
	/**
	 * Initializes the buffer, size, and zeros the read offset
	 */
	FNboSerializeFromBufferUT(uint8* Packet,int32 Length) :
		FNboSerializeFromBufferOSS(Packet,Length)
	{
	}

	/**
	 * Reads UT session info from the buffer
	 */
 	friend inline FNboSerializeFromBufferUT& operator>>(FNboSerializeFromBufferUT& Ar, FOnlineSessionInfoUT& SessionInfo)
 	{
		check(SessionInfo.HostAddr.IsValid());
		// Skip SessionType (assigned at creation)
		SessionInfo.SessionId = FUniqueNetIdUT::Create();
		Ar >> const_cast<FUniqueNetIdUT&>(*SessionInfo.SessionId);
		Ar >> *SessionInfo.HostAddr;
		return Ar;
 	}

	/**
	 * Reads UT Unique Id from the buffer
	 */
	friend inline FNboSerializeFromBufferUT& operator>>(FNboSerializeFromBufferUT& Ar, FUniqueNetIdUT& UniqueId)
	{
		Ar >> UniqueId.UniqueNetIdStr;
		return Ar;
	}
};
