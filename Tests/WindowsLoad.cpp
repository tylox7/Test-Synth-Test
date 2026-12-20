// Minimal native VST3 host. No JUCE or synth code is linked into this process.
#define NOMINMAX
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <initializer_list>
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

#define REQUIRE(expr) do { if (! (expr)) { \
    std::fprintf (stderr, "Line %d failed: %s (last Win32 error %lu)\n", \
                  __LINE__, #expr, GetLastError()); return 1; } } while (false)

// User32 may suppress exceptions escaping a window procedure on Win64.
// Make an access violation inside our DLL fail this isolated test process.
static HMODULE testedModule = nullptr;
static LONG CALLBACK checkPaint (EXCEPTION_POINTERS* event)
{
    const auto* record = event->ExceptionRecord;
    MEMORY_BASIC_INFORMATION mapping {};
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION
        && VirtualQuery (record->ExceptionAddress, &mapping, sizeof (mapping)) != 0
        && mapping.AllocationBase == testedModule)
        ExitProcess (11);
    return EXCEPTION_CONTINUE_SEARCH;
}

int wmain (int argc, wchar_t* argv[])
{
    REQUIRE (argc == 2);
    REQUIRE (SUCCEEDED (OleInitialize (nullptr)));
    auto module = LoadLibraryW (argv[1]);
    REQUIRE (module != nullptr);
    testedModule = module;
    auto* handler = AddVectoredExceptionHandler (1, checkPaint);
    REQUIRE (handler != nullptr);
    auto init = reinterpret_cast<bool (*)()> (GetProcAddress (module, "InitDll"));
    auto finish = reinterpret_cast<bool (*)()> (GetProcAddress (module, "ExitDll"));
    auto getFactory = reinterpret_cast<IPluginFactory* (PLUGIN_API*)()> (GetProcAddress (module, "GetPluginFactory"));
    REQUIRE (init && finish && getFactory && init());
    auto* factory = getFactory();
    PClassInfo info {};
    REQUIRE (factory && factory->getClassInfo (0, &info) == kResultOk);

    IComponent* component = nullptr;
    REQUIRE (factory->createInstance (info.cid, IComponent_iid, (void**) &component) == kResultOk);
    REQUIRE (component->initialize (nullptr) == kResultOk);
    TUID cid {};
    REQUIRE (component->getControllerClassId (cid) == kResultOk);
    IEditController* controller = nullptr;
    REQUIRE (factory->createInstance (cid, IEditController_iid, (void**) &controller) == kResultOk);
    REQUIRE (controller->initialize (nullptr) == kResultOk);
    IConnectionPoint *a = nullptr, *b = nullptr;
    REQUIRE (component->queryInterface (IConnectionPoint_iid, (void**) &a) == kResultOk);
    REQUIRE (controller->queryInterface (IConnectionPoint_iid, (void**) &b) == kResultOk);
    REQUIRE (a->connect (b) == kResultOk && b->connect (a) == kResultOk);
    REQUIRE (controller->getParameterCount() >= 130);
    // JUCE 8 maps the stable string IDs to 31-bit VST3 IDs.
    for (const char* id : { "microphonics", "ironHysteresis" })
    {
        ParamID key = 0;
        for (const char* c = id; *c; ++c) key = 31 * key + *c;
        bool found = false;
        for (int32 i = 0; i < controller->getParameterCount(); ++i)
        {
            ParameterInfo parameter {};
            REQUIRE (controller->getParameterInfo (i, parameter) == kResultOk);
            if (parameter.id != (key & 0x7fffffffu)) continue;
            REQUIRE (parameter.flags & ParameterInfo::kCanAutomate);
            REQUIRE (parameter.stepCount == 0);
            const double expected = *id == 'm' ? .40 : .45;
            REQUIRE (std::abs (parameter.defaultNormalizedValue - expected) < .0001);
            found = true;
            break;
        }
        REQUIRE (found);
    }

    IAudioProcessor* audio = nullptr;
    REQUIRE (component->queryInterface (IAudioProcessor_iid, (void**) &audio) == kResultOk);
    ProcessSetup setup { kRealtime, kSample32, 512, 44100.0 };
    REQUIRE (audio->setupProcessing (setup) == kResultOk);
    REQUIRE (component->setActive (true) == kResultOk);
    REQUIRE (audio->setProcessing (true) == kResultOk);
    for (int pass = 0; pass < 2; ++pass)
    {
        auto* view = controller->createView (ViewType::kEditor);
        ViewRect size {};
        REQUIRE (view && view->getSize (&size) == kResultOk);
        REQUIRE (size.getWidth() > 0 && size.getHeight() > 0);
        HWND window = CreateWindowExW (0, L"STATIC", L"MotorSynthClone test host",
                                       WS_OVERLAPPEDWINDOW, 0, 0, size.getWidth(), size.getHeight(),
                                       nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
        REQUIRE (window != nullptr);
        REQUIRE (view->attached (window, kPlatformTypeHWND) == kResultOk);
        REQUIRE (GetWindow (window, GW_CHILD) != nullptr);
        ShowWindow (window, SW_SHOWNOACTIVATE);
        REQUIRE (view->onSize (&size) == kResultOk);
        RedrawWindow (window, nullptr, nullptr, RDW_UPDATENOW | RDW_INVALIDATE | RDW_ALLCHILDREN);
        const auto end = GetTickCount64() + 250;
        while (GetTickCount64() < end)
        {
            MSG msg {};
            if (PeekMessageW (&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage (&msg);
                DispatchMessageW (&msg);
            }
            else Sleep (1);
        }
        REQUIRE (view->removed() == kResultOk);
        view->release();
        REQUIRE (DestroyWindow (window));
    }
    audio->setProcessing (false);
    component->setActive (false);
    audio->release();
    a->disconnect (b);
    b->disconnect (a);
    a->release();
    b->release();
    controller->terminate();
    controller->release();
    component->terminate();
    component->release();
    factory->release();
    finish();
    REQUIRE (FreeLibrary (module));
    RemoveVectoredExceptionHandler (handler);
    OleUninitialize();
    return 0;
}
