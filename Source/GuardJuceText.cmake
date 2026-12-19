# JUCE 8.0.4 lowLevelShape() can return an empty vector if a font cannot
# be resolved. The trailing-whitespace loop decrements cend() unconditionally.
# Patch only FetchContent's private download, never a system installation.
set(file "${juce_dir}/modules/juce_graphics/fonts/juce_SimpleShapedText.cpp")
file(READ "${file}" source)
set(before "if (options.getTrailingWhitespacesShouldFit())")
set(after "if (glyphs.empty() || options.getTrailingWhitespacesShouldFit())")
string(FIND "${source}" "${after}" patched)
if(patched EQUAL -1)
    string(FIND "${source}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Unexpected JUCE text layout source, review the 8.0.4 glyph guard")
    endif()
    string(REPLACE "${before}" "${after}" source "${source}")
    file(WRITE "${file}" "${source}")
endif()
