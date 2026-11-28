#include "isp_channels.h"

#include <charconv>
#include <dirent.h>
#include <fstream>
#include <string>

std::array<int, 3> findIspChannels() {
    std::array<int, 3> channels{-1, -1, -1};
    const std::string root = "/sys/class/video4linux/";
    DIR *directory = opendir(root.c_str());
    if (!directory)
        return channels;

    while (const auto *entry = readdir(directory)) {
        const std::string node(entry->d_name);
        if (node.compare(0, 5, "video") != 0)
            continue;
        int index;
        const char *end = node.data() + node.size();
        const auto parsed = std::from_chars(node.data() + 5, end, index);
        if (parsed.ec != std::errc{} || parsed.ptr != end || index < 0)
            continue;

        std::ifstream nameFile(root + node + "/name");
        std::string name;
        if (!std::getline(nameFile, name))
            continue;
        for (size_t i = 0; i < channels.size(); ++i) {
            if (name == "vvcam-video.0." + std::to_string(i))
                channels[i] = index;
        }
    }
    closedir(directory);
    return channels;
}
