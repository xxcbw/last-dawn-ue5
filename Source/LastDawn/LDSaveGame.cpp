#include "LDSaveGame.h"
#include "LDPlayerCharacter.h"
#include "LDSurvivalComponent.h"
#include "LDSettings.h"
#include "Kismet/GameplayStatics.h"

void ULDSaveGame::CaptureFromPlayer(ALDPlayerCharacter* Player)
{
	if (!Player) return;
	PlayerLocation = Player->GetActorLocation();
	PlayerRotation = Player->GetActorRotation();
	Inventory = Player->Inventory;
	if (Player->Survival)
	{
		Health = Player->Survival->Health;
		Food = Player->Survival->Food;
		Water = Player->Survival->Water;
	}
}
void ULDSaveGame::ApplyToPlayer(ALDPlayerCharacter* Player) const
{
	if (!Player) return;
	Player->SetActorLocation(PlayerLocation);
	Player->SetActorRotation(PlayerRotation);
	Player->Inventory = Inventory;
	if (Player->Survival)
	{
		Player->Survival->Health = Health;
		Player->Survival->Food = Food;
		Player->Survival->Water = Water;
	}
}
bool ULDSaveGame::SaveToSlot(ULDSaveGame* Save)
{
	return Save && UGameplayStatics::SaveGameToSlot(Save, LDSettings::SaveSlotName, LDSettings::SaveUserIndex);
}
ULDSaveGame* ULDSaveGame::LoadFromSlot()
{
	if (!UGameplayStatics::DoesSaveGameExist(LDSettings::SaveSlotName, LDSettings::SaveUserIndex)) return nullptr;
	return Cast<ULDSaveGame>(UGameplayStatics::LoadGameFromSlot(LDSettings::SaveSlotName, LDSettings::SaveUserIndex));
}
