# Nox uyumu

Bu belge Aura'nın dayandığı Nox sürümünü ve Nox 2.x'te sınanmış dil gerçeklerini tutar. Nox derleyicisi bu depodan değiştirilmez. Kanıtlı Nox limitasyonları ve repro dosyaları [nox-limitasyonlari.md](nox-limitasyonlari.md) belgesindedir.

## Sürüm durumu

- `toolchain/manifest.json` Nox aralığını `2.1.30`–`2.9.23` ve CI etiketini `v2.9.23` olarak sabitler. CI etiketi aralığın en üstüne eşit olmak zorundadır. `scripts/mobile_package.py` bunu denetler.
- Alt sınır `2.1.30`'dur: Nox testleri ve on self-check'in geçtiği en eski sürüm odur (macOS arm64, kaynaktan derlenmiş `noxc`). Aura silmenin amortize sabit zaman olmasına (2.1.3), `nox.mem.stats()`'a (2.1.5) ve modül globalini `return` ile döndürmenin çökmemesine (2.1.30) dayanır.
- Sabitin yükseltilmesi ayrı bir iştir: `manifest.json`, `components.json`, `.github/workflows/certify.yml` ve `mobile_package.py` içindeki örnek birlikte güncellenir, sonra `scripts/certify.sh` üç kabukta geçmelidir.
- Gömme ABI'si `NOX_EMBED_ABI 1` olarak sürer.
- Yerel doğrulama macOS arm64'te yapıldı. Windows ve Linux CI'da yeni etiketle ilk kez koşacak.

## Çözülen istek

Göreli `extern def ... from "native/libaura_host.dylib"` yolu Nox 2.0.178'den beri proje kökünde de aranır. Örnek klasöründen `noxc run main.nox` çalışır. Önceki not (`noxc-extern-yolu.md`) bu yüzden kaldırıldı.

## Sınanmış gerçekler (noxc 2.0.185 ve 2.0.188)

Çalışır:

- `lambda: ...` ve `lambda a, b: ...`. Kapanış değişkenleri yalnız okunur.
- Protokol değer tipi: `nav: Navigates | None` alanı, `list[Shape]`, `-> Shape`.
- Jenerik sınıf ve onun alanı, listesi, `| None` birleşimi: `class Sig[T]`, `Sig[int]` alanı, `list[Sig[int]]`.
- Jenerik metot, `*args`, `**kwargs`, yalnız anahtarlı parametre, `@property`, `@staticmethod`, `@classmethod`, sınıf düzeyi sabit, `nonlocal`, çoklu kalıtım, `__del__`.

2.9.23'te ayrıca çalışır (eskiden sınırdı, kayıt: [nox-limitasyonlari.md](nox-limitasyonlari.md)):

- `dict` değeri üzerinden kapanan döngü çıkışta askıda kalmaz (L1, 2.1.2).
- `dict`, `set` ve `OrderedDict` silme amortize sabit zamandır (L2, 2.1.3).
- `class Alt(Taban[int])` derlenir (L3, 2.1.5).
- `nox.mem.stats()` ayırma sayaçlarını verir (L4, 2.1.5).
- Modül globalini `return` ile döndürmek çıkışta çökmez (L7, 2.1.30).

Kısıt olarak kalır: `isinstance` ve `weakref` yoktur (L6, tasarım kararı).

## Dikkat: `from modül import değişken` anlık kopyadır

Nox 2.2.45'ten beri `from M import VAR`, değişkenin içe aktarma anındaki değerini bağlar (Python ile aynı). Modül onu sonradan değiştirirse içe aktaran taraf eski değeri görür. Değişen modül durumu bir fonksiyonla okunur. `examples/files` self-check'i bu yüzden `current_drop_id()` ve `last_dragged()` kullanır.
