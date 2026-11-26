# GitHub Repo Analizi — Hangi aracı neden seçtik?

> Veriler GitHub'dan 26 Kasım 2026'da çekildi (yıldız sayısı / son güncelleme / lisans).

## Aday repolar

| Repo | ★ | Son güncelleme | Lisans | Ne yapar | Bizim için karar |
|---|---|---|---|---|---|
| [harry0703/MoneyPrinterTurbo](https://github.com/harry0703/MoneyPrinterTurbo) | 145.8k | 2026-11 | MIT | Konu → LLM senaryo → stok video (Pexels) + TTS + altyazı | **Ana motor değil.** Rastgele stok görüntü "nasıl çalışır" anlatımına uymaz; tek tip çıktılar YouTube'un *inauthentic/mass-produced content* kuralına takılabilir. Fikir ve kod referansı olarak faydalı. |
| [FujiwaraChoki/MoneyPrinter](https://github.com/FujiwaraChoki/MoneyPrinter) | 14.2k | 2026-03 | MIT | Turbo'nun atası, MoviePy tabanlı | Aynı nedenle hayır. |
| [RayVentura/ShortGPT](https://github.com/RayVentura/ShortGPT) | 8.2k | 2025-02 | MIT | Shorts otomasyon çerçevesi | ~2 yıldır güncellenmiyor → hayır. |
| [remotion-dev/remotion](https://github.com/remotion-dev/remotion) | 75.9k | 2026-11 | Özel* | React ile kodla video | **Faz 2 adayı.** Claude Code React'i çok iyi yazar, animasyon kalitesi yüksek. *Bireyler ve ≤3 çalışanlı şirketler ücretsiz, daha büyük şirketler lisans alır.* |
| [haidrrrry/claude-remotion-skill](https://github.com/haidrrrry/claude-remotion-skill) | 1.4k | 2026-08 | MIT | Claude'a Remotion öğreten skill | Faz 2'de Remotion'a geçersek kurulacak. |
| [ManimCommunity/manim](https://github.com/ManimCommunity/manim) | 42.9k | 2026-11 | MIT | 3Blue1Brown tarzı açıklayıcı animasyon (Python) | **Faz 2 adayı** — mekanizma/diyagram sahneleri (dalga, devre, dişli) için mükemmel. |
| [motion-canvas/motion-canvas](https://github.com/motion-canvas/motion-canvas) | 20.3k | 2026-07 | MIT | TypeScript ile açıklayıcı animasyon | Manim ile aynı alan; birini seçmek yeterli. |
| [rany2/edge-tts](https://github.com/rany2/edge-tts) | 12.7k | 2026-11 | LGPL/GPL | Ücretsiz Microsoft neural TTS, **Türkçe ses var** (Ahmet, Emel), kelime zamanlaması verir | **Seçildi (MVP).** Resmî olmayan servis; kanal büyüyünce kendi sesin veya ücretli/resmî TTS'e geçiş planlı. |
| [rhasspy/piper](https://github.com/rhasspy/piper) | 11.3k | 2025-08 | MIT | Tamamen offline TTS | Yedek. Türkçe kalitesi edge-tts'ten düşük. |
| [SYSTRAN/faster-whisper](https://github.com/SYSTRAN/faster-whisper) | 27.0k | 2026-11 | MIT | Ses → yazı + kelime zamanlaması | **Faz 2:** Kendi sesini kaydedersen altyazı zamanlaması için. |
| [WyattBlue/auto-editor](https://github.com/WyattBlue/auto-editor) | 6.2k | 2026-11 | Unlicense | Sessiz kısımları otomatik keser | Kendi ses kaydında boşlukları atmak için. |

## Seçilen mimari (MVP)

```
Konu ──► Claude Code (/yeni-video) ──► scripts/<konu>.json   ← tek kredi harcanan adım
                                          │
                     pipeline/render.py  ◄┘   (yerel, 0 kredi)
                       ├─ tts.py: edge-tts → ses + kelime zamanları
                       ├─ Pillow: animasyonlu sahneler + karaoke altyazı
                       └─ ffmpeg → output/<konu>/video.mp4 (1080x1920)
                                     + altyazi.srt + paylasim.txt
```

**Neden kendi küçük renderer'ımız?**
1. **Kredi:** Claude video başına sadece ~1-2 KB JSON yazar. Render tamamen yerel ve ücretsiz.
2. **Bağımlılık az:** Python + Pillow + ffmpeg. Kurulum 1 dakika, her bilgisayarda çalışır.
3. **Özgün görünüm:** Kendi şablonumuz/markamız → "toplu üretilmiş" görünmez.
4. **Büyütülebilir:** Aynı JSON formatı ileride Remotion veya Manim render'ına beslenebilir.

## Faz 2'de eklenecekler (kanal tutarsa)
- Manim veya Remotion ile **mekanizma animasyonları** (en büyük kalite sıçraması).
- `image` sahneleri için görsel: kendi çektiğin fotoğraf/video (en özgün) veya Canva/AI görsel.
- Kendi sesin + faster-whisper ile otomatik altyazı.
- YouTube Data API / Instagram Graph API ile otomatik yükleme.
