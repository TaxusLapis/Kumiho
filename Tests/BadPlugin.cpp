// Absichtlich kaputtes „VST3“ für die Tests: stürzt beim Öffnen ab (TEST_Crash) oder antwortet nie (TEST_Hang).
#include <windows.h>

extern "C" __declspec (dllexport) void* GetPluginFactory()
{
   #if TEST_Crash
    RaiseException (EXCEPTION_ACCESS_VIOLATION, EXCEPTION_NONCONTINUABLE, 0, nullptr);
   #else
    Sleep (INFINITE);
   #endif
    return nullptr;
}
