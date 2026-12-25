// Test runs only: how long the graphics card works on each step of a picture. The averages go to the log.
#pragma once
#include <d3d11.h>

void startGpuTimes(ID3D11Device *device);
void stopGpuTimes();
void beginGpuTimes(ID3D11DeviceContext *context);
// The step that ends here. `step` is a literal.
void gpuStep(ID3D11DeviceContext *context, const char *step);
void endGpuTimes(ID3D11DeviceContext *context);
