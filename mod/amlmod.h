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

struct GotPatch { uintptr_t target, repl; void** orig; int count; };

#ifdef __LP64__
typedef ElfW(Rela) PltRel;
#define PLT_SYM(i) ELF64_R_SYM(i)
#else
typedef ElfW(Rel) PltRel;
#define PLT_SYM(i) ELF32_R_SYM(i)
#endif

// خونه‌های GOT رو از روی جدول relocation پیدا می‌کنه، نه از روی مقدارشون؛
// پس اگه چیز دیگه‌ای (مثلا fastman92) قبلا هوک کرده باشه، زنجیر میشه
static int patchLib(dl_phdr_info* info, size_t, void* data) {
    if (!info->dlpi_name || !strstr(info->dlpi_name, "libR1.so")) return 0;
    GotPatch* g = (GotPatch*)data;
    uintptr_t base = info->dlpi_addr, pageSize = (uintptr_t)sysconf(_SC_PAGESIZE);
    uintptr_t relroStart = 0, relroEnd = 0;
    const ElfW(Dyn)* dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const auto& h = info->dlpi_phdr[i];
        if (h.p_type == PT_DYNAMIC) dyn = (const ElfW(Dyn)*)(base + h.p_vaddr);
        if (h.p_type == PT_GNU_RELRO) {
            relroStart = (base + h.p_vaddr) & ~(pageSize - 1);
            relroEnd = (base + h.p_vaddr + h.p_memsz) & ~(pageSize - 1);
        }
    }
    if (!dyn) return 1;
    uintptr_t jmprel = 0, size = 0, symtab = 0;
    for (; dyn->d_tag != DT_NULL; dyn++) {
        if (dyn->d_tag == DT_JMPREL) jmprel = dyn->d_un.d_ptr;
        else if (dyn->d_tag == DT_PLTRELSZ) size = dyn->d_un.d_val;
        else if (dyn->d_tag == DT_SYMTAB) symtab = dyn->d_un.d_ptr;
    }
    if (!jmprel || !symtab) return 1;
    // اندروید این آدرس‌ها رو نسبی نگه می‌داره، بعضی سیستم‌ها نه
    if (jmprel < base) jmprel += base;
    if (symtab < base) symtab += base;
    const PltRel* rel = (const PltRel*)jmprel;
    for (size_t i = 0; i < size / sizeof(PltRel); i++) {
        const ElfW(Sym)& sym = ((const ElfW(Sym)*)symtab)[PLT_SYM(rel[i].r_info)];
        if (!sym.st_value || base + sym.st_value != g->target) continue;
        uintptr_t* p = (uintptr_t*)(base + rel[i].r_offset);
        void* page = (void*)((uintptr_t)p & ~(pageSize - 1));
        if (mprotect(page, pageSize, PROT_READ | PROT_WRITE)) continue;
        if (*p != g->repl) *g->orig = (void*)*p; // اول اصلی ذخیره میشه، بعد هوک
        __atomic_store_n(p, g->repl, __ATOMIC_SEQ_CST);
        if ((uintptr_t)p >= relroStart && (uintptr_t)p < relroEnd) mprotect(page, pageSize, PROT_READ);
        g->count++;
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
        GotPatch g = { (uintptr_t)target, (uintptr_t)repl, orig, 0 };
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
        if (dlopen("libR1.so", RTLD_NOW | RTLD_NOLOAD)) {
            modLoad();
            JNIEnv* env = nullptr;
            if (javaVm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) javaVm->DetachCurrentThread();
            return nullptr;
        }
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
