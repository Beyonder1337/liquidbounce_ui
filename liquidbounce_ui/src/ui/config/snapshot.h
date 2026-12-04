#pragma once

#include <iosfwd>
#include <string>

namespace ui::config
{
    std::string encode_snapshot();
    void        decode_snapshot(std::istream& input);
}
