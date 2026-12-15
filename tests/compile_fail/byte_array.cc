// EXPECT: Talon byte buffers require an explicit length
#include "talon/status.h"
int main() {
  unsigned char bytes[] = {65, 66, 67};
  (void)talon::InternalError("input=", bytes);
}
