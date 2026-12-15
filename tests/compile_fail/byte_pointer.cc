// EXPECT: Talon byte buffers require an explicit length
#include "talon/status.h"
int main() {
  const signed char* bytes = nullptr;
  (void)talon::InternalError(1.5, bytes);
}
