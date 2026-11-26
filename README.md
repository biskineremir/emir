# NASIL ÇALIŞIR? — Shorts & Reels Üretim Hattı

Her gün kullandığımız ama nasıl çalıştığını bilmediğimiz şeyleri anlatan dikey videoları **Claude Code + ücretsiz araçlarla**, düşük kredi harcayarak üreten proje.

## Hızlı başlangıç (kendi bilgisayarında)
```bash
# Gerekenler: Python 3.10+, ffmpeg  (Mac: brew install ffmpeg | Windows: winget install ffmpeg)
pip install -r requirements.txt
python pipeline/render.py scripts/mikrodalga.json          # sesli video
python pipeline/render.py scripts/mikrodalga.json --no-tts # internetsiz/sessiz önizleme
```
Çıktı: `output/mikrodalga/video.mp4` (1080x1920), `altyazi.srt`, `paylasim.txt`.

Yeni video: Claude Code'da `/yeni-video QR kod` → `scripts/qr-kod.json` oluşur → render et.

## Klasörler
| Yol | İçerik |
|---|---|
| `docs/01-proje-plani.md` | Vizyon, roller, fazlar, kredi stratejisi, bekleyen kararlar |
| `docs/02-repo-analizi.md` | İncelenen GitHub repoları ve seçim gerekçesi |
| `docs/03-icerik-stratejisi.md` | Video formülü, 50 konuluk havuz, yayın akışı |
| `docs/yayin-takip.md` | Yayınlanan videoların metrik tablosu |
| `scripts/` | Video senaryoları (JSON) |
| `pipeline/` | Renderer (`render.py`) ve seslendirme (`tts.py`) |
| `assets/` | `fonts/` (opsiyonel özel font, *Bold*.ttf), `images/`, `music/` |

## Sahne tipleri
`hook`, `fact` (büyük sayı), `text`, `steps` (sırayla gelen maddeler), `compare` (yanlış/doğru), `image` (kendi görselin + yakınlaşma), `outro`. Detay: `.claude/commands/yeni-video.md`.

Arka plan müziği: `python pipeline/render.py scripts/x.json --music assets/music/parca.mp3`
