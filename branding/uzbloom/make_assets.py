#!/usr/bin/env python3
"""Builds the UZBloom logo, icons and launcher banners from the source logo.

Usage (from the repository root, requires Pillow):
    python branding/uzbloom/make_assets.py

Input:  branding/uzbloom/uzbloom-logo-source.png (grey U, red Z on black)
Output: branding/uzbloom/uzbloom-logo.png        transparent master
        branding/uzbloom/uzbloom-appicon.png     1024x1024 application icon
        wadsrc/static/graphics/bootlogo.png      start and loading screens
        wadsrc/static/ui/banner-dark.png         launcher banner, dark theme
        wadsrc/static/ui/banner-light.png        launcher banner, light theme
        src/win32/icon1.ico                      Windows executable icon
        src/posix/osx/zdoom.icns                 macOS bundle icon
        src/posix/zdoom.xpm                      X11 icon
        src/posix/freedesktop/org.zdoom.UZDoom.svg  freedesktop icon
"""

import base64
import io
import os
import zipfile

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
HERE = os.path.join(ROOT, 'branding', 'uzbloom')

# Palette of the logo (also used by wadsrc/static/ui/theme.txt)
BLACK = (0, 0, 0)
GREY = (128, 128, 128)
RED = (250, 1, 1)


def path(*parts):
    return os.path.join(ROOT, *parts)


def key_logo(src):
    """Turns the logo on black into a transparent image with exact colours.

    Every pixel of the source is black, a shade of the grey or a shade of the
    red, so its coverage is its brightness relative to the full colour."""
    src = src.convert('RGB')
    out = Image.new('RGBA', src.size)
    data = []
    for r, g, b in src.getdata():
        if r > g + 40:  # red
            a = min(255, round(r * 255 / RED[0]))
            data.append(RED + (a,))
        else:  # grey or black
            v = (r + g + b) / 3
            a = min(255, round(v * 255 / GREY[0]))
            data.append(GREY + (a,))
    out.putdata(data)
    # drop the faint noise of the black background
    alpha = out.getchannel('A').point(lambda a: 0 if a < 24 else a)
    out.putalpha(alpha)
    return out.crop(alpha.getbbox())


def fit(img, w, h):
    s = min(w / img.width, h / img.height)
    return img.resize((max(1, round(img.width * s)), max(1, round(img.height * s))), Image.LANCZOS)


def on(bg_size, bg_color, img, cx=None, cy=None):
    canvas = Image.new('RGBA', bg_size, bg_color)
    x = (bg_size[0] - img.width) // 2 if cx is None else cx
    y = (bg_size[1] - img.height) // 2 if cy is None else cy
    canvas.alpha_composite(img, (x, y))
    return canvas


def app_icon(logo, size):
    """Black rounded tile with the logo across it."""
    scale = 4 if size < 256 else 1
    big = size * scale
    tile = Image.new('RGBA', (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(tile).rounded_rectangle((0, 0, big - 1, big - 1), radius=round(big * 0.18), fill=BLACK + (255,))
    margin = 0.06 if size <= 32 else 0.10
    mark = fit(logo, round(big * (1 - 2 * margin)), big)
    tile.alpha_composite(mark, ((big - mark.width) // 2, (big - mark.height) // 2))
    return tile.resize((size, size), Image.LANCZOS) if scale > 1 else tile


def font(size):
    with zipfile.ZipFile(path('branding', 'source', 'M_PLUS_1_Code.zip')) as z:
        data = z.read('M_PLUS_1_Code/static/MPLUS1Code-Bold.ttf')
    return ImageFont.truetype(io.BytesIO(data), size)


def banner(logo, dark):
    w, h = 500, 200
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    mark = fit(logo, 230, 130)
    big = font(62)
    d = ImageDraw.Draw(img)
    uz, bloom = 'UZ', 'BLOOM'
    text_w = d.textlength(uz, font=big) + d.textlength(bloom, font=big)
    gap = 26
    total = mark.width + gap + text_w
    x = round((w - total) / 2)
    img.alpha_composite(mark, (x, (h - mark.height) // 2))
    tx = x + mark.width + gap
    top, bottom = d.textbbox((0, 0), uz + bloom, font=big)[1::2]
    ty = round((h - (bottom - top)) / 2 - top)  # wordmark centred on the logo
    d.text((tx, ty), uz, font=big, fill=GREY + (255,))
    d.text((tx + d.textlength(uz, font=big), ty), bloom, font=big, fill=RED + (255,))
    return img


def write_xpm(img, filename, name='zdoom_xpm'):
    img = img.convert('RGBA')
    rgb = Image.new('RGB', img.size, BLACK)
    rgb.paste(img, mask=img.getchannel('A'))
    pal = rgb.quantize(colors=200, method=Image.Quantize.MEDIANCUT)
    alpha = img.getchannel('A')
    chars = ''.join(chr(c) for c in range(35, 127) if chr(c) not in '"\\')
    palette = pal.getpalette()[:3 * 200]
    used = sorted(set(pal.getdata()))
    codes = {}
    for n, i in enumerate(used):
        codes[i] = chars[n // len(chars)] + chars[n % len(chars)]
    lines = ['/* XPM */', 'static char * %s[] = {' % name,
             '"%d %d %d 2",' % (img.width, img.height, len(used) + 1), '"  \tc None",']
    for i in used:
        r, g, b = palette[3 * i:3 * i + 3]
        lines.append('"%s\tc #%02x%02x%02x",' % (codes[i], r, g, b))
    px, pa = pal.load(), alpha.load()
    for y in range(img.height):
        row = ''.join('  ' if pa[x, y] < 128 else codes[px[x, y]] for x in range(img.width))
        lines.append('"%s"%s' % (row, ',' if y + 1 < img.height else '};'))
    with open(filename, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')


def main():
    source = Image.open(os.path.join(HERE, 'uzbloom-logo-source.png'))
    logo = key_logo(source)
    logo.save(os.path.join(HERE, 'uzbloom-logo.png'), optimize=True)

    # start screen: a 1280x960 frame, the logo is centred on (640, 440)
    boot = on((680, 380), BLACK + (255,), fit(logo, 640, 340)).convert('RGB')
    boot.save(path('wadsrc', 'static', 'graphics', 'bootlogo.png'), optimize=True)

    banner(logo, True).save(path('wadsrc', 'static', 'ui', 'banner-dark.png'), optimize=True)
    banner(logo, False).save(path('wadsrc', 'static', 'ui', 'banner-light.png'), optimize=True)

    icon = app_icon(logo, 1024)
    icon.save(os.path.join(HERE, 'uzbloom-appicon.png'), optimize=True)

    sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    frames = [app_icon(logo, s) for s in sizes]
    frames[-1].save(path('src', 'win32', 'icon1.ico'), format='ICO',
                    sizes=[(s, s) for s in sizes], append_images=frames[:-1])
    icon.save(path('src', 'posix', 'osx', 'zdoom.icns'), format='ICNS')
    write_xpm(app_icon(logo, 256), path('src', 'posix', 'zdoom.xpm'))

    png = io.BytesIO()
    app_icon(logo, 256).save(png, format='PNG', optimize=True)
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" '
           'width="256" height="256" viewBox="0 0 256 256">\n'
           '  <title>UZBloom</title>\n'
           '  <image width="256" height="256" xlink:href="data:image/png;base64,%s"/>\n'
           '</svg>\n') % base64.b64encode(png.getvalue()).decode('ascii')
    with open(path('src', 'posix', 'freedesktop', 'org.zdoom.UZDoom.svg'), 'w', newline='\n') as f:
        f.write(svg)
    print('logo', logo.size, 'bootlogo', boot.size)


if __name__ == '__main__':
    main()
