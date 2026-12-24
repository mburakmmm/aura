#pragma once

#include <stdint.h>

#include "include/core/SkRefCnt.h"

class GrDirectContext;
class SkSurface;

// ADR-035: macOS ve iOS için Skia Ganesh bağlamını Metal üzerinde kurar.
// Cihaz veya komut kuyruğu kurulamazsa nullptr döner; çağıran raster yoluna düşer.
sk_sp<GrDirectContext> aura_gpu_make_context(void);

// ADR-035 P2b: bir CAMetalLayer'ın sıradaki çizim yüzeyini sarar. Yüzey tembel örneklenir: drawable
// tutamacı flush sırasında drawable_slot'a yazılır, bu yüzden slot kalıcı bir adres olmalıdır.
// Tutamak aura_gpu_present ile bırakılır. Sarılamazsa nullptr döner.
sk_sp<SkSurface> aura_gpu_wrap_layer(GrDirectContext *context, void *layer, void **drawable_slot);

// Çizim yüzeyini sunar ve drawable referansını bırakır. wait != 0 ise GPU bitene kadar bekler (ölçüm).
void aura_gpu_present(void *drawable, int wait);

// Yalnız test: sahipsiz bir CAMetalLayer üretir/serbest bırakır ve sunumdan önce drawable pikselini okur.
extern "C" void *aura_gpu_debug_make_layer(int width, int height);
extern "C" void aura_gpu_debug_free_layer(void *layer);
extern "C" int aura_gpu_debug_read_drawable(void *drawable, int x, int y, uint32_t *argb);
