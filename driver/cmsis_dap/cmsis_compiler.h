#ifndef ESP32_DAP_CMSIS_COMPILER_H
#define ESP32_DAP_CMSIS_COMPILER_H

/* Compiler helpers used by this CMSIS-DAP port; no ARM core intrinsics. */
#if !defined(ESP_PLATFORM) || !defined(__GNUC__)
#error "This CMSIS-DAP compiler adapter requires ESP-IDF and GCC."
#endif

#define __ASM                  __asm__
#define __STATIC_INLINE        static inline
#define __STATIC_FORCEINLINE   static inline __attribute__((always_inline))
#define __WEAK                 __attribute__((weak))
#define __NO_RETURN            __attribute__((noreturn))
#define __NOP()                __ASM volatile ("nop")

#endif /* ESP32_DAP_CMSIS_COMPILER_H */
