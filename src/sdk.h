// Valve's Half-Life SDK headers, in the order they need. Get them with tools/get-sdk.ps1.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

typedef unsigned char byte;
typedef float vec_t;
typedef float vec3_t[3];

#include "const.h"
#include "wrect.h"
#include "cvardef.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
typedef int (*pfnUserMsgHook)(const char *name, int size, void *buffer);
#include "cdll_int.h"
#include "APIProxy.h"
#include "r_studioint.h"
#include "com_model.h"
