#include "pixelpop/save/save_limits.hpp"

namespace pixelpop::save {

FitResult fit_save(const std::vector<std::uint8_t>& file, std::size_t chip_size,
                   std::size_t max_size) {
    FitResult result;
    if (file.size() > max_size) {
        result.error = "save file is " + std::to_string(file.size()) + " bytes, but the limit is " +
                       std::to_string(max_size) + " bytes";
        return result;
    }

    result.data = file;
    if (result.data.size() < chip_size) {
        result.data.resize(chip_size, 0xFF);
    }
    result.ok = true;
    return result;
}

}  // namespace pixelpop::save
