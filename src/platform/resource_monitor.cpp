#include "gateway/platform/resource_monitor.h"

#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/sysctl.h>
#else
#include <cstdio>
#include <fstream>
#include <string>
#endif
#endif

namespace gateway::platform {
namespace {

#ifdef _WIN32
std::uint64_t fileTimeValue(const FILETIME& time) {
    ULARGE_INTEGER value;
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return value.QuadPart;
}
#endif

}  // namespace

ResourceSample sampleResources() {
    ResourceSample sample;
#ifdef _WIN32
    FILETIME idle{}, kernel{}, user{};
    FILETIME create{}, exit{}, proc_kernel{}, proc_user{};
    if (!GetSystemTimes(&idle, &kernel, &user) ||
        !GetProcessTimes(GetCurrentProcess(), &create, &exit, &proc_kernel, &proc_user)) {
        return sample;
    }
    static std::uint64_t last_idle = 0;
    static std::uint64_t last_total = 0;
    const std::uint64_t idle_now = fileTimeValue(idle);
    const std::uint64_t total_now = fileTimeValue(kernel) + fileTimeValue(user);
    if (last_total != 0 && total_now > last_total) {
        const double idle_delta = static_cast<double>(idle_now - last_idle);
        const double total_delta = static_cast<double>(total_now - last_total);
        sample.cpu_percent = total_delta > 0.0 ? (1.0 - idle_delta / total_delta) * 100.0 : 0.0;
    }
    last_idle = idle_now;
    last_total = total_now;
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys > 0) {
        sample.memory_percent =
            (1.0 - static_cast<double>(memory.ullAvailPhys) / static_cast<double>(memory.ullTotalPhys)) * 100.0;
    }
    sample.available = true;
    return sample;
#elif defined(__APPLE__)
    static std::uint64_t last_user = 0;
    static std::uint64_t last_system = 0;
    static std::uint64_t last_idle = 0;
    host_cpu_load_info_data_t load{};
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&load), &count) !=
        KERN_SUCCESS) {
        return sample;
    }
    const std::uint64_t user = load.cpu_ticks[CPU_STATE_USER] + load.cpu_ticks[CPU_STATE_NICE];
    const std::uint64_t system = load.cpu_ticks[CPU_STATE_SYSTEM];
    const std::uint64_t idle = load.cpu_ticks[CPU_STATE_IDLE];
    if (last_user + last_system + last_idle != 0) {
        const double busy = static_cast<double>((user - last_user) + (system - last_system));
        const double total = busy + static_cast<double>(idle - last_idle);
        sample.cpu_percent = total > 0.0 ? (busy / total) * 100.0 : 0.0;
    }
    last_user = user;
    last_system = system;
    last_idle = idle;
    std::uint64_t total_memory = 0;
    std::size_t size = sizeof(total_memory);
    sysctlbyname("hw.memsize", &total_memory, &size, nullptr, 0);
    mach_msg_type_number_t vm_count = HOST_VM_INFO64_COUNT;
    vm_statistics64_data_t vm{};
    if (total_memory > 0 &&
        host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &vm_count) ==
            KERN_SUCCESS) {
        const std::uint64_t page = static_cast<std::uint64_t>(sysconf(_SC_PAGESIZE));
        const std::uint64_t free_pages = static_cast<std::uint64_t>(vm.free_count + vm.speculative_count);
        const double free_bytes = static_cast<double>(free_pages * page);
        sample.memory_percent = (1.0 - free_bytes / static_cast<double>(total_memory)) * 100.0;
    }
    sample.available = true;
    return sample;
#else
    static unsigned long long last_total = 0;
    static unsigned long long last_idle = 0;
    std::ifstream stat("/proc/stat");
    std::string cpu;
    unsigned long long user = 0, nice = 0, system = 0, idle = 0, iowait = 0, irq = 0, softirq = 0;
    if (stat >> cpu >> user >> nice >> system >> idle >> iowait >> irq >> softirq) {
        const unsigned long long idle_now = idle + iowait;
        const unsigned long long total_now = user + nice + system + idle_now + irq + softirq;
        if (last_total != 0 && total_now > last_total) {
            const double idle_delta = static_cast<double>(idle_now - last_idle);
            const double total_delta = static_cast<double>(total_now - last_total);
            sample.cpu_percent = total_delta > 0.0 ? (1.0 - idle_delta / total_delta) * 100.0 : 0.0;
        }
        last_total = total_now;
        last_idle = idle_now;
    }
    std::ifstream meminfo("/proc/meminfo");
    std::string key;
    unsigned long long value = 0;
    std::string unit;
    unsigned long long total = 0;
    unsigned long long available = 0;
    while (meminfo >> key >> value >> unit) {
        if (key == "MemTotal:") {
            total = value;
        } else if (key == "MemAvailable:") {
            available = value;
        }
    }
    if (total > 0) {
        sample.memory_percent = (1.0 - static_cast<double>(available) / static_cast<double>(total)) * 100.0;
    }
    sample.available = true;
    return sample;
#endif
}

}  // namespace gateway::platform
