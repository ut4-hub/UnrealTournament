// UT4 UE5.9 port: unit checks for the presence join address (what friends may be sent and what is accepted back).
#include "UnrealTournament.h"
#include "Misc/AutomationTest.h"
#include "UTSocialApi.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUTPresenceJoinAddressTest, "UT.Social.Presence.JoinAddress", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)
bool FUTPresenceJoinAddressTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("plain"), IUTSocial::MakeJoinAddress(TEXT("play.example.org"), 7777), FString(TEXT("play.example.org:7777")));
	TestEqual(TEXT("ip"), IUTSocial::MakeJoinAddress(TEXT("10.1.2.3"), 17247), FString(TEXT("10.1.2.3:17247")));
	TestTrue(TEXT("empty host"), IUTSocial::MakeJoinAddress(TEXT(""), 7777).IsEmpty());
	TestTrue(TEXT("port 0"), IUTSocial::MakeJoinAddress(TEXT("a.b"), 0).IsEmpty());
	TestTrue(TEXT("port too high"), IUTSocial::MakeJoinAddress(TEXT("a.b"), 70000).IsEmpty());
	TestTrue(TEXT("travel option injected"), IUTSocial::MakeJoinAddress(TEXT("a.b?Name=x"), 7777).IsEmpty());
	TestTrue(TEXT("space"), IUTSocial::MakeJoinAddress(TEXT("a b"), 7777).IsEmpty());
	TestTrue(TEXT("control char"), IUTSocial::MakeJoinAddress(TEXT("a\x1f.b"), 7777).IsEmpty());

	// wire round trip: status text, unit separator, address
	const FString Wire = IUTSocial::JoinStatusAndAddress(TEXT("In Match"), TEXT("a.b:7777"));
	FString Status, Address;
	IUTSocial::SplitStatusAndAddress(Wire, Status, Address);
	TestEqual(TEXT("status"), Status, FString(TEXT("In Match")));
	TestEqual(TEXT("address"), Address, FString(TEXT("a.b:7777")));
	// cleared when leaving: no address on the wire
	TestEqual(TEXT("no address, no separator"), IUTSocial::JoinStatusAndAddress(TEXT("In Menus"), FString()), FString(TEXT("In Menus")));
	IUTSocial::SplitStatusAndAddress(TEXT("In Menus"), Status, Address);
	TestTrue(TEXT("no address parsed"), Address.IsEmpty() && Status == TEXT("In Menus"));
	// an old client sends no separator; an overlong address is cut
	IUTSocial::SplitStatusAndAddress(FString(TEXT("x\x1f")) + FString::ChrN(200, 'a'), Status, Address);
	TestTrue(TEXT("cut"), Address.Len() <= 80);
	return true;
}

#endif
