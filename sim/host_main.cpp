#include <freertos/task.h>

#include <cstdio>
#include <cstdlib>

extern void setup();
extern void loop();
extern bool aureliusSimShouldQuit();

int main() {
  std::fprintf(stderr, "sim: Aurelius host UI (UC8179 800x480)\n");
  aureliusSimRegisterMainTask();
  setup();
  while (!aureliusSimShouldQuit()) loop();
  std::fprintf(stderr, "sim: quit\n");
  std::fflush(stderr);
  // ActivityManager's destructor asserts. Firmware never destroys it; the
  // host process must exit without running that global destructor.
  std::_Exit(0);
}
