# ADR-009 Signal abonelikleri

## Context

ADR-003 state invalidation'ını kilitler ve Signal aboneliğinin ömrünü ayrı bir karara bırakır. Nox `weakref` sunmaz. `dict[int, Element]` döngü toplayıcısını süreç çıkışında askıda bırakır. Signal, Computed ve Effect widget ağacının yerine geçmez; yalnız okuyan elementi kirletir.

## Decision

`Signal` tamsayı, `TextSignal` metin tutar. Nox generic sınıfı alan tipi olarak kabul etmediği için bu somut tipler kullanılır. `set` aynı değerde bildirim üretmez. `get`, build sırasında aktif elementin kimliğini kaydeder. Sinyal element nesnesi saklamaz. Abonelik, framework modülünde sinyal kimliği ile element kimliğinin paralel listesidir. `BuildOwner` monte elementleri paralel kimlik ve nesne listelerinde tutar, bildirimi bu listeden kirli kuyruğa çevirir. Unmount aynı listedeki kimliği siler; sinyal modülüne geri çağrı yoktur.

`Computed` okuduğu sinyallere abone olur. Değerlendirme yığınında aynı kimlik görünürse `cyclic computed dependency` hatası verilir. Element unmount, kendi kimliğini sinyallerden siler. Build kapsamı iç içe rebuild için bir yığındır ve rebuild bitince kalkar.

Sayaç `State.invalidate` çağırmaz. Düğme sinyal yazar. Yalnız sinyali okuyan builder yeniden kurulur.

## Alternatives

Element nesnesini sinyalde tutmak unmount sonrası sarkan referans bırakırdı. Global rebuild, statik başlığı da yeniden kurardı. `weakref` dilde yoktur.

## Consequences

Tek UI iş parçacığı varsayımı sürer. Sinyal kaydı framework build kapsamına bağlıdır. Olay içinden `get` abonelik eklemez.

## Migration

Abonelik kimliği değişirse `BuildOwner` araması ve unmount temizliği birlikte güncellenir. `State.invalidate` durur.

## Güncelleme: kayıt yapıları (6 Kasım 2026)

Karar değişmedi: sinyal element nesnesi tutmaz, abonelik kimlikle kurulur, unmount aboneliği siler. Değişen, kayıt yapılarının maliyetidir.

Context: Paralel listelerin doğrusal taranması kurulumu ikinci dereceden yapıyordu. Ölçüm (`benchmarks/suite.nox`, `bench_signal_scale`): 2000 okuyucunun kurulumu 146 ms, hepsinin yeniden kurulumu 175 ms sürüyordu. 10.000 widget'ın kurulumu 93–120 ms'ydi. Nox sözlüğünde `del` doğrusaldır (40.000 silme 12,7 sn), bu yüzden sözlüğe geçiş tek başına yetmez.

Decision:

- `BuildOwner` kimlikten indekse `IntIndex` tutar. Silme mezar taşı bırakır; ölü kayıt canlıdan çok olunca sıkıştırılır. Element listesinden çıkarma son elemanı boşluğa taşır.
- Sinyal başına izleyici kümesi `IntIndex`tir. Element yeniden kurulurken önce hepsini bırakıp sonra yeniden abone olmaz: `begin_signals` eski listeyi saklar, `end_scope` içinde `commit_signals` yalnız artık okunmayan sinyalleri bırakır. Unmount hepsini bırakır.
- `Computed` kenarları ve durumu sözlüktür. Kenar yalnız bir basamak yayılır; bu davranış korunmuştur.
- Kirli kuyruğa boyama bayrağı (`in_paint_queue`) eklendi; `schedule_paint` artık kuyruğu taramaz.

Sonuç (düşük yükte üç koşu, `noxc 2.0.188`): 2000 okuyucu kurulumu 146 → 2,5 ms, hepsinin yeniden kurulumu 175 → 1,2 ms, 10.000 widget kurulumu 93–120 → yaklaşık 11 ms. Süreler okuyucu sayısıyla doğrusal büyür. Tek sinyal bildirimi 0,02 ms’nin altında kaldı. Testler: `tests/registry_test.nox`.

Alternatives: Her silmede sözlük kullanmak (Nox'ta doğrusal). Zayıf referans (Nox'ta yok). Sinyalde element nesnesi tutmak (sarkan referans).

Migration: Kayıt alanları dahilidir; genel API değişmedi. Nox `del` maliyeti düzelirse `IntIndex` düz sözlüğe indirilebilir.

Güncelleme (2026-12-24, 1.3.4): Nox 2.1.3 silmeyi amortize sabit zamana indirdi. `IntIndex` kaldırıldı; `BuildOwner` ve sinyal başına izleyici kümesi düz `dict[int, int]` kullanır, izleyicisi kalmayan sinyalin kaydı hemen silinir. Dönüşümlü yedi koşuda ortancalar: 10.000 widget kurulumu 7,9 → 7,7 ms, `reconcile` 3,9 → 4,2 ms, 2000 okuyucu kurulumu 2,1 → 1,9 ms, hepsinin yeniden kurulumu 1,3 → 1,0 ms. Farklar ölçüm gürültüsünün içindedir.
