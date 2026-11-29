"""Portraits of McBurn and Duvalie for Trails of Cold Steel II, made from Trails into Reverie.

Run on the player's machine (both games installed): reads Reverie's assets.pka and CS2's own
packages (Crow's are the templates), writes NEW packages into CS2's data/asset/D3D11 folder
under new names. No existing game file is changed, and no image is stored in this repository.

    python scripts/make_portraits.py [--preview DIR] [--out DIR] [--cs2 DIR] [--reverie DIR]

Needs: Python 3, Pillow, lz4 (pip install pillow lz4).

Formats (see docs/PERSONNAGES-ENNEMIS.md):
- .pkg: u32 0, u32 n, n entries of 0x50 bytes (name[0x40], size, stored size, offset, flags);
  flag 1 = Falcom LZ, 2 = 4-byte checksum first. Written back uncompressed (flags 0): the
  game's own packages are all compressed, which tells them apart from the ones made here.
- .phyre texture: header, then pixels bottom-up (RGBA8, ARGB8 = BGRA in memory, DXT5, BC7).
- Reverie assets.pka: package directory -> files by SHA-256 -> {offset, sizes, type 4 = LZ4}.
"""
import argparse
import io
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

CS2 = r'G:\SteamLibrary\steamapps\common\Trails of Cold Steel II'
REVERIE = r'G:\SteamLibrary\steamapps\common\The Legend of Heroes Trails into Reverie'
NUL = bytes(1)

# CS2 character id, CS2 model number, Reverie character number, display name
CHARS = [
    (27, '071', '034', 'McBurn'),
    (29, '073', '035', 'Duvalie'),
]
CROW_ID, CROW_MODEL = '023', '018'  # templates


# --- CS2 packages ------------------------------------------------------------------------

def falcom_decompress(src):
    usize, csize, marker = struct.unpack_from('<III', src, 0)
    out = bytearray()
    i = 12
    while i < csize:
        b = src[i]
        if b != marker:
            out.append(b)
            i += 1
            continue
        o = src[i + 1]
        if o == marker:
            out.append(marker)
            i += 2
            continue
        if o > marker:
            o -= 1
        n = src[i + 2]
        i += 3
        start = len(out) - o
        for k in range(n):
            out.append(out[start + k])
    if len(out) != usize:
        raise ValueError('bad Falcom LZ data')
    return bytes(out)


def read_pkg(path):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 4)[0]
    files = []
    for k in range(n):
        o = 8 + k * 0x50
        name = d[o:o + 0x40].split(NUL)[0].decode()
        usize, csize, off, flags = struct.unpack_from('<4I', d, o + 0x40)
        raw = d[off:off + csize]
        if flags & 2:
            raw = raw[4:]
        files.append((name, falcom_decompress(raw) if flags & 1 else raw))
    return files


def write_pkg(path, files):
    off = 8 + 0x50 * len(files)
    table, blobs = b'', b''
    for name, data in files:
        table += name.encode().ljust(0x40, NUL) + struct.pack('<4I', len(data), len(data), off + len(blobs), 0)
        blobs += data
    with open(path, 'wb') as f:
        f.write(struct.pack('<II', 0, len(files)) + table + blobs)


def is_game_file(path):
    """The game's packages are compressed; the ones made here are not (flags 0)."""
    if not os.path.exists(path):
        return False
    d = open(path, 'rb').read(8 + 0x50)
    return len(d) < 8 + 0x50 or struct.unpack_from('<I', d, 8 + 0x4C)[0] != 0


# --- textures ----------------------------------------------------------------------------

BLOCK = {b'RGBA8': (1, 4), b'ARGB8': (1, 4), b'DXT1': (4, 8), b'DXT5': (4, 16), b'BC5': (4, 16), b'BC7': (4, 16)}
DXGI = {b'BC7': 98, b'DXT5': 77, b'DXT1': 71, b'BC5': 83}


def level_size(fmt, w, h):
    blk, n = BLOCK[fmt]
    return w * h * n if blk == 1 else max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * n


def chain(fmt, w, h, mips):
    total = 0
    for _ in range(mips):
        total += level_size(fmt, w, h)
        w, h = max(1, w // 2), max(1, h // 2)
    return total


def tex_info(tex):
    p = tex.rfind(b'PTexture2D' + NUL)
    fmt = tex[p + 11:tex.index(NUL, p + 11)]
    q = max(tex.rfind(b'.dds' + NUL), tex.rfind(b'.png' + NUL))
    starts = (list(range(q, min(p, q + 200))) if q > 0 else []) + list(range(0x200, p))
    for o in starts:
        w, h = struct.unpack_from('<II', tex, o)
        if not (4 <= w <= 4096 and 4 <= h <= 4096) or (w & (w - 1)) or (h & (h - 1)):
            continue
        for mips in range(1, 14):
            hl = len(tex) - chain(fmt, w, h, mips)
            if 2000 <= hl <= 3000:
                return fmt, w, h, mips, hl
    raise ValueError('texture size not found')


def tex_decode(tex):
    fmt, w, h, mips, hl = tex_info(tex)
    data = tex[hl:hl + level_size(fmt, w, h)]
    if fmt in (b'RGBA8', b'ARGB8'):
        im = Image.frombytes('RGBA', (w, h), data, 'raw', 'RGBA' if fmt == b'RGBA8' else 'BGRA')
    else:  # through a DDS (DX10) header, which Pillow decodes
        hdr = struct.pack('<4sIIIIIII44s', b'DDS ', 124, 0x1007, h, w, len(data), 0, 1, NUL * 44)
        hdr += struct.pack('<II4sIIIII', 32, 4, b'DX10', 0, 0, 0, 0, 0)
        hdr += struct.pack('<IIIII', 0x1000, 0, 0, 0, 0)
        hdr += struct.pack('<IIIII', DXGI[fmt], 3, 0, 1, 0)
        im = Image.open(io.BytesIO(hdr + data)).convert('RGBA')
    return im.transpose(Image.FLIP_TOP_BOTTOM)


def dxt5_block(px):
    """16 RGBA pixels -> one DXT5 block (simple range fit)."""
    alphas = [p[3] for p in px]
    a0, a1 = max(alphas), min(alphas)
    if a0 == a1:
        aidx = [0] * 16
    else:  # a0 > a1: codes 0 = a0, 1 = a1, 2..7 interpolated
        pal = [a0, a1] + [((7 - k) * a0 + k * a1) // 7 for k in range(1, 7)]
        aidx = [min(range(8), key=lambda k: abs(pal[k] - a)) for a in alphas]
    abits = 0
    for k, v in enumerate(aidx):
        abits |= v << (3 * k)
    lum = [p[0] * 3 + p[1] * 6 + p[2] for p in px]
    hi, lo = px[lum.index(max(lum))], px[lum.index(min(lum))]

    def c565(c):
        return ((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)

    def rgb(v):
        return ((v >> 11) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
    c0, c1 = c565(hi), c565(lo)
    if c0 < c1:
        c0, c1 = c1, c0
    if c0 == c1:
        cidx = [0] * 16
    else:
        e0, e1 = rgb(c0), rgb(c1)
        pal = [e0, e1, tuple((2 * a + b) // 3 for a, b in zip(e0, e1)), tuple((a + 2 * b) // 3 for a, b in zip(e0, e1))]
        cidx = [min(range(4), key=lambda k: sum((pal[k][j] - p[j]) ** 2 for j in range(3))) for p in px]
    cbits = 0
    for k, v in enumerate(cidx):
        cbits |= v << (2 * k)
    return struct.pack('<BB', a0, a1) + abits.to_bytes(6, 'little') + struct.pack('<HHI', c0, c1, cbits)


def encode_level(im, fmt):
    im = im.transpose(Image.FLIP_TOP_BOTTOM)  # stored bottom-up
    if fmt == b'RGBA8':
        return im.tobytes('raw', 'RGBA')
    if fmt == b'ARGB8':
        return im.tobytes('raw', 'BGRA')
    if fmt == b'DXT5':
        w, h = im.size
        p = im.load()
        out = bytearray()
        for by in range(0, max(4, h), 4):
            for bx in range(0, max(4, w), 4):
                out += dxt5_block([p[min(w - 1, bx + i % 4), min(h - 1, by + i // 4)] for i in range(16)])
        return bytes(out)
    raise ValueError(fmt)


def build(template, tokens, image, out_dir, new_symbol):
    """Template package (Crow's) -> new package: names swapped (same length), pixels replaced."""
    out = []
    for name, data in read_pkg(template):
        for old, new in tokens:
            assert len(old) == len(new), (old, new)
            name = name.replace(old.decode(), new.decode())
            data = data.replace(old, new)
        if name.endswith('.phyre'):
            fmt, w, h, mips, hl = tex_info(data)
            level = image if image.size == (w, h) else image.resize((w, h), Image.LANCZOS)
            pixels = b''
            for _ in range(mips):
                pixels += encode_level(level, fmt)
                level = level.resize((max(1, level.size[0] // 2), max(1, level.size[1] // 2)), Image.LANCZOS)
            assert len(pixels) == len(data) - hl
            data = data[:hl] + pixels
        out.append((name, data))
    path = os.path.join(out_dir, new_symbol + '.pkg')
    write_pkg(path, out)
    return path


# --- Reverie -----------------------------------------------------------------------------

class Pka:
    def __init__(self, path):
        self.f = open(path, 'rb')
        magic, npk = struct.unpack('<II', self.f.read(8))
        if magic != 0x7FF7CF0D:
            raise ValueError('not a Reverie assets.pka')
        self.pkgs = {}
        for _ in range(npk):
            name = self.f.read(32).split(NUL)[0].decode()
            n = struct.unpack('<I', self.f.read(4))[0]
            self.pkgs[name] = [(self.f.read(64).split(NUL)[0].decode(), self.f.read(32)) for _ in range(n)]
        n = struct.unpack('<I', self.f.read(4))[0]
        self.table = {}
        for _ in range(n):
            sha = self.f.read(32)
            self.table[sha] = struct.unpack('<QIII', self.f.read(20))

    def texture(self, package):
        import lz4.block
        for fname, sha in self.pkgs[package + '.pkg']:
            if fname.endswith('.phyre'):
                off, csize, usize, ctype = self.table[sha]
                self.f.seek(off)
                raw = self.f.read(csize)
                data = lz4.block.decompress(raw, uncompressed_size=usize) if ctype == 4 else raw
                return tex_decode(data)
        raise KeyError(package)


# --- composition -------------------------------------------------------------------------

def font(size, italic=False):
    name = 'georgiaz.ttf' if italic else 'georgiab.ttf'
    return ImageFont.truetype(os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', name), size)


def opaque_box(im, thr=16):
    return im.getchannel('A').point(lambda a: 255 if a > thr else 0).getbbox()


def head(im):
    """Top of the head and its horizontal centre (from the silhouette)."""
    a = im.getchannel('A').point(lambda v: 255 if v > 32 else 0)
    x0, y0, x1, y1 = a.getbbox()
    b = a.crop((0, y0, im.size[0], y0 + max(8, (y1 - y0) // 10))).getbbox()
    return y0, (b[0] + b[2]) // 2 if b else (x0 + x1) // 2


def fit(src, box_w, box_h, cover=False):
    s = (max if cover else min)(box_w / src.size[0], box_h / src.size[1])
    return src.resize((max(1, round(src.size[0] * s)), max(1, round(src.size[1] * s))), Image.LANCZOS)


def paste_center(dst, src, box):
    x0, y0, x1, y1 = box
    im = fit(src, x1 - x0, y1 - y0)
    dst.alpha_composite(im, (x0 + (x1 - x0 - im.size[0]) // 2, y0 + (y1 - y0 - im.size[1]) // 2))


def masked(src, box, shape):
    """src covering box on a dark background, cut to an ellipse or a rounded rectangle."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    im = fit(src, w, h, cover=True)
    im = im.crop(((im.size[0] - w) // 2, 0, (im.size[0] - w) // 2 + w, h))
    mask = Image.new('L', (w, h), 0)
    d = ImageDraw.Draw(mask)
    if shape == 'ellipse':
        d.ellipse((0, 0, w - 1, h - 1), fill=255)
    else:
        d.rounded_rectangle((0, 0, w - 1, h - 1), radius=min(w, h) // 4, fill=255)
    back = Image.new('RGBA', (w, h), (36, 34, 40, 235))
    back.alpha_composite(im)
    back.putalpha(Image.composite(back.getchannel('A'), Image.new('L', (w, h), 0), mask))
    return back


def text_image(text, size, top, bottom, outline, italic=False, stroke=2):
    f = font(size, italic)
    l, t, r, b = f.getbbox(text, stroke_width=stroke)
    w, h = r - l + 4, b - t + 4
    shape = Image.new('L', (w, h), 0)
    ImageDraw.Draw(shape).text((2 - l, 2 - t), text, font=f, fill=255)
    edge = Image.new('L', (w, h), 0)
    ImageDraw.Draw(edge).text((2 - l, 2 - t), text, font=f, fill=255, stroke_width=stroke, stroke_fill=255)
    grad = Image.new('RGBA', (w, h))
    for y in range(h):
        k = y / max(1, h - 1)
        grad.paste(tuple(round(a + (c - a) * k) for a, c in zip(top, bottom)) + (255,), (0, y, w, y + 1))
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    out.paste(Image.new('RGBA', (w, h), outline + (255,)), (0, 0), edge)
    out.paste(grad, (0, 0), shape)
    return out


def compose(rev, rnum, name):
    """-> {kind: upright RGBA image} for one character."""
    st = rev.texture('I_ST_C' + rnum)          # 2048 full body
    fc = rev.texture('I_FC_C' + rnum)          # 1024 x 256 sheet: faces + name
    out = {}

    # Formation portrait: full body, same framing as the game's (1024).
    out['CHR'] = st.resize((1024, 1024), Image.LANCZOS)

    # Bust: the full body at twice the size, head at a third of the height, name underneath.
    top, hx = head(st)
    bust = Image.new('RGBA', (1024, 1024), (0, 0, 0, 0))
    bust.alpha_composite(st, (532 - hx, int(0.36 * 1024) - top))
    label = text_image(name, 58, (255, 255, 255), (225, 225, 235), (30, 30, 40), italic=True, stroke=3)
    lx, ly = (1024 - label.size[0]) // 2, int(0.80 * 1024)
    bust.alpha_composite(Image.new('RGBA', (label.size[0] + 60, 3), (235, 235, 245, 220)),
                         (lx - 30, ly + label.size[1] + 2))
    bust.alpha_composite(label, (lx, ly))
    out['CHR_BU'] = bust

    # Face sheet (256), in the boxes of Crow's sheet.
    sheet = Image.new('RGBA', (256, 256), (0, 0, 0, 0))
    big = fc.crop((817, 2, 1019, 159))       # large face
    face = fc.crop((165, 3, 315, 123))       # face cut-out
    small = fc.crop((414, 86, 500, 138))     # small face
    upper = st.crop((hx - 260, max(0, top - 40), hx + 260, max(0, top - 40) + 1040))  # head and shoulders
    sheet.alpha_composite(masked(big, (4, 30, 178, 157), 'ellipse'), (4, 30))
    sheet.alpha_composite(masked(upper, (194, 5, 253, 124), 'card'), (194, 5))
    paste_center(sheet, small, (193, 129, 223, 159))
    vname = text_image(name, 22, (245, 232, 190), (190, 160, 100), (40, 35, 30)).rotate(-90, expand=True)
    paste_center(sheet, vname, (228, 132, 254, 254))
    paste_center(sheet, face, (2, 163, 109, 255))
    paste_center(sheet, face, (136, 174, 206, 242))
    out['CHR_F'] = sheet

    # Battle: faces (same layout in both games), name plate, S-craft cut-ins.
    out['BTLFN'] = rev.texture('I_BTLFC' + rnum)
    plate = Image.new('RGBA', (128, 32), (0, 0, 0, 0))
    pname = fit(text_image(name, 19, (248, 238, 205), (200, 170, 110), (30, 25, 20)), 110, 28)
    plate.alpha_composite(pname, (14, (32 - pname.size[1]) // 2))
    out['BTLNN'] = plate
    cb = rev.texture('I_BTLCBC' + rnum)      # 2048 bust
    _, x = head(cb)
    left = max(0, min(cb.size[0] - 1024, x - 512))
    out['BTLCBN'] = cb.crop((left, 0, left + 1024, cb.size[1])).resize((512, 1024), Image.LANCZOS)
    ce = rev.texture('I_BTLCEC' + rnum)      # 2048 x 512 eyes
    out['BTLCEN'] = ce.crop((0, ce.size[1] // 4, ce.size[0], ce.size[1] // 4 + 256))
    return out


def targets(cid, model):
    """kind -> (Crow's template package, [(old, new) names of equal length])."""
    c2, cid3, crow2, m, cm = cid[-2:].encode(), cid.encode(), CROW_ID[-2:].encode(), model.encode(), CROW_MODEL.encode()
    crow3 = CROW_ID.encode()
    t = {
        'CHR': ('I_CHR_' + CROW_ID, [(b'I_CHR_' + crow3, b'I_CHR_' + cid3), (b'ch' + crow2 + b'.png', b'ch' + c2 + b'.png')]),
        'CHR_BU': ('I_CHR_BU_' + CROW_ID, [(b'I_CHR_BU_' + crow3, b'I_CHR_BU_' + cid3), (b'chbu' + crow2, b'chbu' + c2)]),
        'CHR_F': ('I_CHR_F_' + CROW_ID, [(b'I_CHR_F_' + crow3, b'I_CHR_F_' + cid3), (b'chf_' + crow2, b'chf_' + c2)]),
    }
    for kind in ('BTLFN', 'BTLNN', 'BTLCBN', 'BTLCEN'):
        k = kind.encode()
        t[kind] = ('I_' + kind + CROW_MODEL, [(b'I_' + k + cm, b'I_' + k + m), (k.lower() + cm, k.lower() + m)])
    return t


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--cs2', default=CS2)
    ap.add_argument('--reverie', default=REVERIE)
    ap.add_argument('--preview', help='also save the composed images as PNG in this folder')
    ap.add_argument('--out', help='output folder (default: CS2 data/asset/D3D11)')
    args = ap.parse_args()
    assets = os.path.join(args.cs2, 'data', 'asset', 'D3D11')
    out_dir = args.out or assets
    rev = Pka(os.path.join(args.reverie, 'data', 'asset', 'D3D11', 'assets.pka'))
    made = 0
    for cid, model, rnum, name in CHARS:
        images = compose(rev, rnum, name)
        t = targets('%03d' % cid, model)
        for kind, im in images.items():
            if args.preview:
                os.makedirs(args.preview, exist_ok=True)
                im.save(os.path.join(args.preview, '%s_%s.png' % (name, kind)))
            template, tokens = t[kind]
            symbol = tokens[0][1].decode()
            if is_game_file(os.path.join(out_dir, symbol + '.pkg')):
                print('  skipped (a game file with this name exists):', symbol)
                continue
            build(os.path.join(assets, template + '.pkg'), tokens, im, out_dir, symbol)
            made += 1
            print('  ' + symbol)
    print('%d packages written to %s' % (made, out_dir))


if __name__ == '__main__':
    sys.exit(main())
