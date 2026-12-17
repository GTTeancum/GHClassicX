#pragma once

#include <stdint.h>

namespace ghx {
uint32_t checksum(const void* data, uint32_t bytes, uint32_t previous = 0);
}
