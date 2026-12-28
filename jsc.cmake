# SPDX-License-Identifier: LGPL-2.1-or-later
# libjsc.so. ORION_JSC is the folder with the libraries of WebKit.
# JavaScriptCore is LGPL, so it is a library of its own that can be replaced: its C interface and nothing else.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/jsc.map" "{ global: JS[A-Z]*; kJSClassDefinition*; _ZN3WTF7RunLoop5cycleEj; local: *; };\n")
set(ORION_ENDS -Wl,--wrap=setlocale -Wl,--wrap=_Z16WTFCrashWithInfoiPKcS0_)
foreach(VALUES m mm mmm mmmm mmmmm mmmmmm mmmmmmm)
    list(APPEND ORION_ENDS -Wl,--wrap=_Z20WTFCrashWithInfoImpliPKcS0_${VALUES})
endforeach()
add_library(jsc SHARED "${CMAKE_CURRENT_LIST_DIR}/JscHost.cpp")
set_target_properties(jsc PROPERTIES CXX_STANDARD 20)
target_compile_options(jsc PRIVATE -O2 --target=aarch64-none-linux-android28)
target_link_options(jsc PRIVATE --target=aarch64-none-linux-android28 -Wl,--gc-sections ${ORION_ENDS} -Wl,--undefined-glob=JS[A-Z]* -Wl,--undefined-glob=kJSClassDefinition* -Wl,-u,_ZN3WTF7RunLoop5cycleEj "-Wl,--version-script=${CMAKE_CURRENT_BINARY_DIR}/jsc.map" -Wl,-z,max-page-size=16384)
target_link_libraries(jsc PRIVATE "${ORION_JSC}/libJavaScriptCore.a" "${ORION_JSC}/libWTF.a" "${ORION_JSC}/libbmalloc.a" "${ORION_JSC}/libicui18n.a" "${ORION_JSC}/libicuuc.a" "${ORION_JSC}/libicudata.a" android log dl m)
