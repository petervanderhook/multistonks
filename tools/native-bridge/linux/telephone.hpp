#pragma once
#include "../transport/worker/voice-channel.hpp"
#include <memory>

namespace stonks::linuxclient {
int UpdatePhone(std::shared_ptr<voice::Channel> channel,voice::Id id,bool press);
void MutePhone() noexcept;
}
