#include <Controls/controls.hpp>
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <string>
#include <cmath>
#include <stdexcept>

namespace aurelia::controls {
void validateDecimals(int decimals) {
    if (decimals < 0 || decimals > 6)
        throw std::invalid_argument("Aurelia: decimals must be in [0,6]");
}
std::string formatNumber(float value, int decimals) {
    validateDecimals(decimals);
    if (!std::isfinite(value)) throw std::invalid_argument("Aurelia: cannot format non-finite number");
    char buffer[80];
    const auto result=std::to_chars(buffer,buffer+sizeof(buffer),value,std::chars_format::fixed,decimals);
    if (result.ec!=std::errc{}) throw std::invalid_argument("Aurelia: failed to format number");
    return std::string(buffer,result.ptr);
}
std::optional<float> parseNumber(std::string_view text, float minimum, float maximum) {
    validateBounds(minimum,maximum);
    const auto space=[](char c) { return c==' ' || c=='\t' || c=='\r' || c=='\n'; };
    while (!text.empty() && space(text.front())) text.remove_prefix(1);
    while (!text.empty() && space(text.back())) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;
    if (text.front()=='+') {
        text.remove_prefix(1);
        if (!text.empty() && text.front()=='-') return std::nullopt;
    }
    if (text.empty()) return std::nullopt;
    float parsed=0.0f;
    const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),parsed,std::chars_format::general);
    if (error!=std::errc{} || end!=text.data()+text.size() || !std::isfinite(parsed))
        return std::nullopt;
    return (std::clamp)(parsed,minimum,maximum);
}
void validateBounds(float minimum, float maximum) {
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !(minimum < maximum))
        throw std::invalid_argument("Aurelia: slider bounds must be finite and increasing");
}
void validateRange(Range values, float minimum, float maximum) {
    validateBounds(minimum, maximum);
    if (!std::isfinite(values.low) || !std::isfinite(values.high) ||
        values.low < minimum || values.high > maximum || values.low > values.high)
        throw std::invalid_argument("Aurelia: range values must be ordered and inside bounds");
}
float fraction(float value, float minimum, float maximum) {
    validateBounds(minimum,maximum);
    if (!std::isfinite(value)) throw std::invalid_argument("Aurelia: non-finite slider value");
    return static_cast<float>((std::clamp)((double(value)-minimum)/(double(maximum)-minimum),0.0,1.0));
}
float valueAt(float pointer, float start, float end, float minimum, float maximum) {
    validateBounds(minimum,maximum);
    if (!std::isfinite(pointer) || !std::isfinite(start) || !std::isfinite(end) || !(start < end))
        throw std::invalid_argument("Aurelia: invalid slider track");
    const double t = (std::clamp)((double(pointer)-start)/(double(end)-start),0.0,1.0);
    return static_cast<float>(double(minimum) + t*(double(maximum)-minimum));
}
Handle nearestHandle(float pointer, float start, float end,
                     Range values, float minimum, float maximum) {
    validateRange(values, minimum, maximum);
    if (!std::isfinite(pointer) || !std::isfinite(start) || !std::isfinite(end) || !(start < end))
        throw std::invalid_argument("Aurelia: invalid range track");
    const double lo = std::lerp(double(start),double(end),double(fraction(values.low,minimum,maximum)));
    const double hi = std::lerp(double(start),double(end),double(fraction(values.high,minimum,maximum)));
    if (lo == hi) return pointer > lo ? Handle::High : Handle::Low;
    return std::abs(pointer-lo) <= std::abs(pointer-hi) ? Handle::Low : Handle::High;
}
Range setHandle(Range values, Handle handle, float value, float minimum, float maximum) {
    validateRange(values,minimum,maximum);
    if (!std::isfinite(value)) throw std::invalid_argument("Aurelia: invalid range input");
    if (handle == Handle::Low) values.low = (std::clamp)(value,minimum,values.high);
    else values.high = (std::clamp)(value,values.low,maximum);
    return values;
}
} // namespace aurelia::controls
