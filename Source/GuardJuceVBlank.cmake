# In JUCE 8.0.4, the VBlankThread destructor calls stopThread(-1), but
# run() checks its exit state only on a successful DXGI WaitForVBlank.
# Let shutdown finish even when the display driver keeps returning errors.
set(file "${juce_dir}/modules/juce_gui_basics/native/juce_VBlank_windows.cpp")
file(READ "${file}" source)
set(before "for (;;)")
set(after "while (! threadShouldExit())")
string(FIND "${source}" "${after}" patched)
if(patched EQUAL -1)
    string(FIND "${source}" "${before}" first)
    string(FIND "${source}" "${before}" last REVERSE)
    if(first EQUAL -1 OR NOT first EQUAL last)
        message(FATAL_ERROR "Unexpected JUCE Windows source, review the 8.0.4 VBlank guard")
    endif()
    string(REPLACE "${before}" "${after}" source "${source}")
    file(WRITE "${file}" "${source}")
endif()
