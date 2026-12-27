#include <windows.h>
#include <stdio.h>
int main(){HMODULE r=LoadLibraryW(L"RED4ext.dll");LoadLibraryW(L"user32.dll");int x=((int(*)(const wchar_t*))GetProcAddress(r,"Rehearse"))(L"MouseDrive.dll");printf("result %d\n",x);return x;}
