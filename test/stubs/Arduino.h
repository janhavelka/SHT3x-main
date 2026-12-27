/// @file Arduino.h
/// @brief Minimal Arduino stub for native testing
#pragma once

#include <cstdint>

// Timing stubs (controllable for tests)
extern uint32_t gMillis;
extern uint32_t gMicros;
extern uint32_t gMillisStep;
extern uint32_t gMicrosStep;

inline uint32_t millis() {
  uint32_t value = gMillis;
  gMillis += gMillisStep;
  return value;
}

inline uint32_t micros() {
  uint32_t value = gMicros;
  gMicros += gMicrosStep;
  return value;
}

inline void yield() {}

// Serial stub
class SerialClass {
public:
  void begin(uint32_t baud) { (void)baud; }
  void println(const char* s = "") { (void)s; }
  void printf(const char* fmt, ...) { (void)fmt; }
};

extern SerialClass Serial;
