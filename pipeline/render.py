#!/usr/bin/env python3
"""Senaryo JSON'u -> 1080x1920 dikey MP4 (YouTube Shorts + Instagram Reels).

Kullanim:
    python pipeline/render.py scripts/mikrodalga.json            # sesli (edge-tts, internet gerekir)
    python pipeline/render.py scripts/mikrodalga.json --no-tts   # sessiz onizleme (zamanlama tahmini)

Cikti: output/<slug>/video.mp4, altyazi.srt, paylasim.txt
Bagimliliklar: ffmpeg, Pillow, edge-tts (bkz. requirements.txt)
"""
import argparse
import json
import math
import subprocess
import sys
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from tts import build_audio  # noqa: E402

W, H, FPS = 1080, 1920, 30
ROOT = Path(__file__).resolve().parent.parent
PALETTE = ["#0F1B3D", "#2A1450", "#0B3B3A", "#3A1020", "#1C2A1A"]
SUB_Y = 1300          # altyazi merkezi (Shorts/Reels alt arayuzunun ustunde kalir)
TRANSITION = 0.35     # sahne giris animasyonu (sn)


# ---------------------------------------------------------------- yardimcilar
def font_path(bold=True):
    local = sorted((ROOT / "assets" / "fonts").glob("*Bold*.ttf" if bold else "*.ttf"))
    if local:
        return str(local[0])
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    for d in ["/usr/share/fonts/truetype/dejavu", "/Library/Fonts", "C:/Windows/Fonts"]:
        if Path(d, name).exists():
            return str(Path(d, name))
    return name  # Pillow kendi arar


@lru_cache(maxsize=32)
def font(size, bold=True):
    return ImageFont.truetype(font_path(bold), size)


def hex_rgb(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def ease_out_back(x):
    x = max(0.0, min(1.0, x))
    c1, c3 = 1.70158, 2.70158
    return 1 + c3 * (x - 1) ** 3 + c1 * (x - 1) ** 2


def ease_out(x):
    x = max(0.0, min(1.0, x))
    return 1 - (1 - x) ** 3


def wrap(text, fnt, max_w):
    lines = []
    for para in str(text).split("\n"):
        cur = ""
        for word in para.split():
            test = f"{cur} {word}".strip()
            if fnt.getlength(test) <= max_w or not cur:
                cur = test
            else:
                lines.append(cur)
                cur = word
        lines.append(cur)
    return lines


@lru_cache(maxsize=512)
def text_img(text, size, fill="#FFFFFF", stroke=0, max_w=940, align="center", bold=True):
    """Metni bir kez cizip RGBA olarak onbellege alir; kareler sadece yapistirir."""
    fnt = font(size, bold)
    lines = wrap(text, fnt, max_w)
    lh = int(size * 1.18)
    widths = [int(fnt.getlength(l)) for l in lines] or [1]
    w, h = max(widths) + stroke * 2 + 4, lh * len(lines) + stroke * 2 + int(size * 0.25)
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for i, line in enumerate(lines):
        x = (w - widths[i]) // 2 if align == "center" else stroke
        d.text((x, stroke + i * lh), line, font=fnt, fill=fill,
               stroke_width=stroke, stroke_fill="#000000")
    return im


def paste(canvas, im, cx, cy, scale=1.0, alpha=1.0):
    if scale <= 0.01 or alpha <= 0.01:
        return
    if abs(scale - 1) > 0.01:
        im = im.resize((max(1, int(im.width * scale)), max(1, int(im.height * scale))), Image.BILINEAR)
    if alpha < 0.99:
        im = im.copy()
        im.putalpha(im.getchannel("A").point(lambda v: int(v * alpha)))
    canvas.alpha_composite(im, (int(cx - im.width / 2), int(cy - im.height / 2)))


@lru_cache(maxsize=64)
def rounded_box(w, h, color, radius=36, alpha=230):
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(im).rounded_rectangle((0, 0, w - 1, h - 1), radius, fill=hex_rgb(color) + (alpha,))
    return im


@lru_cache(maxsize=16)
def background(color, seed):
    base = hex_rgb(color)
    im = Image.new("RGB", (W, H), base)
    d = ImageDraw.Draw(im)
    for y in range(0, H, 8):  # dikey gradyan
        k = 1 - 0.55 * (y / H)
        d.rectangle((0, y, W, y + 8), fill=tuple(int(c * k) for c in base))
    glow = Image.new("RGB", (W, H), (0, 0, 0))
    g = ImageDraw.Draw(glow)
    light = tuple(min(255, int(c * 2.2) + 40) for c in base)
    for i in range(3):
        x = (seed * 397 + i * 431) % W
        y = (seed * 211 + i * 613) % (H - 400) + 200
        r = 260 + (seed + i) * 37 % 200
        g.ellipse((x - r, y - r, x + r, y + r), fill=light)
    glow = glow.filter(ImageFilter.GaussianBlur(160))
    return Image.blend(im, glow, 0.35).convert("RGBA")


@lru_cache(maxsize=16)
def load_image(path):
    im = Image.open(ROOT / path).convert("RGB")
    scale = max(W / im.width, H / im.height) * 1.12
    return im.resize((int(im.width * scale), int(im.height * scale)), Image.LANCZOS)


# ---------------------------------------------------------------- sahne cizimi
def draw_scene(canvas, sc, lt, dur, accent):
    p = lt / TRANSITION           # giris ilerlemesi
    typ = sc.get("type", "text")
    show = sc.get("show", "")

    if typ == "image" and sc.get("image"):
        src = load_image(sc["image"])
        z = 1 + 0.08 * (lt / max(dur, 0.1))              # Ken Burns yakinlasma
        w, h = int(W * z), int(H * z)
        crop = src.resize((max(w, W), max(h, H)), Image.BILINEAR)
        x0, y0 = (crop.width - W) // 2, (crop.height - H) // 2
        frame = crop.crop((x0, y0, x0 + W, y0 + H)).convert("RGBA")
        frame.alpha_composite(Image.new("RGBA", (W, H), (0, 0, 0, 90)))
        canvas.paste(frame, (0, 0))
        if show:
            paste(canvas, text_img(show, 70, "#FFFFFF", 6), W / 2, 420, ease_out_back(p))
        return

    if typ in ("hook", "outro"):
        paste(canvas, text_img(show, 104, accent if typ == "hook" else "#FFFFFF", 8, 960),
              W / 2, 700, ease_out_back(p))
        if sc.get("sub"):
            paste(canvas, text_img(sc["sub"], 56, "#FFFFFF", 4), W / 2, 960, 1, ease_out((lt - 0.4) / 0.4))
        return

    if typ == "fact":
        big_txt = sc.get("big", "")
        size = 200
        while size > 60 and font(size).getlength(big_txt) > 960:  # tek satira sigdir
            size -= 10
        big = text_img(big_txt, size, accent, 10, 2000)
        paste(canvas, big, W / 2, 620, ease_out_back(p))
        if show:
            sub = text_img(show, 60, "#FFFFFF", 4, 900)
            paste(canvas, sub, W / 2, 620 + big.height / 2 + 50 + sub.height / 2, 1,
                  ease_out((lt - 0.3) / 0.4))
        return

    if typ == "steps":
        items = sc.get("items", [])
        if show:
            paste(canvas, text_img(show, 72, accent, 6), W / 2, 330, ease_out_back(p))
        n = max(1, len(items))
        slot = (dur * 0.85) / n
        for i, item in enumerate(items):
            q = ease_out((lt - i * slot) / 0.35)
            if q <= 0:
                continue
            y = 520 + i * 190
            box = rounded_box(940, 160, "#000000", 34, 150)
            x = W / 2 + (1 - q) * 300
            paste(canvas, box, x, y, 1, q)
            paste(canvas, text_img(str(i + 1), 72, accent, 0), x - 400, y, 1, q)
            paste(canvas, text_img(item, 50, "#FFFFFF", 0, 760), x + 50, y, 1, q)
        return

    if typ == "compare":
        q1, q2 = ease_out_back(p), ease_out_back((lt - dur * 0.4) / TRANSITION)
        paste(canvas, rounded_box(940, 300, "#B3261E", 40, 235), W / 2, 520, q1)
        paste(canvas, text_img("✗ YANLIŞ", 48, "#FFFFFF", 0), W / 2, 430, q1)
        paste(canvas, text_img(sc.get("wrong", ""), 58, "#FFFFFF", 0, 860), W / 2, 545, q1)
        paste(canvas, rounded_box(940, 300, "#1E7B34", 40, 235), W / 2, 870, q2)
        paste(canvas, text_img("✓ DOĞRU", 48, "#FFFFFF", 0), W / 2, 780, q2)
        paste(canvas, text_img(sc.get("right", ""), 58, "#FFFFFF", 0, 860), W / 2, 895, q2)
        return

    # varsayilan: "text"
    if show:
        img = text_img(show, 80, "#FFFFFF", 6, 900)
        paste(canvas, rounded_box(min(1000, img.width + 80), img.height + 80, "#000000", 40, 120),
              W / 2, 680, ease_out(p))
        paste(canvas, img, W / 2, 680, ease_out_back(p))


def chunk_words(words, max_n=3, max_gap=0.5):
    """Kelimeleri 2-3'lu altyazi parcalarina boler: [(start, end, [kelimeler])]."""
    chunks, cur = [], []
    for w in words:
        if cur and (len(cur) >= max_n or w[0] - cur[-1][1] > max_gap
                    or cur[-1][2].endswith((".", ",", "?", "!", ":"))):
            chunks.append(cur)
            cur = []
        cur.append(w)
    if cur:
        chunks.append(cur)
    return [(c[0][0], c[-1][1], c) for c in chunks]


@lru_cache(maxsize=2048)
def subtitle_img(words, active, accent):
    fnt = font(78)
    sp = fnt.getlength(" ")
    widths = [fnt.getlength(w) for w in words]
    total = sum(widths) + sp * (len(words) - 1)
    lines, cur, cw = [], [], 0
    for i, w in enumerate(widths):     # en fazla 2 satir
        if cur and cw + sp + w > 960:
            lines.append(cur)
            cur, cw = [], 0
        cur.append(i)
        cw += w + (sp if len(cur) > 1 else 0)
    lines.append(cur)
    lh = 96
    im = Image.new("RGBA", (int(min(total, 980)) + 30, lh * len(lines) + 20), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for li, line in enumerate(lines):
        lw = sum(widths[i] for i in line) + sp * (len(line) - 1)
        x = (im.width - lw) / 2
        for i in line:
            d.text((x, 6 + li * lh), words[i], font=fnt, fill=accent if i == active else "#FFFFFF",
                   stroke_width=7, stroke_fill="#000000")
            x += widths[i] + sp
    return im


# ---------------------------------------------------------------- ana akis
def fmt_srt(t):
    ms = int(round(t * 1000))
    return f"{ms // 3600000:02}:{ms // 60000 % 60:02}:{ms // 1000 % 60:02},{ms % 1000:03}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("script")
    ap.add_argument("--no-tts", action="store_true", help="ses uretme, sessiz onizleme")
    ap.add_argument("--music", help="arka plan muzigi (mp3), JSON'daki 'music' alanini ezer")
    args = ap.parse_args()

    spec = json.loads(Path(args.script).read_text(encoding="utf-8"))
    slug = spec["slug"]
    out = ROOT / "output" / slug
    out.mkdir(parents=True, exist_ok=True)
    accent = spec.get("accent", "#FFD23F")
    series = spec.get("series", "NASIL ÇALIŞIR?")
    scenes = spec["scenes"]

    print(f"[1/3] Ses: {'kapali (tahmini sure)' if args.no_tts else spec.get('voice')}")
    audio_path, timings = build_audio(scenes, spec.get("voice", "tr-TR-AhmetNeural"),
                                      spec.get("rate", "+8%"), out, use_tts=not args.no_tts,
                                      music=args.music or spec.get("music"), root=ROOT)
    total = timings[-1]["end"]
    words = [w for t in timings for w in t["words"]]
    chunks = chunk_words(words)

    # altyazi dosyasi (platformlara yuklemek icin)
    with open(out / "altyazi.srt", "w", encoding="utf-8") as f:
        for i, (s, e, c) in enumerate(chunks, 1):
            f.write(f"{i}\n{fmt_srt(s)} --> {fmt_srt(e)}\n{' '.join(w[2] for w in c)}\n\n")

    print(f"[2/3] Goruntu: {len(scenes)} sahne, {total:.1f} sn, {int(total * FPS)} kare")
    video = out / "video.mp4"
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgba",
           "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-", "-i", str(audio_path),
           "-c:v", "libx264", "-preset", "medium", "-crf", "20", "-pix_fmt", "yuv420p",
           "-c:a", "aac", "-b:a", "192k", "-shortest", "-movflags", "+faststart", str(video)]
    ff = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    tag = text_img(series, 40, "#000000", 0)
    tag_box = rounded_box(tag.width + 56, tag.height + 26, accent, 30, 255)

    for fi in range(int(math.ceil(total * FPS))):
        t = fi / FPS
        si = next((i for i, s in enumerate(timings) if t < s["end"]), len(timings) - 1)
        sc, tm = scenes[si], timings[si]
        canvas = background(sc.get("color", PALETTE[si % len(PALETTE)]), si).copy()
        draw_scene(canvas, sc, t - tm["start"], tm["end"] - tm["start"], accent)

        # seri etiketi + ilerleme cubugu
        paste(canvas, tag_box, W / 2, 150)
        paste(canvas, tag, W / 2, 150)
        d = ImageDraw.Draw(canvas)
        d.rectangle((0, 0, int(W * t / total), 12), fill=accent)

        # karaoke altyazi
        ch = next((c for c in chunks if c[0] - 0.05 <= t < c[1] + 0.15), None)
        if ch:
            ws = tuple(w[2] for w in ch[2])
            active = max([i for i, w in enumerate(ch[2]) if w[0] <= t] or [0])
            pop = 0.9 + 0.1 * ease_out_back((t - ch[0]) / 0.18)
            paste(canvas, subtitle_img(ws, active, accent), W / 2, SUB_Y, pop)
        ff.stdin.write(canvas.tobytes())
    ff.stdin.close()
    if ff.wait() != 0:
        sys.exit("ffmpeg hatasi")

    pub = spec.get("publish", {})
    tags = " ".join(pub.get("hashtags", []))
    (out / "paylasim.txt").write_text(
        f"=== YOUTUBE SHORTS ===\nBaslik: {pub.get('title', '')}\n\n{pub.get('description', '')}\n\n{tags} #shorts\n\n"
        f"=== INSTAGRAM REELS ===\n{pub.get('instagram', pub.get('description', ''))}\n\n{tags}\n",
        encoding="utf-8")
    print(f"[3/3] Hazir: {video.relative_to(ROOT)}  ({total:.1f} sn)")


if __name__ == "__main__":
    main()
