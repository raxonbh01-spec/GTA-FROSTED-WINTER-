#pragma once
#include <android/log.h>
#include <stdarg.h>
struct Logger {
    const char* tag = "GTA3 Persian";
    void SetTag(const char* t) { tag = t; }
    void Info(const char* f, ...) { va_list a; va_start(a, f); __android_log_vprint(ANDROID_LOG_INFO, tag, f, a); va_end(a); }
    void Error(const char* f, ...) { va_list a; va_start(a, f); __android_log_vprint(ANDROID_LOG_ERROR, tag, f, a); va_end(a); }
};
static Logger loggerObject;
static Logger* logger = &loggerObject;
