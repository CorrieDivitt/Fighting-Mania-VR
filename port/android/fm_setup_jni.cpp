/* fm_setup_jni.cpp - the setup of the player's raw MAME files, for the Quest app (libfmsetup.so).
 * FightingManiaActivity.nativeSetup(game, src, out) runs fmsetup::run (fm_setup_core.cpp, the same code as the
 * PC setup exe and launcher) and returns "rc\n" + the problems (or, with none, the log). Every log line also goes to
 * logcat, tag fm573-setup. Its own shared library: SDL is linked into each game library and only one of them is loaded. */
#include <jni.h>
#include <android/log.h>
#include <sstream>
#include <string>
#include "fm_setup_core.h"

static std::string str(JNIEnv *env, jstring s) {
    if (!s) return "";
    const char *c = env->GetStringUTFChars(s, nullptr);
    std::string r = c ? c : "";
    if (c) env->ReleaseStringUTFChars(s, c);
    return r;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_corriedivitt_fightingmaniavr_FightingManiaActivity_nativeSetup(JNIEnv *env, jclass, jint game, jstring src, jstring out) {
    fmsetup::Result r = fmsetup::run(game ? 1 : 0, str(env, src), str(env, out));
    std::istringstream in(r.log);
    std::string line;
    while (std::getline(in, line)) __android_log_print(ANDROID_LOG_INFO, "fm573-setup", "%s", line.c_str());
    std::string text = std::to_string(r.rc) + "\n" + (r.problems.empty() ? r.log : r.problems);
    return env->NewStringUTF(text.c_str());
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *, void *) { return JNI_VERSION_1_6; }
