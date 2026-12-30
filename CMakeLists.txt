cmake_minimum_required(VERSION 3.28...4.5)

project(scapix-jni VERSION 2.9.0 LANGUAGES CXX)

option(SCAPIX_JNI_CACHE_CLASS_LOADER "Load classes with cached ClassLoader instead of JNI FindClass()" ON)
option(SCAPIX_JNI_AUTO_ATTACH_THREAD "Automatically attach native threads to JVM" ON)
option(SCAPIX_JNI_BUILD_TESTS "Build scapix-jni tests" ${PROJECT_IS_TOP_LEVEL})
option(SCAPIX_JNI_TESTS_ANALYZE "MSVC: check dangling diagnostics in tests with /analyze" OFF)

find_package(ScapixCore 2.7.1 REQUIRED)

if(ANDROID)

    # SCAPIX_JNI_PLATFORM_CLASSES
    # For Android, this is the path to the android.jar file (highest installed platform).

    file(GLOB platform_dirs "${CMAKE_ANDROID_NDK}/../../platforms/android-*")
    list(SORT platform_dirs COMPARE NATURAL)

    if(platform_dirs)
        list(GET platform_dirs -1 platform_classes)
        cmake_path(APPEND platform_classes "android.jar")
        cmake_path(NORMAL_PATH platform_classes)
    endif()

    set(SCAPIX_JNI_PLATFORM_CLASSES "${platform_classes}" CACHE FILEPATH "Path to Java platform classes")

else()

    # Function scope restores CMAKE_FIND_FRAMEWORK.
    # Imported targets JNI::* remain visible after the function returns.

    function(scapix_jni_find_jni)
        set(CMAKE_FIND_FRAMEWORK LAST)
        find_package(JNI REQUIRED COMPONENTS JVM)
    endfunction()

    scapix_jni_find_jni()

    find_package(Java REQUIRED COMPONENTS Development)
    include(UseJava)

    # SCAPIX_JNI_PLATFORM_CLASSES
    # For JDK, this is the path to the jmods directory.
    # For JDK-8, this is the path to the "lib/ct.sym" file.
    #
    # Use the JDK found by FindJNI (the one whose headers and JVM we build against).
    # Its include directory is always "<jdk>/include", even when it is found via symlinks
    # (e.g. /usr/lib/jvm/default-java), unlike "javac" which is often a symlink or a launcher stub
    # (/usr/bin/javac on Linux and macOS, "Common Files/Oracle/Java/javapath" on Windows).
    # The JDK version is read from "<jdk>/release", which belongs to the same JDK.

    cmake_path(GET JAVA_INCLUDE_PATH PARENT_PATH jdk_home)

    set(jdk_version "")
    if(EXISTS "${jdk_home}/release")
        file(STRINGS "${jdk_home}/release" jdk_version REGEX "^JAVA_VERSION=" LIMIT_COUNT 1)
        string(REGEX REPLACE "^JAVA_VERSION=\"?([^\"]*)\"?$" "\\1" jdk_version "${jdk_version}")
    endif()

    # Major version: 8 for "1.8.0_402", 21 for "21.0.1", empty if unknown.

    set(jdk_major "")
    if(jdk_version MATCHES "^(1\\.)?([0-9]+)")
        set(jdk_major "${CMAKE_MATCH_2}")
    endif()

    if(jdk_version MATCHES "^1\\.")
        set(platform_classes "${jdk_home}/lib/ct.sym")
        set(platform_classes_type FILEPATH)
    else()
        set(platform_classes "${jdk_home}/jmods")
        set(platform_classes_type PATH)
    endif()

    # Replace a cached value that does not exist (e.g. computed by an earlier version of this file),
    # but never override a valid user-provided path.

    if(NOT EXISTS "${SCAPIX_JNI_PLATFORM_CLASSES}")
        set(SCAPIX_JNI_PLATFORM_CLASSES "${platform_classes}" CACHE ${platform_classes_type} "Path to Java platform classes" FORCE)
    endif()

endif()

message(STATUS "SCAPIX_JNI_PLATFORM_CLASSES: ${SCAPIX_JNI_PLATFORM_CLASSES}")

if(NOT EXISTS "${SCAPIX_JNI_PLATFORM_CLASSES}")
    set(hint "")
    if(NOT ANDROID AND SCAPIX_JNI_PLATFORM_CLASSES STREQUAL "${jdk_home}/jmods")
        set(package_version "${jdk_major}")
        if(NOT package_version)
            set(package_version "<version>")
        endif()
        string(CONCAT hint
            "\nThis JDK (${jdk_home}) does not include the jmods directory. "
            "Some Linux distributions package jmods separately (e.g. 'openjdk-${package_version}-jmods'); install it if available. "
            "Some JDK 24+ builds do not ship jmods at all (JEP 493); use a JDK distribution that includes them. "
            "Alternatively, set SCAPIX_JNI_PLATFORM_CLASSES to an existing jmods directory.")
    endif()
    message(WARNING "SCAPIX_JNI_PLATFORM_CLASSES not found at: ${SCAPIX_JNI_PLATFORM_CLASSES}${hint}")
endif()

add_library(scapix_jni)
add_library(scapix::jni ALIAS scapix_jni)

target_include_directories(scapix_jni PUBLIC "source")
target_compile_features(scapix_jni PUBLIC cxx_std_20)
target_link_libraries(scapix_jni PUBLIC scapix::core)
set_property(TARGET scapix_jni PROPERTY POSITION_INDEPENDENT_CODE ON)

foreach(option IN ITEMS SCAPIX_JNI_CACHE_CLASS_LOADER SCAPIX_JNI_AUTO_ATTACH_THREAD)
    message(STATUS "${option}: ${${option}}")

    if(${option})
        target_compile_definitions(scapix_jni PUBLIC ${option})
    endif()
endforeach()

file(GLOB_RECURSE sources CONFIGURE_DEPENDS "source/*")
source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES ${sources})
target_sources(scapix_jni PRIVATE ${sources})

file(GLOB_RECURSE java_sources CONFIGURE_DEPENDS "source/*.java")
set(proguard_rules "${CMAKE_CURRENT_SOURCE_DIR}/source/META-INF/proguard/scapix-jni.pro")

# SCAPIX_JNI_JAVA_SOURCES: Java sources of scapix_jni.jar (absolute paths).
# SCAPIX_JNI_JAVA_SOURCE_DIR: their root directory (package com.scapix is in com/scapix).
# SCAPIX_JNI_PROGUARD_RULES: their R8 and ProGuard keep rules (META-INF/proguard/scapix-jni.pro in scapix_jni.jar).
#
# For a project which compiles them into its own jar, instead of using scapix_jni.jar:
#
#   get_target_property(java_sources scapix::jni SCAPIX_JNI_JAVA_SOURCES)
#   get_target_property(proguard_rules scapix::jni SCAPIX_JNI_PROGUARD_RULES)
#   add_jar(app_jar SOURCES ${app_sources} ${java_sources} RESOURCES NAMESPACE "META-INF/proguard" "${proguard_rules}")

set_target_properties(scapix_jni PROPERTIES
    SCAPIX_JNI_JAVA_SOURCES "${java_sources}"
    SCAPIX_JNI_JAVA_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/source"
    SCAPIX_JNI_PROGUARD_RULES "${proguard_rules}"
)

if(NOT ANDROID)

    target_link_libraries(scapix_jni PUBLIC JNI::JVM)

    # SCAPIX_JNI_JDK_VERSION: major version of the JDK found by FindJNI (8, 21, etc.), empty if unknown. Not set for Android.

    set_property(TARGET scapix_jni PROPERTY SCAPIX_JNI_JDK_VERSION "${jdk_major}")

    # Java 8 class files: loaded by any JVM since Java 8 and by Android, whichever JDK builds them.
    # --release (JDK 9+) also restricts code to Java 8 API. -Xlint:-options: JDK 21+ warns that release 8 is obsolete.
    # block(): flags apply to this jar only.

    block()
        if(Java_VERSION VERSION_GREATER_EQUAL 9)
            list(APPEND CMAKE_JAVA_COMPILE_FLAGS --release 8 -Xlint:-options)
        endif()

        # META-INF/proguard: R8 and ProGuard keep rules, applied automatically when app is shrunk.

        add_jar(scapix_jni_jar
            SOURCES ${java_sources}
            RESOURCES NAMESPACE "META-INF/proguard" "${proguard_rules}"
            OUTPUT_NAME scapix_jni
        )
    endblock()

    add_dependencies(scapix_jni scapix_jni_jar)

    get_target_property(scapix_jni_jar_file scapix_jni_jar JAR_FILE)
    target_compile_definitions(scapix_jni PUBLIC SCAPIX_JNI_JAR_FILE="${scapix_jni_jar_file}")

endif()

if(SCAPIX_JNI_BUILD_TESTS AND NOT ANDROID)
    enable_testing()
    add_subdirectory(tests)
endif()
