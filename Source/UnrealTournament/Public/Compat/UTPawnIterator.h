// UE5 port compatibility shim.
#pragma once

#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Engine/PawnIterator.h"

/**
 * UE5 removed UWorld::GetPawnIterator(), and FConstPawnIterator's constructor is
 * private with `friend UWorld` — so the engine's own shim is unreachable from game
 * code. UT4 iterates pawns with the TWeakObjectPtr-ish idiom `It->Get()` in ~36
 * places; this preserves that exactly over TActorIterator rather than rewriting
 * every loop body.
 */
struct FUTPawnIterRef
{
	APawn* P = nullptr;
	APawn* Get() const { return P; }
	operator APawn*() const { return P; }
	bool IsValid() const { return P != nullptr; }
	// Arrow-proxy support: C++ re-applies operator-> to the object returned by
	// FUTConstPawnIterator::operator-> until a raw pointer is produced.
	const FUTPawnIterRef* operator->() const { return this; }
};

class FUTConstPawnIterator
{
public:
	explicit FUTConstPawnIterator(UWorld* InWorld) : It(InWorld) {}

	explicit operator bool() const { return static_cast<bool>(It); }
	// Returns APawn* directly: UT4 does Cast<T>(*It), and Cast<> is a template
	// so it cannot go through FUTPawnIterRef's conversion operator.
	APawn* operator*() const { return *It; }
	// By-value arrow proxy: no heap allocation (this runs in per-tick loops,
	// e.g. UTCharacterMovement.cpp / UTHUD.cpp / UTWeaponStateZooming.cpp).
	FUTPawnIterRef operator->() const { return FUTPawnIterRef{ *It }; }
	FUTConstPawnIterator& operator++() { ++It; return *this; }
	FUTConstPawnIterator operator++(int) { FUTConstPawnIterator Tmp(*this); ++It; return Tmp; }

private:
	TActorIterator<APawn> It;
};
