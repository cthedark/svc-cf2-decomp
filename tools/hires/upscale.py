#!/usr/bin/env python3
"""Upscale the exported pictures (docs/upscale.md, "Asset pipeline", step 2).

  tools/hires/upscale.py --scale N (--filter nearest|scalex | --upscaler 'CMD') [--name NAME]
                         [--only ID|KIND,...] [--batch] [--jobs J] [--in DIR] [--out DIR]

Reads work/hires/export/pictures/ (tools/hires/export.py) and writes
work/hires/up/<name>/<id>/<layer>.png plus manifest.json. Each picture layer is upscaled
on its own (the hardware composes the layers).

Built-in filters work on the layer's colours (equal colours compare equal, colour 0 is
its own value), so their output holds only colours of the picture:
  nearest   N x N copies of each pixel (exact; a pack from it must pass the exactness test)
  scalex    Scale2x (= EPX) for 2, Scale3x for 3, Scale2x twice for 4, 2x/3x chains for
            6 and 8 (our own code from the published rules; MIT)

--upscaler runs a command the user installed (nothing is bundled). Placeholders: {in}
{out} input/output PNG, {scale} N, {pct} 100 * N. The input is the layer in RGB with
colour 0 drawn in a key colour (chosen per picture as far as possible from the
picture's colours, recorded in the manifest), so the command never sees alpha; pixels
that come back closest to the key become transparent again in tools/hires/build_pack.py.
With --batch, {in} and {out} are directories holding all inputs / outputs at once (for
tools such as realesrgan-ncnn-vulkan -i DIR -o DIR). An output of the wrong size is
resized to N x the input with Lanczos (a warning names it: e.g. a model that only does 4x
asked for 2x). Examples (docs/upscale.md, Pipeline):
  --upscaler 'ffmpeg -loglevel error -y -i {in} -vf xbr={scale} {out}'
  --upscaler 'magick {in} -filter Lanczos -resize {pct}% {out}'
  --upscaler 'realesrgan-ncnn-vulkan -i {in} -o {out} -s {scale} -n realesrgan-x4plus-anime'
"""
import argparse
import json
import shlex
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

from hireslib import FILTERS, OUT, colour_image, composed_rgb, key_colour, load_pictures, rgba_image


def run_cmd(tpl, src, dst, scale):
    cmd = tpl.format(**{"in": shlex.quote(str(src)), "out": shlex.quote(str(dst)), "scale": scale,
                        "pct": 100 * scale})
    r = subprocess.run(cmd, shell=True, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError("upscaler failed (%d): %s\n%s" % (r.returncode, cmd, (r.stderr or r.stdout)[-800:]))


def fit(img, size, warn, what):
    if img.size != size:
        warn.append("%s: upscaler gave %dx%d, expected %dx%d; resized with Lanczos" % (what, img.width, img.height,
                                                                                    size[0], size[1]))
        img = img.resize(size, Image.LANCZOS)
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scale", type=int, required=True)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--filter", choices=sorted(FILTERS))
    g.add_argument("--upscaler", help="command template, see the module doc")
    ap.add_argument("--name")
    ap.add_argument("--only", help="picture ids, id prefixes or kinds (card, background, portrait, face, object, "
                                   "inventory), comma-separated")
    ap.add_argument("--batch", action="store_true")
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--in", dest="inp", default=str(OUT / "export" / "pictures"))
    ap.add_argument("--out")
    a = ap.parse_args()
    if not 2 <= a.scale <= 8:
        ap.error("--scale must be 2-8 (the cf2-gfx/2 range)")
    name = a.name or ("%s%d" % (a.filter or "ext", a.scale))
    out = Path(a.out) if a.out else OUT / "up" / name
    pics = load_pictures(a.inp, a.only.split(",") if a.only else None)
    if not pics:
        sys.exit("no pictures in %s (run tools/hires/export.py)" % a.inp)
    out.mkdir(parents=True, exist_ok=True)
    N = a.scale
    man = dict(format="cf2-hires-upscaled/1", scale=N, method=a.filter or "external",
               command=a.upscaler, source=str(Path(a.inp).resolve()), pictures={})
    warn = []
    jobs = []   # external: (pic id, layer, input png, output png, size)
    tmp = Path(tempfile.mkdtemp(prefix="cf2up_", dir=str(OUT)))
    for p in pics:
        d = out / p.id
        d.mkdir(parents=True, exist_ok=True)
        cids = {l["name"]: colour_image(p, l) for l in p.layers}
        ent = dict(layers=[l["name"] for l in p.layers])
        if a.filter:
            f = FILTERS[a.filter]
            for ln, cid in cids.items():
                up = f(cid, N)
                rgba_image(up).save(d / ("%s.png" % ln))
            ent["exact_colours"] = True
        else:
            key = key_colour(list(cids.values()))
            ent["key"] = list(key)
            for ln, cid in cids.items():
                src = tmp / "in" / ("%s__%s.png" % (p.id, ln))
                src.parent.mkdir(parents=True, exist_ok=True)
                Image.fromarray(composed_rgb(cid, key), "RGB").save(src)
                jobs.append((p.id, ln, src, d / ("%s.png" % ln), (cid.shape[1] * N, cid.shape[0] * N)))
        man["pictures"][p.id] = ent
    if jobs:
        if a.batch:
            (tmp / "out").mkdir(exist_ok=True)
            run_cmd(a.upscaler, tmp / "in", tmp / "out", N)
            for pid, ln, src, dst, size in jobs:
                got = tmp / "out" / src.name
                if not got.exists():
                    cands = sorted((tmp / "out").glob(src.stem + ".*"))
                    if not cands:
                        raise SystemExit("upscaler wrote no output for %s" % src.name)
                    got = cands[0]
                fit(Image.open(got).convert("RGBA"), size, warn, src.name).save(dst)
        else:
            def one(j):
                pid, ln, src, dst, size = j
                o = src.with_name(src.stem + ".up.png")
                run_cmd(a.upscaler, src, o, N)
                fit(Image.open(o).convert("RGBA"), size, warn, src.name).save(dst)
            with ThreadPoolExecutor(a.jobs) as ex:
                for _ in ex.map(one, jobs):
                    pass
    shutil.rmtree(tmp, ignore_errors=True)
    man["warnings"] = warn
    (out / "manifest.json").write_text(json.dumps(man, indent=1))
    for w in warn[:10]:
        print("warning:", w)
    print("%s: %d pictures, %d layers upscaled x%d by %s%s" % (out, len(pics), sum(len(p.layers) for p in pics), N,
                                                               a.filter or "external command",
                                                               (", %d warnings" % len(warn)) if warn else ""))


if __name__ == "__main__":
    main()
