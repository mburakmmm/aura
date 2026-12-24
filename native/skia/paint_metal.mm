// ADR-035: Skia Ganesh için Metal bağlamı ve CAMetalLayer sunumu. Skia ve Metal tipleri bu dosyanın dışına çıkmaz.
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include "paint_gpu.h"

#include "include/core/SkColorSpace.h"
#include "include/core/SkSurface.h"
#include "include/gpu/ganesh/GrDirectContext.h"
#include "include/gpu/ganesh/mtl/GrMtlBackendContext.h"
#include "include/gpu/ganesh/mtl/GrMtlDirectContext.h"
#include "include/gpu/ganesh/mtl/SkSurfaceMetal.h"
#include "include/ports/SkCFObject.h"

// Skia bağlamıyla aynı komut kuyruğu: sunum komutları çizim komutlarından sonra sıralanır.
static id<MTLCommandQueue> g_queue = nil;

sk_sp<GrDirectContext> aura_gpu_make_context(void) {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (device == nil) {
            return nullptr;
        }
        id<MTLCommandQueue> queue = [device newCommandQueue];
        if (queue == nil) {
            return nullptr;
        }
        GrMtlBackendContext backend = {};
        backend.fDevice.retain((__bridge GrMTLHandle)device);
        backend.fQueue.retain((__bridge GrMTLHandle)queue);
        sk_sp<GrDirectContext> context = GrDirectContexts::MakeMetal(backend);
        g_queue = context ? queue : nil;
        return context;
    }
}

sk_sp<SkSurface> aura_gpu_wrap_layer(GrDirectContext *context, void *layer, void **drawable_slot) {
    if (context == nullptr || layer == nullptr || drawable_slot == nullptr) {
        return nullptr;
    }
    // Skia yüzeyi tembel örnekler: drawable tutamacı flush sırasında bu yuvaya yazılır.
    // Yuva, flush ve sunum bitene kadar yaşayan bir adres olmalıdır (yerel değişken olamaz).
    *drawable_slot = nullptr;
    return SkSurfaces::WrapCAMetalLayer(context, (GrMTLHandle)layer, kTopLeft_GrSurfaceOrigin, 1, kBGRA_8888_SkColorType,
                                        nullptr, nullptr, (GrMTLHandle *)drawable_slot);
}

void aura_gpu_present(void *drawable, int wait) {
    if (drawable == nullptr) {
        return;
    }
    @autoreleasepool {
        if (g_queue != nil) {
            id<CAMetalDrawable> target = (__bridge id<CAMetalDrawable>)drawable;
            id<MTLCommandBuffer> commands = [g_queue commandBuffer];
            [commands presentDrawable:target];
            [commands commit];
            if (wait != 0) {
                [commands waitUntilCompleted];
            }
        }
    }
    CFRelease(drawable);
}

extern "C" void *aura_gpu_debug_make_layer(int width, int height) {
    id<MTLDevice> device = MTLCreateSystemDefaultDevice();
    if (device == nil) {
        return nullptr;
    }
    CAMetalLayer *layer = [CAMetalLayer layer];
    layer.device = device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = NO;  // okuma için
    layer.drawableSize = CGSizeMake(width, height);
    return (void *)CFBridgingRetain(layer);
}

extern "C" void aura_gpu_debug_free_layer(void *layer) {
    if (layer != nullptr) {
        CFRelease(layer);
    }
}

extern "C" int aura_gpu_debug_read_drawable(void *drawable, int x, int y, uint32_t *argb) {
    if (drawable == nullptr || argb == nullptr || g_queue == nil) {
        return -1;
    }
    @autoreleasepool {
        id<CAMetalDrawable> target = (__bridge id<CAMetalDrawable>)drawable;
        id<MTLCommandBuffer> fence = [g_queue commandBuffer];  // aynı kuyruk: önceki çizim bitince tamamlanır
        [fence commit];
        [fence waitUntilCompleted];
        uint8_t px[4] = {0, 0, 0, 0};
        [target.texture getBytes:px bytesPerRow:4 fromRegion:MTLRegionMake2D((NSUInteger)x, (NSUInteger)y, 1, 1) mipmapLevel:0];
        *argb = ((uint32_t)px[3] << 24) | ((uint32_t)px[2] << 16) | ((uint32_t)px[1] << 8) | (uint32_t)px[0];
    }
    return 0;
}
