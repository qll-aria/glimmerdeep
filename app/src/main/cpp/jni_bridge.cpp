#include "game.h"
#include "platform_bridge.h"
#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <jni.h>
#include <memory>

#define JLOGE(...) __android_log_print(ANDROID_LOG_ERROR, "GlimmerJNI", __VA_ARGS__)

namespace {
JavaVM* gVm = nullptr;
jclass gBridgeClass = nullptr;
jmethodID gHapticsMethod = nullptr;
jmethodID gHapticPatternMethod = nullptr;
jmethodID gSetTargetFpsMethod = nullptr;
jmethodID gRasterTextMethod = nullptr;
jmethodID gLoadAssetPngMethod = nullptr;
std::unique_ptr<gd::Game> gGame;

JNIEnv* getJniEnv(bool& didAttach) {
    didAttach = false;
    if (!gVm) return nullptr;
    JNIEnv* env = nullptr;
    jint st = gVm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (st == JNI_OK) return env;
    if (st == JNI_EDETACHED) {
        if (gVm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
            didAttach = true;
            return env;
        }
    }
    return nullptr;
}
bool extractRgbaByteArray(JNIEnv* env, jbyteArray jBytes,
                          int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba) {
    if (!jBytes) return false;
    jsize len = env->GetArrayLength(jBytes);
    if (len < 8) return false;

    uint8_t hdr[8];
    env->GetByteArrayRegion(jBytes, 0, 8, reinterpret_cast<jbyte*>(hdr));
    outWidth  = static_cast<int>(hdr[0] | (hdr[1] << 8) | (hdr[2] << 16) | (hdr[3] << 24));
    outHeight = static_cast<int>(hdr[4] | (hdr[5] << 8) | (hdr[6] << 16) | (hdr[7] << 24));
    if (outWidth <= 0 || outHeight <= 0) return false;

    size_t expected = static_cast<size_t>(outWidth) * static_cast<size_t>(outHeight) * 4u;
    if (static_cast<size_t>(len) < 8u + expected) return false;

    // Copy pixel payload directly into outRgba without an extra full-size intermediate vector!
    outRgba.resize(expected);
    env->GetByteArrayRegion(jBytes, 8, static_cast<jsize>(expected),
                            reinterpret_cast<jbyte*>(outRgba.data()));
    return true;
}
} // namespace

namespace gd {

void platformTriggerHaptics(int durationMs, int amplitude) {
    if (!gBridgeClass || !gHapticsMethod) return;
    bool attached = false;
    JNIEnv* env = getJniEnv(attached);
    if (!env) return;
    env->CallStaticVoidMethod(gBridgeClass, gHapticsMethod, durationMs, amplitude);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) gVm->DetachCurrentThread();
}

void platformTriggerHapticPattern(HapticPattern pattern) {
    if (!gBridgeClass || !gHapticPatternMethod) return;
    bool attached = false;
    JNIEnv* env = getJniEnv(attached);
    if (!env) return;
    env->CallStaticVoidMethod(gBridgeClass, gHapticPatternMethod, static_cast<jint>(pattern));
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) gVm->DetachCurrentThread();
}

void platformSetTargetFps(int fps) {
    if (!gBridgeClass || !gSetTargetFpsMethod) return;
    bool attached = false;
    JNIEnv* env = getJniEnv(attached);
    if (!env) return;
    env->CallStaticVoidMethod(gBridgeClass, gSetTargetFpsMethod, fps);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (attached) gVm->DetachCurrentThread();
}

bool platformLoadAssetRgba(const std::string& assetPath,
                           int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba) {
    if (!gBridgeClass || !gLoadAssetPngMethod) return false;
    bool attached = false;
    JNIEnv* env = getJniEnv(attached);
    if (!env) return false;

    jstring jPath = env->NewStringUTF(assetPath.c_str());
    auto jBytes = static_cast<jbyteArray>(
        env->CallStaticObjectMethod(gBridgeClass, gLoadAssetPngMethod, jPath));
    env->DeleteLocalRef(jPath);

    bool ok = false;
    if (!env->ExceptionCheck() && jBytes) {
        ok = extractRgbaByteArray(env, jBytes, outWidth, outHeight, outRgba);
    } else if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    if (jBytes) env->DeleteLocalRef(jBytes);
    if (attached) gVm->DetachCurrentThread();
    return ok;
}

bool platformRasterizeText(const std::string& utf8, float fontSizePx, bool bold,
                           int& outWidth, int& outHeight, std::vector<uint8_t>& outRgba) {
    if (!gBridgeClass || !gRasterTextMethod) return false;
    bool attached = false;
    JNIEnv* env = getJniEnv(attached);
    if (!env) return false;

    jstring jText = env->NewStringUTF(utf8.c_str());
    auto jBytes = static_cast<jbyteArray>(
        env->CallStaticObjectMethod(gBridgeClass, gRasterTextMethod, jText, fontSizePx, bold ? JNI_TRUE : JNI_FALSE));
    env->DeleteLocalRef(jText);

    bool ok = false;
    if (!env->ExceptionCheck() && jBytes) {
        ok = extractRgbaByteArray(env, jBytes, outWidth, outHeight, outRgba);
    } else if (env->ExceptionCheck()) {
        env->ExceptionClear();
    }
    if (jBytes) env->DeleteLocalRef(jBytes);
    if (attached) gVm->DetachCurrentThread();
    return ok;
}

} // namespace gd

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* /*reserved*/) {
    gVm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        return JNI_ERR;
    }
    jclass localCls = env->FindClass("com/rp6/glimmerdeep/NativeBridge");
    if (localCls) {
        gBridgeClass = static_cast<jclass>(env->NewGlobalRef(localCls));
        gHapticsMethod = env->GetStaticMethodID(gBridgeClass, "triggerHapticsFromNative", "(II)V");
        gHapticPatternMethod = env->GetStaticMethodID(gBridgeClass, "triggerHapticPatternFromNative", "(I)V");
        gSetTargetFpsMethod = env->GetStaticMethodID(gBridgeClass, "setTargetFpsFromNative", "(I)V");
        gRasterTextMethod = env->GetStaticMethodID(gBridgeClass, "rasterizeTextFromNative", "(Ljava/lang/String;FZ)[B");
        gLoadAssetPngMethod = env->GetStaticMethodID(gBridgeClass, "loadAssetPngFromNative", "(Ljava/lang/String;)[B");
        env->DeleteLocalRef(localCls);
    } else {
        JLOGE("Could not find NativeBridge class");
    }
    return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeInit(
    JNIEnv* env, jobject /*thiz*/, jobject assetManager, jstring saveDir) {
    AAssetManager* mgr = AAssetManager_fromJava(env, assetManager);
    const char* s = env->GetStringUTFChars(saveDir, nullptr);
    std::string dir = s ? s : "";
    if (s) env->ReleaseStringUTFChars(saveDir, s);
    if (!gGame) gGame = std::make_unique<gd::Game>();
    gGame->init(mgr, dir);
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnSurfaceCreated(JNIEnv*, jobject) {
    if (gGame) gGame->onSurfaceCreated();
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnSurfaceChanged(JNIEnv*, jobject, jint w, jint h) {
    if (gGame) gGame->onSurfaceChanged(w, h);
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnDrawFrame(JNIEnv*, jobject) {
    if (gGame) gGame->onFrame();
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnPause(JNIEnv*, jobject) {
    if (gGame) gGame->onPause();
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnResume(JNIEnv*, jobject) {
    if (gGame) gGame->onResume();
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnDestroy(JNIEnv*, jobject) {
    if (gGame) {
        gGame->onDestroy();
        gGame.reset();
    }
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnKeyEvent(JNIEnv*, jobject, jint keyCode, jboolean isDown) {
    if (gGame) gGame->onKeyEvent(keyCode, isDown == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnAxisEvent(
    JNIEnv*, jobject, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat hx, jfloat hy, jfloat lt, jfloat rt) {
    if (gGame) gGame->onAxisEvent(lx, ly, rx, ry, hx, hy, lt, rt);
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnTouchTap(
    JNIEnv*, jobject, jfloat nx, jfloat ny, jboolean isDown) {
    if (gGame) gGame->onTouchTap(nx, ny, isDown == JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_rp6_glimmerdeep_NativeBridge_nativeOnMotionSensor(
    JNIEnv*, jobject, jfloat screenGx, jfloat screenGy, jfloat gyroZ) {
    if (gGame) gGame->onMotionSensor(screenGx, screenGy, gyroZ);
}

} // extern "C"
