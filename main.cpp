#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <functional>
#include <iostream>
#include <mutex>
#include <thread>

#include <hidapi/hidapi.h>
#include <libudev.h>
#include <poll.h>

namespace {
std::atomic<bool> g_quit = false;
void SignalHandler(int) {
  g_quit = true;
}
class UsbConnectionCallbacks {
 public:
  virtual ~UsbConnectionCallbacks() = default;
  virtual void DevicePluggedIn() = 0;
  virtual void DeviceUnplugged() = 0;
};
class UsbConnectionNotifier {
 public:
  explicit UsbConnectionNotifier(std::unique_ptr<UsbConnectionCallbacks> callbacks)
      : quit_(true),
        callbacks_(std::move(callbacks)) {}
  ~UsbConnectionNotifier() {
    if (cnx_mgr_thread_.joinable()) {
      cnx_mgr_thread_.join();
    }
  }
  void StartMonitoringConnections(uint32_t vendor_id, uint32_t product_id) {
    std::lock_guard lock(mtx_thread_);
    vendor_id_ = vendor_id;
    product_id_ = product_id;
    if (!cnx_mgr_thread_.joinable()) {
      quit_ = false;
      cnx_mgr_thread_ = std::thread(&UsbConnectionNotifier::CnxMgrThread, this);
    }
  }
  void StopMonitoringConnections() {
    std::lock_guard lock(mtx_thread_);
    if (cnx_mgr_thread_.joinable()) {
      quit_ = true;
      cnx_mgr_thread_.join();
    }
    vendor_id_ = 0;
    product_id_ = 0;
  }

 private:
  void CnxMgrThread() const {
    // initialize hid to access usb devices
    hid_init();

    // initialize udev to monitor usb devices
    udev* udev_ctx = udev_new();
    if (!udev_ctx) {
      std::cerr << "udev_new failed" << std::endl;
      return;
    }

    udev_monitor* udev_mon = udev_monitor_new_from_netlink(udev_ctx, "udev");
    udev_monitor_filter_add_match_subsystem_devtype(udev_mon, "usb", "usb_device");
    udev_monitor_enable_receiving(udev_mon);

    // Check if device  is plugged in:
    if (DeviceIsDetected()) {
      callbacks_->DevicePluggedIn();
    }

    // Hot plug logic: Connect or disconnect upon 'add' or 'remove' action
    while (!g_quit) {
      pollfd items[1];
      items[0].fd = udev_monitor_get_fd(udev_mon);
      items[0].events = POLLIN;
      items[0].revents = 0;
      auto ret = poll(items, 1, 1000);
      if (items[0].revents & POLLIN && ret > 0) {
        // TODO(pkyle): sometimes, on 'add' the device is added, removed, then added again. It would
        //  be nice to get rid of this 'bouncing'. Not sure how critical it is.
        udev_device* dev = udev_monitor_receive_device(udev_mon);
        if (!dev) {
          break;
        }

        const auto action = udev_device_get_action(dev);
        // Try to add a new connection
        if (action && strcmp(action, "bind") == 0) {
          if (DeviceIsDetected()) {
            callbacks_->DevicePluggedIn();
          }
        }
        else if (action && strcmp(action, "remove") == 0) {
          if (!DeviceIsDetected()) {
            callbacks_->DeviceUnplugged();
          }
        }

        udev_device_unref(dev);
      }
    }

    udev_monitor_unref(udev_mon);
    udev_unref(udev_ctx);
    hid_exit();
  }
  bool DeviceIsDetected() const {
    const auto list = hid_enumerate(vendor_id_, product_id_);
    const bool plugged_in = (list != nullptr);
    hid_free_enumeration(list);
    return plugged_in;
  }


  uint32_t vendor_id_ = 0;
  uint32_t product_id_ = 0;
  std::atomic<bool> quit_;
  std::mutex mtx_thread_;
  std::thread cnx_mgr_thread_;
  std::unique_ptr<UsbConnectionCallbacks> callbacks_{nullptr};
};
}  // namespace

int main() {
  constexpr uint32_t kAmfiVendorId = 0x0c17;
  constexpr uint32_t kAmfiProductId = 0x0d12;
  signal(SIGINT, SignalHandler);
  signal(SIGTERM, SignalHandler);

  class AmfiHubConnectionCallbacksImpl : public UsbConnectionCallbacks {
   public:
    ~AmfiHubConnectionCallbacksImpl() override = default;

    void DevicePluggedIn() override { std::cout << "Amfi Hub Is available" << std::endl; }
    void DeviceUnplugged() override { std::cout << "Amfi Hub is not available" << std::endl; }
  };
  UsbConnectionNotifier cnx_mgr(std::make_unique<AmfiHubConnectionCallbacksImpl>());
  cnx_mgr.StartMonitoringConnections(kAmfiVendorId, kAmfiProductId);

  while (!g_quit) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  cnx_mgr.StopMonitoringConnections();

  return 0;
}
