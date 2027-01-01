#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "Systems/LDItemTypes.h"
#include "Systems/LDSystemSaveData.h"
#include "Systems/LDSystemSerializable.h"
#include "LDCraftingComponent.generated.h"

class ULDInventoryComponent;

// 配方定义（DataTable 行，行名即 RecipeId）。未配表时用内置默认配方。
USTRUCT(BlueprintType)
struct LASTDAWN_API FLDCraftRecipe : public FTableRowBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FText DisplayName;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FLDItemAmount Output;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FLDItemAmount> Costs;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (ClampMin = "0")) float CraftSeconds = 3.f;
	// 所需工作台标记（如 Campfire / Workbench），None = 随身可做。
	// 靠近工作台的 Actor 调 SetNearbyStation 告知本组件，不做距离轮询。
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName RequiredStation = NAME_None;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDCraftQueueChanged);
// 附近工作台集合变化（进出站半径）：制作面板据此刷新行内
// 「需在工作台旁」提示，不轮询距离
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLDNearbyStationsChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCraftFinished, FName, RecipeId, FLDItemAmount, Output);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLDCraftProgress, FName, RecipeId, float, Fraction);

// ============================================================================
// 制作系统：配方 + 材料消耗 + 制作队列。
// - 材料入队即扣（防排队期间把材料花掉导致完成时无料）；
//   取消未开始条目全额返还，进行中条目取消不返还（已投入）。
// - 只在队列非空时 Tick，空闲零开销；进度事件节流到 0.25s 一次发 UI。
// ============================================================================
UCLASS(ClassGroup = (LastDawn), meta = (BlueprintSpawnableComponent))
class LASTDAWN_API ULDCraftingComponent : public UActorComponent, public ILDSystemSerializable
{
	GENERATED_BODY()
public:
	ULDCraftingComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crafting")
	UDataTable* RecipeTable = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Crafting", meta = (ClampMin = "1"))
	int32 MaxQueueLength = 10;

	UPROPERTY(BlueprintAssignable, Category = "Crafting") FOnLDCraftQueueChanged OnQueueChanged;
	UPROPERTY(BlueprintAssignable, Category = "Crafting") FOnLDCraftFinished OnCraftFinished;
	UPROPERTY(BlueprintAssignable, Category = "Crafting") FOnLDCraftProgress OnCraftProgress;
	UPROPERTY(BlueprintAssignable, Category = "Crafting") FOnLDNearbyStationsChanged OnNearbyStationsChanged;

	// 工作台靠近/离开时由触发器调用（事件式，不轮询距离）
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	void SetNearbyStation(FName Station, bool bNearby);
	// 当前是否在某工作台旁（UI 显示站状态/配方门槛用）
	UFUNCTION(BlueprintPure, Category = "Crafting")
	bool IsNearStation(FName Station) const { return NearbyStations.Contains(Station); }

	UFUNCTION(BlueprintPure, Category = "Crafting")
	bool CanCraft(FName RecipeId, FString& OutReason) const;
	// 入队（CraftSeconds==0 的配方立即完成）。成功返回 true。
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	bool EnqueueCraft(FName RecipeId);
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	bool CancelCraft(int32 QueueIndex);
	UFUNCTION(BlueprintPure, Category = "Crafting")
	TArray<FLDCraftQueueEntry> GetQueue() const { return Queue; } // 按值返回，同 GetSlots 说明；队列很小
	UFUNCTION(BlueprintPure, Category = "Crafting")
	TArray<FName> GetAllRecipeIds() const;
	const FLDCraftRecipe* FindRecipe(FName RecipeId) const;
	static const TMap<FName, FLDCraftRecipe>& DefaultRecipes();

	// 存档
	FLDCraftingSaveData ExportState() const;
	void ImportState(const FLDCraftingSaveData& Data);
	virtual void ExportToSave(ULDSaveGameEx* Save) const override;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) override;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	TArray<FLDCraftQueueEntry> Queue;
	TArray<FLDItemAmount> PendingOutput;
	TArray<FName> UnlockedRecipes;
	TSet<FName> NearbyStations;
	float ProgressNotifyAccum = 0.f;

	ULDInventoryComponent* GetInventory() const;
	void CompleteHead();
	void RefreshTickEnabled();
};
