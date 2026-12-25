// A minimal DirectDraw for slash4.dll. Its surfaces are plain memory, showing them is up to the presenter.
#pragma once
#include <windows.h>
#define DIRECTDRAW_VERSION 0x0700
#include <ddraw.h>

// One entry per copy of the renderer, see layers.h
using CreateFn = HRESULT(WINAPI *)(GUID *, IDirectDraw **, IUnknown *);
CreateFn shimDirectDrawCreate(int instance);
HRESULT WINAPI shimDirectDrawEnumerateA(LPDDENUMCALLBACKA callback, void *context);
