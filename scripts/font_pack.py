#!/usr/bin/env python3
"""Build a bounded PSP glyph atlas from HTML text and optional emoji font fallback."""
import argparse
import html
import math
import os
import re
from html.parser import HTMLParser
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

EMOJI_PUA_BASE = 0xF0000
EMOJI_PUA_COUNT = 0xFFFE
EMOJI_MODIFIERS = range(0x1F3FB, 0x1F400)
EMOJI_IGNORABLE = {0x200D, 0xFE0E, 0xFE0F}

def is_emoji_base(ch):
    cp = ord(ch)
    return (0x1F000 <= cp <= 0x1FAFF or 0x2300 <= cp <= 0x23FF or
            0x2600 <= cp <= 0x27BF or 0x2B00 <= cp <= 0x2BFF or
            0x1F1E6 <= cp <= 0x1F1FF or
            cp in {0x00A9, 0x00AE, 0x203C, 0x2049, 0x2122, 0x2139,
                   0x3030, 0x303D, 0x3297, 0x3299})

def is_emoji_ignorable(cp):
    return cp in EMOJI_IGNORABLE or cp in EMOJI_MODIFIERS or 0xE0020 <= cp <= 0xE007F

def _consume_extensions(text, i):
    while i < len(text):
        cp = ord(text[i])
        if cp in (0xFE0E, 0xFE0F, 0x20E3) or cp in EMOJI_MODIFIERS or 0xE0020 <= cp <= 0xE007F:
            i += 1
        else:
            break
    return i

def emoji_clusters(text):
    """Yield (cluster, is_emoji); ZWJ/variation/modifier tails attach to one emoji."""
    i = 0
    while i < len(text):
        start = i
        ch = text[i]
        if is_emoji_base(ch):
            i += 1
            cp = ord(ch)
            if 0x1F1E6 <= cp <= 0x1F1FF and i < len(text) and 0x1F1E6 <= ord(text[i]) <= 0x1F1FF:
                i += 1
            i = _consume_extensions(text, i)
            while i + 1 < len(text) and ord(text[i]) == 0x200D and is_emoji_base(text[i + 1]):
                i += 2
                i = _consume_extensions(text, i)
            yield text[start:i], True
        else:
            i += 1
            yield ch, False

def emoji_key(cluster):
    """Stable C/Python-compatible FNV-1a mapping into supplementary private use."""
    h = 2166136261
    for byte in cluster.encode('utf-8'):
        h = ((h ^ byte) * 16777619) & 0xFFFFFFFF
    return EMOJI_PUA_BASE + h % EMOJI_PUA_COUNT

class TextCollector(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.hidden = 0
        self.parts = []
    def handle_starttag(self, tag, attrs):
        if tag.lower() in ('script', 'style'):
            self.hidden += 1
    def handle_endtag(self, tag):
        if tag.lower() in ('script', 'style') and self.hidden:
            self.hidden -= 1
    def handle_data(self, data):
        if not self.hidden:
            self.parts.append(data)

def cstr(s):
    return ','.join('0x%02X' % b for b in s.encode('utf-8') + b'\0')

def resolve_emoji_font(explicit=None):
    candidate = explicit or os.environ.get('WEB2PSP_EMOJI_FONT')
    if candidate:
        path = Path(candidate).expanduser()
        if not path.is_file():
            raise SystemExit(f'Emoji font not found: {path}')
        return path
    for path in (Path('/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf'),
                 Path('/usr/share/fonts/opentype/noto/NotoColorEmoji.ttf')):
        if path.is_file():
            return path
    return None

def load_emoji_font(path):
    errors = []
    for size in (109, 128, 96, 72, 48, 32, 24, 18):
        try:
            return ImageFont.truetype(str(path), size)
        except OSError as exc:
            errors.append(str(exc))
    raise SystemExit(f'Cannot rasterize emoji font {path}: {errors[-1] if errors else "unsupported font"}')

def rasterize_emoji(cluster, font, cell=22):
    bbox = font.getbbox(cluster)
    w, h = max(1, bbox[2] - bbox[0]), max(1, bbox[3] - bbox[1])
    src = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    draw = ImageDraw.Draw(src)
    try:
        draw.text((-bbox[0], -bbox[1]), cluster, font=font, embedded_color=True)
    except TypeError:
        draw.text((-bbox[0], -bbox[1]), cluster, font=font, fill=(255, 255, 255, 255))
    ink = src.getbbox()
    if not ink:
        return Image.new('RGBA', (1, 1), (0, 0, 0, 0))
    src = src.crop(ink)
    scale = min(cell / src.width, cell / src.height)
    size = (max(1, round(src.width * scale)), max(1, round(src.height * scale)))
    return src.resize(size, Image.Resampling.LANCZOS)

def collect_glyphs(text):
    ordinary = set(' ?•…0123456789')
    clusters = {}
    for part, is_emoji in emoji_clusters(text):
        if is_emoji:
            key = emoji_key(part)
            if key in clusters and clusters[key] != part:
                raise SystemExit('Emoji sequence hash collision; simplify the project emoji set.')
            clusters[key] = part
        elif part and not is_emoji_ignorable(ord(part)) and ord(part) >= 32:
            ordinary.add(part)
    return sorted(ord(ch) for ch in ordinary), clusters

def collect_project_emojis(root, clusters):
    extensions = {'.html', '.htm', '.js', '.mjs', '.css', '.json', '.txt', '.xml', '.svg'}
    ignored = {'.git', 'node_modules', '.venv', 'venv', '__pycache__', 'output'}
    for path in Path(root).rglob('*'):
        if not path.is_file() or path.suffix.lower() not in extensions or any(part in ignored for part in path.parts):
            continue
        try:
            text = path.read_text(encoding='utf-8', errors='replace')
        except OSError:
            continue
        for cluster, is_emoji in emoji_clusters(text):
            if is_emoji:
                key = emoji_key(cluster)
                if key in clusters and clusters[key] != cluster:
                    raise SystemExit('Emoji sequence hash collision; simplify the project emoji set.')
                clusters[key] = cluster

def collect_runtime_literals(root, codepoints, emoji_map):
    """Pack user-visible text stored in JS literals, not only HTML text nodes."""
    extensions = {'.html', '.htm', '.js', '.mjs'}
    ignored = {'.git', 'node_modules', '.venv', 'venv', '__pycache__', 'output'}
    literal = re.compile(r"([\"'`])((?:\\.|.)*?)\1", re.S)
    for path in Path(root).rglob('*'):
        if not path.is_file() or path.suffix.lower() not in extensions or any(part in ignored for part in path.parts):
            continue
        try:
            source = path.read_text(encoding='utf-8', errors='replace')
        except OSError:
            continue
        for match in literal.finditer(source):
            for cluster, is_emoji in emoji_clusters(match.group(2)):
                if is_emoji:
                    key = emoji_key(cluster)
                    if key in emoji_map and emoji_map[key] != cluster:
                        raise SystemExit('Emoji sequence hash collision; simplify the project emoji set.')
                    emoji_map[key] = cluster
                elif cluster and not is_emoji_ignorable(ord(cluster)) and ord(cluster) >= 32:
                    codepoints.add(ord(cluster))

def build(html_path, font_path, out_dir, emoji_font_path=None, max_glyphs=440):
    raw = Path(html_path).read_bytes()
    if len(raw) > 65535:
        raise SystemExit('HTML page exceeds supported 64 KiB embed limit')
    text = raw.decode('utf-8', errors='replace')
    collector = TextCollector()
    collector.feed(text)
    collector.close()
    codepoints, emoji_map = collect_glyphs(''.join(collector.parts))
    codepoints = set(codepoints)
    collect_project_emojis(Path(html_path).parent, emoji_map)
    collect_runtime_literals(Path(html_path).parent, codepoints, emoji_map)
    codepoints = sorted(codepoints)
    if set(codepoints).intersection(emoji_map):
        raise SystemExit('Emoji synthetic key conflicts with a literal private-use character in project text.')
    all_codepoints = sorted(set(codepoints) | set(emoji_map))
    if len(all_codepoints) * 2 > max_glyphs:
        raise SystemExit(f'page needs {len(all_codepoints) * 2} glyph variants; limit is {max_glyphs}. Reduce page character set or increase atlas policy.')
    emoji_path = resolve_emoji_font(emoji_font_path) if emoji_map else None
    if emoji_map and not emoji_path:
        sample = next(iter(emoji_map.values()))
        raise SystemExit(f'Emoji text found ({sample}); set WEB2PSP_EMOJI_FONT or pass --emoji-font to a compatible emoji font.')
    regular = ImageFont.truetype(str(font_path), 18)
    boldfont = ImageFont.truetype(str(font_path), 18)
    emoji_font = load_emoji_font(emoji_path) if emoji_path else None
    cellw, cellh, cols = 24, 24, 21
    entries = []
    for cp in all_codepoints:
        if cp in emoji_map:
            for bold in (0, 1):
                entries.append((cp, bold, 22, 22, None, emoji_font, emoji_map[cp], 1))
        else:
            ch = chr(cp)
            for bold, f in ((0, regular), (1, boldfont)):
                box = f.getbbox(ch, stroke_width=1 if bold else 0)
                w = max(1, min(22, box[2] - box[0]))
                h = max(1, min(22, box[3] - box[1]))
                entries.append((cp, bold, w, h, box, f, ch, 0))
    rows = math.ceil(len(entries) / cols)
    height = 1
    while height < rows * cellh:
        height *= 2
    atlas = Image.new('RGBA', (512, height), (255, 255, 255, 0))
    draw = ImageDraw.Draw(atlas)
    metrics = []
    for ix, (cp, bold, w, h, box, font, sample, is_color) in enumerate(entries):
        cell_x, cell_y = (ix % cols) * cellw, (ix // cols) * cellh
        if is_color:
            glyph = rasterize_emoji(sample, font)
            w, h = glyph.size
            x, y = cell_x + (cellw - w) // 2, cell_y + (cellh - h) // 2
            atlas.alpha_composite(glyph, (x, y))
        else:
            x, y = cell_x, cell_y
            draw.text((x - box[0], y - box[1]), sample, font=font,
                      fill=(255, 255, 255, 255), stroke_width=1 if bold else 0,
                      stroke_fill=(255, 255, 255, 255))
        adv = max(1, min(24, round(font.getlength(sample)))) if not is_color else 18
        metrics.append((cp, x, y, w, h, adv, bold, is_color))
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    with (out_dir / 'font_data.h').open('w', encoding='ascii') as out:
        out.write('#ifndef WEB2PSP_FONT_DATA_H\n#define WEB2PSP_FONT_DATA_H\n#include <stdint.h>\n')
        out.write('typedef struct { uint32_t cp; uint16_t x,y,w,h,advance; uint8_t bold,color_emoji; } FontGlyph;\n')
        out.write(f'#define FONT_TEX_W 512\n#define FONT_TEX_H {height}\n#define FONT_GLYPH_COUNT {len(metrics)}\n')
        out.write('static const FontGlyph font_glyphs[FONT_GLYPH_COUNT]={\n')
        for metric in metrics:
            out.write('{%d,%d,%d,%d,%d,%d,%d,%d},\n' % metric)
        out.write('};\nstatic const uint32_t font_pixels[FONT_TEX_W*FONT_TEX_H] __attribute__((aligned(16)))={\n')
        pixels = atlas.tobytes()
        for i in range(0, len(pixels), 4):
            r, g, b, a = pixels[i:i+4]
            out.write('0x%08X,' % ((a << 24) | (b << 16) | (g << 8) | r))
            if (i // 4 + 1) % 512 == 0:
                out.write('\n')
        out.write('};\n#endif\n')
    with (out_dir / 'page_data.h').open('w', encoding='ascii') as out:
        out.write('#ifndef WEB2PSP_PAGE_DATA_H\n#define WEB2PSP_PAGE_DATA_H\nstatic const unsigned char web2psp_html[]={' + cstr(text) + '};\n#endif\n')
    print(f'Packed {len(all_codepoints)} glyph keys / {len(metrics)} variants; atlas 512x{height}; HTML {len(raw)} bytes; font={font_path}; emoji_font={emoji_path or "none"}')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('html', type=Path)
    ap.add_argument('--font', required=True, type=Path)
    ap.add_argument('--emoji-font', type=Path, default=None)
    ap.add_argument('--out-dir', required=True, type=Path)
    ap.add_argument('--max-glyphs', type=int, default=440)
    args = ap.parse_args()
    build(args.html, args.font, args.out_dir, args.emoji_font, args.max_glyphs)

if __name__ == '__main__':
    main()
