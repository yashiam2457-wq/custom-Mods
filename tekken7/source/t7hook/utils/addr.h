#pragma once
#include <cstdint>
typedef int64_t int64;
typedef int8_t int8;
typedef uint8_t uint8;

#define MODULE_NAME L"TekkenGame-Win64-Shipping.exe"


int64 GetEntryPoint();
int64 _addr(int64 addr);
