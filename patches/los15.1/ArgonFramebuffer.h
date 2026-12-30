#pragma once

#include <hardware/gralloc.h>
#include <ui/GraphicBuffer.h>

namespace android {

int openArgonFramebuffer(framebuffer_device_t** device);
int postArgonFramebuffer(framebuffer_device_t* device, GraphicBuffer& buffer);
int setArgonFramebufferPowerMode(framebuffer_device_t* device, int mode);

} // namespace android
