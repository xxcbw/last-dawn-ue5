#include "Systems/LDSystemSerializable.h"

// 默认空实现：具体组件在状态变化时直接调用
// ULDSaveSubsystem::MarkDirty(GetWorld()) 标脏（见 LDSaveSubsystem.h），
// 接口留此钩子供需要自定义脏标记策略的系统覆写。
void ILDSystemSerializable::MarkSaveDirty()
{
}
