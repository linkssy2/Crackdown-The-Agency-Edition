#pragma once
namespace gpu::texturedumper { struct Image; struct Level; }

namespace crackdown {
enum class Face { Sprite, Button, Focus, Left, Middle, Right, Ribbon, Panel, Map, Print,
                  Agency, Locked, OutOfReach, Muertos, ShaiGen, Volk };
void PaintInterface(Face face, gpu::texturedumper::Level& level, bool rgba);
void PaintHud(gpu::texturedumper::Image& image);
}
