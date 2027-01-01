"""Build an uncompressed PSB v3 with two original test sprites, no external assets."""
import struct
import zlib


def array(values):
    # PSB unsigned array, two-byte count and four-byte entries.
    return struct.pack(f"<BHB{len(values)}I", 14, len(values), 16, *values)


def name_table(keys):
    # Each ASCII prefix owns a disjoint row. Entry zero terminates a key.
    bases, parents, indices = [0], [0], []
    for key in keys:
        node = 0
        for code in key.encode("ascii") + b"\0":
            if not bases[node]:
                bases[node] = len(bases)
                bases.extend([0] * 128)
                parents.extend([0] * 128)
            child = bases[node] + code
            parents[child] = node
            node = child
        indices.append(node)
    return array(bases) + array(parents) + array(indices)


def sprite_psb():
    def icon(index):
        return dict(originX=16, originY=16, width=32, height=32, pixel=bytes([25, index]))

    def motion(name):
        frame = dict(time=0, type=2, content=dict(src="src/signal/" + name, coord=[0, 0, 0]))
        layer = dict(type=0, label="lamp", frameList=[frame, dict(time=60, type=0)], children=[])
        return dict(lastTime=60, loopTime=0, layer=[layer], priority=[dict(content=[0])], parameter=[])

    root = dict(spec="krkr", metadata=dict(base=dict(chara="Beacon", motion="idle"), scale=1),
                object=dict(Beacon=dict(type=0, motion=dict(idle=motion("off"), lit=motion("on")))),
                source=dict(signal=dict(type=0, icon=dict(off=icon(0), on=icon(1)))),
                screenSize=dict(originX=64, originY=64, width=128, height=128),
                stereovisionProfile=dict(dist_e2d=0, dist_eye=0, eye_angle_ltd=0, f_level=0, fov=0, len_disp=0))
    names, strings = {}, {}

    def encode(item):
        if isinstance(item, bytes):
            return item
        if isinstance(item, int):
            return struct.pack("<Bi", 8, item)
        if isinstance(item, str):
            return bytes([21, strings.setdefault(item, len(strings))])
        if isinstance(item, dict):
            prefix = b"!" + array([names.setdefault(key, len(names)) for key in item])
            item = item.values()
        else:
            prefix = b" "
        offsets, payload = [], bytearray()
        for value in item:
            offsets.append(len(payload))
            payload.extend(encode(value))
        return prefix + array(offsets) + payload

    entries = encode(root)
    blocks = bytearray()
    def append(data):
        position = 44 + len(blocks)
        blocks.extend(data)
        return position

    name_pos = append(name_table(names))
    entry_pos = append(entries)
    text, offsets = bytearray(), []
    for s in strings:
        offsets.append(len(text))
        text.extend(s.encode("ascii") + b"\0")
    strings_pos = append(array(offsets))
    text_pos = append(text)
    pixels = 32 * 32
    chunk_pos = append(array([0, 4 * pixels]))
    sizes_pos = append(array([4 * pixels] * 2))
    data_pos = append(b"".join(bytes([shade, shade, shade, 255]) * pixels for shade in (80, 224)))
    offsets = struct.pack("<8I", 44, name_pos, strings_pos, text_pos, chunk_pos, sizes_pos, data_pos, entry_pos)
    return b"PSB\0\x03\0\0\0" + offsets + struct.pack("<I", zlib.adler32(offsets)) + blocks
