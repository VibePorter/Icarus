#pragma once

class Instance;

namespace cdc {

class Euler;
class Vector3;
struct Matrix;

// Writes the matrices of an instance in place of its animation, if it returns true. For cinematics, null without them
extern bool (*g_poseInstance)(Instance *instance, Matrix *matrices);

void G2Instance_UpdateAllAnimComponents(float frameTime); // HACK
void G2Instance_BuildAllTransforms(); // guessed name
void G2Instance_BuildTransformsForList(Instance *instance);
bool G2Instance_NeedsBuildTransforms(Instance *instance);
void G2Instance_BuildTransforms(Instance *instance);
void G2Instance_RebuildTransforms(Instance *instance);
void G2Instance_PostRebuildTransforms(Instance *instance);
void G2Instance_SetTransformsToIdentity(Instance *instance);
void G2Instance_Place(Instance *instance, Vector3 const& position, Euler const& rotation); // guessed name

}
