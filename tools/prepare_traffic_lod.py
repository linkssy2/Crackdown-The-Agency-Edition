"""Build a private Max crowd overlay from the base game's own RW4 LOD3 vehicles.

Python stdlib only. Mount the returned crowd directory only for the supported
Max setting, after checking the complete sidecar. Never edit the source disc.
"""
import argparse
import hashlib
import math
import os
from pathlib import Path
import struct
import tempfile
import zlib


def check(ok, message):
    if not ok:
        raise ValueError(message)


def source(path, digest):
    data = path.read_bytes()
    check(hashlib.sha256(data).hexdigest() == digest, f'Unsupported {path.name}')
    return data


def u32(b, p):
    return struct.unpack_from('>I', b, p)[0]


def inflate(b, expected):
    stream = zlib.decompressobj()
    data = stream.decompress(b, expected+1)
    check(stream.eof and len(data) == expected, 'Unexpected resource length')
    return data


def car_lod3(meta, res, name, model):
    # The "Ren_cVehicle" catalogue gives compressed and sector-padded lengths.
    key = (name+'\0').encode('utf-16le')
    i = meta.index(key)
    check(meta[i+256:i+282] == 'Ren_cVehicle\0'.encode('utf-16le'), 'Wrong catalogue')
    start, unpacked, padded, size = struct.unpack_from('<QIII', meta, i+320)
    check(0 < size <= padded and start+padded <= len(res) and 0 < unpacked < 2**22, 'Bad vehicle block')
    block = inflate(res[start+padded-size:start+padded], unpacked)
    p = meta.index((model+'\0').encode('ascii'))
    check(meta[p+75:p+75+len(key)] == key, 'LOD3 belongs to another vehicle')
    off, magic, length = struct.unpack_from('<I4sI', meta, p+0x14b)
    check(magic == b'RX2\0' and 0 < length <= len(block)-off, 'Wrong resource record')
    return block[off:off+length]


def unpack_rw4(b):
    check(b[:8] == b'\x89RW4xb2\0', 'Wrong mesh format')
    toc, count = u32(b, 48), u32(b, 32)
    sections = []
    for i in range(count):
        pos, _, n, _, tag = struct.unpack_from('>5I', b, toc+20*i)
        check(n <= len(b)-pos, 'Section bounds')
        sections.append((u32(b, 0x74+4*tag), b[pos:pos+n]))

    def get(i, kind):
        check(i < len(sections) and sections[i][0] == kind, 'Unexpected section type')
        return sections[i][1]

    for kind, part in sections:
        if kind != 0x2000c:
            continue
        transform = struct.unpack_from('>16f', part, 144)
        for j in range(u32(part, 4)):
            draw = 0x2d8 if not j else 0x36c+160*(j-1)
            tag, nv, first, ni, ib, vb = struct.unpack_from('>6I', part, draw)
            vi, ii = get(vb, 0x20005), get(ib, 0x20007)
            check(tag == 0x180001 and first == 0 and u32(vi, 36) == nv and
                  u32(vi, 32) >> 16 == 20 and u32(ii, 32) == ni, 'Unexpected draw')
            vertices = get(u32(vi, 24) >> 2, 0)
            indices = struct.unpack_from(f'>{ni}H', get(u32(ii, 24), 0))
            check(len(vertices) >= nv*20 and all(x == 65535 or x < nv for x in indices), 'Buffer bounds')
            tex = u32(part, draw-16 if j else 0x130)
            descriptor = get(tex, 0x20003)
            fetch, wh = struct.unpack_from('>II', descriptor, 32)
            check(fetch & 0xfff == 0x52 and u32(descriptor, 28) == 0x81000002, 'Expected tiled BC1')
            w, h = 1+(wh & 8191), 1+((wh >> 13) & 8191)
            yield transform, vertices, indices, tex, (get(fetch >> 12, 0), w, h)


def tile_offset(x, y):
    # sdk/runtime/gpu/xenos_format.cpp TiledOffset2D for one 32x32 tile of BC1 blocks.
    micro = ((x & 7)+((y & 6) << 2)) << 3
    offset = ((micro & ~15) << 1)+(micro & 15)+((y & 8) << 6)+((y & 1) << 4)
    pipe = (((y & 8) >> 2)+(x >> 3)) & 3
    return ((offset & ~511) << 3)+((offset & 448) << 2)+(offset & 63)+((y & 16) << 7)+(pipe << 6)


def texture_atlas(dds, size, layout, textures):
    check(dds[:4] == b'DDS ' and dds[84:88] == b'DXT1' and len(dds) == 8320, 'Unexpected DDS')
    result = bytearray(dds[:128])+bytearray(size*size//2)
    struct.pack_into('<IIII', result, 8, 0x81007, size, size, size*size//2)
    for tex, (x0, y0, width, height, u0, v0) in layout.items():
        raw, w, h = textures[tex]
        check(len(raw) == 8192 and x0+width <= size and y0+height <= size, 'Texture bounds')
        for y in range(y0, y0+height, 4):
            for x in range(x0, x0+width, 4):
                src = tile_offset((x-u0) % w//4, (y-v0) % h//4)
                dst = 128+(y*size//16+x//4)*8
                words = struct.unpack_from('>4H', raw, src)
                struct.pack_into('<4H', result, dst, *words)
    return result


def sub(a, b):
    return tuple(x-y for x,y in zip(a,b))


def scale(a, k):
    return tuple(x*k for x in a)


def dot(a, b):
    return sum(x*y for x,y in zip(a,b))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def unit(a):
    n = math.sqrt(dot(a,a))
    check(n > 1e-7, 'Zero length normal')
    return scale(a, 1/n)


def pack_normal(n):
    return sum((round(v*511) & 1023) << (10*i) for i,v in enumerate(unit(n)))


def triangles(indices):
    strip = []
    for i in indices:
        if i == 65535:
            strip.clear()
            continue
        strip.append(i)
        if len(strip) >= 3 and len(set(strip[-3:])) == 3:
            a, b, c = strip[-3:]
            yield (a,b,c) if len(strip) % 2 else (b,a,c)


def tangent_basis(positions, uvs, normals, indices):
    # Keep the original normal at each UV seam. Use the largest non-degenerate
    # UV triangle at the seam for tangent and binormal.
    weights = [0.0]*len(positions)
    directions = [None]*len(positions)
    for i,j,k in triangles(indices):
        e, f = sub(positions[j], positions[i]), sub(positions[k], positions[i])
        a, b = sub(uvs[j], uvs[i]), sub(uvs[k], uvs[i])
        det = a[0]*b[1]-a[1]*b[0]
        if abs(det) < 1e-9:
            continue
        t = scale(sub(scale(e,b[1]), scale(f,a[1])), 1/det)
        v = scale(sub(scale(f,a[0]), scale(e,b[0])), 1/det)
        for ix in i,j,k:
            n = normals[ix]
            tangent = sub(t, scale(n, dot(t,n)))
            if abs(det) <= weights[ix] or dot(tangent,tangent) < 1e-10:
                continue
            binormal = cross(n,tangent)
            directions[ix] = tangent, scale(binormal, -1 if dot(binormal,v)<0 else 1)
            weights[ix] = abs(det)
    for n, basis in zip(normals, directions):
        if not basis:
            t = cross(n,(1,0,0) if abs(n[0]) < .8 else (0,1,0))
            basis = t, cross(n,t)
        yield tuple(map(pack_normal, (n,*basis)))


# Atlas rectangles include wrap gutters. The original van body repeats its
# 128x128 texture over more than six periods along each axis.
SALOON = {23:(0,0,144,144,8,8), 24:(144,0,80,80,152,8), 25:(144,80,48,20,152,88)}
VAN = {25:(0,0,832,832,352,352), 0:(832,0,144,144,840,8),
       28:(832,144,48,48,840,152), 26:(832,192,48,20,840,200), 29:(832,212,144,144,840,220)}


def convert(rw, native, dds, layout, size):
    pos, normals, uvs, indices, textures = [], [], [], [], {}
    for matrix, vertices, strip, tex, texture in unpack_rw4(rw):
        if indices:
            indices.append(65535)
        textures[tex] = texture
        _, w, h = texture
        x, y, width, height, u0, v0 = layout[tex]
        remap = {}
        uv_tiles = {}
        for index in strip:
            if index == 65535:
                indices.append(index)
                continue
            if index not in remap:
                remap[index] = len(pos)
                px,py,pz,packed,u,v = struct.unpack_from('>fffIee', vertices, 20*index)
                n = tuple((((packed >> r) & 1023)^512)-512 for r in (0,10,20))
                pos.append(tuple(dot((px,py,pz,1), matrix[j::4]) for j in range(3)))
                normals.append(unit(tuple(dot(n, matrix[j::4]) for j in range(3))))
                if tex == 29:
                    # The van wheel material has disjoint strips in adjacent
                    # UV tiles. Move only complete triangles to the same tile.
                    uv_tiles[index] = math.floor(u), math.floor(v)
                    u,v = u % 1, v % 1
                au, av = u0+w*u, v0+h*v
                check(x+4 <= au <= x+width-4 and y+4 <= av <= y+height-4, 'Atlas gutter')
                uvs.append((au/size,av/size))
            indices.append(remap[index])
        if uv_tiles:
            check(all(uv_tiles[i] == uv_tiles[j] == uv_tiles[k] for i,j,k in triangles(strip)), 'Cross-tile triangle')
    check(textures.keys() == layout.keys(), 'Unmatched materials')
    # The guest normalizes minimum Y to zero. Centre XZ on the original proxy
    # because the near van's origin sits well ahead of its geometric centre.
    nv = u32(native,36)
    old = [struct.unpack_from('>fff',native,64+i*28) for i in range(nv)]
    def center(points):
        return tuple((min(v)+max(v))*.5 for v in zip(*points))
    shift = sub(center(pos), center(old))
    count = len(pos)
    start = (64+count*28+15) & ~15
    check(count < 65535 and len(indices) < 65535, 'Mesh limits')
    mesh = bytearray(native[:64])+bytearray(start-64)
    struct.pack_into('>4I',mesh,32,64,count,start,len(indices))
    for i, basis in enumerate(tangent_basis(pos, uvs, normals, indices)):
        struct.pack_into('>fffIIIee',mesh,64+i*28,*sub(pos[i],shift),*basis,*uvs[i])
    mesh.extend(struct.pack(f'>{len(indices)}H', *indices))
    return mesh, texture_atlas(dds,size,layout,textures)


def build(root):
    ccf = source(root/'crowd/crowdConcat.ccf', '344d8ebcb3605d5e637e485a48944afc00e318aa3d3177a36e0c371adad66289')
    meta = inflate(source(root/'global.dff', '54a82f04822b2dcc00a386631ef7f7d390d7ac9882ecc54fb9ff1f970c45d925'), 51206014)
    res = source(root/'Streaming/global.resblock','2104eb506451ea35d9e7c1fce44129ee57fd65c227a203eb188cda7262616e1a')
    out = bytearray(ccf)
    for slot,name,model,layout,size in (
        (6,'Ren_CIV_001_Saloon','CIV_001_LOD3_SALOON.dff',SALOON,256),
        (10,'Ren_CIV_022_BoxVan','CIV_022_LOD3_BoxVan.dff',VAN,1024)):
        rw = car_lod3(meta,res,name,model)
        def entry(ix):
            off,n = struct.unpack_from('>II',ccf,8*ix)
            return ccf[off:off+n]
        mesh,dds = convert(rw,entry(slot),entry(slot+1),layout,size)
        for idx, data in ((slot,mesh),(slot+1,dds)):
            out.extend(bytes(-len(out)%16))
            struct.pack_into('>II',out,idx*8,len(out),len(data))
            out.extend(data)
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--assets', type=Path, default=Path('assets'))
    parser.add_argument('--output', type=Path, required=True, help='Private overlay directory')
    args = parser.parse_args()
    target = args.output/'crowdConcat.ccf'
    check(not target.resolve().is_relative_to(args.assets.resolve()), 'Refusing a write in source assets')
    result = build(args.assets)
    args.output.mkdir(exist_ok=True,parents=True)
    with tempfile.NamedTemporaryFile(dir=args.output,delete=False) as temp:
        temp.write(result)
    try:
        os.replace(temp.name,target)
    finally:
        Path(temp.name).unlink(missing_ok=True)
    print(f'{target}: {len(result)} bytes SHA1={hashlib.sha1(result).hexdigest()}')


if __name__ == '__main__':
    main()
