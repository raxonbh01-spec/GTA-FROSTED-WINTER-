// جایگزین مستقل AML: با System.loadLibrary("gta3persian") لود میشه
// هوک‌ها با عوض کردن آدرس تو GOT انجام میشن (فقط یک‌بار از main.cpp include میشه)
#pragma once
#include <jni.h>
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "logger.h"

static JavaVM* javaVm;

struct GotPatch { uintptr_t target, repl; int count; };

static int patchLib(dl_phdr_info* info, size_t, void* data) {
    if (!info->dlpi_name || !strstr(info->dlpi_name, "libR1.so")) return 0;
    GotPatch* g = (GotPatch*)data;
    uintptr_t pageSize = (uintptr_t)sysconf(_SC_PAGESIZE);
    uintptr_t relroStart = 0, relroEnd = 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& h = info->dlpi_phdr[i];
        if (h.p_type == PT_GNU_RELRO) {
            relroStart = (info->dlpi_addr + h.p_vaddr) & ~(pageSize - 1);
            relroEnd = (info->dlpi_addr + h.p_vaddr + h.p_memsz) & ~(pageSize - 1);
        }
    }
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& h = info->dlpi_phdr[i];
        if (h.p_type != PT_LOAD || !(h.p_flags & PF_W)) continue;
        uintptr_t a = (info->dlpi_addr + h.p_vaddr + 7) & ~(uintptr_t)7;
        uintptr_t b = info->dlpi_addr + h.p_vaddr + h.p_filesz;
        for (; a + 8 <= b; a += 8) {
            uintptr_t* p = (uintptr_t*)a;
            if (*p != g->target) continue;
            void* page = (void*)(a & ~(pageSize - 1));
            if (mprotect(page, pageSize, PROT_READ | PROT_WRITE)) continue;
            __atomic_store_n(p, g->repl, __ATOMIC_SEQ_CST);
            if (a >= relroStart && a < relroEnd) mprotect(page, pageSize, PROT_READ);
            g->count++;
        }
    }
    return 1;
}

struct AML {
    void* GetLibHandle(const char* name) { return dlopen(name, RTLD_NOW | RTLD_NOLOAD); }
    uintptr_t GetSym(void* lib, const char* name) { return (uintptr_t)dlsym(lib, name); }
    const char* GetAndroidDataPath() { return "/storage/emulated/0/Android/data/com.rockstar.gta3/files/"; }
    JNIEnv* GetJNIEnvironment() {
        JNIEnv* env = nullptr;
        if (!javaVm) return nullptr;
        if (javaVm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK && javaVm->AttachCurrentThread(&env, nullptr) != JNI_OK) return nullptr;
        return env;
    }
    void Hook(void* target, void* repl, void** orig) {
        *orig = target; // قبل از عوض کردن GOT
        GotPatch g = { (uintptr_t)target, (uintptr_t)repl, 0 };
        dl_iterate_phdr(patchLib, &g);
        if (g.count) logger->Info("hooked %p (%d)", target, g.count);
        else logger->Error("no GOT entry for %p", target);
    }
};
static AML amlObject;
static AML* aml = &amlObject;

#define MYMOD(...)
#define NEEDGAME(...)
#define ON_MOD_LOAD() static void modLoad()
static void modLoad();

static void* waitForGame(void*) {
    for (int i = 0; i < 1200; i++) { // تا دو دقیقه
        if (dlopen("libR1.so", RTLD_NOW | RTLD_NOLOAD)) { modLoad(); return nullptr; }
        usleep(100000);
    }
    logger->Error("libR1.so not loaded");
    return nullptr;
}

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    javaVm = vm;
    logger->Info("standalone library loaded");
    pthread_t t;
    if (!pthread_create(&t, nullptr, waitForGame, nullptr)) pthread_detach(t);
    return JNI_VERSION_1_6;
}
