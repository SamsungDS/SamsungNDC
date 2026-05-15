#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <string.h>
#include <sys/ioctl.h>
#include "ndc_internal.h"

struct ndc_region_info registered_infos[MAX_REGION_COUNT];
static int registered_count = 0;

static uint64_t read_sysfs_u64(const char *path)
{
    FILE *fp = fopen(path, "r");
    if (!fp) {
        ndcError("Failed to open %s: %s\n", path, strerror(errno));
        return errno;
    }
    uint64_t val;
    if (fscanf(fp, "%lx", &val) != 1) {
        ndcError("Failed fsacnf: %s\n", strerror(errno));
        fclose(fp);
        return errno;
    }
    fclose(fp);
    return val;
}

NDCresult ndcInitPlatform(void)
{
    ndcDebug("[%s:%d]\n", __func__, __LINE__);

    init_cmd_id_base();

    devcnt = get_ndc_devices_info();
    if (devcnt < 0) {
        ndcError("Failed to get ndc device info.\n");
        return NDC_ERROR_UNKNOWN;
    }

    int fd = open(DEVICE_FILE, O_RDWR);
    if (fd < 0) {
        ndcError("Failed to open %s: %s\n", DEVICE_FILE, strerror(errno));
        return NDC_ERROR_UNKNOWN;
    }

#ifdef REGION_SRC_CXL
    DIR *dir;
    struct dirent *entry;

    dir = opendir("/sys/bus/cxl/devices");
    if (!dir) {
        ndcError("Failed to open %s: %s\n", "/sys/bus/cxl/devices", strerror(errno));
        close(fd);
        return NDC_ERROR_UNKNOWN;
    }

	while ((entry = readdir(dir)) != NULL) {
		if (strncmp(entry->d_name, "region", 6) == 0) {
			int region_id = atoi(entry->d_name + 6);
			char base_path[300], resource_path[512], size_path[512];

			snprintf(base_path, sizeof(base_path), "/sys/bus/cxl/devices/%s", entry->d_name);
			snprintf(resource_path, sizeof(resource_path), "%s/resource", base_path);
			snprintf(size_path, sizeof(size_path), "%s/size", base_path);

			struct ndc_region_info info;
			info.region_id = region_id;
			info.resource = read_sysfs_u64(resource_path);
			info.size = read_sysfs_u64(size_path);

			int ret = ioctl(fd, IOCTL_SET_REGION_INFO, &info);
			if (ret == 0 || (ret < 0 && errno == EEXIST)) {
				if (ret == 0)
                    ndcDebug("[%s:%d] Registered region %d\n", __func__, __LINE__, region_id);
				else
                    ndcDebug("[%s:%d] region %d already registered, skipping duplicate\n", __func__, __LINE__, region_id);
				registered_infos[registered_count++] = info;
                ndcDebug("[%s:%d] Successfully set region %d.\n", __func__, __LINE__, region_id);

				if (registered_count == MAX_REGION_COUNT)
					break;
			} else {
                ndcError("Failed ioctl SET_REGION_INFO: %s\n", strerror(errno));
			}
		}
	}
    ndcDebug("[%s:%d] registered_count=%d\n", __func__, __LINE__, registered_count);

	closedir(dir);
	close(fd);
#elif REGION_SRC_IOMEM
    char *iomem_path = "/proc/iomem";
    FILE *fp = fopen(iomem_path, "r");
    if (!fp) {
        ndcError("Failed to open %s: %s\n", iomem_path, strerror(errno));
        close(fd);
        return NDC_ERROR_UNKNOWN;
    }

    char line[256];
    int region_id = 0;
    while (fgets(line, sizeof(line), fp)) {
        uint64_t start, end;
        char label[128];
        if (sscanf(line, "%lx-%lx : %127s", &start, &end, label) == 3) {
            if (strncmp(label, "dax", 3) == 0) {
                struct ndc_region_info info;
                info.region_id = region_id;
                info.resource = start;
                info.size = end - start + 1;

                int ret = ioctl(fd, IOCTL_SET_REGION_INFO, &info);
                if (ret == 0 || (ret < 0 && errno == EEXIST)) {
                    if (ret == 0)
                        ndcDebug("[%s:%d] Registered region %d\n", __func__, __LINE__, region_id);
                    else
                        ndcDebug("[%s:%d] region %d already registered, skipping duplicate\n", __func__, __LINE__, region_id);
                    registered_infos[registered_count++] = info;
                    ndcDebug("[%s:%d] Registered dax region: start=0x%lx size=0x%lx label=%s\n", __func__, __LINE__, start, info.size, label);
                    region_id++;

                    if (registered_count == MAX_REGION_COUNT)
                        break;
                } else {
                    ndcError("Failed ioctl SET_REGION_INFO (iomem): %s\n", strerror(errno));
                }
            }
        }
    }

    fclose(fp);
    close(fd);
#else
    #error "REGION_SRC is not defined. Compilation abored."
#endif

    return NDC_SUCCESS;
}
