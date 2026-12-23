// The toolkit's driver for the sound chip. What the chip reads of it lies in
// this program, whose memory the kernel can no longer look up (see xbox.c).
#include <string.h>
#include <stdbool.h>
#include <hal/audio.h>
#include <xboxkrnl/xboxkrnl.h>
void* for_the_system(void* p);
static ULONG_PTR place(void* p) { return MmGetPhysicalAddress(for_the_system(p)); }
static void lock(void* p, ULONG size, BOOLEAN undo) { if (for_the_system(p) == p) MmLockUnlockBufferPages(p, size, undo); }
#define MmGetPhysicalAddress place
#define MmLockUnlockBufferPages lock
#include <hal/audio.c>
