// Exact deterministic outputs of tools/build_native_options.py. No game data.
#pragma once
#include <cstddef>
namespace crackdown {
struct NativeMenuPackage { const char* path; size_t size; const char* sha1; };
inline constexpr NativeMenuPackage kNativeMenuPackages[] = {
    {"XUIFrontEnd/Scene.xzp", 25920575, "16bb2cbd18bd7f542dbedddcfb3cb0efc0db33aa"},
    {"XUIFrontEnd/menuHUD_3.xzp", 64636, "6158e42f5d51af668a38983b58244d8e02adc61a"},
    {"XUIFrontEnd/auto_save_game.xzp", 13477, "f9424b8cf1f8f1d7c0b144eab986067bd0880efe"},
    {"Local/cs-CZ/XUIFrontEnd/Scene.xzp", 5248074, "f27c81d01eedcc7cc9e181e7c61d5f0333f1d9a3"},
    {"Local/de-DE/XUIFrontEnd/Scene.xzp", 5250401, "bb7d8f7db13dcc5cecee62085a8e9f16111235bf"},
    {"Local/en-US/XUIFrontEnd/Scene.xzp", 5107207, "cd7c208a1e3b4fe98f6023770ec38a8a86f547b8"},
    {"Local/es-ES/XUIFrontEnd/Scene.xzp", 5253241, "a054b0e8a1d186492f7bdb0dd8dd05e2bbffb27b"},
    {"Local/es-LA/XUIFrontEnd/Scene.xzp", 5253241, "a054b0e8a1d186492f7bdb0dd8dd05e2bbffb27b"},
    {"Local/fr-FR/XUIFrontEnd/Scene.xzp", 5239691, "389d9db90d26360511113575c14cf4dea1eff4c5"},
    {"Local/hu-HU/XUIFrontEnd/Scene.xzp", 5239105, "a7b83d275d666fb7aafd4bb22624430975093a3c"},
    {"Local/it-IT/XUIFrontEnd/Scene.xzp", 5247766, "7fe16bfc2a51dad6f6e2642f587221d23e45d15b"},
    {"Local/ja-JP/XUIFrontEnd/Scene.xzp", 5070029, "4eb2f1921c36b3c5e176af16a000acfc25ce1bc4"},
    {"Local/ko-KR/XUIFrontEnd/Scene.xzp", 5085331, "b3ea5f9b3023ca7cfb10f7474fab8e00a7233b19"},
    {"Local/pl-PL/XUIFrontEnd/Scene.xzp", 5239581, "dc78e610ba31945b7e7775fb5f4cc4ed0b38d175"},
    {"Local/sk-SK/XUIFrontEnd/Scene.xzp", 5248074, "f27c81d01eedcc7cc9e181e7c61d5f0333f1d9a3"},
    {"Local/zh-TW/XUIFrontEnd/Scene.xzp", 5099131, "00d35dae22c8bac3f86c96ba4a05122f60f7508b"},
};
}
