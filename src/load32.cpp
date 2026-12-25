// rsscaled-load32 <process id> <thread id> <library>: only a 32-bit program knows where LoadLibraryW is in another one.
#include "handle.h"
#include "load.h"

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4)
        return ERROR_INVALID_PARAMETER;
    const Handle process = own(OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_WRITE, FALSE, wcstoul(argv[1], nullptr, 10)));
    const Handle thread = own(OpenThread(THREAD_SET_CONTEXT, FALSE, wcstoul(argv[2], nullptr, 10)));
    if (!process || !thread)
        return static_cast<int>(GetLastError());
    return static_cast<int>(queueLibrary(process.get(), thread.get(), argv[3]));
}
