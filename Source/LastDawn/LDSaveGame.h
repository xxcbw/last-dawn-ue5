#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "LDSaveGame.generated.h"

class ALDPlayerCharacter;

// 存档：玩家位置/生存数值/背包/天数。槽位与网页版、公众 v58 完全隔离。
UCLASS()
class LASTDAWN_API ULDSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() FVector PlayerLocation = FVector::ZeroVector;
	UPROPERTY() FRotator PlayerRotation = FRotator::ZeroRotator;
	UPROPERTY() float Health = 100.f;
	UPROPERTY() float Food = 100.f;
	UPROPERTY() float Water = 100.f;
	UPROPERTY() int32 DayCount = 1;
	UPROPERTY() float TimeOfDay = 9.5f;
	UPROPERTY() TMap<FName, int32> Inventory;

	void CaptureFromPlayer(ALDPlayerCharacter* Player);
	void ApplyToPlayer(ALDPlayerCharacter* Player) const;
	static bool SaveToSlot(ULDSaveGame* Save);
	static ULDSaveGame* LoadFromSlot();
};
