#pragma once
#include <windows.h>
#include <intrin.h>
#include <cmath>
#include <cstring>
#include <cstddef>
#ifndef _InterlockedCompareExchange8
#define _InterlockedCompareExchange8(p,x,c) ((char)__sync_val_compare_and_swap((volatile char*)(p),(char)(c),(char)(x)))
#define InterlockedExchange8(p,x) ((char)__atomic_exchange_n((volatile char*)(p),(char)(x),__ATOMIC_SEQ_CST))
#define _InterlockedExchangeAdd8(p,x) ((char)__sync_fetch_and_add((volatile char*)(p),(char)(x)))
#endif
namespace std { using ::sqrtf; }
