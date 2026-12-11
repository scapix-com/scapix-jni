# scapix-jni: R8 and ProGuard keep rules, embedded in scapix_jni.jar (META-INF/proguard),
# so they apply automatically when an app using scapix_jni.jar is shrunk (Android release build).
#
# C++ uses these classes and members by name (JNI FindClass, GetFieldID, GetMethodID, RegisterNatives),
# so shrinking must not remove or rename them.

-keep class com.scapix.CppException {
    <init>(long);
    long ptr;
    native <methods>;
}

-keep class com.scapix.CppObject {
    long ptr;
    void attach(long);
    native <methods>;
}

-keep class com.scapix.CppFunction {
    long ptr;
    void attach(long);
    native <methods>;
}

# Derived classes (wrappers of C++ classes and functions): allocated from C++ by name (JNI AllocObject),
# with natives registered by name. includedescriptorclasses: classes in native method signatures keep their names.

-keep,includedescriptorclasses class * extends com.scapix.CppObject {
    native <methods>;
}

-keep,includedescriptorclasses class * extends com.scapix.CppFunction {
    native <methods>;
}
