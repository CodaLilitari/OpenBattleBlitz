#include <android/bitmap.h>
#include <jni.h>
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include "platform/mobile_player.hpp"
#include "platform/pixel_font.hpp"

#define BRIDGE(type,name) extern "C" JNIEXPORT type JNICALL Java_io_github_codalilitari_openbattleblitz_RuntimeBridge_##name
namespace {
using bb::MobilePlayer;
MobilePlayer& player(jlong id) { return *reinterpret_cast<MobilePlayer*>(id); }
std::string text(JNIEnv* env,jstring value) {
    const auto* raw=env->GetStringUTFChars(value,nullptr);
    if (!raw) throw std::runtime_error("Cannot read string");
    std::string result(raw);
    env->ReleaseStringUTFChars(value,raw);
    return result;
}
void error(JNIEnv* env,const std::exception& e) {
    if (!env->ExceptionCheck()) env->ThrowNew(env->FindClass("java/lang/IllegalStateException"),e.what());
}
void copy(JNIEnv* env,jobject bitmap,const std::vector<uint32_t>& argb,int width,int height) {
    AndroidBitmapInfo info{};
    void* bits=nullptr;
    if (AndroidBitmap_getInfo(env,bitmap,&info)!=ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format!=ANDROID_BITMAP_FORMAT_RGBA_8888 ||
        info.width!=uint32_t(width) || info.height!=uint32_t(height) ||
        argb.size()!=size_t(width)*height ||
        AndroidBitmap_lockPixels(env,bitmap,&bits)!=ANDROID_BITMAP_RESULT_SUCCESS)
        throw std::runtime_error("Cannot update stage surface");
    for (int y=0;y<height;++y) {
        auto dest=reinterpret_cast<uint32_t*>(static_cast<unsigned char*>(bits)+size_t(y)*info.stride);
        auto src=argb.data()+size_t(y)*width;
        for (int i=0;i<width;++i) {
            auto c=src[i];
            dest[i]=0xff000000u | (c&0xff00u) | ((c&0xffu)<<16) | ((c>>16)&0xffu);
        }
    }
    AndroidBitmap_unlockPixels(env,bitmap);
}
} // namespace

BRIDGE(jint,installed)(JNIEnv* env,jclass,jstring dir) {
    try {
        auto root=bb::nativePath(text(env,dir));
        if (!std::filesystem::exists(root/"active.txt")) return 0;
        auto o=bb::setup::readInstallation(root).enabled;
        return 4 | (o.picture?1:0) | (o.sound?2:0);
    } catch (const std::exception&) { return 8; }
}

BRIDGE(void,install)(JNIEnv* env,jclass,jstring dir,jstring zip,jboolean picture,jboolean sound,jobject progress) {
    try {
        auto path=text(env,dir);
        auto root=bb::nativePath(path);
        if (setenv("OBB_HOME",path.c_str(),1)!=0) throw std::runtime_error("No app storage");
        auto source=zip?bb::nativePath(text(env,zip)):bb::setup::suggestSource(root);
        jmethodID report=progress?env->GetMethodID(env->GetObjectClass(progress),"report","(I)V"):nullptr;
        bb::setup::install(root,source,{bool(picture),bool(sound)},[&](int percent) {
            if (report) env->CallVoidMethod(progress,report,jint(percent));
            if (env->ExceptionCheck()) throw std::runtime_error("Setup stopped");
        });
    } catch (const std::exception& e) { error(env,e); }
}
BRIDGE(jlong,open)(JNIEnv* env,jclass,jstring dir) {
    try { return reinterpret_cast<jlong>(new MobilePlayer(bb::nativePath(text(env,dir)))); }
    catch (const std::exception& e) { error(env,e); return 0; }
}
BRIDGE(void,close)(JNIEnv*,jclass,jlong id) { delete reinterpret_cast<MobilePlayer*>(id); }
BRIDGE(void,focus)(JNIEnv* env,jclass,jlong id,jboolean on,jboolean audio,jlong time) {
    try {
        if (on) player(id).soundAvailable(audio);
        player(id).focus(on,time);
    } catch (const std::exception& e) { error(env,e); }
}
BRIDGE(void,input)(JNIEnv* env,jclass,jlong id,jint type,jint x,jint y,jlong time) {
    try {
        auto& p=player(id);
        if (type==3) p.gamepad(x,time);
        else if (type==4) p.key(x,y!=0,time);
        else p.mouse(type,x,y,time);
    } catch (const std::exception& e) { error(env,e); }
}
BRIDGE(jint,step)(JNIEnv* env,jclass,jlong id,jlong time) {
    try { return player(id).advance(time); }
    catch (const std::exception& e) { error(env,e); return 0; }
}
BRIDGE(void,draw)(JNIEnv* env,jclass,jlong id,jobject bitmap) {
    try {
        const auto& pixels=player(id).pixels();
        int scale=pixels.size()==600*400?1:2;
        copy(env,bitmap,pixels,600*scale,400*scale);
    } catch (const std::exception& e) { error(env,e); }
}
// Uninstalled first-run controls use the compact fallback alphabet.
// One ALPHA_8 strip covers ASCII space through Z, with 3 px of tracking
// either side. Layout and accessibility stay with the system controls.
BRIDGE(jbyteArray,setupInk)(JNIEnv* env,jclass) {
    try {
        namespace font = bb::ui::narrow;
        constexpr int pitch=32, height=56;
        const font::Alphabet face(26,height);
        std::vector<uint8_t> sheet(pitch*height*('Z'-' '+1));
        for (size_t i=0;i<font::alphabet.size();++i) {
            int code=font::alphabet[i]-' ';
            if (code<0 || code>'Z'-' ') continue;
            for (int y=0;y<height;++y) for (int x=0;x<face.pitch;++x) {
                int a=face.cover[(i*height+y)*face.pitch+x];
                sheet[(code*height+y)*pitch+x+3]=uint8_t((a*255+8)/16);
            }
        }
        jsize n=static_cast<jsize>(sheet.size());
        jbyteArray result=env->NewByteArray(n);
        if (result) env->SetByteArrayRegion(result,0,n,reinterpret_cast<const jbyte*>(sheet.data()));
        return result;
    } catch (const std::exception& e) { error(env,e); return nullptr; }
}
BRIDGE(jbyteArray,touchInk)(JNIEnv* env,jclass,jlong id) {
    try {
        auto alpha=player(id).touchInk();
        jsize n=static_cast<jsize>(alpha.size());
        jbyteArray result=env->NewByteArray(n);
        if (result) env->SetByteArrayRegion(result,0,n,reinterpret_cast<const jbyte*>(alpha.data()));
        return result;
    } catch (const std::exception& e) { error(env,e); return nullptr; }
}
BRIDGE(void,panel)(JNIEnv* env,jclass,jboolean right,jobject bitmap) {
    try { copy(env,bitmap,bb::PlayerUi::panel(right),bb::PlayerUi::PanelWidth,bb::PlayerUi::PanelHeight); }
    catch (const std::exception& e) { error(env,e); }
}
BRIDGE(void,mix)(JNIEnv* env,jclass,jlong id,jshortArray pcm) {
    try {
        int samples=env->GetArrayLength(pcm);
        if (samples!=2048) throw std::runtime_error("Audio buffer size");
        int16_t buf[2048];
        player(id).mix(buf,1024);
        env->SetShortArrayRegion(pcm,0,samples,buf);
    } catch (const std::exception& e) { error(env,e); }
}
BRIDGE(void,updateText)(JNIEnv* env,jclass,jlong id,jstring message) {
    try { player(id).updateText()=text(env,message); }
    catch (const std::exception& e) { error(env,e); }
}
BRIDGE(jboolean,automatic)(JNIEnv*,jclass,jlong id) { return player(id).wantsUpdates(); }
