// LLVM-MinGW uses type-based UUID lookup for COM. Two JUCE 8.0.4 calls
// take the UUID of the smart pointer instead of the underlying interface.
#if defined(__MINGW32__)
#include <windows.h>
#include <dxgi.h>
namespace juce { template <typename T> class ComSmartPtr; }

template<> const GUID& __mingw_uuidof<juce::ComSmartPtr<IDXGISurface>>()
{
    return __uuidof (IDXGISurface);
}

template<> const GUID& __mingw_uuidof<juce::ComSmartPtr<IDXGIDevice>>()
{
    return __uuidof (IDXGIDevice);
}
#endif
