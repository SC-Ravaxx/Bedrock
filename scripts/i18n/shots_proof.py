# The English proof on the pictures: a shot run before and one after, held against what two runs of ONE binary
# differ in by themselves (dates of files, the run's own folder, QR codes, blink phases).
#   python3 shots_proof.py <before dir> <after dir> <before again dir> <out.md> [<crops dir>]
# For every picture: the same; or it differs only where the two runs of the old binary differ too (widened by
# 8 px); or it differs elsewhere - then the box is printed and a crop before | after written, four times
# enlarged, to look at.
# With Pillow (python3-pil) pictures are held pixel for pixel. Without it they are held byte for byte (the
# same pixels give the same file), and a picture that differs is only named: "noise" when the old binary's
# two runs differ in it as well, "elsewhere" when they do not.
import os
import sys

try:
    from PIL import Image, ImageChops, ImageFilter
except ImportError:
    Image = None

WIDEN = 17   # MaxFilter size: 8 px to each side


def mask(a, b):
    if a.size != b.size:
        return None
    return ImageChops.difference(a, b).convert('L').point(lambda v: 255 if v else 0)


def count(m):
    return m.histogram()[255]


def data(path):
    with open(path, 'rb') as f:
        return f.read()


def main(argv):
    if len(argv) < 5:
        print('usage: shots_proof.py <before dir> <after dir> <before again dir> <out.md> [<crops dir>]')
        return 2
    before_dir, after_dir, again_dir, out = argv[1:5]
    crops = argv[5] if len(argv) > 5 else None
    names = sorted(n for n in os.listdir(before_dir) if n.endswith('.png'))
    same, noise, elsewhere, missing = [], [], [], []
    lines = []
    for name in names:
        pa, pb, pn = (os.path.join(d, name) for d in (before_dir, after_dir, again_dir))
        if not os.path.exists(pb):
            missing.append(name)
            continue
        if data(pa) == data(pb):
            same.append(name)
            continue
        if Image is None:
            twice = os.path.exists(pn) and data(pa) != data(pn)
            (noise if twice else elsewhere).append(name)
            lines.append(f'| {name} | differs | | {"differs too" if twice else "the same twice"} | '
                         f'{"not compared (no Pillow)" if twice else "ALL OF IT"} |')
            continue
        a = Image.open(pa).convert('RGB')
        b = Image.open(pb).convert('RGB')
        d = mask(a, b)
        if d is None:
            elsewhere.append(name)
            lines.append(f'| {name} | size {a.size} -> {b.size} | | | ALL OF IT |')
            continue
        if d.getbbox() is None:
            same.append(name)
            continue
        n = mask(a, Image.open(pn).convert('RGB')) if os.path.exists(pn) else None
        if n is not None and n.getbbox() is not None:
            left = ImageChops.multiply(d, ImageChops.invert(n.filter(ImageFilter.MaxFilter(WIDEN))))
        else:
            left = d
        box = left.getbbox()
        line = (f'| {name} | {d.getbbox()} | {count(d)} | '
                f'{n.getbbox() if n is not None and n.getbbox() else "the same twice"} | ')
        if box is None:
            noise.append(name)
            lines.append(line + 'nothing |')
            continue
        elsewhere.append(name)
        lines.append(line + f'{count(left)} px in {box}, {box[2] - box[0]}x{box[3] - box[1]} |')
        if crops:
            os.makedirs(crops, exist_ok=True)
            x0, y0 = max(0, box[0] - 40), max(0, box[1] - 30)
            x1, y1 = min(a.width, box[2] + 40), min(a.height, box[3] + 30)
            w, h = x1 - x0, y1 - y0
            scale = 4 if w * 4 <= 1200 else max(1, 1200 // w)
            sheet = Image.new('RGB', (w * scale * 2 + 12, h * scale), (200, 60, 60))
            sheet.paste(a.crop((x0, y0, x1, y1)).resize((w * scale, h * scale), Image.NEAREST), (0, 0))
            sheet.paste(b.crop((x0, y0, x1, y1)).resize((w * scale, h * scale), Image.NEAREST), (w * scale + 12, 0))
            sheet.save(os.path.join(crops, 'crop_' + name))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(f'# {os.path.basename(os.path.normpath(before_dir))} -> {os.path.basename(os.path.normpath(after_dir))}, '
                f'noise from {os.path.basename(os.path.normpath(again_dir))}\n\n')
        f.write(f'{len(names)} pictures: {len(same)} the same, {len(noise)} differ only where two runs of the old '
                f'binary differ, {len(elsewhere)} differ elsewhere, {len(missing)} missing.\n\n')
        f.write('| picture | box before -> after | pixels | box old binary twice | outside that |\n|---|---|---|---|---|\n')
        f.write('\n'.join(lines) + '\n')
    print(f'{len(names)} pictures: same {len(same)}, noise only {len(noise)}, elsewhere {len(elsewhere)}, '
          f'missing {len(missing)}' + ('' if Image else ' (no Pillow: byte for byte)'))
    for line in lines:
        if not line.endswith('nothing |'):
            print('  ' + line)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
