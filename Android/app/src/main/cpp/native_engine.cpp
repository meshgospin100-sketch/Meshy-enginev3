#include <jni.h>
#include "Engine/Renderer/Renderer.h"
#include "Engine/Core/Engine.h"
namespace { meshy::Renderer renderer; meshy::Engine engine; }
extern "C" JNIEXPORT void JNICALL Java_com_meshy_engine_NativeBridge_nativeInit(JNIEnv*,jclass){engine.initialize();}
extern "C" JNIEXPORT void JNICALL Java_com_meshy_engine_NativeBridge_nativeResize(JNIEnv*,jclass,jint w,jint h){renderer.resize(w,h);}
extern "C" JNIEXPORT void JNICALL Java_com_meshy_engine_NativeBridge_nativeRender(JNIEnv*,jclass){renderer.beginFrame(0.10f,0.13f,0.19f,1.0f);engine.update(1.0f/60.0f);}
extern "C" JNIEXPORT void JNICALL Java_com_meshy_engine_NativeBridge_nativeShutdown(JNIEnv*,jclass){engine.shutdown();}
