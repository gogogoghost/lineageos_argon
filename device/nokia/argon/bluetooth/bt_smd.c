/* SPDX-License-Identifier: Apache-2.0 */

#include <errno.h>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

#include "bt_vendor_lib.h"

static const bt_vendor_callbacks_t *callbacks;
static int command_fd = -1;
static int acl_fd = -1;
static int power_error = -ENODEV;

static int open_smd(const char *path)
{
    int fd = open(path, O_RDWR | O_NOCTTY | O_CLOEXEC);
    struct termios tty;
    int error;

    if (fd < 0)
        return -errno;
    if (tcgetattr(fd, &tty))
        goto fail;
    cfmakeraw(&tty);
    tty.c_cflag |= CLOCAL;
    if (tcsetattr(fd, TCSANOW, &tty) || tcflush(fd, TCIOFLUSH))
        goto fail;
    return fd;

fail:
    error = -errno;
    close(fd);
    return error;
}

static void close_transport(void)
{
    if (command_fd >= 0)
        close(command_fd);
    if (acl_fd >= 0)
        close(acl_fd);
    command_fd = -1;
    acl_fd = -1;
}

static int vendor_init(const bt_vendor_callbacks_t *cb, unsigned char *address)
{
    /* WCNSS obtains the controller address from its factory data. */
    (void)address;
    if (!cb || cb->size < sizeof(*cb))
        return -EINVAL;

    callbacks = cb;
    power_error = -ENODEV;
    return 0;
}

static int vendor_operation(bt_vendor_opcode_t opcode, void *argument)
{
    int *fds;
    int fd, error;

    switch (opcode) {
    case BT_VND_OP_POWER_CTRL:
        if (*(int *)argument == BT_VND_PWR_OFF) {
            power_error = -ENODEV;
            return 0;
        }
        fd = open("/dev/wcnss_wlan", O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            power_error = -errno;
            return power_error;
        }
        close(fd);
        power_error = 0;
        return 0;
    case BT_VND_OP_USERIAL_OPEN:
        if (power_error)
            return power_error;
        command_fd = open_smd("/dev/smd3");
        if (command_fd < 0)
            return command_fd;
        acl_fd = open_smd("/dev/smd2");
        if (acl_fd < 0) {
            error = acl_fd;
            close_transport();
            return error;
        }
        fds = argument;
        fds[CH_CMD] = fds[CH_EVT] = command_fd;
        fds[CH_ACL_OUT] = fds[CH_ACL_IN] = acl_fd;
        return 2;
    case BT_VND_OP_USERIAL_CLOSE:
        close_transport();
        return 0;
    case BT_VND_OP_FW_CFG:
        callbacks->fwcfg_cb(BT_VND_OP_RESULT_SUCCESS);
        return 0;
    case BT_VND_OP_GET_LPM_IDLE_TIMEOUT:
        *(uint32_t *)argument = 3000;
        return 0;
    case BT_VND_OP_LPM_SET_MODE:
        callbacks->lpm_cb(BT_VND_OP_RESULT_SUCCESS);
        return 0;
    case BT_VND_OP_LPM_WAKE_SET_STATE:
        return 0;
    case BT_VND_OP_EPILOG:
        callbacks->epilog_cb(BT_VND_OP_RESULT_SUCCESS);
        return 0;
    default:
        return -EOPNOTSUPP;
    }
}

static void vendor_cleanup(void)
{
    close_transport();
    callbacks = NULL;
}

const bt_vendor_interface_t BLUETOOTH_VENDOR_LIB_INTERFACE = {
    .size = sizeof(bt_vendor_interface_t),
    .init = vendor_init,
    .op = vendor_operation,
    .cleanup = vendor_cleanup,
};
