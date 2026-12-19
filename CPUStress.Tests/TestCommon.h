// TestCommon.h : what the production headers expect from the app's pch.h, minus _HAS_EXCEPTIONS 0
// (Catch2 needs exceptions; the production .cpp files are compiled without them, as in the app).

#pragma once

#define WINVER		0x0601
#define _WIN32_WINNT _WIN32_WINNT_WIN10
#define _WIN32_IE	0x0700

#include <atlbase.h>
#include <atlapp.h>

extern CAppModule _Module;

#include <atlwin.h>
#include <atlstr.h>
#include <atltypes.h>
#include <atltime.h>
#include <vector>
#include <memory>
#include <wil\resource.h>
#include <catch2/catch_test_macros.hpp>
