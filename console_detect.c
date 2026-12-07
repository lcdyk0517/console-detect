/*
 * console_detect.c - Linux ARM64 设备检测工具 (ArkOS4Clone)
 * 读取 /boot/.console 文件并解析设备配置信息
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>

#define MAX_LINE_LENGTH 256
#define MAX_DEVICES 64
#define CONFIG_FILE "/boot/.console"
#define BOOT_INI_FILE "/boot/boot.ini"
#define EXTLINUX_CONF_FILE "/boot/extlinux/extlinux.conf"
#define OS_RELEASE_FILE "/etc/os-release"

/* 屏幕分辨率映射 */
typedef struct {
    const char *resolution_str;
    int width;
    int height;
} ResolutionMap;

static ResolutionMap resolution_map[] = {
    {"320p",   480,  320},
    {"480p",   640,  480},
    {"540p",   720,  540},
    {"720p",   720, 720},
    {"768p",   1024, 768},
    {"800p480", 800, 480},
    {"854p480", 854, 480},
    {"720p1280", 1280, 720},
    {NULL, 0, 0}
};

/* 设备信息结构体 */
typedef struct {
    char device_name[64];
    int screen_width;
    int screen_height;
    int joystick_count;     /* 0: none, 1: single, 2: dual */
    const char *hotkey_type;
    int rotation;           /* 屏幕旋转角度 */
    const char *led_type;   /* mcu_led, gpio, ws2812, unsupported */
    const char *otg_type;   /* auto, manual */
    const char *volume_type; /* adc, gpio */
    int hdmi_support;        /* 1 if a DRM HDMI connector exists */
    char os_version[128];   /* 系统版本 */
} DeviceInfo;

/* 设备配置表 */
typedef struct {
    const char *name;
    const char *resolution_str;
    const char *joystick_type;  /* single, dual, none */
    const char *hotkey_type;    /* select, happy5 */
    int rotation;
    const char *led_type;       /* mcu_led, gpio, ws2812, unsupported */
    const char *otg_type;       /* auto, manual */
    const char *volume_type;    /* adc, gpio */
    int hdmi_support;           /* 1 if HDMI output is supported */
} DeviceConfig;

/* 预定义设备配置 (顺序与 dtb_selector.go 的 Consoles 一致) */
static DeviceConfig device_configs[] = {
    /*==================  YMC  ===================================*/
    {"a10mini",   "480p",   "none",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"a10miniv4", "540p",   "none",   "happy5", 180,  "unsupported","auto",    "gpio", 0},
    /*==================  UDT  ===================================*/
    {"r36ultra",  "720p",   "dual",   "happy5", 0,    "r36ultra",   "auto",    "adc", 0},
    {"r36ultrax", "768p",   "dual",   "happy5", 0,    "ws2812",     "auto",    "adc", 0},
    /*==================  AISLPC  ===================================*/
    {"k36s",      "480p",   "single", "happy5", 0,    "mcu_led",    "auto",    "adc", 0},
    {"r36t",      "480p",   "single", "happy5", 0,    "mcu_led",    "auto",    "adc", 0},
    {"r36tmax",   "720p",   "dual",   "happy5", 0,    "mcu_led",    "auto",    "adc", 0},
    /*==================  GUSGU  ===================================*/
    {"h7",        "768p",   "single", "happy5", 0,    "ws2812",     "auto",    "gpio", 0},
    /*==================  Lenovo  ===================================*/
    {"go2",       "768p",   "single", "happy5", 0,    "ws2812",     "auto",    "gpio", 0},
    /*==================  MagicX  ===================================*/
    {"xu10",      "480p",   "none",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    /*==================  Batlexp  ===================================*/
    {"g350",      "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    /*==================  CoolBoy  ===================================*/
    {"rs16",      "480p",   "dual",   "happy5", 0,    "ws2812",     "auto",    "adc", 0},
    /*==================  Kinhank  ===================================*/
    {"k36",       "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "adc", 0},
    /*==================  Anbernic  ===================================*/
    {"rg351mp",   "480p",   "dual",   "select", 0,    "unsupported","auto",    "gpio", 0},
    {"rg351p",    "320p",   "single", "select", 270,  "unsupported","auto",    "", 0},
    {"rg351v",    "480p",   "single", "happy5", 0,    "unsupported","auto",    "gpio", 0},
    /*==================  RetroBox  ===================================*/
    {"rp1",       "480p",   "single", "happy5", 0,    "unsupported","auto",    "gpio", 0},
    /*==================  Powkiddy  ===================================*/
    {"rgb10",     "320p",   "single", "select", 270,  "unsupported","auto",    "gpio", 0},
    {"rgbv10",    "320p",   "none",   "select", 270,  "unsupported","auto",    "gpio", 0},
    {"rgb10x",    "480p",   "single", "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"rgb10max1", "854p480","dual",   "happy5", 270,  "unsupported","auto",    "gpio", 0},
    {"rgb10max2", "854p480","dual",   "happy5", 270,  "unsupported","auto",    "gpio", 0},
    {"rgb20s",    "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    /*==================  Clone R36s  ===================================*/
    {"clone-r36s","480p",   "dual",   "happy5", 0,    "unsupported","auto",     "adc", 0},
    /*==================  GameConsole  ===================================*/
    {"r46h",       "768p",   "dual",   "select", 0,    "unsupported","auto",    "gpio", 0},
    {"r40xxpromax","768p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"r40xx",      "768p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"r36hpromax", "768p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"r45h",       "768p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"r36splus",   "720p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"r33s",       "480p",   "none",   "select", 0,    "unsupported","auto",    "gpio", 0},
    {"r36xx",      "480p",   "dual",   "select", 0,    "unsupported","auto",    "gpio", 0},
    {"o30s",       "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"r36h",       "480p",   "dual",   "select", 0,    "unsupported","auto",    "gpio", 0},
    {"r50s",       "854p480","dual",   "happy5", 270,  "unsupported","auto",    "gpio", 0},
    {"r50h",       "720p1280","dual",  "happy5", 270,  "unsupported","auto",    "gpio", 0},
    /*==================  Soysauce R36s  ==============================*/
    /* (sauce panel1-5 均映射到 r36s，见 dtb_mapping) */
    /*==================  Diium(SZDiiER)  ==============================*/
    {"dr28s",     "480p",   "none",   "happy5", 270,  "unsupported","auto",    "adc", 0},
    {"d007",      "480p",   "dual",   "select", 0,    "dual-gpio",  "auto",    "adc", 0},
    /*==================  XiFan HandHelds  ============================*/
    {"mymini",    "480p",   "single", "select", 0,    "gpio",       "auto",    "gpio", 0},
    {"mini40",    "720p",   "single", "select", 0,    "gpio",       "auto",    "gpio", 0},
    {"r36max",    "720p",   "dual",   "happy5", 0,    "unsupported","auto",    "adc", 0},
    {"r36pro",    "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "adc", 0},
    {"xf35h",     "480p",   "dual",   "select", 0,    "mcu_led",    "auto",    "adc", 0},
    {"rf35h",     "480p",   "dual",   "select", 0,    "mcu_led",    "auto",    "adc", 0},
    {"xf40h",     "720p",   "dual",   "select", 0,    "mcu_led",    "auto",    "adc", 0},
    {"rf40h",     "720p",   "dual",   "select", 0,    "mcu_led",    "auto",    "adc", 0},
    {"dc35v",     "480p",   "dual",   "happy5", 0,    "ws2812",     "auto",    "adc", 0},
    {"dc40v",     "720p",   "dual",   "happy5", 0,    "ws2812",     "auto",    "adc", 0},
    {"xf40v",     "720p",   "dual",   "happy5", 0,    "ws2812",     "auto",    "adc", 0},
    {"xf28",      "480p",   "single", "select", 90,   "ws2812",     "auto",    "adc", 0},
    {"r36max2",   "768p",   "dual",   "happy5", 0,    "ws2812",     "manual",  "adc", 0},
    {"xf45v",     "768p",   "dual",   "happy5", 0,    "ws2812",     "manual",  "adc", 0},
    {"dc45v",     "768p",   "dual",   "happy5", 0,    "ws2812",     "manual",  "adc", 0},
    {"rf45v",     "768p",   "dual",   "happy5", 0,    "ws2812",     "manual",  "adc", 0},
    {"rf45h",     "768p",   "dual",   "happy5", 0,    "ws2812",     "manual",  "adc", 0},
    {"rf55h",     "720p1280","dual",  "happy5", 90,   "ws2812",     "manual",  "adc", 0},
    /*==================  Other  =====================================*/
    {"hg36",      "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "adc", 0},
    {"rx6h",      "480p",   "dual",   "select", 0,    "unsupported","auto",    "adc", 0},
    {"xgb36",     "480p",   "single", "happy5", 0,    "gpio",       "auto",    "gpio", 0},
    {"t16max",    "720p",   "dual",   "happy5", 0,    "unsupported","auto",    "adc", 0},
    {"u8",        "800p480","dual",   "happy5", 270,  "unsupported","auto",    "adc", 0},
    {"rg36",      "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {"rg36pro",   "480p",   "dual",   "happy5", 0,    "single-gpio","auto",    "gpio", 0},
    {"r40s",      "800p480","dual",   "happy5", 270,  "unsupported","auto",    "gpio", 0},
    /*==================  rk3326S  ===================================*/
    {"pixel2s",   "480p",   "none",   "happy5", 270,  "unsupported","auto",    "gpio", 0},
    /*==================  rk3562  ===================================*/
    {"ais",       "768p",   "dual",   "mode",   0,     "mcu_led",  "auto",    "adc", 0},
    {"ngp45ht",   "768p",   "dual",   "mode",   0,     "ws2812",   "auto",    "adc", 1},
    {"xf55h",     "720p1280","dual",  "mode",   90,    "mcu_led",  "auto",    "adc", 1},
    {"rg43h",     "768p",   "dual",   "select", 0,     "mcu_led",  "auto",    "adc", 1},
    {"rg43v",     "768p",   "dual",   "mode",   0,     "mcu_led",  "auto",    "adc", 1},
    {"rg52mini",  "720p1280","dual",  "mode",   90,    "mcu_led",  "auto",    "adc", 1},
    /*==================  fallback  ===================================*/
    {"r36s",      "480p",   "dual",   "happy5", 0,    "unsupported","auto",    "gpio", 0},
    {NULL, NULL, NULL, NULL, 0, NULL, NULL, NULL, 0}
};

/* DTB 到设备名称映射表 */
typedef struct {
    const char *dtb_name;
    const char *device_name;
} DtbMap;

/* DTB 到设备名称映射表 (顺序与 dtb_selector.go 的 Consoles 一致) */
static DtbMap dtb_mapping[] = {
    /*==================  YMC  ===================================*/
    {"rk3326-a10mini-linux.dtb",          "a10mini"},
    {"rk3326-a10mini-v4-linux.dtb",       "a10miniv4"},
    /*==================  UDT  ===================================*/
    {"rk3326-r36ultra-linux.dtb",         "r36ultra"},
    {"rk3326-r36ultrax-linux.dtb",        "r36ultrax"},
    /*==================  AISLPC  ===================================*/
    {"rk3326-k36s-linux.dtb",             "k36s"},
    {"rk3326-r36t-linux.dtb",             "r36t"},
    {"rk3326-r36tmax-linux.dtb",          "r36tmax"},
    /*==================  GUSGU  ===================================*/
    {"rk3326-h7-linux.dtb",               "h7"},
    /*==================  Lenovo  ===================================*/
    {"rk3326-go2-linux.dtb",              "go2"},
    /*==================  MagicX  ===================================*/
    {"rk3326-xu10-linux.dtb",             "xu10"},
    /*==================  Batlexp  ===================================*/
    {"rk3326-g350-linux.dtb",             "g350"},
    /*==================  CoolBoy  ===================================*/
    {"rk3326-rs16-linux.dtb",             "rs16"},
    /*==================  Kinhank  ===================================*/
    {"rk3326-k36-linux.dtb",              "k36"},
    /*==================  Anbernic  ===================================*/
    {"rk3326-rg351mp-linux.dtb",          "rg351mp"},
    {"rk3326-rg351p-linux.dtb",           "rg351p"},
    {"rk3326-rg351v-panel1-linux.dtb",    "rg351v"},
    {"rk3326-rg351v-panel2-linux.dtb",    "rg351v"},
    /*==================  RetroBox  ===================================*/
    {"rk3326-rp1-linux.dtb",              "rp1"},
    /*==================  Powkiddy  ===================================*/
    {"rk3326-rgb10-linux.dtb",            "rgb10"},
    {"rk3326-rgbv10-linux.dtb",           "rgbv10"},
    {"rk3326-rgb10x-linux.dtb",           "rgb10x"},
    {"rk3326-rgb10max1-linux.dtb",        "rgb10max1"},
    {"rk3326-rgb10max2-linux.dtb",        "rgb10max2"},
    {"rk3326-rgb20s-linux.dtb",           "rgb20s"},
    /*==================  Clone R36s  ===================================*/
    /* fallback 默认为 "clone-r36s" */
    /*==================  GameConsole  ===================================*/
    {"rk3326-r46h-linux.dtb",             "r46h"},
    {"rk3326-r40xxpromax-linux.dtb",      "r40xxpromax"},
    {"rk3326-r40xx-linux.dtb",            "r40xx"},
    {"rk3326-r36hpromax-linux.dtb",       "r36hpromax"},
    {"rk3326-r45h-linux.dtb",             "r45h"},
    {"rk3326-r36splus-linux.dtb",         "r36splus"},
    {"rk3326-r33s-linux.dtb",             "r33s"},
    {"rk3326-r36xx-linux.dtb",            "r36xx"},
    {"rk3326-o30s-linux.dtb",             "o30s"},
    {"rk3326-r36h-linux.dtb",             "r36h"},
    {"rk3326-r50s-linux.dtb",             "r50s"},
    {"rk3326-r50h-linux.dtb",             "r50h"},
    /*==================  Soysauce R36s  ==============================*/
    /* fallback 默认为 "r36s" */
    /*==================  Diium(SZDiiER)  ==============================*/
    {"rk3326-dr28s-linux.dtb",            "dr28s"},
    {"rk3326-d007-linux.dtb",             "d007"},
    /*==================  XiFan HandHelds  ============================*/
    {"rk3326-mymini-linux.dtb",           "mymini"},
    {"rk3326-mini40-linux.dtb",           "mini40"},
    {"rk3326-r36max-type1-linux.dtb",     "r36max"},
    {"rk3326-r36max-type2-linux.dtb",     "r36max"},
    {"rk3326-r36max-type3-linux.dtb",     "r36max"},
    {"rk3326-r36pro-linux.dtb",           "r36pro"},
    {"rk3326-xf35h-linux.dtb",            "xf35h"},
    {"rk3326-rf35h-linux.dtb",            "rf35h"},
    {"rk3326-xf40h-linux.dtb",            "xf40h"},
    {"rk3326-rf40h-linux.dtb",            "rf40h"},
    {"rk3326-dc35v-linux.dtb",            "dc35v"},
    {"rk3326-dc40v-linux.dtb",            "dc40v"},
    {"rk3326-xf40v-linux.dtb",            "xf40v"},
    {"rk3326-xf28-linux.dtb",             "xf28"},
    {"rk3326-r36max2-linux.dtb",          "r36max2"},
    {"rk3326-xf45v-linux.dtb",            "xf45v"},
    {"rk3326-dc45v-linux.dtb",            "dc45v"},
    {"rk3326-rf45v-linux.dtb",            "rf45v"},
    {"rk3326-rf45h-linux.dtb",            "rf45h"},
    {"rk3326-rf55h-linux.dtb",            "rf55h"},
    /*==================  Other  =====================================*/
    {"rk3326-hg36-linux.dtb",             "hg36"},
    {"rk3326-rx6h-linux.dtb",             "rx6h"},
    {"rk3326-xgb36-linux.dtb",            "xgb36"},
    {"rk3326-t16max-linux.dtb",           "t16max"},
    {"rk3326-u8-panel1-linux.dtb",        "u8"},
    {"rk3326-u8-panel2-linux.dtb",        "u8"},
    {"rk3326-rg36-linux.dtb",             "rg36"},
    {"rk3326-rg36pro-linux.dtb",          "rg36pro"},
    {"rk3326-r40s-linux.dtb",             "r40s"},
    /*==================  3326S =====================================*/
    {"rk3326-pixel2s-linux.dtb",          "pixel2s"},
    /*==================  3562  =====================================*/
    {"rk3562-ais.dtb",                    "ais"},
    {"rk3562-ngp45ht.dtb",                "ngp45ht"},
    {"rk3562-xf55h.dtb",                  "xf55h"},
    {"rk3562-rg52mini.dtb",               "rg52mini"},
    {"rk3562-rg43h.dtb",                  "rg43h"},
    {"rk3562-rg43v.dtb",                  "rg43v"},
    {NULL, NULL}
};

/* 去除字符串两端空白 */
static char *trim(char *str) {
    char *end;
    
    while (isspace((unsigned char)*str)) str++;
    
    if (*str == 0) return str;
    
    end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    
    end[1] = '\0';
    
    return str;
}

/* 解析分辨率字符串 */
static void parse_resolution(const char *res_str, int *width, int *height) {
    ResolutionMap *map = resolution_map;
    
    while (map->resolution_str != NULL) {
        if (strcmp(res_str, map->resolution_str) == 0) {
            *width = map->width;
            *height = map->height;
            return;
        }
        map++;
    }
    
    /* 默认值 */
    *width = 640;
    *height = 480;
}

/* 解析摇杆类型 */
static int parse_joystick(const char *joystick_type) {
    if (strcmp(joystick_type, "single") == 0) return 1;
    if (strcmp(joystick_type, "dual") == 0) return 2;
    if (strcmp(joystick_type, "none") == 0) return 0;
    return 1;  /* 默认单摇杆 */
}

/* 从配置表中查找设备 */
static DeviceConfig *find_device_config(const char *device_name) {
    DeviceConfig *config = device_configs;
    
    while (config->name != NULL) {
        if (strcmp(config->name, device_name) == 0) {
            return config;
        }
        config++;
    }
    
    return NULL;
}

/* 从 DTB 映射表中查找设备名称 */
static const char *find_device_by_dtb(const char *dtb_name) {
    DtbMap *map = dtb_mapping;

    /* Clone R36S: 匹配所有 rk3326-r36s-type* DTB */
    if (strncmp(dtb_name, "rk3326-r36s-type", 16) == 0) {
        return "clone-r36s";
    }

    while (map->dtb_name != NULL) {
        if (strcmp(map->dtb_name, dtb_name) == 0) {
            return map->device_name;
        }
        map++;
    }

    return NULL;
}

/* 从 extlinux/extlinux.conf 读取 FDT 行的 dtb 并获取设备名称 (5.10/rk3562) */
static int read_extlinux_conf(char *device_name, size_t max_len) {
    FILE *fp;
    char line[MAX_LINE_LENGTH];

    fp = fopen(EXTLINUX_CONF_FILE, "r");
    if (fp == NULL) {
        return -1;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p = line;
        char *s, *e;
        char dtb_name[128];
        const char *dev_name;

        while (*p == ' ' || *p == '\t') p++;

        /* FDT /rk3562-xxx.dtb */
        if (strncmp(p, "FDT", 3) != 0)
            continue;

        p += 3;
        while (*p == ' ' || *p == '\t') p++;
        /* 去掉前导路径, 取 basename */
        s = strrchr(p, '/');
        s = (s != NULL) ? s + 1 : p;
        e = s;
        while (*e != '\0' && *e != '\n' && *e != '\r' && *e != ' ' && *e != '\t')
            e++;
        fclose(fp);
        if (e == s)
            return -1;
        *e = '\0';

        strncpy(dtb_name, s, sizeof(dtb_name) - 1);
        dtb_name[sizeof(dtb_name) - 1] = '\0';

        dev_name = find_device_by_dtb(dtb_name);
        if (dev_name == NULL) {
            fprintf(stderr, "extlinux.conf 中的 dtb 不在映射表: %s\n", dtb_name);
            return -1;
        }
        strncpy(device_name, dev_name, max_len - 1);
        device_name[max_len - 1] = '\0';
        return 0;
    }

    fclose(fp);
    return -1;
}

/* 从 boot.ini 读取 dtb 并获取设备名称 */
static int read_boot_ini(char *device_name, size_t max_len) {
    FILE *fp;
    char line[MAX_LINE_LENGTH];
    char *dtb_start, *dtb_end;
    char dtb_name[128];
    
    fp = fopen(BOOT_INI_FILE, "r");
    if (fp == NULL) {
        return -1;
    }
    
    device_name[0] = '\0';
    
    while (fgets(line, sizeof(line), fp) != NULL) {
        /* 查找包含 dtb_loadaddr 的行 */
        if (strstr(line, "${dtb_loadaddr}") != NULL) {
            dtb_start = strstr(line, "${dtb_loadaddr}");
            if (dtb_start != NULL) {
                dtb_start += strlen("${dtb_loadaddr}");
                /* 跳过空格 */
                while (*dtb_start == ' ' || *dtb_start == '\t') dtb_start++;
                
                /* 提取 dtb 文件名 */
                dtb_end = dtb_start;
                while (*dtb_end != '\0' && *dtb_end != '\n' && *dtb_end != '\r' && 
                       *dtb_end != ' ' && *dtb_end != '\t') {
                    dtb_end++;
                }
                
                int len = dtb_end - dtb_start;
                if (len > 0 && len < (int)sizeof(dtb_name)) {
                    strncpy(dtb_name, dtb_start, len);
                    dtb_name[len] = '\0';
                    
                    /* 查找映射，未找到则使用默认值 r36s */
                    const char *dev_name = find_device_by_dtb(dtb_name);
                    if (dev_name == NULL) {
                        dev_name = "r36s";
                    }
                    strncpy(device_name, dev_name, max_len - 1);
                    device_name[max_len - 1] = '\0';
                    break;
                }
            }
        }
    }
    
    fclose(fp);
    
    return (device_name[0] != '\0') ? 0 : -1;
}

/* 写入设备名称到 .console 文件 */
static int write_console_file(const char *device_name) {
    FILE *fp;
    
    fp = fopen(CONFIG_FILE, "w");
    if (fp == NULL) {
        return -1;
    }
    
    fprintf(fp, "%s\n", device_name);
    fclose(fp);
    
    return 0;
}

/* 读取 .console 文件并获取设备名称 */
static int read_console_file(char *device_name, size_t max_len) {
    FILE *fp;
    char line[MAX_LINE_LENGTH];
    
    fp = fopen(CONFIG_FILE, "r");
    if (fp == NULL) {
        /* .console 不存在: 先 boot.ini (RK3326), 不存在再 extlinux.conf (5.10/rk3562) */
        if (read_boot_ini(device_name, max_len) == 0 || read_extlinux_conf(device_name, max_len) == 0) {
            /* 写入 .console 文件 */
            write_console_file(device_name);
            return 0;
        }
        fprintf(stderr, "无法打开配置文件: %s (boot.ini / extlinux.conf 均不可用)\n", CONFIG_FILE);
        return -1;
    }
    
    device_name[0] = '\0';
    
    while (fgets(line, sizeof(line), fp) != NULL) {
        /* 跳过注释和空行 */
        char *trimmed = trim(line);
        if (*trimmed == '#' || *trimmed == '\0') {
            continue;
        }
        
        /* 直接读取设备名称 */
        strncpy(device_name, trimmed, max_len - 1);
        device_name[max_len - 1] = '\0';
        break;
    }
    
    fclose(fp);
    
    if (device_name[0] == '\0') {
        fprintf(stderr, "未在配置文件中找到设备信息\n");
        return -1;
    }
    
    return 0;
}

/* 读取系统版本 */
static int read_os_version(char *os_version, size_t max_len) {
    FILE *fp;
    char line[MAX_LINE_LENGTH];
    char *value_start, *value_end;
    
    fp = fopen(OS_RELEASE_FILE, "r");
    if (fp == NULL) {
        strncpy(os_version, "Unknown", max_len - 1);
        os_version[max_len - 1] = '\0';
        return -1;
    }
    
    os_version[0] = '\0';
    
    while (fgets(line, sizeof(line), fp) != NULL) {
        char *trimmed = trim(line);
        
        /* 查找 PRETTY_NAME 字段 */
        if (strncmp(trimmed, "PRETTY_NAME=", 12) == 0) {
            value_start = trimmed + 12;
            
            /* 跳过开头的引号 */
            if (*value_start == '"') {
                value_start++;
            }
            
            /* 查找结尾的引号或行尾 */
            value_end = value_start;
            while (*value_end != '\0' && *value_end != '"' && *value_end != '\n' && *value_end != '\r') {
                value_end++;
            }
            
            int len = value_end - value_start;
            if (len > 0 && len < (int)max_len) {
                strncpy(os_version, value_start, len);
                os_version[len] = '\0';
                
                /* 如果是 Ubuntu 19.10 输出 ArkOS4Clone，Debian 13 输出 dArkOS4Clone，否则输出 NULL */
                if (strcmp(os_version, "Ubuntu 19.10") == 0) {
                    strncpy(os_version, "ArkOS4Clone", max_len - 1);
                } else if (strcmp(os_version, "Debian GNU/Linux 13 (trixie)") == 0) {
                    strncpy(os_version, "dArkOS4Clone", max_len - 1);
                } else {
                    strncpy(os_version, "NULL", max_len - 1);
                }
                os_version[max_len - 1] = '\0';
                break;
            }
        }
    }
    
    fclose(fp);
    
    if (os_version[0] == '\0') {
        strncpy(os_version, "Unknown", max_len - 1);
        os_version[max_len - 1] = '\0';
        return -1;
    }
    
    return 0;
}

/* 当前启动配置是否选择了 HDMI 模式 */
static int display_mode_is_hdmi(void) {
    static const char *files[] = {
        "/boot/extlinux/extlinux.conf",
        "/boot/boot.ini",
    };
    char line[1024];

    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        FILE *fp = fopen(files[i], "r");
        if (!fp)
            continue;
        while (fgets(line, sizeof(line), fp)) {
            if (strstr(line, "rk628_hdmi=1")) {
                fclose(fp);
                return 1;
            }
        }
        fclose(fp);
    }
    return 0;
}

/* 从启动配置读取 HDMI 输出分辨率 */
static int hdmi_output_resolution(int *width, int *height) {
    static const char *files[] = {
        "/boot/extlinux/extlinux.conf",
        "/boot/boot.ini",
    };
    const char *key = "video=HDMI-A-1:";
    char line[1024];
    size_t i;

    for (i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        FILE *fp = fopen(files[i], "r");
        if (!fp)
            continue;
        while (fgets(line, sizeof(line), fp)) {
            char *p = strstr(line, key);
            if (p && sscanf(p + strlen(key), "%dx%d", width, height) == 2) {
                fclose(fp);
                return 1;
            }
        }
        fclose(fp);
    }
    return 0;
}

/* 获取设备信息 */
int get_device_info(DeviceInfo *info) {
    char device_name[64];
    DeviceConfig *config;
    
    if (read_console_file(device_name, sizeof(device_name)) != 0) {
        return -1;
    }
    
    config = find_device_config(device_name);
    if (config == NULL) {
        fprintf(stderr, "未知设备: %s\n", device_name);
        return -1;
    }
    
    /* 填充设备信息 */
    strncpy(info->device_name, config->name, sizeof(info->device_name) - 1);
    info->device_name[sizeof(info->device_name) - 1] = '\0';
    
    parse_resolution(config->resolution_str, &info->screen_width, &info->screen_height);
    info->joystick_count = parse_joystick(config->joystick_type);
    info->hotkey_type = config->hotkey_type;
    info->rotation = config->rotation;
    info->led_type = config->led_type;
    info->otg_type = config->otg_type;
    info->volume_type = config->volume_type;
    info->hdmi_support = config->hdmi_support;
    if (display_mode_is_hdmi()) {
        int hdmi_w, hdmi_h;

        info->rotation = 0;
        if (hdmi_output_resolution(&hdmi_w, &hdmi_h)) {
            info->screen_width = hdmi_w;
            info->screen_height = hdmi_h;
        } else {
            info->screen_width = 1920;
            info->screen_height = 1080;
        }
    }
    
    /* 读取系统版本 */
    read_os_version(info->os_version, sizeof(info->os_version));
    
    return 0;
}

/* 打印设备信息 */
void print_device_info(const DeviceInfo *info) {
    printf("========== 设备信息 ==========\n");
    printf("设备名称:     %s\n", info->device_name);
    printf("屏幕分辨率:   %d x %d\n", info->screen_width, info->screen_height);
    printf("摇杆数量:     %d\n", info->joystick_count);
    printf("热键类型:     %s\n", info->hotkey_type);
    printf("屏幕旋转:     %d 度\n", info->rotation);
    printf("LED类型:      %s\n", info->led_type);
    printf("OTG类型:      %s\n", info->otg_type);
    printf("音量键类型:   %s\n", info->volume_type);
    printf("HDMI支持:     %s\n", info->hdmi_support ? "是" : "否");
    printf("系统版本:     %s\n", info->os_version);
    printf("==============================\n");
}

/* JSON 格式输出 */
void print_device_info_json(const DeviceInfo *info) {
    printf("{\n");
    printf("  \"device_name\": \"%s\",\n", info->device_name);
    printf("  \"screen_width\": %d,\n", info->screen_width);
    printf("  \"screen_height\": %d,\n", info->screen_height);
    printf("  \"joystick_count\": %d,\n", info->joystick_count);
    printf("  \"hotkey_type\": \"%s\",\n", info->hotkey_type);
    printf("  \"rotation\": %d,\n", info->rotation);
    printf("  \"led_type\": \"%s\",\n", info->led_type);
    printf("  \"otg_type\": \"%s\",\n", info->otg_type);
    printf("  \"volume_type\": \"%s\",\n", info->volume_type);
    printf("  \"os_version\": \"%s\"\n", info->os_version);
    printf("}\n");
}

/* Shell 变量格式输出 */
void print_device_info_shell(const DeviceInfo *info) {
    printf("DEVICE_NAME=%s\n", info->device_name);
    printf("SCREEN_WIDTH=%d\n", info->screen_width);
    printf("SCREEN_HEIGHT=%d\n", info->screen_height);
    printf("JOYSTICK_COUNT=%d\n", info->joystick_count);
    printf("HOTKEY_TYPE=%s\n", info->hotkey_type);
    printf("SCREEN_ROTATION=%d\n", info->rotation);
    printf("LED_TYPE=%s\n", info->led_type);
    {
        int fan_present = (access("/sys/devices/platform/pwm-fan", F_OK) == 0 ||
                           system("ls /sys/class/pwm/pwmchip*/pwm0 >/dev/null 2>&1") == 0);
        printf("FAN=%s\n", fan_present ? "yes" : "no");
        printf("FAN_NODE=%s\n", fan_present ? "/sys/devices/platform/pwm-fan" : "none");
    }
    printf("OTG_TYPE=%s\n", info->otg_type);
    printf("VOLUME_TYPE=%s\n", info->volume_type);
    printf("HDMI_SUPPORT=%d\n", info->hdmi_support);
    printf("OS_VERSION=%s\n", info->os_version);
}

void print_usage(const char *program_name) {
    printf("用法: %s [选项]\n", program_name);
    printf("\n选项:\n");
    printf("  -h, --help     显示帮助信息\n");
    printf("  -j, --json     JSON 格式输出\n");
    printf("  -s, --shell    Shell 变量格式输出\n");
    printf("  -n, --name     仅输出设备名称\n");
    printf("  -r, --resolution  仅输出分辨率 (格式: 宽x高)\n");
    printf("  -k, --joystick    仅输出摇杆数量\n");
    printf("  -t, --hotkey      仅输出热键类型\n");
    printf("  -o, --rotation    仅输出屏幕旋转角度\n");
    printf("  -l, --led         仅输出LED类型\n");
    printf("  -O, --otg         仅输出OTG类型\n");
    printf("  -v, --volume      仅输出音量键类型\n");
    printf("  -H, --hdmi        仅输出 HDMI 支持 (1/0)\n");
    printf("  -b, --bootini     仅输出 boot.ini 检测的设备名称\n");
    printf("  -V, --version     仅输出系统版本\n");
}

int main(int argc, char *argv[]) {
    DeviceInfo info;
    int output_format = 0;  /* 0: 普通格式, 1: JSON, 2: Shell */
    int single_output = 0;  /* 单项输出模式 */
    char bootini_device[64] = "";
    
    /* 解析命令行参数 */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--json") == 0) {
            output_format = 1;
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--shell") == 0) {
            output_format = 2;
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--name") == 0) {
            single_output = 1;
        } else if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--resolution") == 0) {
            single_output = 2;
        } else if (strcmp(argv[i], "-k") == 0 || strcmp(argv[i], "--joystick") == 0) {
            single_output = 3;
        } else if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--hotkey") == 0) {
            single_output = 4;
        } else if (strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--rotation") == 0) {
            single_output = 5;
        } else if (strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--led") == 0) {
            single_output = 6;
        } else if (strcmp(argv[i], "-O") == 0 || strcmp(argv[i], "--otg") == 0) {
            single_output = 8;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--volume") == 0) {
            single_output = 10;
        } else if (strcmp(argv[i], "-H") == 0 || strcmp(argv[i], "--hdmi") == 0) {
            single_output = 11;
        } else if (strcmp(argv[i], "-b") == 0 || strcmp(argv[i], "--bootini") == 0) {
            single_output = 7;
        } else if (strcmp(argv[i], "-V") == 0 || strcmp(argv[i], "--version") == 0) {
            single_output = 9;
        }
    }
    
    /* 如果是 -b 选项，直接从 boot.ini 读取 */
    if (single_output == 7) {
        /* rk3326 走 boot.ini; rk3562 走 extlinux.conf (无 boot.ini) */
        if (read_boot_ini(bootini_device, sizeof(bootini_device)) == 0 ||
            read_extlinux_conf(bootini_device, sizeof(bootini_device)) == 0) {
            printf("%s\n", bootini_device);
            return 0;
        } else {
            fprintf(stderr, "无法从 boot.ini/extlinux.conf 读取设备信息\n");
            return 1;
        }
    }
    
    /* 获取设备信息 */
    if (get_device_info(&info) != 0) {
        return 1;
    }
    
    /* 根据模式输出 */
    if (single_output > 0) {
        switch (single_output) {
            case 1: printf("%s\n", info.device_name); break;
            case 2: printf("%dx%d\n", info.screen_width, info.screen_height); break;
            case 3: printf("%d\n", info.joystick_count); break;
            case 4: printf("%s\n", info.hotkey_type); break;
            case 5: printf("%d\n", info.rotation); break;
            case 6: printf("%s\n", info.led_type); break;
            case 8: printf("%s\n", info.otg_type); break;
            case 10: printf("%s\n", info.volume_type); break;
            case 11: printf("%d\n", info.hdmi_support); break;
            case 9: printf("%s\n", info.os_version); break;
        }
    } else {
        switch (output_format) {
            case 1: print_device_info_json(&info); break;
            case 2: print_device_info_shell(&info); break;
            default: print_device_info(&info); break;
        }
    }
    
    return 0;
}
