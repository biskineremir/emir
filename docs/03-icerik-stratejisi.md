# İçerik Stratejisi

## Video formülü (35-50 sn, 5-7 sahne)

| Sn | Sahne tipi | Amaç | Örnek |
|---|---|---|---|
| 0-3 | `hook` | Kaydırmayı durdur: soru veya çelişki | "Ateş yok. Peki nasıl ısınıyor?" |
| 3-10 | `fact` / `text` | Şaşırtıcı ilk bilgi | "Saniyede 2,45 milyar titreşim" |
| 10-25 | `steps` | Mekanizma, en fazla 3 adım | Dalga → su molekülü → ısı |
| 25-35 | `compare` | Yaygın efsaneyi çürüt | "İçten dışa ısıtır" ✗ |
| 35-42 | `text` / `image` | "Vay be" anı, paylaşılacak bilgi | Kapı ızgarası = kalkan |
| son | `outro` | Yorum/takip çağrısı, başa bağlanan döngü | "Sıradaki cihazı sen seç" |

**Yazım kuralları**
- Cümleler kısa (en fazla ~15 kelime), konuşma dili, "sen" diye hitap.
- Ekranda yazan (`show`) ile söylenen (`say`) aynı olmasın; ekran özetler, ses anlatır.
- Her videoda **1 sayı** ve **1 efsane** olsun — paylaşılan kısım bunlar.
- Emin olmadığın bilgiyi kullanma. Sayıları yuvarla ve "yaklaşık" de.
- Başlık = merak boşluğu: "Telefon Ekranı Eldivenle Neden Çalışmaz?"

## Konu havuzu (50 konu)
✅ = senaryosu hazır

**Mutfak:** ✅ Mikrodalga fırın · Buzdolabı nasıl soğutur · Düdüklü tencere · Termos sıcağı nasıl korur · Yapışmaz tava · İndüksiyon ocak · Su ısıtıcısı kendini nasıl kapatır · Bulaşık makinesi tableti · Ekmek kızartma makinesi · Kibrit nasıl yanar

**Telefon & teknoloji:** ✅ Dokunmatik ekran · QR kod · Temassız kart (NFC) · Hızlı şarj · GPS · Gürültü engelleyici kulaklık · Parmak izi okuyucu · Yüz tanıma · Kablosuz şarj · Uçak modu

**Ev:** ✅ Fermuar · Kombi · LED ampul · Kaçak akım rölesi (sigorta) · Sifon · Kapı kilidi ve anahtar · Duman dedektörü · Temassız ateş ölçer · Pil · Sabun yağı nasıl temizler

**Sokak & ulaşım:** Trafik ışığı arabayı nasıl görür · Otomatik kapı · Asansör halatı koparsa · ATM · Barkod okuyucu · Mağaza kapısındaki alarm · Hız kamerası · Hava yastığı · ABS fren · Toplu taşıma kartı

**Küçük ama dahice:** Kurşun kalem · Silgi · Yapışkan not kağıdı · Cırt cırt · Tükenmez kalem · Ayna · Yapıştırıcı · Termometre · Pusula · Şemsiye mekanizması

## Yayın akışı
1. `/yeni-video <konu>` → `scripts/<konu>.json`
2. `python pipeline/render.py scripts/<konu>.json`
3. `output/<konu>/video.mp4`'ü izle; beğenmediğin cümleyi JSON'da düzelt, tekrar render et (0 kredi).
4. YouTube'a yükle: başlık/açıklama `paylasim.txt`'den, `altyazi.srt`'yi altyazı olarak ekle.
5. Instagram'a yükle: açıklamayı yapıştır, uygulamadan trend müzik ekle (düşük ses).
6. `docs/yayin-takip.md`'ye satır ekle; 48 saat sonra metrikleri yaz.
