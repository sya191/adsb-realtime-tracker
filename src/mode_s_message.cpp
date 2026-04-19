#include "mode_s_message.h"

ModeSMessage::ModeSMessage(std::string frame) 
    : frame_(frame), bytes_()
{
    char temp[3] = {0};
    size_t idx = 0;
    for (size_t i = 0; i < frame_.size(); i += 2) {
        // retrieve 2 characters
        temp[0] = frame_[i];
        temp[1] = frame_[i + 1];
        // convert to byte
        bytes_[idx++] = strtol(temp, nullptr, 16);
    }
}

const std::array<uint8_t, 14>& ModeSMessage::bytes() const {
    return bytes_;
}