#include "exceptions_Mgr.hh"
#include <windows.h>
#include "common/logger.hh"
#include <thread>

namespace Rainbomizer {

/*******************************************************/
void
ExceptionHandlerMgr::RunThread ()
{
    std::thread ([] {
        while (true)
        {
            Sleep (1000);
            SetUnhandledExceptionFilter (RunExceptionHandler);
        }
    }).detach ();
}

/*******************************************************/
ExceptionHandlerMgr &
ExceptionHandlerMgr::GetInstance ()
{
    static ExceptionHandlerMgr sm_Instance;
    return sm_Instance;
}

/*******************************************************/
void
ExceptionHandlerMgr::Init ()
{
    SetUnhandledExceptionFilter (RunExceptionHandler);
    //AddVectoredExceptionHandler (1, RunExceptionHandler);
    //RunThread ();
}

/*******************************************************/
ExceptionHandlerMgr::ExceptionHandlerMgr ()
{
    Logger::LogMessage ("Registering ExceptionHandlerMgr");

    atexit (RunExitHandler);
    SetUnhandledExceptionFilter (RunExceptionHandler);
    RunThread ();
    //AddVectoredExceptionHandler (1, RunExceptionHandler);
}

/*******************************************************/
LONG CALLBACK
ExceptionHandlerMgr::RunExceptionHandler (_EXCEPTION_POINTERS *ep)
{
    RunExitHandler ();

    for (const auto &i : GetInstance ().mExceptionHandlers)
        i->OnException (ep);

    return EXCEPTION_CONTINUE_SEARCH;
}

/*******************************************************/
void
ExceptionHandlerMgr::RunExitHandler ()
{
    for (const auto &i : GetInstance ().mExceptionHandlers)
        i->OnExit ();
}

} // namespace Rainbomizer
