#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dlfcn.h>

/* Minimal NVML definitions */
typedef void*       nvmlDevice_t;
typedef int         nvmlReturn_t;
typedef enum { NVML_FAN_POLICY_AUTO = 1, NVML_FAN_POLICY_MANUAL = 2 } nvmlFanPolicy_t;

typedef nvmlReturn_t (*nvmlInit_t)(void);
typedef nvmlReturn_t (*nvmlShutdown_t)(void);
typedef nvmlReturn_t (*nvmlDeviceGetCount_t)(unsigned int*);
typedef nvmlReturn_t (*nvmlDeviceGetHandleByIndex_t)(unsigned int, nvmlDevice_t*);
typedef nvmlReturn_t (*nvmlDeviceSetFanControlPolicy_t)(nvmlDevice_t, unsigned int, nvmlFanPolicy_t);
typedef nvmlReturn_t (*nvmlDeviceSetFanSpeed_v2_t)(nvmlDevice_t, unsigned int, unsigned int);
typedef const char*  (*nvmlErrorString_t)(nvmlReturn_t);

static nvmlInit_t                     nvmlInit;
static nvmlShutdown_t                 nvmlShutdown;
static nvmlDeviceGetCount_t           nvmlDeviceGetCount;
static nvmlDeviceGetHandleByIndex_t   nvmlDeviceGetHandleByIndex;
static nvmlDeviceSetFanControlPolicy_t nvmlDeviceSetFanControlPolicy;
static nvmlDeviceSetFanSpeed_v2_t     nvmlDeviceSetFanSpeed;
static nvmlErrorString_t              nvmlErrorString;

static void* load_library() {
    const char* paths[] = {
        "libnvidia-ml.so.1",
        "/usr/lib/x86_64-linux-gnu/libnvidia-ml.so.1",
        "/usr/lib64/libnvidia-ml.so.1",
        "/usr/lib/libnvidia-ml.so.1",
        "/usr/local/cuda/lib64/libnvidia-ml.so.1",
        NULL
    };
    for (int i = 0; paths[i]; i++) {
        void* h = dlopen(paths[i], RTLD_LAZY);
        if (h) {
            fprintf(stderr, "Loaded NVML library: %s\n", paths[i]);
            return h;
        }
    }
    return NULL;
}

static void usage(const char* prog) {
    fprintf(stderr, "Usage: %s --gpu <index> --speed <percent>\n", prog);
    fprintf(stderr, "       %s --speed <percent>            (all GPUs)\n", prog);
    fprintf(stderr, "       %s --help\n\n", prog);
    fprintf(stderr, "Sets NVIDIA GPU fan speed and exits. Most drivers remember the last\n");
    fprintf(stderr, "manual setting; if not, use --persist to keep the program running.\n");
}

int main(int argc, char* argv[]) {
    int target_speed = -1;
    int gpu_index = -1;
    int set_gpu = 0;
    int persist = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--help")) {
            usage(argv[0]);
            return 0;
        } else if (!strcmp(argv[i], "--gpu") && i+1 < argc) {
            gpu_index = atoi(argv[++i]);
            set_gpu = 1;
        } else if (!strcmp(argv[i], "--speed") && i+1 < argc) {
            target_speed = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--persist")) {
            persist = 1;
        }
    }

    if (target_speed < 0 || target_speed > 100) {
        fprintf(stderr, "Error: fan speed must be 0-100.\n");
        usage(argv[0]);
        return 1;
    }
    if (set_gpu && gpu_index < 0) {
        fprintf(stderr, "Error: GPU index must be >= 0.\n");
        return 1;
    }

    void* handle = load_library();
    if (!handle) {
        fprintf(stderr, "Cannot find libnvidia-ml.so.1. Is the NVIDIA driver installed?\n");
        return 1;
    }

    #define LOAD_SYM(var) do { \
        *(void**)&var = dlsym(handle, #var); \
        if (!var) { \
            fprintf(stderr, "Missing symbol: %s\n", #var); \
            dlclose(handle); \
            return 1; \
        } \
    } while(0)

    LOAD_SYM(nvmlInit);
    LOAD_SYM(nvmlShutdown);
    LOAD_SYM(nvmlDeviceGetCount);
    LOAD_SYM(nvmlDeviceGetHandleByIndex);
    LOAD_SYM(nvmlDeviceSetFanControlPolicy);
    LOAD_SYM(nvmlErrorString);

    nvmlDeviceSetFanSpeed = (nvmlDeviceSetFanSpeed_v2_t) dlsym(handle, "nvmlDeviceSetFanSpeed_v2");
    if (!nvmlDeviceSetFanSpeed) {
        fprintf(stderr, "Missing symbol: nvmlDeviceSetFanSpeed_v2\n");
        dlclose(handle);
        return 1;
    }

    nvmlReturn_t res = nvmlInit();
    if (res != 0) {
        fprintf(stderr, "nvmlInit failed: %s\n", nvmlErrorString(res));
        dlclose(handle);
        return 1;
    }

    unsigned int gpu_count = 0;
    res = nvmlDeviceGetCount(&gpu_count);
    if (res != 0) {
        fprintf(stderr, "Failed to get GPU count: %s\n", nvmlErrorString(res));
        nvmlShutdown();
        dlclose(handle);
        return 1;
    }

    if (!set_gpu) {
        fprintf(stderr, "Found %u GPU(s). Setting all to %d%% fan speed.\n", gpu_count, target_speed);
    } else if (gpu_index >= (int)gpu_count) {
        fprintf(stderr, "GPU index %d out of range (0-%u).\n", gpu_index, gpu_count-1);
        nvmlShutdown();
        dlclose(handle);
        return 1;
    }

    int ok = 0;
    for (unsigned int i = 0; i < gpu_count; i++) {
        if (set_gpu && (int)i != gpu_index) continue;

        nvmlDevice_t device;
        res = nvmlDeviceGetHandleByIndex(i, &device);
        if (res != 0) {
            fprintf(stderr, "GPU %u: cannot get handle: %s\n", i, nvmlErrorString(res));
            continue;
        }

        res = nvmlDeviceSetFanControlPolicy(device, 0, NVML_FAN_POLICY_MANUAL);
        if (res != 0) {
            fprintf(stderr, "GPU %u: manual fan control not supported (%s).\n", i, nvmlErrorString(res));
            continue;
        }

        res = nvmlDeviceSetFanSpeed(device, 0, target_speed);
        if (res != 0) {
            fprintf(stderr, "GPU %u: failed to set fan speed: %s\n", i, nvmlErrorString(res));
            continue;
        }

        printf("GPU %u: fan set to %d%%\n", i, target_speed);
        ok++;
    }

    nvmlShutdown();
    dlclose(handle);

    if (ok == 0) {
        fprintf(stderr, "No fans were set. Check GPU compatibility.\n");
        return 1;
    }

    if (persist) {
        printf("Running indefinitely to keep manual control active. Press Ctrl+C to stop.\n");
        while (1) sleep(60);
    }

    return 0;
}
