#pragma once

namespace crackdown {
// Set once at title load, before any streaming pools are allocated.
inline bool city_detail_experiment = false;
inline bool CityDetailExperiment() { return city_detail_experiment; }
inline bool native_world_streaming = false;
inline bool NativeWorldStreaming() { return native_world_streaming; }
void PreloadCityBuildings();
} // namespace crackdown
