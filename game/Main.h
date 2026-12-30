#pragma once

void SetupBuildDir(const char *prefix);
bool readStartScene(int argc, char **argv, const char *&scene);
int MainG2(const char *startScene = nullptr);
