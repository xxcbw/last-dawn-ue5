#pragma once
#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "LDSystemSerializable.generated.h"

class ULDSaveGameEx;

// ============================================================================
// 系统序列化接口：每个玩法组件实现它，存档子系统统一收集/分发，
// 新增系统时不用改存档代码。实现方只读写 Save 里属于自己的那块结构。
// ============================================================================
UINTERFACE(MinimalAPI, Blueprintable)
class ULDSystemSerializable : public UInterface
{
	GENERATED_BODY()
};

class LASTDAWN_API ILDSystemSerializable
{
	GENERATED_BODY()
public:
	virtual void ExportToSave(ULDSaveGameEx* Save) const = 0;
	virtual void ImportFromSave(const ULDSaveGameEx* Save) = 0;
	// 状态变化时调用（组件内部触发），存档子系统据此标脏、合并异步写。
	virtual void MarkSaveDirty();
};
