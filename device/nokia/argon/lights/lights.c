// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <hardware/lights.h>

#define LCD_BRIGHTNESS "/sys/class/leds/lcd-backlight/brightness"
#define KEYPAD_BRIGHTNESS "/sys/class/leds/button-backlight/brightness"
#define KEYPAD_ON 40

static int write_brightness(const char *path, unsigned int brightness)
{
    char value[5];
    int length = snprintf(value, sizeof(value), "%u\n", brightness);
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return -errno;

    ssize_t written;
    do {
        written = write(fd, value, length);
    } while (written < 0 && errno == EINTR);
    int result = written < 0 ? -errno : (written == length ? 0 : -EIO);
    close(fd);
    return result;
}

static int set_lcd(struct light_device_t *device __unused,
                   const struct light_state_t *state)
{
    if (state->brightnessMode == BRIGHTNESS_MODE_LOW_PERSISTENCE)
        return -ENOSYS;

    uint32_t red = (state->color >> 16) & 0xff;
    uint32_t green = (state->color >> 8) & 0xff;
    uint32_t blue = state->color & 0xff;
    return write_brightness(LCD_BRIGHTNESS, (77 * red + 150 * green + 29 * blue) >> 8);
}

static int set_keypad(struct light_device_t *device __unused,
                      const struct light_state_t *state)
{
    unsigned int brightness = (state->color & 0xffffff) ? KEYPAD_ON : 0;
    return write_brightness(KEYPAD_BRIGHTNESS, brightness);
}

static int close_light(struct hw_device_t *device)
{
    free(device);
    return 0;
}

static int open_light(const struct hw_module_t *module, const char *name,
                      struct hw_device_t **result)
{
    int (*set_light)(struct light_device_t *, const struct light_state_t *);
    if (strcmp(name, LIGHT_ID_BACKLIGHT) == 0)
        set_light = set_lcd;
    else if (strcmp(name, LIGHT_ID_BUTTONS) == 0 && access(KEYPAD_BRIGHTNESS, W_OK) == 0)
        set_light = set_keypad;
    else
        return -EINVAL;

    struct light_device_t *light = calloc(1, sizeof(*light));
    if (light == NULL)
        return -ENOMEM;

    light->common.tag = HARDWARE_DEVICE_TAG;
    light->common.version = LIGHTS_DEVICE_API_VERSION_1_0;
    light->common.module = (struct hw_module_t *)module;
    light->common.close = close_light;
    light->set_light = set_light;
    *result = &light->common;
    return 0;
}

static struct hw_module_methods_t light_methods = {
    .open = open_light,
};

struct hw_module_t HAL_MODULE_INFO_SYM = {
    .tag = HARDWARE_MODULE_TAG,
    .module_api_version = HARDWARE_MODULE_API_VERSION(1, 0),
    .hal_api_version = HARDWARE_HAL_API_VERSION,
    .id = LIGHTS_HARDWARE_MODULE_ID,
    .name = "Nokia 8110 4G backlights",
    .author = "Argon device maintainers",
    .methods = &light_methods,
};
