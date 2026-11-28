#pragma once

#include <array>

// V4L2 device indices for ISP 0 channels 0..2. Missing channels have index -1.
std::array<int, 3> findIspChannels();
