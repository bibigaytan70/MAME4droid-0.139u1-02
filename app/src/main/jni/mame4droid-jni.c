/*
 * This file is part of MAME4droid.
 * Copyright (C) 2011 David Valdeita (Seleuco)
 */

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <android/log.h>
#include <math.h>
#include <pthread.h>

#include "com_seleuco_mame4droid_Emulator.h"

#define DEBUG 1

int  (*android_main)(int argc, char **argv)=NULL;
void (*setAudioCallbacks)(void *func1,void *func2,void *func3)= NULL;
void (*setVideoCallbacks)(void *func1,void *func2,void *func3) = NULL;
void (*setPadStatus)(int i, unsigned long pad_status) = NULL;
void (*setGlobalPath)(const char *path) = NULL;

void  (*setMyValue)(int key,int i, int value)=NULL;
int  (*getMyValue)(int key, int i)=NULL;
void  (*setMyValueStr)(int key, int i,const char *value)=NULL;
char *(*getMyValueStr)(int key,int i)=NULL;

void  (*setMyAnalogData)(int i, float v1,float v2)=NULL;
void  (*droid_video_thread)()=NULL;

int (*netplayInit)(const char *value, int i, int j)=NULL;
void (*setNetplayCallbacks)(void *func1) = NULL;
void (*setSAFCallbacks)(void *func1,void *func2,void *func3,void *func4) = NULL;

jmethodID android_dumpVideo;
jmethodID android_changeVideo;
jmethodID android_openAudio;
jmethodID android_dumpAudio;
jmethodID android_closeAudio;
jmethodID android_netplayWarn;
jmethodID android_safOpenFile;
jmethodID android_safReadDir;
jmethodID android_safGetNextDirEntry;
jmethodID android_safCloseDir;

static JavaVM *jVM = NULL;
static void *libdl = NULL;
static jclass cEmulator = NULL;

static jobject videoBuffer=NULL;
static jbyteArray jbaAudioBuffer = NULL;

static jobject audioBuffer=NULL;
static unsigned char audioByteBuffer[882 * 2 * 2 * 10];

static pthread_t main_tid;
static char g_debug_path[512] = "/sdcard/Download/mame_jni_debug.txt";

static void write_debug_log(const char *msg)
{
    FILE *f = fopen(g_debug_path, "a");
    if (f) {
        fprintf(f, "%s\n", msg);
        fflush(f);
        fclose(f);
    }
    FILE *f2 = fopen("/sdcard/Download/mame_jni_debug.txt", "a");
    if (f2) {
        fprintf(f2, "%s\n", msg);
        fflush(f2);
        fclose(f2);
    }
}

static void load_lib(const char *str)
{
    char str2[512];
    char logbuf[1024];
    
    strcpy(str2, str);
    strcpy(str2 + strlen(str), "/libMAME4droid.so");

    snprintf(logbuf, sizeof(logbuf), "1. Intentando abrir: %s", str2);
    write_debug_log(logbuf);

    if(libdl != NULL)
        return;

    libdl = dlopen(str2, RTLD_NOW);
    if(!libdl)
    {
        const char *err = dlerror();
        snprintf(logbuf, sizeof(logbuf), "ERROR dlopen: %s", err ? err : "desconocido");
        write_debug_log(logbuf);
        return;
    }

    write_debug_log("2. dlopen OK! Buscando simbolos...");

    android_main = dlsym(libdl, "android_main");
    setVideoCallbacks = dlsym(libdl, "setVideoCallbacks");
    setAudioCallbacks = dlsym(libdl, "setAudioCallbacks");
    setPadStatus = dlsym(libdl, "setPadStatus");
    setGlobalPath = dlsym(libdl, "setGlobalPath");
    setMyValue = dlsym(libdl, "setMyValue");
    getMyValue = dlsym(libdl, "getMyValue");
    setMyValueStr = dlsym(libdl, "setMyValueStr");
    getMyValueStr = dlsym(libdl, "getMyValueStr");
    setMyAnalogData = dlsym(libdl, "setMyAnalogData");
    droid_video_thread = dlsym(libdl, "droid_ios_video_thread");
    netplayInit = dlsym(libdl, "netplayInit");
    setNetplayCallbacks = dlsym(libdl, "setNetplayCallbacks");
    setSAFCallbacks = dlsym(libdl, "setSAFCallbacks");

    snprintf(logbuf, sizeof(logbuf),
        "3. Simbolos -> main:%d vid:%d aud:%d pad:%d path:%d val:%d/%d str:%d/%d ana:%d vthr:%d net:%d/%d saf:%d",
        android_main!=NULL, setVideoCallbacks!=NULL, setAudioCallbacks!=NULL,
        setPadStatus!=NULL, setGlobalPath!=NULL, setMyValue!=NULL, getMyValue!=NULL,
        setMyValueStr!=NULL, getMyValueStr!=NULL, setMyAnalogData!=NULL,
        droid_video_thread!=NULL, netplayInit!=NULL, setNetplayCallbacks!=NULL,
        setSAFCallbacks!=NULL);
    write_debug_log(logbuf);
}

void myJNI_initVideo(void *buffer, int width, int height, int pitch)
{
    JNIEnv *env;
    jobject tmp;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    tmp = (*env)->NewDirectByteBuffer(env, buffer, width * height * pitch);
    videoBuffer = (jobject)(*env)->NewGlobalRef(env, tmp);
}

void myJNI_dumpVideo()
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    (*env)->CallStaticVoidMethod(env, cEmulator, android_dumpVideo, videoBuffer);
}

void myJNI_changeVideo(int newWidth, int newHeight, int newVisWidth, int newVisHeight)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    (*env)->CallStaticVoidMethod(env, cEmulator, android_changeVideo, (jint)newWidth,(jint)newHeight,(jint)newVisWidth,(jint)newVisHeight);
}

void myJNI_closeAudio()
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    (*env)->CallStaticVoidMethod(env, cEmulator, android_closeAudio);
}

void myJNI_openAudio(int rate, int stereo)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    (*env)->CallStaticVoidMethod(env, cEmulator, android_openAudio, (jint)rate,(jboolean)stereo);
}

void myJNI_dumpAudio(void *buffer, int size)
{
    JNIEnv *env;
    jobject tmp;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);

    if(jbaAudioBuffer==NULL)
    {
        jbaAudioBuffer=(*env)->NewByteArray(env, 882*2*2*10);
        tmp = jbaAudioBuffer;
        jbaAudioBuffer=(jbyteArray)(*env)->NewGlobalRef(env, jbaAudioBuffer);
        (*env)->DeleteLocalRef(env, tmp);
    }    

    (*env)->SetByteArrayRegion(env, jbaAudioBuffer, 0, size, (jbyte *)buffer);
    (*env)->CallStaticVoidMethod(env, cEmulator, android_dumpAudio,jbaAudioBuffer,(jint)size);
}

void myJNI_dumpAudio2(void *buffer, int size)
{
    JNIEnv *env;
    jobject tmp;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);

    if(audioBuffer==NULL)
    {
       tmp = (*env)->NewDirectByteBuffer(env, audioByteBuffer, 882*2*2*10);
       audioBuffer = (jobject)(*env)->NewGlobalRef(env, tmp);
    }
    
    memcpy(audioByteBuffer, buffer, (size_t) size);
    (*env)->CallStaticVoidMethod(env, cEmulator, android_dumpAudio, audioBuffer,(jint)size);
}

void myJNI_netplayWarn(char *msg)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    int attached  = 0;

    if(msg!=NULL)
    {
        if(env==NULL)
        {
            attached  = 1;
            (*jVM)->AttachCurrentThread(jVM,(void *) &env, NULL);
        }

        jstring jstrBuf = (*env)->NewStringUTF(env, msg);
        (*env)->CallStaticVoidMethod(env, cEmulator, android_netplayWarn, jstrBuf);

        if(attached)
            (*jVM)->DetachCurrentThread(jVM);
    }
}

int myJNI_safOpenFile(char *pathName,char *mode)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    int attached  = 0;

    if(pathName!=NULL)
    {
        if(env==NULL)
        {
            attached  = 1;
            (*jVM)->AttachCurrentThread(jVM,(void *) &env, NULL);
        }

        jstring jstrBuf1 = (*env)->NewStringUTF(env, pathName);
        jstring jstrBuf2 = (*env)->NewStringUTF(env, mode);
        jint ret =(*env)->CallStaticIntMethod(env, cEmulator, android_safOpenFile, jstrBuf1,jstrBuf2);

        if(attached)
            (*jVM)->DetachCurrentThread(jVM);

        return ret;
    }
    return -1;
}

int myJNI_safReadDir(char *dirName, int reload)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    int attached  = 0;

    if(dirName!=NULL)
    {
        if(env==NULL)
        {
            attached  = 1;
            (*jVM)->AttachCurrentThread(jVM,(void *) &env, NULL);
        }

        jstring jstrBuf = (*env)->NewStringUTF(env, dirName);
        jint ret =(*env)->CallStaticIntMethod(env, cEmulator, android_safReadDir, jstrBuf, reload);

        if(attached)
            (*jVM)->DetachCurrentThread(jVM);

        return ret;
    }
    return 0;
}

char *myJNI_safGetNextDirEntry(int id)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    int attached  = 0;

    if(id!=0)
    {
        if(env==NULL)
        {
            attached  = 1;
            (*jVM)->AttachCurrentThread(jVM,(void *) &env, NULL);
        }

        jstring ret =(*env)->CallStaticObjectMethod(env, cEmulator, android_safGetNextDirEntry, id);

        char *str = NULL;

        if(ret!=NULL)
        {
            char *tmp = (char *) (*env)->GetStringUTFChars(env, ret, 0);
            str = (char*)malloc(strlen(tmp)+1);
            strcpy(str,tmp);
            (*env)->ReleaseStringUTFChars(env, ret, tmp);
        }

        if(attached)
            (*jVM)->DetachCurrentThread(jVM);

        return str;
    }
    return NULL;
}
void myJNI_safCloseDir(int id)
{
    JNIEnv *env;
    (*jVM)->GetEnv(jVM, (void**) &env, JNI_VERSION_1_4);
    int attached  = 0;

    if(id!=0)
    {
        if(env==NULL)
        {
            attached  = 1;
            (*jVM)->AttachCurrentThread(jVM,(void *) &env, NULL);
        }

        (*env)->CallStaticVoidMethod(env, cEmulator, android_safCloseDir, id);

        if(attached)
            (*jVM)->DetachCurrentThread(jVM);
    }
}

int JNI_OnLoad(JavaVM* vm, void* reserved)
{
    JNIEnv *env;
    jVM = vm;

    if((*vm)->GetEnv(vm, (void**) &env, JNI_VERSION_1_4) != JNI_OK)
        return -1;
    
    cEmulator = (*env)->FindClass (env, "com/seleuco/mame4droid/Emulator"); 
    if(cEmulator==NULL)
        return -1; 

    cEmulator = (jclass) (*env)->NewGlobalRef(env,cEmulator );

    android_dumpVideo = (*env)->GetStaticMethodID(env,cEmulator,"bitblt","(Ljava/nio/ByteBuffer;)V");
    if(android_dumpVideo==NULL) return -1;

    android_changeVideo= (*env)->GetStaticMethodID(env,cEmulator,"changeVideo","(IIII)V");
    if(android_changeVideo==NULL) return -1;

    android_dumpAudio = (*env)->GetStaticMethodID(env,cEmulator,"writeAudio","([BI)V");
    if(android_dumpAudio==NULL) return -1;

    android_openAudio = (*env)->GetStaticMethodID(env,cEmulator,"initAudio","(IZ)V");
    if(android_openAudio==NULL) return -1;

    android_closeAudio = (*env)->GetStaticMethodID(env,cEmulator,"endAudio","()V");
    if(android_closeAudio==NULL) return -1;

    android_netplayWarn = (*env)->GetStaticMethodID(env,cEmulator,"netplayWarn","(Ljava/lang/String;)V");
    if(android_netplayWarn==NULL) return -1;

    android_safOpenFile = (*env)->GetStaticMethodID(env,cEmulator,"safOpenFile","(Ljava/lang/String;Ljava/lang/String;)I");
    if(android_safOpenFile==NULL) return -1;

    android_safReadDir = (*env)->GetStaticMethodID(env,cEmulator,"safReadDir","(Ljava/lang/String;I)I");
    if(android_safReadDir==NULL) return -1;

    android_safGetNextDirEntry = (*env)->GetStaticMethodID(env,cEmulator,"safGetNextDirEntry","(I)Ljava/lang/String;");
    if(android_safGetNextDirEntry==NULL) return -1;

    android_safCloseDir = (*env)->GetStaticMethodID(env,cEmulator,"safCloseDir","(I)V");
    if(android_safCloseDir==NULL) return -1;

    return JNI_VERSION_1_4;
}

void* app_Thread_Start(void* args)
{
    android_main(0, NULL); 
    return NULL;
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_init
  (JNIEnv *env, jclass c, jstring s1, jstring s2)
{
    const char *str2 = (*env)->GetStringUTFChars(env, s2, 0);
    snprintf(g_debug_path, sizeof(g_debug_path), "%s/mame_jni_debug.txt", str2);
    write_debug_log("=== INICIANDO Emulator_init ===");

    const char *str1 = (*env)->GetStringUTFChars(env, s1, 0);
    load_lib(str1);
    (*env)->ReleaseStringUTFChars(env, s1, str1);
    
    if(setVideoCallbacks!=NULL)
        setVideoCallbacks(&myJNI_initVideo,&myJNI_dumpVideo,&myJNI_changeVideo);   

    if(setAudioCallbacks!=NULL)
       setAudioCallbacks(&myJNI_openAudio,&myJNI_dumpAudio,&myJNI_closeAudio);

    if(setNetplayCallbacks!=NULL)
        setNetplayCallbacks(&myJNI_netplayWarn);

    if(setSAFCallbacks!=NULL)
        setSAFCallbacks(&myJNI_safOpenFile,&myJNI_safReadDir,&myJNI_safGetNextDirEntry,&myJNI_safCloseDir);

    if(setGlobalPath!=NULL) {
        setGlobalPath(str2);
        write_debug_log("4. setGlobalPath ejecutado OK.");
    } else {
        write_debug_log("ERROR: setGlobalPath es NULL (libMAME4droid.so no cargo).");
    }

    (*env)->ReleaseStringUTFChars(env, s2, str2);
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_setPadData
  (JNIEnv *env, jclass c, jint i, jlong jl)
{
    unsigned long l = (unsigned long)jl;
    if(setPadStatus!=NULL)
       setPadStatus(i,l);
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_setAnalogData
  (JNIEnv *env, jclass c, jint i, jfloat v1, jfloat v2)
{
    if(setMyAnalogData!=NULL)
       setMyAnalogData(i,v1,v2);
}

JNIEXPORT jint JNICALL Java_com_seleuco_mame4droid_Emulator_getValue
  (JNIEnv *env, jclass c, jint key, jint i)
{
      if(getMyValue!=NULL)
         return getMyValue(key,i);
      return -1;
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_setValue
  (JNIEnv *env, jclass c, jint key, jint i, jint value)
{
    if(setMyValue!=NULL)
      setMyValue(key,i,value);
}

JNIEXPORT jstring JNICALL Java_com_seleuco_mame4droid_Emulator_getValueStr
  (JNIEnv *env, jclass c, jint key, jint i)
{
      if(getMyValueStr!=NULL)
      {
         const char * r = getMyValueStr(key,i);
         return (*env)->NewStringUTF(env,r);
      }
      return NULL;
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_setValueStr
  (JNIEnv *env, jclass c, jint key, jint i, jstring s1)
{
    if(setMyValueStr!=NULL)
    {
       const char *value = (*env)->GetStringUTFChars(env, s1, 0);
       setMyValueStr(key,i,value);
       (*env)->ReleaseStringUTFChars(env, s1, value);
    }
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_runT
  (JNIEnv *env, jclass c)
{
    if(android_main!=NULL)
       android_main(0, NULL);  
}

JNIEXPORT void JNICALL Java_com_seleuco_mame4droid_Emulator_runVideoT
  (JNIEnv *env, jclass c)
{
    if(droid_video_thread!=NULL)        
       droid_video_thread();
}

JNIEXPORT jint JNICALL Java_com_seleuco_mame4droid_Emulator_netplayInit
  (JNIEnv *env, jclass c, jstring addr, jint port, jint join)
{
    int res = -1;
    if(droid_video_thread!=NULL && netplayInit!=NULL)    
    {     
        const char *str = NULL;
        if(addr!=NULL)
           str = (*env)->GetStringUTFChars(env, addr, 0);
        res = netplayInit(str,port,join);
        if(addr!=NULL)
           (*env)->ReleaseStringUTFChars(env, addr, str);
    }
    return res;
}
