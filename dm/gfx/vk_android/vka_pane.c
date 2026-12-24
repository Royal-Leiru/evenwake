// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen: a part of the game's own picture, small, for a view on another display (BottomScreen.java's Live). The present thread adds one scaled copy to the
// present's command buffer when a picture is due, and nothing else: no wait, no submission of its own. A copy is ready once the present comes back to the frame slot it was
// recorded in, whose fence that thread has waited for anyway. (Android's PixelCopy finds no frame of the engine's swapchain on the Thor: "Surface doesn't have any previously
// queued frames".) Costs nothing while nobody asks.
#include "vka.h"
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

enum { FREE, RECORDED, READY, READ };
enum { N = 3, SIDE = 640 };   // the largest picture, in pixels a side
static struct { VkBuffer buf; VkDeviceMemory mem; uint32_t *map; int state, w, h, swap; unsigned slot; uint64_t n; } g_p[N];
static VkImage g_img; static VkDeviceMemory g_imem; static VkFormat g_fmt;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static struct { float x, y, w, h; int mw, mh; uint64_t period; } g_ask;   // the part as shares of the picture, the most pixels wanted
static _Atomic uint64_t g_until;   // asked for until then: a view that stops asking stops the copies
static uint64_t g_last, g_n;
static int g_bad;

static int make(VkFormat fmt) {   // present thread
    if (g_img && g_fmt == fmt) return 1;
    if (g_img) { for (int i = 0; i < N; i++) if (g_p[i].state == RECORDED) return 0;   // the old one is still written to
        vk.vkDestroyImage(V.dev, g_img, NULL); vk.vkFreeMemory(V.dev, g_imem, NULL); g_img = VK_NULL_HANDLE; g_imem = VK_NULL_HANDLE; }
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = fmt, .extent = {SIDE, SIDE, 1}, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    VkResult r = vk.vkCreateImage(V.dev, &ci, NULL, &g_img); VkMemoryRequirements mr = {0};
    if (!r) vk.vkGetImageMemoryRequirements(V.dev, g_img, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = r ? 0 : vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0)};
    if (!r && ai.memoryTypeIndex == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &g_imem);
    if (!r) r = vk.vkBindImageMemory(V.dev, g_img, g_imem, 0);
    for (int i = 0; i < N && !r; i++) if (!g_p[i].buf) {
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = SIDE * SIDE * 4, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
        if ((r = vk.vkCreateBuffer(V.dev, &bi, NULL, &g_p[i].buf))) break;
        vk.vkGetBufferMemoryRequirements(V.dev, g_p[i].buf, &mr);
        uint32_t t = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, 0);
        if (t == UINT32_MAX) t = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0);
        VkMemoryAllocateInfo ba = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t};
        if (t == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (!r) r = vk.vkAllocateMemory(V.dev, &ba, NULL, &g_p[i].mem);
        if (!r) r = vk.vkBindBufferMemory(V.dev, g_p[i].buf, g_p[i].mem, 0);
        if (!r) r = vk.vkMapMemory(V.dev, g_p[i].mem, 0, VK_WHOLE_SIZE, 0, (void **)&g_p[i].map);
    }
    if (r) { VRED("bottom screen: no memory for its picture (%d)", r); g_bad = 1; return 0; }   // what was made stays, unused
    g_fmt = fmt; return 1;
}

void vka_pane_slot(unsigned k) {   // present thread: frame slot k's fence was waited for
    if (!atomic_load_explicit(&g_until, memory_order_relaxed)) return;
    pthread_mutex_lock(&g_mu);
    for (int i = 0; i < N; i++) if (g_p[i].state == RECORDED && g_p[i].slot == k) {
        for (int j = 0; j < N; j++) if (g_p[j].state == READY) g_p[j].state = FREE;   // nobody took the older one
        g_p[i].state = READY;
    }
    pthread_mutex_unlock(&g_mu);
}

void vka_pane_record(VkCommandBuffer cb, unsigned k, vka_img *im, int cx, int cy, int cw, int ch) {   // present thread, before vkEndCommandBuffer
    uint64_t until = atomic_load_explicit(&g_until, memory_order_relaxed), now; if (!until || g_bad || (now = now_ns()) > until) return;
    if (!im || !im->inited || im->samples != 1 || im->aspect != VK_IMAGE_ASPECT_COLOR_BIT || !(im->usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT)) return;
    if (cx < 0 || cy < 0 || cw <= 0 || ch <= 0 || (uint32_t)(cx + cw) > im->w || (uint32_t)(cy + ch) > im->h) { cx = cy = 0; cw = (int)im->w; ch = (int)im->h; }
    pthread_mutex_lock(&g_mu);
    int i = 0; while (i < N && g_p[i].state != FREE) i++;
    if (i == N || now - g_last < g_ask.period) { pthread_mutex_unlock(&g_mu); return; }
    float ax = g_ask.x, ay = g_ask.y, aw = g_ask.w, ah = g_ask.h; int mw = g_ask.mw, mh = g_ask.mh;
    pthread_mutex_unlock(&g_mu);
    VkFormat f = im->f.vk; int srgb = f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_B8G8R8A8_SRGB;   // stored values through, as the screen gets them
    if (!make(srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM)) return;
    int x0 = cx + (int)(ax * cw), y0 = cy + (int)(ay * ch), w = (int)(aw * cw), h = (int)(ah * ch);
    if (w < 8 || h < 8 || x0 < cx || y0 < cy || x0 + w > cx + cw || y0 + h > cy + ch) return;
    double s = 1; if (mw < w) s = (double)mw / w; if (mh < h * s) s = (double)mh / h;
    int ow = (int)(w * s), oh = (int)(h * s); if (ow < 1 || oh < 1 || ow > SIDE || oh > SIDE) return;
    int t = y0, b = y0 + h; if (vka_origin_ll()) { t = 2 * cy + ch - y0; b = t - h; }   // stored bottom-up
    vka_barrier(cb);
    vka_img_barrier(cb, g_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageBlit bl = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{x0, t, 0}, {x0 + w, b, 1}}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {ow, oh, 1}}};
    vk.vkCmdBlitImage(cb, im->img, VK_IMAGE_LAYOUT_GENERAL, g_img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
    vka_img_barrier(cb, g_img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {(uint32_t)ow, (uint32_t)oh, 1}};
    vk.vkCmdCopyImageToBuffer(cb, g_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g_p[i].buf, 1, &c);
    VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    vk.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    pthread_mutex_lock(&g_mu);
    g_p[i].state = RECORDED; g_p[i].slot = k; g_p[i].w = ow; g_p[i].h = oh; g_p[i].swap = vka_swap_rb(); g_p[i].n = ++g_n; g_last = now;
    pthread_mutex_unlock(&g_mu);
    if (g_n == 1) VLOG("bottom screen: %d x %d of the %d x %d picture, copied to %d x %d", w, h, cw, ch, ow, oh);
}

// The part wanted (its left, top, width and height as shares of the picture), the most pixels, and pictures a second; fills px (R, G, B, A bytes, most_w * most_h * 4 of them)
// with the newest picture and returns width << 16 | height, or 0: none since the last call. Any one thread
__attribute__((visibility("default"))) int nxhost_pane(float x, float y, float w, float h, int most_w, int most_h, int rate, void *px) {
    if (most_w > SIDE) most_w = SIDE;
    if (most_h > SIDE) most_h = SIDE;
    if (rate < 1) { atomic_store(&g_until, 0); return 0; }
    pthread_mutex_lock(&g_mu);
    g_ask.x = x; g_ask.y = y; g_ask.w = w; g_ask.h = h; g_ask.mw = most_w; g_ask.mh = most_h; g_ask.period = 1000000000ull / (unsigned)rate - 4000000;
    int i = 0; while (i < N && g_p[i].state != READY) i++;
    if (i < N) g_p[i].state = READ;
    pthread_mutex_unlock(&g_mu);
    atomic_store(&g_until, now_ns() + 1000000000ull);
    if (i == N) return 0;
    int pw = g_p[i].w, ph = g_p[i].h, r = 0;
    if (px && pw <= most_w && ph <= most_h) {
        const uint32_t *s = g_p[i].map; uint32_t *o = px; size_t n = (size_t)pw * (size_t)ph; int sw = g_p[i].swap;
        for (size_t j = 0; j < n; j++) { uint32_t v = s[j]; o[j] = 0xff000000u | (sw ? (v & 0xff00) | (v >> 16 & 0xff) | (v & 0xff) << 16 : v & 0xffffff); }
        r = pw << 16 | ph;
    }
    pthread_mutex_lock(&g_mu); g_p[i].state = FREE; pthread_mutex_unlock(&g_mu);
    return r;
}
