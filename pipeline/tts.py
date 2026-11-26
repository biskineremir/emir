"""Seslendirme: edge-tts (ucretsiz, Turkce sesler) + kelime zamanlamalari.

Turkce sesler: tr-TR-AhmetNeural (erkek), tr-TR-EmelNeural (kadin).
Internet yoksa veya --no-tts verilirse sure tahmini + sessiz ses uretilir.
"""
import asyncio
import os
import subprocess
from pathlib import Path

GAP = 0.25           # sahneler arasi nefes payi (sn)
CHARS_PER_SEC = 15   # sessiz modda okuma hizi tahmini


def probe_duration(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                        "-of", "csv=p=0", str(path)], capture_output=True, text=True, check=True)
    return float(r.stdout.strip())


async def _synth(text, voice, rate, mp3_path):
    import edge_tts
    comm = edge_tts.Communicate(text, voice, rate=rate, boundary="WordBoundary",
                                proxy=os.environ.get("HTTPS_PROXY") or None)
    words = []
    with open(mp3_path, "wb") as f:
        async for chunk in comm.stream():
            if chunk["type"] == "audio":
                f.write(chunk["data"])
            elif chunk["type"] == "WordBoundary":
                s = chunk["offset"] / 1e7
                words.append((s, s + chunk["duration"] / 1e7, chunk["text"]))
    return words


def _estimate_words(text, dur):
    toks = text.split()
    weights = [len(t) + 2 for t in toks]
    tot, acc, out = sum(weights), 0.0, []
    for tok, w in zip(toks, weights):
        s = acc / tot * dur
        acc += w
        out.append((s, acc / tot * dur, tok))
    return out


def _attach_punct(words, text):
    """edge-tts kelimeleri noktalamasiz dondurur; altyazi icin metindeki haliyle eslestir."""
    toks = text.split()
    if len(toks) != len(words):
        return words
    return [(s, e, tok) for (s, e, _), tok in zip(words, toks)]


def build_audio(scenes, voice, rate, out_dir, use_tts=True, music=None, root=Path(".")):
    out_dir = Path(out_dir)
    tmp = out_dir / "_ses"
    tmp.mkdir(exist_ok=True)
    timings, parts, t0 = [], [], 0.0
    for i, sc in enumerate(scenes):
        text = sc["say"].strip()
        wav = tmp / f"{i:02}.wav"
        if use_tts:
            mp3 = tmp / f"{i:02}.mp3"
            words = _attach_punct(asyncio.run(_synth(text, voice, rate, mp3)), text)
            dur = probe_duration(mp3) + GAP
            subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(mp3), "-af",
                            f"apad=whole_dur={dur}", "-ar", "44100", "-ac", "2", str(wav)], check=True)
        else:
            dur = max(1.6, len(text) / CHARS_PER_SEC) + GAP
            words = _estimate_words(text, dur - GAP)
            subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i",
                            "anullsrc=r=44100:cl=stereo", "-t", f"{dur}", str(wav)], check=True)
        timings.append({"start": t0, "end": t0 + dur,
                        "words": [(t0 + s, t0 + e, w) for s, e, w in words]})
        parts.append(wav)
        t0 += dur

    lst = tmp / "liste.txt"
    lst.write_text("".join(f"file '{p.resolve()}'\n" for p in parts), encoding="utf-8")
    voice_wav = tmp / "anlatim.wav"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0",
                    "-i", str(lst), "-c", "copy", str(voice_wav)], check=True)
    if not music:
        return voice_wav, timings

    final = out_dir / "_ses" / "karisik.wav"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(voice_wav),
                    "-stream_loop", "-1", "-i", str(root / music), "-filter_complex",
                    "[1:a]volume=0.12[m];[0:a][m]amix=inputs=2:duration=first:dropout_transition=0:normalize=0[a]",
                    "-map", "[a]", str(final)], check=True)
    return final, timings
