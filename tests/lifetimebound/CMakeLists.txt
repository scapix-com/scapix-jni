# Dangling diagnostics (SCAPIX_JNI_LIFETIMEBOUND, SCAPIX_JNI_GSL_OWNER):
# lifetimebound.cpp is compiled, not run, as a dependency of scapix_jni_tests.
# The build fails when a diagnostic expected in a comment is missed, or one not expected is reported.
#
# Clang: -verify checks the warnings (not notes: some are in library headers).
# MSVC: SCAPIX_JNI_TESTS_ANALYZE compiles with /analyze, check_analyze.cmake checks its log.
# Other compilers: not checked.

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")

    add_library(scapix_jni_lifetimebound OBJECT lifetimebound.cpp)
    target_link_libraries(scapix_jni_lifetimebound PRIVATE scapix::jni)
    target_compile_options(scapix_jni_lifetimebound PRIVATE "SHELL:-Xclang -verify -Xclang -verify-ignore-unexpected=note")

elseif(MSVC AND SCAPIX_JNI_TESTS_ANALYZE)

    # Static library: POST_BUILD is not supported for object libraries by all generators.
    # Only lifetime warnings (lifetimebound.ruleset), not in external headers (scapix-core, JDK, standard library).
    # Option arguments attached: Visual Studio generator takes a separate argument for a source file.

    set(log "${CMAKE_CURRENT_BINARY_DIR}/lifetimebound.sarif")

    add_library(scapix_jni_lifetimebound STATIC lifetimebound.cpp)
    target_link_libraries(scapix_jni_lifetimebound PRIVATE scapix::jni)
    target_compile_options(scapix_jni_lifetimebound PRIVATE
        /analyze
        /analyze:pluginEspXEngine.dll
        /analyze:external-
        "/analyze:ruleset${CMAKE_CURRENT_SOURCE_DIR}/lifetimebound.ruleset"
        /analyze:log:format:sarif
        "/analyze:log${log}"
    )

    add_custom_command(TARGET scapix_jni_lifetimebound POST_BUILD
        COMMAND ${CMAKE_COMMAND} -D "SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/lifetimebound.cpp" -D "LOG=${log}" -P "${CMAKE_CURRENT_SOURCE_DIR}/check_analyze.cmake"
        VERBATIM
    )

endif()

if(TARGET scapix_jni_lifetimebound)
    add_dependencies(scapix_jni_tests scapix_jni_lifetimebound)
endif()
