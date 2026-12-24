# Nox limitasyonları ve geliştirme önerileri

> **Durum (24 Aralık 2026):** L1, L2, L3, L4, L5 ve L7 Nox'ta kapandı; repro'lar `noxc 2.9.23` ile yeniden koşuldu. L7'nin kök nedeni bu belgede şüphelenilen atama değil, modül globalini `return` ile döndürmekti (Nox 2.1.30). L6 tasarım kararı olarak kalır. Aura'daki geçici çözümler (`IntIndex`, `_keep_path`, `_roots[0]`) 1.3.4'te kaldırıldı. Aşağısı 2.0.188'e ait tarihsel kayıttır.

Bu belge Aura'yı geliştirirken karşılaşılan ve **çalıştırılarak kanıtlanmış** Nox sınırlarını tutar. Tahmin yoktur; kanıtı olmayan yer açıkça "çıkarım" diye işaretlidir. Düzeltmeleri Nox'un sahibi yapacak; **issue açılmayacak** ve Aura bu depodan Nox dosyalarına hiçbir şey yazmaz (AGENTS.md bölüm 76 ve 111). Belge düzeltme sırasında tek başvuru olacak şekilde yazıldı: her madde için tekrar üretme komutu, Nox kaynağında nereden başlanacağı ve "düzeldi" sayılması için kabul ölçütü var.

Nox kaynağı `~/Documents/nox-lang` (v2.0.188) yalnız **okundu**; "başlangıç noktaları" satırları o okumadan gelir ve satır numaraları o sürüme aittir.

## Ortam

- Tarih: 2026-11-10 (ölçümler 6 Kasım 2026'da alındı, repro'lar 10 Kasım'da `noxc 2.0.188` ile yeniden doğrulandı). macOS arm64.
- Sınanan sürümler: `noxc 2.0.185` ve `2.0.188`. Sonuçlar ikisinde de aynıdır.
- Tüm repro dosyaları `docs/nox-repro/` altındadır. Hepsini bir komutla koşturmak için:

```sh
docs/nox-repro/run.sh 20
```

Düzeltmeden sonra beklenen çıktı: `dict_cycle_exit` "bitti rc=0" (şu an "ASKIDA"), `generic_base` derlenir (veya açık tanı verir), `silme ölçeği` tablosunda 10000→20000 katsayısı 2'ye yakın.

## Özet

| # | Konu | Tür | Etki | Kanıt |
| --- | --- | --- | --- | --- |
| L1 | Sözlük içeren döngü çıkışta askıda kalıyor (toplayıcı kendi kilidini bekliyor) | Hata | Yüksek | `dict_cycle_exit.nox` |
| L2 | `dict`, `set` ve `OrderedDict` silme işlemi doğrusal | Performans | Yüksek | `delete_scaling.nox` |
| L3 | Somut jenerik sınıf taban sınıf olamıyor | Dil boşluğu | Orta | `generic_base.nox` |
| L4 | Bellek ayırma sayacı yok | Eksik API | Orta | arama sonucu, aşağıda |
| L5 | Belge `__del__` yok diyor, `__del__` çalışıyor | Belge | Düşük | `destructor_doc.nox` |
| L6 | `isinstance` ve `weakref` yok | Tasarım kararı | Bilgi | `isinstance_missing.nox` |
| L7 | Modül düzeyi `str` değişkenine atama çıkışta RC havuzunu bozabiliyor (şüphe, bağımsız repro yok) | Olası hata | Yüksek | Aura içinde: aşağıda |

Önerilen sıra: L1 (kök neden büyük olasılıkla belli), L7 (L1 ile ilgili olabilir, bkz. L7), L2, L4, L3, L5. L6 bir istek değildir, yalnız Aura'nın neden bazı yollarla gitmediğini açıklar.

## L1. Sözlük içeren döngü çıkışta askıda kalıyor

Bir nesne, kendisine (veya bir döngü üzerinden kendisine) dönen bir `dict` değeri taşıyorsa program işini bitirir, son `print` yazılır, süreç çıkışta sonsuza kadar askıda kalır. Sürecin CPU'su doludur.

Minimal repro (`docs/nox-repro/dict_cycle_exit.nox`):

```nox
class Node:
    kids: dict[str, Node]

    def __init__(self) -> None:
        self.kids = {}


def make() -> None:
    a: Node = Node()
    a.kids["self"] = a


make()
print("cycle ok")
```

| Durum | Sonuç |
| --- | --- |
| Beklenen | `cycle ok` yazılır, program çıkar |
| Gerçek | `cycle ok` yazılır, süreç çıkmaz (15–20 sn sonra elle durduruldu, ilk gözlemde 240 sn) |
| Kontrol: aynı döngü `list` ile (`list_cycle_exit.nox`) | çıkar |
| Kontrol: `dict` var, döngü yok (`dict_no_cycle_exit.nox`) | çıkar |
| İki düğümlü karşılıklı bağ (`dict[int, Node]` ve `parent`) | çıkmaz |

Tetikleyici `dict` değeri üzerinden kapanan döngüdür.

### Kanıt: askıdaki sürecin yığını

Askıdaki süreç macOS `sample` ile örneklendi (2 sn, 1492 örnek, hepsi ana iş parçacığında):

```
main
  nox_runtime_deinit
    Node_trace  (+384)
      nox_rc_release_enqueue_fixed
        nox_cycle_possible_root      (1489 / 1492 örnek)
          cthread_yield              (3 örnek)
```

Yani süreç `nox_runtime_deinit` içindeki son döngü toplamasında, üretilen `Node_trace` fonksiyonundan `nox_cycle_possible_root` içine giriyor ve orada **bir spin kilidini bekleyerek** (`cthread_yield`) dönüyor.

### Kök neden (çıkarım; yığın ve kaynak yorumuyla güçlü biçimde desteklenir, değişiklikle doğrulanmadı)

`runtime/alloc/cycle_detector.zig:312` `nox_cycle_possible_root` ilk iş olarak `state.cycle_gc_lock.lock()` alır (satır 327). Aynı fonksiyonun yorumu (satır 315–319) bu kilidin **yeniden girilebilir olmadığını** ve içeriden `nox_cycle_collect` çağrılırsa "kendi kendisiyle kilitleneceğini" söyler; bu yüzden eşik aşılınca `collectLocked` çağrılır. `nox_runtime_deinit` (`runtime/alloc/asap.zig:897`) çıkışta `nox_cycle_collect(rt)` çağırır; bu çağrı kilidi tutarken üretilen `Node_trace` çocukları gezer ve `nox_rc_release_enqueue_fixed` (`runtime/alloc/arc.zig:587`) üzerinden `nox_cycle_possible_root`'a girer, aynı kilidi tekrar almak ister ve sonsuza kadar döner.

Neden yalnız `dict` için olduğu **belirlenmedi**: `list` ile aynı döngü çıkıyor. İki dal `compiler/codegen_qbe/layout.zig:426` `genClassTrace` içinde ayrılıyor (satır ~447–470: `list_class_fields` ve `dict_class_fields` ayrı toplanıyor). Fark, dict yolunun çocuk için bırakma/kuyruğa alma çağrısı üretip list yolunun üretmemesi olabilir; bunu kaynağı okuyarak doğrulamak gerekir.

### Düzeltme için başlangıç noktaları

1. `compiler/codegen_qbe/layout.zig` `genClassTrace`: dict-of-class dalı (`dict_class_fields`) çocukları neden `_release_enqueue` yoluyla işliyor; list dalıyla karşılaştır.
2. `runtime/alloc/cycle_detector.zig` `nox_cycle_possible_root`: toplama sırasında (kilit tutulurken) çağrılırsa kilit almadan dönmeli, ya da toplayıcı "toplama sürüyor" bayrağıyla bu çağrıları yoksaymalı.
3. `nox_runtime_deinit`'te son toplamanın kilidi nasıl aldığına bak (`nox_cycle_collect` mi `collectLocked` mi).
4. Aynı kök nedenin çıkış dışındaki eşik tetiklemeli toplamalarda da olup olmadığını denetle: uzun yaşayan bir programda dict-döngülü nesneler biriktikten sonra eşik aşılırsa aynı kilitlenme yaşanabilir (denenmedi).

### Kabul ölçütü

`docs/nox-repro/run.sh` içinde `dict_cycle_exit` satırı "bitti rc=0: cycle ok" vermeli; `list_cycle_exit` ve `dict_no_cycle_exit` değişmeden çıkmalı. İki düğümlü `dict[int, Node]` + `parent` varyantı da çıkmalı.

### Neden önemli (framework'ten bağımsız)

Ebeveyn bağı olan ağaç ve graf yapıları doğal olarak `dict[str, Node]` çocuk tablosu ve geri bağ kullanır. Bu desen, işi doğru bitirip kapanışta takılan bir programa yol açıyor ve kullanıcıya hiçbir hata mesajı gelmiyor.

**Aura'ya etkisi.** ADR-001 `dict[int, Element]` kullanılamadığı için paralel liste kuralını zorunlu kılıyor. Element, State ve RenderObject ağaçları ebeveyn bağı taşıdığından çoğu yapı sözlük kullanamıyor. Kayıt yapıları bu yüzden doğrusal listeler olarak kalmıştı (bkz. L2).

## L2. `dict`, `set` ve `OrderedDict` silme işlemi doğrusal

`dict`, `set` ve `nox.collections.OrderedDict` ekleme sırasını korur. Eleman silme sabit zamanlı değildir: n elemanı tek tek silmek ikinci derecedendir. Ekleme ve arama ihmal edilebilir sürede biter.

Repro: `docs/nox-repro/delete_scaling.nox` (kullanım: `delete_scaling.bin <işlem> <n>`; işlem `none|del|pop|discard|ordered`). Kullanıcı CPU saniyesi (n eleman ekleyip hepsini silme), makine yükü düşük, 10 Kasım 2026, `noxc 2.0.188`:

| Yapı ve işlem | n=5000 | n=10000 | n=20000 | 10000→20000 katı |
| --- | ---: | ---: | ---: | ---: |
| ekleme (`none`, kontrol) | 0,00 | 0,00 | 0,00 | - |
| `del d[k]` | 0,07 | 0,29 | 1,52 | 5,2 |
| `d.pop(k)` | 0,07 | 0,30 | 1,51 | 5,0 |
| `s.discard(k)` | 0,07 | 0,30 | 1,53 | 5,1 |
| `OrderedDict.remove(k)` | 0,25 | 1,01 | 4,10 | 4,1 |

Doğrusal olsaydı katsayı 2, ikinci derece için 4 beklenir. Makine yükü çok yüksekken (6 Kasım) mutlak değerler 3–4 kat büyüktü, oranlar aynıydı. Daha önce 40.000 elemanda `del` için duvar saati 12,7 sn ölçüldü.

### Kök neden (kaynakta görüldü)

`runtime/collections/dict.zig` içinde `removeAt` (satır ~461) her silmede:

1. `d.entries.orderedRemove(i)` çağırır: ekleme sırasını korumak için sonraki tüm girdileri kaydırır, O(n).
2. Hash indeksi varsa (`index_built`) onu **baştan siler ve yeniden kurar** (`d.index.deinit(...)`, `buildIndex(...)`), bu da O(n).

`nox_dict_remove` (satır 482) ve `nox_dict_pop` (satır 495) ikisi de buna gider. Kaynağın kendi yorumu bunu "Karmaşıklık O(n) ... bilinen sınırlama" olarak kaydeder ve `nox-teknik-spesifikasyon.md` §3.266 ile `project/v2-hazirlik-yol-haritasi.md:27` ("Silme O(n)") da aynı şeyi söyler. Yani Nox bunu biliyor; bu madde, sınırlamanın pratikteki bedelini ölçülü olarak kayda geçiriyor.

`nox.collections.OrderedDict` ve `Set` Nox ile yazılmış (`stdlib/nox/collections.nox`) ve silmede `_hx_rebuild(...)` çağırıyor (satır 240, 257, 335, 390, 416): aynı sınıfta. `set[T]` yerleşik türü için aynı yolun kullanıldığı **doğrulanmadı**, ama ölçüm aynı katsayıyı veriyor.

### Düzeltme için başlangıç noktaları

- `removeAt`'te girdiyi silmek yerine **mezar taşı** bırak (`entries[i]` ölü işaretlenir, hash indeksinde ilgili yuva da ölü/silinmiş işaretlenir) ve ölü sayısı canlıdan fazla olunca bir kerede sıkıştır ve indeksi o zaman yeniden kur. Amortize O(1) silme verir ve ekleme sırasını korur. Yineleme (`for k in d`) ölü girdileri atlamalı; `len` canlı sayıyı döndürmeli.
- Hash indeksini her silmede yeniden kurmaktan vazgeç. Kaydırma gerekmiyorsa indeksteki konumlar zaten doğrudur.
- `OrderedDict.remove` ve `Set` için aynı fikri `collections.nox` içinde uygula ya da yerleşik dict'e bağla.
- Düzeltilemiyorsa `docs/language/types.md` ve `docs/stdlib/collections.md` içine her işlemin karmaşıklığını yaz; şu an yalnız spec'te geçiyor.

### Kabul ölçütü

`run.sh` "silme ölçeği" tablosunda `del`, `pop`, `discard` ve `ordered` için 10000→20000 katsayısı 3'ün altına inmeli (ideal 2). 40.000 eleman silme 1 sn'nin altında olmalı. Eklemenin sırası ve `for` ile yineleme sırası değişmemeli (mevcut dict/set testleri geçmeli).

### Neden önemli (framework'ten bağımsız)

Önbellekler, kayıt defterleri, "bağlı öğeleri sil" döngüleri ve oturum tabloları `dict`'ten yoğun silme yapar. Silme doğrusal olunca 20.000 kayıtlık bir tabloyu boşaltmak saniyeler sürüyor.

**Aura'ya etkisi.** Sözlük silmesi kullanılamaz. Aura, kayıt yapılarında silmeyi mezar taşı ve seyrek sıkıştırma ile yapan `IntIndex` yazmak zorunda kaldı (`aura/widgets/int_index.nox`, ADR-009 güncellemesi). Çözüm çalışıyor ama Nox'un standart yapısının yerine geçen ek koddur. L2 düzelirse `IntIndex` düz sözlüğe indirilebilir.

## L3. Somut jenerik sınıf taban sınıf olamıyor

`class Sub(Base[int])` sözdizimi hatasıdır. Jenerik sınıf, alan tipi, liste elemanı, `| None` birleşimi ve jenerik metot olarak kullanılabiliyor; yalnız taban olamıyor. Bu bir dil özelliği isteğidir.

Repro: `docs/nox-repro/generic_base.nox`.

| Durum | Sonuç |
| --- | --- |
| Beklenen | derlenir, `3` yazar (ya da "somut jenerik sınıf taban olamaz" diyen açık tanı) |
| Gerçek | `syntax error: unexpected '[' (expected ')')` |

### Kaynakta görüldü

`compiler/parser/parser.zig:855` `parseClassDef` tabanları ayrıştırır; ek tabanlar (satır 867) `self.expect(.identifier)` ile **yalnız düz bir tanımlayıcı** olarak alınır. Birinci taban için de aynı biçim geçerli görünüyor. Bu yüzden `Base[int]` köşeli parantezde sözdizimi hatası verir, tip denetimine hiç ulaşmaz. `docs/language/classes.md:221` yalnız çoklu kalıtım için "generic classes cannot be bases" der; tek kalıtım için açık bir cümle yok.

### Düzeltme için başlangıç noktaları

- Seçenek (b), küçük: hata mesajını anlamlı yap. Taban konumunda `[` görülürse "a concrete generic class cannot be a base class" de ve `classes.md`'ye yaz.
- Seçenek (a), özellik: taban sözdizimini `identifier [ type_args ]` olarak kabul et, `ast.zig`'deki sınıf tanımına taban tip argümanlarını ekle, tip denetimi taban sınıfı `Base[int]` olarak somutlaştırsın (monomorphisation zaten jenerik sınıf başına kopya üretiyor). Muhtemelen etkilenen yerler (kod okunarak doğrulanmadı): `compiler/parser/parser.zig`, `compiler/parser/ast.zig`, `compiler/typecheck/` (taban çözümleme), `compiler/codegen_qbe/` (vtable ve alan yerleşimi).

### Kabul ölçütü

`generic_base.nox` ya derlenip `3` yazmalı ya da `syntax error` yerine taban sınıf kısıtını adıyla söyleyen bir hata vermeli. Mevcut jenerik sınıf testleri değişmeden geçmeli.

### Neden önemli (framework'ten bağımsız)

Jenerik bir kapsayıcıyı belirli bir türe uzmanlaştırıp davranış eklemek yaygın bir kalıptır: `class IntStack(Stack[int])`, `class UserRepo(Repository[User])`. Bunun yerine bugün bileşim ve elle yönlendirme gerekiyor.

**Aura'ya etkisi.** AGENTS.md bölüm 72'nin `State[T]` hedefi yazılamıyor. `State` jenerik olamıyor, widget alanları `create_state` sırasında kopyalanıyor (ADR-001, ADR-003).

## L4. Bellek ayırma sayacı yok

Bir Nox programı çalışma zamanının ayırma sayısını, ayrılan toplam baytı veya canlı nesne sayısını okuyamıyor. Bu bir API isteğidir.

Kanıt: `stdlib/nox/*.nox` ve `docs/stdlib/*.md` içinde ayırma, yığın veya canlı nesne sayacı arayan sorgu sonuç vermedi (`alloc_count`, `heap_stat`, `allocation_count`, `bytes_allocated`, `live_objects`, `gc_stat`, `memory_usage`, `rss`). `nox.mem` yalnız işaretçi işlemleri içerir (`copy`, `move`, `set`, `read_volatile`, `write_volatile`). Çalışma zamanı ortam değişkenleri (`NOX_STACK_PAINT`, `NOX_POOL_WORKERS`, `NOX_RESOURCE_DIR` vb.) arasında ayırma istatistiği yok. `docs/internals/runtime.md` yalnız hata ayıklama kipinde `DebugAllocator`'ın sızıntıları raporladığını söyler.

### Düzeltme için başlangıç noktaları

- Sayaçlar `runtime/alloc/asap.zig:233` `RuntimeState` içinde durabilir. Ayırma noktaları: `nox_alloc` ve `nox_rc_alloc` (`runtime/alloc/arc.zig`).
- **Dikkat:** `arc.zig` Release kipinde serbest blokları kendi boyut sınıfı havuzunda geri dönüştürüyor (`use_pool`, `nox_rc_alloc` içinde `pop`, `nox_rc_free_payload` içinde `push`). Anlamlı bir sayaç hem "yeni ayırma" hem "havuzdan yeniden kullanım" ayrımını, hem de canlı nesne sayısını (ayırma eksi serbest bırakma) vermeli; yalnız `nox_alloc`'u saymak havuzlanan nesneleri kaçırır.
- Çok iş parçacıklı çalışma zamanı olduğu için (`WorkerPool`) sayaçlar iş parçacığı başına tutulup okunurken toplanmalı; kapalıyken maliyet sıfıra yakın olmalı.
- Stdlib yüzeyi: örneğin `nox.mem.stats()` (`stdlib/nox/mem.nox`, `docs/stdlib/mem.md`) toplam ayırma, toplam bayt, canlı nesne.

### Kabul ölçütü

Küçük bir Nox programı, bir döngüde N sınıf örneği oluşturup bıraktıktan sonra canlı nesne sayısının başlangıca döndüğünü ve toplam ayırma sayısının N kadar arttığını okuyabilmeli.

### Neden önemli (framework'ten bağımsız)

Karşılaştırmalı performans ölçümlerinde ayırma sayısı süreden bağımsız, gürültüsüz bir metriktir. Sızıntı ve yaşam döngüsü testleri ("mount → unmount sonrası sıfır canlı nesne") bugün yalnız dolaylı yoldan yazılabiliyor. Üçüncü taraf kütüphaneler kendi benchmark paketlerinde ayırma raporlayamıyor.

**Aura'ya etkisi.** AGENTS.md bölüm 86 her benchmark'ın ayırma sayısını raporlamasını ister. `FramePump` `widgets_built` ve `elements_updated` gibi mantıksal sayaçları tutuyor; gerçek heap ayırması ölçülemiyor. Bölüm 68 "önce ölç" diyor, ayırma kısmı ölçülemiyor.

## L5. Belge `__del__` yok diyor, `__del__` çalışıyor

`docs/language/memory.md` (satır 96) "no destructor/`__del__` method, no weak references" der. CHANGELOG 2.0.74 yok edici eklediğini yazar ve çalışır.

Repro: `docs/nox-repro/destructor_doc.nox`. Çıktı: `in scope`, `del a`, `after scope`. Yok edici kapsam sonunda çalıştı.

**Öneri.** `memory.md` güncellensin. Weak reference cümlesi doğrudur ve kalmalı.

## L6. `isinstance` ve `weakref` yok (tasarım kararı)

`docs/language/classes.md` "There is no `isinstance` and no run-time type test" der. Repro `isinstance_missing.nox` `undefined function or class: isinstance` ile derlenmez. `weakref` modülü yoktur.

Bu bir hata ya da istek değildir. Aura bunlara göre tasarlanmıştır: tip ayrımı protokol, sanal metot veya `type_id` ile yapılır. Protokol artık değer tipidir (`Navigates | None` alanı çalışır), bu yüzden `Element` tabanındaki alana özgü metotlar protokol alanlarına taşınabilir (ADR-034).

## L7. Modül düzeyi `str` atamasının ardından çıkışta çökme (şüphe)

Bu madde **kanıtlanmış bir Nox hatası değil, Aura içinde daraltılmış bir belirtidir**; bağımsız küçük bir repro elde edilemedi.

Belirti: `examples/files` self-check'i "ok" yazdıktan sonra `nox_runtime_deinit` → `nox_rc_pool_drain` içinde SIGSEGV (`rc=139`) ile çıkıyordu. Kullanıcı çökme raporu aynı yığını gösterir. `NSEventThread` ve dizin listeleme işçisi canlıydı.

Daraltma (hepsi `examples/files` üzerinde, derlenmiş ikili, üç ile beş koşu):

| Deney | Sonuç |
| --- | --- |
| Self-check'in son `host.frame()` çağrısından önce kes | çıkar |
| O kareden sonra kes (klasör bırakıldı) | çöker |
| Klasör yerine var olan metin dosyası bırak | çıkar |
| Bırakmada görüntü açmayı klasör için atla | çöker |
| Dinleyicide `start_listing` ve `invalidate` ayrı ayrı çıkar | çöker |
| Dinleyicide `set_listing_root(path)` çıkar | çıkar |
| `set_listing_root` içinde yalnız `_root = path` | çöker |
| Aynı fonksiyonda önceki değerleri `_keep_path` ile canlı tut | çöker |
| `_root` bir `list[str]` hücresinin elemanı olsun (`_roots[0] = path`) | çıkar (5/5) |
| LLVM ve QBE arka uçları | ikisi de çöker |
| `NOX_POOL_WORKERS` 1, 2, 8 | değişmez |

Çalışma zamanı kaynağı (`runtime/alloc/arc.zig`): havuz, serbest bloğun ilk 8 baytına sonraki işaretçiyi yazar; `nox_rc_pool_drain` bu listeyi gezer. Serbest kalmış bir nesnenin sayaç kelimesine gelen geç bir `retain`, `release` veya yazma listeyi bozar ve çıkışta geçersiz adres okunur. Belirti bununla uyumludur; hangi nesnenin bozulduğu belirlenmedi.

**L1 ile olası ilişki.** L1'de kök neden çıkıştaki toplayıcının kilididir; L7 ise çıkışta `nox_rc_pool_drain` içinde bozuk bir serbest liste. İkisi de `nox_runtime_deinit` sırasında ortaya çıkıyor (önce `nox_cycle_collect`, sonra `nox_rc_pool_drain`). L1 düzeldikten sonra ucuz bir kontrol yapılabilir: `aura/files/listing.nox` içindeki `_roots[0]` geçici olarak eski `_root: str` haline çevrilip `files` self-check'i koşulur; çökme sürüyorsa L7 ayrı bir hatadır.

Aynı dosyadaki `_keep_path` ve `_keep_names` önceki iki değeri canlı tutmak için yazılmış eski bir yamadır ve aynı sorunun izi olabilir. Bağımsız repro (`docs/nox-repro/` altında değil) şu yapıyla çökmedi: modül düzeyi iki `str`'e, saklanan bir kapanış üzerinden gelen parametre atamak; ve `listing.nox`'u pencere olmadan doğrudan sürmek.

**Aura'ya etkisi.** Düzeltme Aura'da yapıldı: `_root` artık liste hücresinde (`aura/files/listing.nox`). Başka yerlerde modül düzeyi `str` yeniden ataması (`_current`, `_requested`, `_path_a`) duruyor ve aynı sınıf risk taşıyor olabilir.

**Öneri.** Nox tarafında, `examples/files` self-check'ini koşturup `_root` atamasını geri alarak çökmeyi gösteren bir azaltma (delta debugging) yapılsın. Aura tarafında `files` self-check'i bu hatanın regresyon korumasıdır (`certify.sh` çıkış kodunu denetler).

## Sandığımız ama çözülmüş olanlar

Eski ADR ve notlar bunları sınır sayıyordu. `noxc 2.0.185/188` ile sınandı, artık çalışıyorlar. Bunlar için Nox'a istek açılmamalı.

| Konu | Durum |
| --- | --- |
| `lambda` | Çalışır. Kapanış değişkenleri yalnız okunur |
| Protokolün alan ve liste tipi olması | Çalışır (2.0.34) |
| Jenerik sınıf alanı, `list[Sig[int]]`, `Sig[str] \| None` | Çalışır |
| Göreli `extern def ... from "yol"` | Proje kökünde de aranır (2.0.178). Örnek klasöründen `noxc run main.nox` çalışır |
| `*args`, `**kwargs`, `@property`, sınıf sabiti, `nonlocal`, çoklu kalıtım | Çalışır |

## Bu belgenin sınırı

- Repro'lar macOS arm64'te koşuldu. Linux ve Windows'ta sonuç sınanmadı.
- L1'in kök nedeni örneklenen yığın ve kaynak yorumuyla desteklenir ama bir değişiklikle doğrulanmadı; Nox dosyalarına yazılmadığı için doğrulama düzeltmeyi yapacak kişiye bırakıldı.
- L2'deki mutlak süreler makine yüküne bağlıdır; ölçek oranı güvenilir olandır.
- L7 kanıtlanmış bir Nox hatası değildir (bağımsız repro yok).
