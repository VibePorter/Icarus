#pragma once

namespace cdc { class NativeScriptType; }

// Natives of the script types actor and actornpc
void InitActorMethods(cdc::NativeScriptType& type);
void InitActorNpcMethods(cdc::NativeScriptType& type);
void InitActorPlayerMethods(cdc::NativeScriptType& type);
