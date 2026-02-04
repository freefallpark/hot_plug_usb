#include <hidapi/hidapi.h>
#include <libudev.h>
#include <atomic>
#include <csignal>
#include <cstring>
#include <iostream>

std::atomic<bool> quit = false;
void SignalHandler(int) {
  quit = true;
}

int main() {
  signal(SIGINT, SignalHandler);
  signal(SIGTERM, SignalHandler);

  udev* udev_ctx = udev_new();
  if (!udev_ctx) {
    std::cerr << "udev_new failed" << std::endl;
    return 1;
  }

  udev_monitor* udev_mon = udev_monitor_new_from_netlink(udev_ctx, "udev");
  udev_monitor_filter_add_match_subsystem_devtype(udev_mon, "usb", "usb_device");
  udev_monitor_enable_receiving(udev_mon);
  const int fd = udev_monitor_get_fd(udev_mon);

  while (!quit) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    auto ret = select(fd+1, &fds, nullptr, nullptr, nullptr);
    if (ret < 0) { break; }

    udev_device* dev = udev_monitor_receive_device(udev_mon);
    if (!dev) {
      break;
    }

    const char* action = udev_device_get_action(dev);
    const char* sys_path = udev_device_get_syspath(dev);
    std::cout << "action: "    << (action ? action : "unknown")
              << " sys path: " << (sys_path ? sys_path : "unknown");
    if (action && std::strcmp(action, "add") == 0) {
      const char* vid = udev_device_get_sysattr_value(dev, "idVendor");
      const char* pid = udev_device_get_sysattr_value(dev, "idProduct");
      if (vid && pid) {
        std::cout << " VID = 0x" << vid << " PID = 0x" << pid;
      }
    }
    std::cout << std::endl;

    udev_device_unref(dev);
  }
  udev_monitor_unref(udev_mon);
  udev_unref(udev_ctx);
  return 0;
}
