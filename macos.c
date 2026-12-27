// The few things Roomy asks macOS for that Blood has no call for yet. Used by macos.blood only.
#include <CoreFoundation/CoreFoundation.h>
#include <libproc.h>
#include <mach/mach.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>

void *objc_autoreleasePoolPush(void);
void objc_autoreleasePoolPop(void *pool);

// Whether a process has a Dock icon.
static int in_dock(pid_t pid) {
    static Class app_class;
    if (!app_class) app_class = objc_getClass("NSRunningApplication");
    if (!app_class) return 0;
    id app = ((id (*)(Class, SEL, pid_t))objc_msgSend)(app_class, sel_registerName("runningApplicationWithProcessIdentifier:"), pid);
    // 0 is NSApplicationActivationPolicyRegular.
    return app && ((long (*)(id, SEL))objc_msgSend)(app, sel_registerName("activationPolicy")) == 0;
}

// Writes the counts Activity Monitor's sums are made of, in pages:
// `total_bytes page_bytes anonymous purgeable wired compressed files`,
// then `pid bytes dock path` for each process. Bytes is `-` when only root may know.
int64_t roomy_mac_memory(uint8_t *out, uint64_t cap) {
    uint64_t total = 0;
    size_t len = sizeof(total);
    if (sysctlbyname("hw.memsize", &total, &len, NULL, 0) != 0) return 0;
    vm_statistics64_data_t vm;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    mach_port_t host = mach_host_self();
    kern_return_t got = host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &count);
    mach_port_deallocate(mach_task_self(), host);
    if (got != KERN_SUCCESS) return 0;
    int first = snprintf((char *)out, cap, "%llu %llu %llu %llu %llu %llu %llu\n", total, (uint64_t)vm_kernel_page_size,
                         (uint64_t)vm.internal_page_count, (uint64_t)vm.purgeable_count, (uint64_t)vm.wire_count,
                         (uint64_t)vm.compressor_page_count, (uint64_t)vm.external_page_count);
    if (first <= 0 || (uint64_t)first >= cap) return 0;
    uint64_t used = (uint64_t)first;

    // Room for the ones that start in between.
    int room = proc_listallpids(NULL, 0) + 256;
    pid_t *pids = malloc((size_t)room * sizeof(pid_t));
    if (!pids) return 0;
    int n = proc_listallpids(pids, room * (int)sizeof(pid_t));
    void *pool = objc_autoreleasePoolPush();
    for (int i = 0; i < n; i++) {
        char path[PROC_PIDPATHINFO_MAXSIZE];
        if (pids[i] == 0) snprintf(path, sizeof(path), "kernel_task");
        else if (proc_pidpath(pids[i], path, sizeof(path)) <= 0 && proc_name(pids[i], path, sizeof(path)) <= 0) continue;
        // One line each, whatever the name.
        for (char *c = path; *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
        struct rusage_info_v2 use;
        char size[24] = "-";
        if (proc_pid_rusage(pids[i], RUSAGE_INFO_V2, (rusage_info_t *)&use) == 0) snprintf(size, sizeof(size), "%llu", use.ri_phys_footprint);
        int dock = strstr(path, ".app/") && in_dock(pids[i]);
        int row = snprintf((char *)out + used, cap - used, "%d %s %d %s\n", pids[i], size, dock, path);
        if (row <= 0 || (uint64_t)row >= cap - used) break;
        used += (uint64_t)row;
    }
    objc_autoreleasePoolPop(pool);
    free(pids);
    return (int64_t)used;
}

// Whether macOS is set to reduce motion.
int32_t roomy_mac_still(void) {
    return CFPreferencesGetAppBooleanValue(CFSTR("ReduceMotionEnabled"), CFSTR("com.apple.Accessibility"), NULL) ? 1 : 0;
}
