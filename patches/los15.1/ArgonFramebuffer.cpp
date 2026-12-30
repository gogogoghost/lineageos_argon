#include "ArgonFramebuffer.h"

#include <algorithm>
#include <android-base/unique_fd.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#include <errno.h>
#include <fcntl.h>
#include <hardware/hwcomposer_defs.h>
#include <linux/fb.h>
#include <memory>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

namespace android {
namespace {

struct ArgonFramebuffer : framebuffer_device_t {
    ArgonFramebuffer() : framebuffer_device_t{} {}

    base::unique_fd fd;
    fb_var_screeninfo mode{};
    fb_fix_screeninfo memory{};
    void* pixels = MAP_FAILED;
    uint32_t page = 0;
    bool blanked = false;

    ~ArgonFramebuffer() {
        if (pixels != MAP_FAILED) {
            munmap(pixels, memory.smem_len);
        }
    }
};

int closeFramebuffer(hw_device_t* device) {
    delete static_cast<ArgonFramebuffer*>(reinterpret_cast<framebuffer_device_t*>(device));
    return 0;
}

} // namespace

int openArgonFramebuffer(framebuffer_device_t** device) {
    auto fb = std::make_unique<ArgonFramebuffer>();
    fb->fd.reset(open("/dev/graphics/fb0", O_RDWR | O_CLOEXEC));
    if (fb->fd.get() < 0 || ioctl(fb->fd.get(), FBIOGET_VSCREENINFO, &fb->mode) < 0 ||
        ioctl(fb->fd.get(), FBIOGET_FSCREENINFO, &fb->memory) < 0) {
        return -errno;
    }

    const auto& mode = fb->mode;
    const auto& memory = fb->memory;
    if (!mode.xres || !mode.yres || mode.yres_virtual < mode.yres ||
        mode.bits_per_pixel != 16 || mode.red.offset != 11 || mode.green.offset != 5 ||
        mode.blue.offset != 0 || memory.line_length < mode.xres * sizeof(uint16_t) ||
        memory.smem_len / memory.line_length < mode.yres) {
        return -EINVAL;
    }

    fb->pixels = mmap(nullptr, memory.smem_len, PROT_READ | PROT_WRITE,
                      MAP_SHARED, fb->fd.get(), 0);
    if (fb->pixels == MAP_FAILED) {
        return -errno;
    }

    fb->common.tag = HARDWARE_DEVICE_TAG;
    fb->common.close = closeFramebuffer;
    const_cast<uint32_t&>(fb->width) = mode.xres;
    const_cast<uint32_t&>(fb->height) = mode.yres;
    const_cast<int&>(fb->format) = HAL_PIXEL_FORMAT_RGBA_8888;
    const_cast<float&>(fb->xdpi) = mode.width ? mode.xres * 25.4f / mode.width : 160.0f;
    const_cast<float&>(fb->ydpi) = mode.height ? mode.yres * 25.4f / mode.height : 160.0f;
    const_cast<float&>(fb->fps) = 30.0f;
    *device = fb.release();
    return 0;
}

int postArgonFramebuffer(framebuffer_device_t* device, GraphicBuffer& buffer) {
    auto* fb = static_cast<ArgonFramebuffer*>(device);
    if (fb->blanked) {
        return 0;
    }
    auto& mode = fb->mode;
    const auto& memory = fb->memory;
    const int format = buffer.getPixelFormat();
    if (buffer.getWidth() != mode.xres || buffer.getHeight() != mode.yres ||
        buffer.getStride() < mode.xres ||
        (format != HAL_PIXEL_FORMAT_RGBA_8888 && format != HAL_PIXEL_FORMAT_RGBX_8888 &&
         format != HAL_PIXEL_FORMAT_RGB_565)) {
        return -EINVAL;
    }

    void* address = nullptr;
    const status_t locked = buffer.lock(GRALLOC_USAGE_SW_READ_OFTEN, &address);
    if (locked != NO_ERROR) {
        return locked;
    }

    const uint32_t pages = std::min(mode.yres_virtual, memory.smem_len / memory.line_length)
            / mode.yres;
    const uint32_t nextPage = (fb->page + 1) % pages;
    auto* target = static_cast<uint8_t*>(fb->pixels) + nextPage * mode.yres * memory.line_length;
    const auto* source = static_cast<const uint8_t*>(address);
    const bool isRgb565 = format == HAL_PIXEL_FORMAT_RGB_565;
    const uint32_t sourceStride = buffer.getStride() * (isRgb565 ? 2 : 4);
    for (uint32_t y = 0; y < mode.yres; ++y) {
        if (isRgb565) {
            memcpy(target, source, mode.xres * sizeof(uint16_t));
        } else {
            auto* line = reinterpret_cast<uint16_t*>(target);
            uint32_t x = 0;
#ifdef __ARM_NEON
            for (; x + 8 <= mode.xres; x += 8) {
                uint8x8x4_t rgba = vld4_u8(source + 4 * x);
                uint16x8_t rgb565 = vshll_n_u8(rgba.val[0], 8);
                rgb565 = vsriq_n_u16(rgb565, vshll_n_u8(rgba.val[1], 8), 5);
                rgb565 = vsriq_n_u16(rgb565, vshll_n_u8(rgba.val[2], 8), 11);
                vst1q_u16(line + x, rgb565);
            }
#endif
            for (; x < mode.xres; ++x) {
                line[x] = ((source[4 * x] & 0xf8) << 8) |
                          ((source[4 * x + 1] & 0xfc) << 3) |
                          (source[4 * x + 2] >> 3);
            }
        }
        source += sourceStride;
        target += memory.line_length;
    }

    const status_t unlocked = buffer.unlock();
    if (unlocked != NO_ERROR) {
        return unlocked;
    }
    mode.yoffset = nextPage * mode.yres;
    mode.activate = FB_ACTIVATE_VBL;
    if (ioctl(fb->fd.get(), FBIOPAN_DISPLAY, &mode) < 0) {
        return -errno;
    }
    fb->page = nextPage;
    return 0;
}

int setArgonFramebufferPowerMode(framebuffer_device_t* device, int mode) {
    auto* fb = static_cast<ArgonFramebuffer*>(device);
    const bool wantBlank = (mode == HWC_POWER_MODE_OFF);
    if (fb->blanked == wantBlank) {
        return 0;
    }
    if (ioctl(fb->fd.get(), FBIOBLANK,
              wantBlank ? FB_BLANK_POWERDOWN : FB_BLANK_UNBLANK) < 0) {
        return -errno;
    }
    fb->blanked = wantBlank;
    return 0;
}

} // namespace android
